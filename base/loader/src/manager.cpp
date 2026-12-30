#include "ol_loader/manager.hpp"

#include <algorithm>
#include <cerrno>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ol/update.hpp"
#include "ol_loader/json.hpp"

namespace ol::loader {

namespace {

using Clock = std::chrono::steady_clock;

constexpr size_t longestHead = size_t{8} * 1024;
constexpr size_t longestBody = size_t{256} * 1024; /* its own limit */

/* Only inside this console. */
class Connection {
  public:
    explicit Connection(Clock::time_point end) : end_(end), socket_(socket(AF_INET, SOCK_STREAM, 0)) {
        if (socket_ >= 0) {
            fcntl(socket_, F_SETFL, O_NONBLOCK);
#ifdef SO_NOSIGPIPE
            constexpr int on = 1;
            setsockopt(socket_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        }
    }
    ~Connection() {
        if (socket_ >= 0) {
            close(socket_);
        }
    }
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;

    ManagerAnswer open(uint16_t port, std::chrono::milliseconds patience) {
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (socket_ < 0) {
            return ManagerAnswer::NotThere;
        }
        if (connect(socket_, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0) {
            return ManagerAnswer::Fine;
        }
        if (errno != EINPROGRESS) {
            return ManagerAnswer::NotThere;
        }
        if (!waitFor(POLLOUT, std::min(end_, Clock::now() + patience))) {
            return ManagerAnswer::NoAnswer;
        }
        int error = 0;
        socklen_t size = sizeof error;
        const bool isOpen = getsockopt(socket_, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && error == 0;
        return isOpen ? ManagerAnswer::Fine : ManagerAnswer::NotThere;
    }

    bool send(std::string_view text) {
        while (!text.empty()) {
            const ssize_t size = ::send(socket_, text.data(), text.size(), MSG_NOSIGNAL);
            if (size > 0) {
                text.remove_prefix(static_cast<size_t>(size));
            } else if (!isWaiting(size) || !waitFor(POLLOUT, end_)) {
                return false;
            }
        }
        return true;
    }

    /* The next part, empty at the end. */
    ManagerAnswer read(std::string &part) {
        part.resize(4096);
        for (;;) {
            const ssize_t size = recv(socket_, part.data(), part.size(), 0);
            if (size >= 0) {
                part.resize(static_cast<size_t>(size));
                return ManagerAnswer::Fine;
            }
            if (!isWaiting(size)) {
                return ManagerAnswer::Unclear;
            }
            if (!waitFor(POLLIN, end_)) {
                return ManagerAnswer::NoAnswer;
            }
        }
    }

  private:
    static bool isWaiting(ssize_t size) {
        return size < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR);
    }

    [[nodiscard]] bool waitFor(int16_t what, Clock::time_point end) const {
        for (;;) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
            if (left <= 0) {
                return false;
            }
            pollfd place = {.fd = socket_, .events = what, .revents = 0};
            const int result = poll(&place, 1, static_cast<int>(std::min<int64_t>(left, 60'000)));
            if (result == 1) {
                return true;
            }
            if (result < 0 && errno != EINTR) {
                return false;
            }
        }
    }

    Clock::time_point end_;
    int socket_;
};

struct Reply {
    ManagerAnswer answer = ManagerAnswer::Unclear;
    int32_t status = 0;
    std::string body;
};

Reply request(uint16_t port, const std::string &what, std::chrono::milliseconds toConnect,
              std::chrono::milliseconds patience) {
    Connection connection(Clock::now() + patience);
    if (const ManagerAnswer answer = connection.open(port, toConnect); answer != ManagerAnswer::Fine) {
        return {.answer = answer};
    }
    const std::string text = what + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
                             "\r\nX-PLDMGR-Request: 1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    if (!connection.send(text)) {
        return {};
    }
    std::string all;
    std::string part;
    while (all.size() <= longestHead + longestBody) {
        if (const ManagerAnswer answer = connection.read(part); answer != ManagerAnswer::Fine) {
            return {.answer = answer};
        }
        all += part;
        if (const std::optional<HttpAnswer> found = readHttp(all, part.empty())) {
            return {.answer = ManagerAnswer::Fine, .status = found->status, .body = std::string(found->body)};
        }
        if (part.empty()) {
            break;
        }
    }
    return {};
}

/* What every answer has. */
struct Common {
    std::optional<bool> isOk;
    std::string error;

    bool read(JsonReader &json, std::string_view key) {
        if (key == "ok") {
            isOk = json.boolean();
        } else if (key == "error") {
            error = json.string().value_or("");
        } else {
            return false;
        }
        return true;
    }

    [[nodiscard]] ManagerAnswer answer(bool isWhole, int32_t status) const {
        if (!isWhole || !isOk) {
            return status == 404 ? ManagerAnswer::TooOld : ManagerAnswer::Unclear;
        }
        if (*isOk) {
            return status == 200 ? ManagerAnswer::Fine : ManagerAnswer::Unclear;
        }
        return error == "api_disabled"                                 ? ManagerAnswer::Off
               : error == "not_found" || error == "method_not_allowed" ? ManagerAnswer::TooOld
                                                                       : ManagerAnswer::Refused;
    }
};

ManagerCopy readCopy(JsonReader &json) {
    ManagerCopy copy;
    json.object([&](std::string_view key) {
        if (key == "slot") {
            copy.slot = json.string().value_or("");
        } else if (key == "kind") {
            copy.isLocal = json.string() != "repo"; /* one that is not known is left alone as well */
        } else if (key == "installed_version") {
            copy.installed = managerVersion(json.string().value_or(""));
        } else if (key == "latest_version") {
            copy.latest = managerVersion(json.string().value_or(""));
        } else if (key == "updatable") {
            copy.isUpdatable = json.boolean().value_or(false);
        } else if (key == "stale") {
            copy.isStale = json.boolean().value_or(false);
        } else if (key == "reason") {
            copy.reason = json.string().value_or("");
        } else {
            json.skip();
        }
    });
    return copy;
}

bool isSlot(std::string_view slot) {
    constexpr size_t longest = 127;
    return !slot.empty() && slot.size() <= longest &&
           std::ranges::all_of(slot, [](char letter) { return letter > ' ' && letter < 0x7f; });
}

std::string forAddress(std::string_view text) {
    constexpr const char *digits = "0123456789ABCDEF";
    std::string out;
    for (const char letter : text) {
        const bool isPlain = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
                             (letter >= '0' && letter <= '9') || letter == '-' || letter == '.' || letter == '_';
        if (isPlain) {
            out += letter;
        } else {
            const auto byte = static_cast<uint8_t>(letter);
            out += '%';
            out += digits[byte >> 4U];
            out += digits[byte & 0xfU];
        }
    }
    return out;
}

bool isHeader(std::string_view line, std::string_view name) {
    return line.size() > name.size() && line[name.size()] == ':' &&
           std::ranges::equal(line.substr(0, name.size()), name,
                              [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + ('a' - 'A') : a) == b; });
}

std::optional<size_t> readNumber(std::string_view text) {
    constexpr size_t mostDigits = 7;
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    size_t number = 0;
    if (text.empty() || text.size() > mostDigits) {
        return std::nullopt;
    }
    for (const char digit : text) {
        if (digit < '0' || digit > '9') {
            return std::nullopt;
        }
        number = (number * 10) + static_cast<size_t>(digit - '0');
    }
    return number;
}

} // namespace

int32_t managerVersion(std::string_view text) {
    if (text.starts_with('v')) {
        text.remove_prefix(1);
    }
    return versionNumber(text.data(), text.size());
}

std::optional<HttpAnswer> readHttp(std::string_view all, bool isEnded) {
    const size_t end = all.substr(0, longestHead).find("\r\n\r\n");
    if (end == std::string_view::npos || !all.starts_with("HTTP/1.") || all.size() < 13 || all[8] != ' ' ||
        all[12] != ' ') {
        return std::nullopt;
    }
    const std::optional<size_t> status = readNumber(all.substr(9, 3));
    std::optional<size_t> length;
    std::string_view lines = all.substr(0, end);
    while (!lines.empty()) {
        const size_t size = std::min(lines.find("\r\n"), lines.size());
        const std::string_view line = lines.substr(0, size);
        lines.remove_prefix(std::min(size + 2, lines.size()));
        if (isHeader(line, "transfer-encoding")) {
            return std::nullopt; /* it never does that for such an answer */
        }
        if (isHeader(line, "content-length")) {
            const std::optional<size_t> given = readNumber(line.substr(line.find(':') + 1));
            if (!given || (length && length != given)) {
                return std::nullopt;
            }
            length = given;
        }
    }
    const std::string_view body = all.substr(end + 4);
    const bool isWhole = length ? body.size() == *length : isEnded;
    if (!status || !isWhole || body.size() > longestBody) {
        return std::nullopt;
    }
    return HttpAnswer{.status = static_cast<int32_t>(*status), .body = body};
}

ManagerAnswer PayloadManager::check() const {
    const Reply reply = request(port_, "GET /api/v1/info", patience_.connect, patience_.info);
    if (reply.answer != ManagerAnswer::Fine) {
        return reply.answer;
    }
    Common common;
    int32_t level = 0;
    bool isOn = false;
    JsonReader json(reply.body);
    json.object([&](std::string_view key) {
        if (common.read(json, key)) {
            return;
        }
        if (key == "api") {
            level = json.integer().value_or(0);
        } else if (key == "enabled") {
            isOn = json.boolean().value_or(false);
        } else {
            json.skip();
        }
    });
    const ManagerAnswer answer = common.answer(json.isDone(), reply.status);
    if (answer == ManagerAnswer::Unclear) { /* an old one may have a page for every address */
        return ManagerAnswer::TooOld;
    }
    return answer != ManagerAnswer::Fine ? answer
           : level < 1                   ? ManagerAnswer::TooOld
           : isOn                        ? answer
                                         : ManagerAnswer::Off;
}

ManagerStatus PayloadManager::status(std::string_view id, bool isFresh) const {
    constexpr size_t mostCopies = 16;
    const std::string what = "GET /api/v1/status?id=" + forAddress(id) + (isFresh ? "&refresh=1" : "");
    const Reply reply = request(port_, what, patience_.connect, patience_.status);
    if (reply.answer != ManagerAnswer::Fine) {
        return {.answer = reply.answer};
    }
    ManagerStatus status;
    Common common;
    bool hasCopies = false;
    bool isRight = true;
    JsonReader json(reply.body);
    json.object([&](std::string_view key) {
        if (common.read(json, key)) {
            return;
        }
        if (key != "slots" || hasCopies) {
            isRight = isRight && key != "slots";
            json.skip();
            return;
        }
        hasCopies = true;
        json.array([&] {
            const ManagerCopy copy = readCopy(json);
            isRight = isRight && isSlot(copy.slot);
            if (status.copies.size() < mostCopies) {
                status.copies.push_back(copy);
            }
        });
    });
    status.answer = common.answer(json.isDone(), reply.status);
    status.error = common.error;
    if (status.answer == ManagerAnswer::Fine && (!isRight || !hasCopies)) {
        status.answer = ManagerAnswer::Unclear;
    }
    if (status.answer != ManagerAnswer::Fine) {
        status.copies.clear();
    }
    return status;
}

ManagerUpdate PayloadManager::update(std::string_view slot) const {
    const Reply reply =
        request(port_, "POST /api/v1/update?slot=" + forAddress(slot), patience_.connect, patience_.update);
    if (reply.answer != ManagerAnswer::Fine) {
        return {.answer = reply.answer};
    }
    ManagerUpdate update;
    Common common;
    JsonReader json(reply.body);
    json.object([&](std::string_view key) {
        if (common.read(json, key)) {
            return;
        }
        if (key == "updated") {
            update.isUpdated = json.boolean().value_or(false);
        } else if (key == "version") {
            update.version = managerVersion(json.string().value_or(""));
        } else {
            json.skip();
        }
    });
    update.answer = common.answer(json.isDone(), reply.status);
    update.error = common.error;
    return update;
}

} // namespace ol::loader
