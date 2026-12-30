#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ol/update.hpp"
#include "ol_loader/manager.hpp"

/* Payload Manager as its PAYLOAD_API.md describes it. */
class FakeManager {
  public:
    struct Slot {
        std::string key;
        std::string kind = "repo";
        std::string version;     /* installed */
        std::string latest = ""; /* in the list that it has now */
        std::string fresh = "";  /* in the one on the web, which refresh=1 gets */
        std::string reason = ""; /* why it cannot be updated */
        bool isStale = false;
        std::string fails = ""; /* the error of an update */
    };

    /* What it does before it was changed is set here, and only read after stop() or between two requests. */
    std::vector<Slot> slots;
    bool isOff = false;
    int32_t level = 1;
    int32_t busyTimes = 0;
    std::chrono::milliseconds delay{0};
    bool endsSlowUpdates = true;
    std::function<std::string(const std::string &path)>
        answers; /* something else than an answer of it, as it is sent */
    std::vector<std::string> requests;

    FakeManager() : server_(socket(AF_INET, SOCK_STREAM, 0)) {
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof address;
        CHECK(bind(server_, reinterpret_cast<sockaddr *>(&address), size) == 0 && listen(server_, 8) == 0);
        getsockname(server_, reinterpret_cast<sockaddr *>(&address), &size);
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this] {
            for (int connection = 0; (connection = accept(server_, nullptr, nullptr)) >= 0;) {
                serve(connection);
                close(connection);
            }
        });
    }
    ~FakeManager() { stop(); }
    FakeManager(const FakeManager &) = delete;
    FakeManager &operator=(const FakeManager &) = delete;

    void stop() {
        if (thread_.joinable()) {
            shutdown(server_, SHUT_RDWR);
            thread_.join();
            close(server_);
        }
    }

    [[nodiscard]] ol::loader::PayloadManager client(int32_t patience = 5'000) const {
        const std::chrono::milliseconds time(patience);
        return ol::loader::PayloadManager(port_, {.connect = time, .info = time, .status = time, .update = time});
    }
    [[nodiscard]] size_t count(const std::string &what) const {
        const std::scoped_lock lock(mutex_);
        size_t found = 0;
        for (const std::string &request : requests) {
            found += request.starts_with(what) ? 1 : 0;
        }
        return found;
    }

    static std::string http(int32_t status, const std::string &body) {
        return "HTTP/1.1 " + std::to_string(status) +
               " X\r\nConnection: close\r\nVary: Origin\r\ncontent-length: " + std::to_string(body.size()) +
               "\r\nContent-Type: application/json\r\n\r\n" + body;
    }
    static std::string error(int32_t status, const std::string &code) {
        return http(status, R"({"ok":false,"error":")" + code + R"(","message":"Some \"text\""})");
    }

  private:
    void serve(int connection) {
        std::string head;
        char letter = 0;
        while (!head.ends_with("\r\n\r\n") && read(connection, &letter, 1) == 1) {
            head += letter;
        }
        const std::string what = head.substr(0, head.find(" HTTP/1.1"));
        {
            const std::scoped_lock lock(mutex_);
            requests.push_back(what);
        }
        const bool isPost = what.starts_with("POST ");
        const std::string path = what.substr(what.find(' ') + 1);
        CHECK(head.find("\r\nX-PLDMGR-Request: 1\r\n") != std::string::npos);
        CHECK(head.find("\r\nContent-Length: 0\r\n") != std::string::npos);
        CHECK(head.find("Origin") == std::string::npos && head.find("Referer") == std::string::npos);
        CHECK(path.find("/launch") == std::string::npos);
        std::string answer = answers ? answers(path) : "";
        if (answer.empty()) {
            if (delay.count() > 0 && isPost && !endsSlowUpdates) {
                std::this_thread::sleep_for(delay);
                return;
            }
            answer = answerTo(path, isPost);
            if (path.find("/info") == std::string::npos) {
                std::this_thread::sleep_for(delay);
            }
        }
        for (size_t at = 0; at < answer.size();) {
            const ssize_t size = send(connection, answer.data() + at, answer.size() - at, MSG_NOSIGNAL);
            if (size <= 0) {
                break;
            }
            at += static_cast<size_t>(size);
        }
    }

    std::string answerTo(const std::string &path, bool isPost) {
        const std::string start = "/api/v1/";
        const std::string name =
            path.starts_with(start) ? path.substr(start.size(), path.find('?') - start.size()) : "";
        if (name == "info" && !isPost) {
            return http(200, R"({"ok":true,"version":"0.6.5","api":)" + std::to_string(level) + R"(,"enabled":)" +
                                 (isOff ? "false" : "true") + R"(,"later":{"x":[1,null]}})");
        }
        if (isOff) {
            return error(403, "api_disabled");
        }
        if (name == "status" && !isPost) {
            return status(path);
        }
        return name == "update" && isPost ? update(path) : error(404, "not_found");
    }

    static std::string part(const std::string &path, const std::string &field) {
        const size_t at = path.find(field + "=");
        std::string value = at == std::string::npos ? "" : path.substr(at + field.size() + 1);
        value = value.substr(0, value.find('&'));
        std::string out;
        for (size_t i = 0; i < value.size(); i++) {
            CHECK(value[i] != '/' && value[i] != '@');
            out += value[i] == '%' ? static_cast<char>(std::stoi(value.substr(i + 1, 2), nullptr, 16)) : value[i];
            i += value[i] == '%' ? 2 : 0;
        }
        return out;
    }

    std::string status(const std::string &path) {
        if (part(path, "id") != "leonidapro") {
            return error(400, "bad_request");
        }
        std::string list;
        for (Slot &slot : slots) {
            slot.latest = part(path, "refresh") == "1" && !slot.fresh.empty() ? slot.fresh : slot.latest;
            const std::string reason = slot.kind == "local" ? "local_slot" : slot.reason;
            const bool isNewer = !slot.latest.empty() && slot.latest != slot.version;
            list += std::string(list.empty() ? "" : ",") + R"({"slot":")" + slot.key + R"(","kind":")" + slot.kind +
                    R"(","installed_version":")" + slot.version +
                    R"(","source_name":"a \u00e9","source_url":"https:\/\/x")" +
                    (slot.latest.empty() ? "" : R"(,"latest_version":")" + slot.latest + "\"") +
                    R"(,"update_available":)" + (isNewer && reason.empty() ? "true" : "false") + R"(,"updatable":)" +
                    (reason.empty() ? "true" : "false") + (reason.empty() ? "" : R"(,"reason":")" + reason + "\"") +
                    R"(,"stale":)" + (slot.isStale ? "true" : "false") + "}";
        }
        return http(200, std::string(R"({"ok":true,"id":"leonidapro","installed":)") +
                             (slots.empty() ? "false" : "true") + R"(,"slots":[)" + list + "]}");
    }

    std::string update(const std::string &path) {
        const std::string key = part(path, "slot");
        for (Slot &slot : slots) {
            if (slot.key != key) {
                continue;
            }
            if (busyTimes > 0) {
                busyTimes--;
                return error(409, "busy");
            }
            if (!slot.fails.empty()) {
                return error(409, slot.fails);
            }
            if (slot.kind == "local" || !slot.reason.empty()) {
                return error(409, slot.kind == "local" ? "local_slot" : slot.reason);
            }
            const std::string before = slot.version;
            slot.version = slot.latest;
            return http(200, std::string(R"({"ok":true,"updated":)") + (before != slot.latest ? "true" : "false") +
                                 R"(,"slot":")" + key + R"(","previous_version":")" + before + R"(","version":")" +
                                 slot.version + "\"}");
        }
        return error(404, "not_installed");
    }

    mutable std::mutex mutex_;
    int server_;
    uint16_t port_ = 0;
    std::thread thread_;
};
