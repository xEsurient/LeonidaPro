#include "ol_loader/install.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <utility>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ol/update.hpp"
#include "ol_loader/authorities.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/sha256.hpp"
#include "ol_version.hpp"

namespace ol::loader {

namespace {

InstallStage stageOf(const WebFile &file) {
    constexpr uint32_t date = refusal::over | refusal::notBegun;
    switch (file.result) {
    case WebResult::Refused: {
        const bool isOnlyDate =
            (file.refusal & date) != 0 && (file.refusal & (refusal::wrongName | refusal::unknownAuthority)) == 0;
        return isOnlyDate ? InstallStage::WrongDate : InstallStage::NotTrusted;
    }
    case WebResult::NoCheck:
    case WebResult::Believed:
        return InstallStage::CannotCheck;
    case WebResult::NotFound:
        return InstallStage::NotFound;
    case WebResult::TooSlow:
        return InstallStage::TooSlow;
    case WebResult::CutOff:
        return InstallStage::CutOff;
    case WebResult::TooLarge:
        return InstallStage::WrongFile;
    case WebResult::NoMemory:
        return InstallStage::NoMemory;
    case WebResult::Fine:
    case WebResult::Moved:
    case WebResult::NoAnswer:
        break;
    }
    return InstallStage::NotReached;
}

InstallStage stageOf(const ReleaseChecksum &sum) {
    return sum.stage;
}

/* Whether the library of the console really refuses a server, as nothing says so when it does not: first one that
 * nobody known signed for, then one with another name. Somebody in the network cannot make up either answer: when only
 * the name is wrong, an authority signed, and the library looked at the name. Returns what is wrong, or a file with the
 * result Fine. */
WebFile testChecks(const WebLibrary &web, ReleaseRules rules) {
    constexpr uint32_t others = refusal::unknownAuthority | refusal::over | refusal::notBegun;
    rules.percent = nullptr;
    rules.test = WebTest::NoAuthorities;
    WebFile file = getFile(web, {.address = rightNameAddress, .most = 0, .release = &rules});
    if (file.result == WebResult::Refused && (file.refusal & refusal::unknownAuthority) != 0) {
        rules.test = WebTest::WrongName;
        file = getFile(web, {.address = wrongNameAddress, .most = 0, .release = &rules});
        if (file.result == WebResult::Refused && (file.refusal & (refusal::wrongName | others)) == refusal::wrongName) {
            return {};
        }
        file.refusal &= others; /* the wrong name was meant to be */
        if (file.result == WebResult::Refused) {
            file.problem = "nobody known signed for the test server, though the authorities are loaded";
        }
    }
    if (file.result == WebResult::Refused && (file.refusal & others) == 0) { /* for no reason that is known */
        file.result = WebResult::NoCheck;
        file.problem = "a server was refused, but not for what is wrong with it";
    }
    return file;
}

/* Goes where GitHub sends us, but nowhere else. */
WebFile getReleaseFile(const WebLibrary &web, std::string_view releases, std::string address, size_t most,
                       const ReleaseRules &rules) {
    constexpr int32_t mostSteps = 4;
    WebFile file;
    file.result = WebResult::NoAnswer;
    for (int32_t i = 0; i < mostSteps; i++) {
        if (!mayGoTo(address, releases)) {
            file.problem = "a redirect to somewhere else";
            return file;
        }
        if (std::chrono::steady_clock::now() >= rules.end) {
            file.result = WebResult::TooSlow;
            file.problem = "time";
            return file;
        }
        file = getFile(web, {.address = address.c_str(), .most = most, .release = &rules});
        if (file.result != WebResult::Moved) {
            return file;
        }
        address = file.location;
    }
    file.problem = "too many redirects";
    return file;
}

/* Whether it has this version as a text of its own, as every payload of the menu does. */
bool hasVersion(std::span<const uint8_t> file, std::string_view version) {
    const std::string_view all(reinterpret_cast<const char *>(file.data()), file.size());
    const std::string text = std::string(version) + '\0';
    for (size_t at = all.find(text); at != std::string_view::npos; at = all.find(text, at + 1)) {
        const char before = at == 0 ? '\0' : all[at - 1];
        if (before != '.' && (before < '0' || before > '9')) {
            return true;
        }
    }
    return false;
}

bool isReady(int connection, int16_t what, int milliseconds) {
    pollfd place = {.fd = connection, .events = what, .revents = 0};
    return poll(&place, 1, milliseconds) == 1;
}

ReleaseChecksum getChecksum(const WebLibrary &web, const char *releases, const Release &release,
                            const ReleaseRules &rules) {
    constexpr size_t mostForChecksum = 1024;
    const auto notGot = [](const WebFile &file) {
        return ReleaseChecksum{
            .stage = stageOf(file), .problem = file.problem, .error = file.error, .refusal = file.refusal};
    };
    if (const WebFile test = testChecks(web, rules); test.result != WebResult::Fine) {
        return notGot(test);
    }
    const WebFile file = getReleaseFile(web, releases, release.address + ".sha256", mostForChecksum, rules);
    if (file.result != WebResult::Fine) {
        return notGot(file);
    }
    const std::optional<Checksum> sum = readChecksum(file.room.text(), release.name);
    if (!sum) {
        return {.stage = InstallStage::Damaged, .problem = "the file with the checksum cannot be read"};
    }
    return {.stage = InstallStage::Starting, .value = sum};
}

} // namespace

Release Release::of(const char *releases, int32_t version) {
    char number[24];
    TextWriter out(number);
    appendVersion(out, version);
    const std::string name = std::string(version::menuName) + "-v" + number + ".elf";
    return {.name = name,
            .address = std::string(releases) + version::menuId + "-v" + number + "/" + name,
            .version = number};
}

bool mayGoTo(std::string_view address, std::string_view releases) {
    constexpr std::string_view start = "https://";
    constexpr std::string_view files = ".githubusercontent.com";
    if (releases.empty()) {
        return false;
    }
    if (address.starts_with(releases)) {
        return address.find("..") == std::string_view::npos;
    }
    if (!address.starts_with(start)) {
        return false;
    }
    address.remove_prefix(start.size());
    const std::string_view host = address.substr(0, address.find('/'));
    const bool isPlain = std::ranges::all_of(host, [](char letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '.';
    });
    return host.size() < address.size() && isPlain && host.size() > files.size() && host.ends_with(files);
}

const char *findElfProblem(std::span<const uint8_t> file) {
    constexpr size_t smallest = size_t{64} * 1024;
    constexpr std::array<uint8_t, 7> start = {0x7f, 'E', 'L', 'F', 2, 1, 1}; /* 64 bits, little end first */
    constexpr uint16_t program = 2;
    constexpr uint16_t movable = 3;
    constexpr uint16_t x86 = 62;
    constexpr uint16_t entrySize = 56;
    const auto read = [file]<typename T>(size_t at, T value) {
        std::memcpy(&value, file.data() + at, sizeof value);
        return value;
    };
    if (file.size() < smallest) {
        return "it is too small";
    }
    if (!std::ranges::equal(start, file.first(start.size()))) {
        return "it is no ELF for 64 bits";
    }
    const auto type = read(16, uint16_t{});
    if ((type != program && type != movable) || read(18, uint16_t{}) != x86) {
        return "it is no program for x86-64";
    }
    const auto table = read(32, uint64_t{});
    const auto count = read(56, uint16_t{});
    if (read(54, uint16_t{}) != entrySize || count == 0 || table > file.size() ||
        uint64_t{count} * entrySize > file.size() - table) {
        return "its table of parts is wrong";
    }
    for (uint16_t i = 0; i < count; i++) {
        const size_t entry = table + (size_t{i} * entrySize);
        const auto place = read(entry + 8, uint64_t{});
        const auto size = read(entry + 32, uint64_t{});
        if (place > file.size() || size > file.size() - place) {
            return "a part of it is missing";
        }
    }
    return nullptr;
}

const char *findPayloadProblem(std::span<const uint8_t> file, std::string_view version) {
    const char *const problem = findElfProblem(file);
    return problem || hasVersion(file, version) ? problem : "it is another version";
}

ReleaseChecksum getChecksum(const WebLibrary &web, const char *releases, const Release &release,
                            const DownloadLimits &limits) {
    return getChecksum(web, releases, release, ReleaseRules{.end = std::chrono::steady_clock::now() + limits.patience});
}

Download downloadRelease(const WebLibrary &web, const char *releases, const Release &release,
                         const DownloadLimits &limits, std::atomic<int32_t> *percent) {
    const auto failed = [](InstallStage stage, const char *problem) {
        Download download;
        download.stage = stage;
        download.problem = problem;
        return download;
    };
    const auto notGot = [failed](const auto &file) {
        Download download = failed(stageOf(file), file.problem);
        download.error = file.error;
        download.refusal = file.refusal;
        return download;
    };
    ReleaseRules rules = {.end = std::chrono::steady_clock::now() + limits.patience};
    const ReleaseChecksum wanted = getChecksum(web, releases, release, rules);
    if (!wanted.value) {
        return notGot(wanted);
    }
    rules.percent = percent;
    WebFile file = getReleaseFile(web, releases, release.address, limits.most, rules);
    if (file.result != WebResult::Fine) {
        return notGot(file);
    }
    if (checksumOf(file.room.file()) != *wanted.value) {
        return failed(InstallStage::Damaged, "the checksum is another one");
    }
    if (const char *const problem = findPayloadProblem(file.room.file(), release.version)) {
        return failed(InstallStage::WrongFile, problem);
    }
    Download download;
    download.stage = InstallStage::Starting;
    download.room = std::move(file.room);
    return download;
}

Handing::Handing(uint16_t port) : port_(port), connection_(socket(AF_INET, SOCK_STREAM, 0)) {
    if (connection_ >= 0) {
        fcntl(connection_, F_SETFL, O_NONBLOCK); /* so that nothing here can wait for ever */
        setEnd(false);
#ifdef SO_NOSIGPIPE
        constexpr int on = 1;
        setsockopt(connection_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    }
}

Handing::~Handing() {
    if (connection_ >= 0) {
        close(connection_);
    }
}

/* The ELF loader takes the end of the connection for the end of the ELF. Until all of it was sent, closing is an error
 * for it instead, also when the system closes because this process ended. */
void Handing::setEnd(bool isWhole) const {
    const linger end = {.l_onoff = isWhole ? 0 : 1, .l_linger = 0};
    setsockopt(connection_, SOL_SOCKET, SO_LINGER, &end, sizeof end);
}

/* Only inside this console. */
bool Handing::connect() const {
    constexpr int patience = 5'000;
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port_);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(connection_, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0) {
        return true;
    }
    if (errno != EINPROGRESS) {
        return false;
    }
    if (!isReady(connection_, POLLOUT, patience)) {
        errno = ETIMEDOUT;
        return false;
    }
    int error = 0;
    socklen_t size = sizeof error;
    if (getsockopt(connection_, SOL_SOCKET, SO_ERROR, &error, &size) == 0) {
        errno = error;
    }
    return errno == 0;
}

InstallStage Handing::send(std::span<const uint8_t> payload) {
    constexpr int patience = 10'000; /* for each part */
    if (connection_ < 0 || !connect()) {
        error_ = errno;
        return InstallStage::NoElfLoader;
    }
    while (!payload.empty()) {
        const ssize_t size = ::send(connection_, payload.data(), payload.size(), MSG_NOSIGNAL);
        if (size > 0) {
            payload = payload.subspan(static_cast<size_t>(size));
            continue;
        }
        const int error = errno;
        const bool isFull = size < 0 && (error == EAGAIN || error == EWOULDBLOCK || error == EINTR);
        if (!isFull || !isReady(connection_, POLLOUT, patience)) {
            error_ = isFull ? ETIMEDOUT : error;
            return InstallStage::NotTaken; /* a part of an ELF does not start */
        }
    }
    setEnd(true);
    shutdown(connection_, SHUT_WR); /* that was all */
    return InstallStage::Starting;
}

/* Closing with something unread would throw away what the ELF loader has not read yet. */
void Handing::finish() const {
    constexpr int32_t mostLooks = 20;
    constexpr int patience = 100;
    std::array<char, 1024> answer;
    for (int32_t i = 0; i < mostLooks; i++) {
        if (isReady(connection_, POLLIN, patience) && recv(connection_, answer.data(), answer.size(), 0) <= 0) {
            return;
        }
    }
}

void *Installer::run(void *self) {
    static_cast<Installer *>(self)->work();
    return nullptr;
}

/* Once the payload is handed over, the new version may ask the menu to leave, and then this process ends at any moment.
 * So nothing that matters comes after that. */
void Installer::work() {
    Download download = downloadRelease(web_, setup_.releases, release_, setup_.limits, &percent_);
    problem_ = download.problem;
    error_ = download.error;
    refusal_ = download.refusal;
    size_ = download.room.file().size();
    if (download.stage != InstallStage::Starting) {
        stage_.store(download.stage, std::memory_order_relaxed);
        isDone_.store(true, std::memory_order_release);
        return;
    }
    stage_.store(InstallStage::Starting, std::memory_order_relaxed);
    Handing handing(setup_.port);
    const InstallStage result = handing.send(download.room.file());
    download.room.release(); /* the new version needs memory too */
    if (result != InstallStage::Starting) {
        problem_ =
            result == InstallStage::NoElfLoader ? "nothing listens where payloads go" : "the ELF loader broke off";
        error_ = handing.error();
        stage_.store(result, std::memory_order_relaxed);
    }
    isDone_.store(true, std::memory_order_release);
    if (result == InstallStage::Starting) {
        handing.finish();
    }
}

InstallStage Installer::start(int32_t version, std::optional<int32_t> newest) {
    constexpr size_t stackSize = size_t{1024} * 1024;
    if (setup_.releases[0] == '\0' || setup_.own == 0 || version < setup_.own ||
        (version == setup_.own && setup_.isRelease) || (newest && version != *newest)) {
        log("install: ", version, " is not a newer version that was found; nothing is done");
        return InstallStage::NotNewer;
    }
    if (!setup_.open(web_, true)) {
        return InstallStage::CannotCheck; /* what only an installation needs is missing */
    }
    release_ = Release::of(setup_.releases, version);
    stage_ = InstallStage::Downloading;
    percent_ = 0;
    isDone_ = false;
    log("install: getting ", release_.address);
    pthread_t thread = {};
    pthread_attr_t options;
    if (pthread_attr_init(&options) != 0) {
        return InstallStage::NoMemory;
    }
    pthread_attr_setstacksize(&options, stackSize);
    pthread_attr_setdetachstate(&options, PTHREAD_CREATE_DETACHED);
    const int error = pthread_create(&thread, &options, run, this);
    pthread_attr_destroy(&options);
    if (error != 0) {
        log("install: no thread for it, error ", error);
        return InstallStage::NoMemory;
    }
    isWorking_ = true;
    return InstallStage::Downloading;
}

std::optional<InstallBox::Answer> Installer::poll(const InstallBox &box, std::optional<int32_t> newest) {
    InstallBox::Answer now = told_;
    if (!isFollowing_) { /* the loader before this one may have been closed in the middle of it */
        isFollowing_ = true;
        number_ = box.wanted.number;
        told_ = now = box.answer;
        now.stage = isBusy(now.stage) ? InstallStage::NotStarted : now.stage;
    } else if (box.wanted.number != number_ && box.wanted.number != 0) { /* 0 while the game closes */
        number_ = box.wanted.number;
        now.number = number_;
        if (!isWorking_ && waits_ == 0) {
            now.stage = start(box.wanted.version, newest);
        }
    }
    if (isWorking_) {
        const bool isDone = isDone_.load(std::memory_order_acquire);
        now.stage = stage_.load(std::memory_order_relaxed);
        now.percent = percent_.load(std::memory_order_relaxed);
        if (isDone) {
            isWorking_ = false;
            if (now.stage == InstallStage::Starting) {
                log("install: ", size_, " bytes with the right checksum were handed to the ELF loader");
                waits_ = setup_.pollsToWait;
            } else {
                log("install: FAILED, ", problem_ ? problem_ : "?", ", error ", error_, ", reasons ",
                    static_cast<int32_t>(refusal_), "; this version goes on");
            }
        }
    } else if (waits_ > 0 && --waits_ == 0) {
        log("install: FAILED, the new version did not take over; this version goes on");
        now.stage = InstallStage::NotStarted;
    }
    const bool isSame = now.number == told_.number && now.stage == told_.stage && now.percent == told_.percent;
    told_ = now;
    return isSame ? std::nullopt : std::optional(now);
}

} // namespace ol::loader
