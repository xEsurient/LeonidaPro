#include "check.hpp"

#include "ol/update.hpp"
#include "ol_loader/authorities.hpp"
#include "ol_loader/install.hpp"
#include "ol_loader/sha256.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace ol;
using namespace ol::loader;

namespace {

std::span<const uint8_t> bytesOfText(const std::string &text) {
    return {reinterpret_cast<const uint8_t *>(text.data()), text.size()};
}

/* A payload, as far as it is looked at. */
std::string payload(const std::string &version = "2.0.0") {
    std::string data(100'000, 'x');
    const auto put = [&data](size_t at, uint64_t value, size_t size) { std::memcpy(data.data() + at, &value, size); };
    put(0, 0x00010102464c457f, 8);
    put(16, 3, 2);
    put(18, 62, 2);
    put(32, 64, 8);
    put(54, 56, 2);
    put(56, 1, 2);
    put(64 + 8, 0x1000, 8);
    put(64 + 32, 0x2000, 8);
    std::memcpy(data.data() + 50'000, version.c_str(), version.size() + 1);
    return data;
}

std::string hex(const Checksum &sum) {
    std::string text;
    for (const uint8_t byte : sum) {
        text += "0123456789abcdef"[byte >> 4];
        text += "0123456789abcdef"[byte & 0xf];
    }
    return text;
}

constexpr const char *releases = "https://github.com/a/b/releases/download/";
const Release release = Release::of(releases, 2'000'000);
const std::string stored = "https://release-assets.githubusercontent.com/some/file?with=a&long=name";

/* The web as the console's library shows it. */
struct Web {
    std::map<std::string, std::string> files; /* or where a file is, after a '>' */
    std::map<std::string, size_t> promised;   /* another length than the file has */
    bool saysLength = true;
    int32_t failsReading = 0; /* after so many bytes */

    std::string address;
    std::string headers;
    size_t at = 0;
    int32_t open = 0;
    int32_t redirects = -1;
    std::string visited; /* where the request was sent, so not where the server was refused */

    /* What is wrong with the certificate of a server, as in namespace refusal. */
    std::map<std::string, uint32_t> servers = {{"github.map.fastly.net", refusal::wrongName}};
    uint32_t date = 0; /* the same for all, when the clock is wrong */
    uint32_t looksAt = refusal::wrongName | refusal::over | refusal::notBegun | refusal::unknownAuthority;
    bool takesChecks = true;
    bool takesAuthorities = true;
    bool saysReasons = true;
    bool isOffline = false;

    uint32_t checks = 0;
    int32_t authorities = 0;
    int32_t loaded = 0; /* authorities, for the settings that are made next */
    uint32_t reasons = 0;
} web;

/* As the console does it, when it does. */
uint32_t refusalOf(const std::string &address) {
    const std::string host = address.substr(8, address.find('/', 8) - 8);
    const uint32_t wrong = web.servers[host] | web.date | (web.authorities == 0 ? refusal::unknownAuthority : 0);
    return (web.checks & 1) != 0 ? wrong & web.checks & web.looksAt : 0;
}

int32_t take() {
    web.open++;
    return 3;
}

int32_t giveBack(int32_t /*id*/) {
    web.open--;
    return 0;
}

const WebLibrary library = {
    .netInit = [] { return 0; },
    .poolCreate = [](const char *, int32_t, int32_t) { return take(); },
    .poolDestroy = giveBack,
    .sslInit = [](size_t) { return take(); },
    .sslTerm = giveBack,
    .httpInit =
        [](int32_t, int32_t, size_t) {
            web.redirects = -1;
            return take();
        },
    .httpTerm = giveBack,
    .createTemplate =
        [](int32_t, const char *, int32_t, int32_t) {
            web.checks = 0;
            web.authorities = web.loaded; /* those that are there now */
            web.loaded = 0;
            web.redirects = -1;
            return take();
        },
    .deleteTemplate = giveBack,
    .setSslCallback =
        [](int32_t, int32_t (*)(), void *) {
            CHECK(false); /* it would take every certificate */
            return 0;
        },
    .setHeaderSize = [](int32_t, size_t) { return 0; },
    .setResolveTimeout = [](int32_t, uint32_t) { return 0; },
    .setConnectTimeout = [](int32_t, uint32_t) { return 0; },
    .setSendTimeout = [](int32_t, uint32_t) { return 0; },
    .setReceiveTimeout = [](int32_t, uint32_t) { return 0; },
    .createConnection = [](int32_t, const char *, int32_t) { return take(); },
    .deleteConnection = giveBack,
    .createRequest =
        [](int32_t, int32_t, const char *address, uint64_t) {
            web.address = address;
            web.at = 0;
            return take();
        },
    .deleteRequest = giveBack,
    .send =
        [](int32_t, const void *, size_t) {
            CHECK_EQUAL(web.redirects, 0);
            web.reasons = refusalOf(web.address);
            if (web.isOffline || web.reasons != 0) {
                return web.isOffline ? -7 : static_cast<int32_t>(0x80435060);
            }
            web.visited += web.address + "\n";
            return 0;
        },
    .status =
        [](int32_t, int32_t *status) {
            const auto file = web.files.find(web.address);
            *status = file == web.files.end() ? 404 : file->second.starts_with(">") ? 302 : 200;
            return 0;
        },
    .read =
        [](int32_t, void *data, size_t size) {
            const std::string &file = web.files[web.address];
            if (web.failsReading != 0 && web.at >= static_cast<size_t>(web.failsReading)) {
                return -9;
            }
            const size_t part = std::min({size, file.size() - web.at, size_t{30'000}});
            std::memcpy(data, file.data() + web.at, part);
            web.at += part;
            return static_cast<int32_t>(part);
        },
    .loadAuthorities =
        [](int32_t, int32_t count, const WebData *const *list, const WebData *own, const WebData *key) {
            CHECK(own == nullptr && key == nullptr);
            for (int32_t i = 0; i < count; i++) {
                const std::string_view text(list[i]->text, list[i]->size);
                CHECK(text.starts_with("-----BEGIN CERTIFICATE-----\n") &&
                      text.ends_with("-----END CERTIFICATE-----\n"));
            }
            web.loaded = web.takesAuthorities ? count : 0;
            return web.takesAuthorities ? 0 : -8;
        },
    .setChecks =
        [](int32_t, uint32_t checks) {
            CHECK_EQUAL(checks, 0x3dU);
            web.checks = web.takesChecks ? checks : 0;
            return web.takesChecks ? 0 : -8;
        },
    .sslError =
        [](int32_t, int32_t *error, uint32_t *reasons) {
            *error = 0;
            *reasons = web.saysReasons ? web.reasons : 0;
            return web.saysReasons ? 0 : -8;
        },
    .setRedirect =
        [](int32_t, int32_t isOn) {
            web.redirects = isOn;
            return 0;
        },
    .headers =
        [](int32_t, char **text, size_t *size) {
            web.headers =
                "HTTP/1.1 302 Found\r\nServer: x\r\nlocation: " + web.files[web.address].substr(1) + "\r\nX: y\r\n\r\n";
            *text = web.headers.data();
            *size = web.headers.size();
            return 0;
        },
    .length =
        [](int32_t, int32_t *isMissing, uint64_t *length) {
            const auto other = web.promised.find(web.address);
            *isMissing = web.saysLength ? 0 : 1;
            *length = other != web.promised.end() ? other->second : web.files[web.address].size();
            return 0;
        },
};

/* Everything as it should be. */
Web goodWeb(const std::string &file = payload()) {
    Web good;
    good.files[release.address] = ">" + stored;
    good.files[stored] = file;
    good.files[release.address + ".sha256"] = ">" + stored + ".sum";
    good.files[stored + ".sum"] = hex(checksumOf(bytesOfText(file))) + "  " + release.name + "\n";
    return good;
}

Download get(const Web &with, const DownloadLimits &limits = {}) {
    web = with;
    std::atomic<int32_t> percent = 0;
    Download download = downloadRelease(library, releases, release, limits, &percent);
    const bool isFine = download.stage == InstallStage::Starting;
    CHECK_EQUAL(web.open, 0);
    CHECK(download.room.file().empty() == !isFine);
    CHECK((download.problem == nullptr) == isFine);
    CHECK(!isFine || !web.saysLength || percent == 100);
    return download;
}

/* Stands for the ELF loader of the console. */
class ElfLoader {
  public:
    /* Closes the connection after `most` bytes. */
    explicit ElfLoader(size_t most = SIZE_MAX) : server_(socket(AF_INET, SOCK_STREAM, 0)) {
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof address;
        constexpr int32_t little = 4096; /* so that a part of the payload waits */
        setsockopt(server_, SOL_SOCKET, SO_RCVBUF, &little, sizeof little);
        CHECK(bind(server_, reinterpret_cast<sockaddr *>(&address), size) == 0 && listen(server_, 4) == 0);
        getsockname(server_, reinterpret_cast<sockaddr *>(&address), &size);
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this, most] {
            for (int connection = 0; (connection = accept(server_, nullptr, nullptr)) >= 0;) {
                errno = 0;
                std::string all;
                char part[4096];
                for (ssize_t n = 0; all.size() < most && (n = read(connection, part, sizeof part)) > 0;) {
                    all.append(part, static_cast<size_t>(n));
                    if (all.size() == static_cast<size_t>(n)) {
                        CHECK(write(connection, "hello", 5) == 5); /* some answer */
                    }
                }
                wasBrokenOff = all.size() < most && errno == ECONNRESET;
                received = all;
                connections++;
                close(connection);
            }
        });
    }
    ~ElfLoader() { stop(); }
    ElfLoader(const ElfLoader &) = delete;
    ElfLoader &operator=(const ElfLoader &) = delete;

    void stop() {
        if (thread_.joinable()) {
            shutdown(server_, SHUT_RDWR);
            thread_.join();
            close(server_);
        }
    }
    [[nodiscard]] uint16_t port() const { return port_; }

    std::string received; /* only after stop() */
    bool wasBrokenOff = false;
    std::atomic<int32_t> connections = 0;

  private:
    int server_;
    uint16_t port_ = 0;
    std::thread thread_;
};

/* They stay, as their threads may still use them. */
Installer &makeInstaller(const Installer::Setup &setup) {
    static auto &all = *new std::vector<Installer *>;
    return *all.emplace_back(new Installer(setup));
}

/* Asks as the menu does, and plays the loader that looks every 50 ms. */
struct Desk {
    explicit Desk(uint16_t port, int32_t own = 1'050'000, bool isRelease = true)
        : installer(makeInstaller({.own = own,
                                   .releases = releases,
                                   .isRelease = isRelease,
                                   .open =
                                       [](WebLibrary &out, bool forReleases) {
                                           CHECK(forReleases);
                                           out = library;
                                           return true;
                                       },
                                   .port = port,
                                   .pollsToWait = 40})) {
        poll();
    }
    void poll() {
        if (const auto answer = installer.poll(box, newest)) {
            box.answer = *answer;
            told.push_back(answer->stage);
        }
    }
    void ask(int32_t version) {
        box.wanted.version = version;
        box.wanted.number++;
        poll();
    }
    bool waitFor(InstallStage stage) {
        for (int32_t i = 0; i < 5'000 && box.answer.stage != stage; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (isBusy(box.answer.stage)) {
                poll();
            }
        }
        return box.answer.stage == stage && box.answer.number == box.wanted.number;
    }

    InstallBox box = {};
    std::optional<int32_t> newest = 2'000'000;
    std::vector<InstallStage> told;
    Installer &installer;
};

} // namespace

TEST(theChecksumIsSha256) {
    const auto sum = [](const std::string &text) { return hex(checksumOf(bytesOfText(text))); };
    CHECK_EQUAL(sum(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK_EQUAL(sum("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK_EQUAL(sum("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK_EQUAL(sum(std::string(1'000'000, 'a')), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(readsTheChecksumOfItsFileOnly) {
    const Checksum right = checksumOf(bytesOfText("abc"));
    const std::string sum = hex(right);
    CHECK(readChecksum(sum + "  a.elf\n", "a.elf") == right);
    CHECK(readChecksum(sum + " *a.elf", "a.elf") == right);
    for (const std::string &wrong : {sum + "  b.elf\n", sum, sum + "\n", std::string(), "z" + sum.substr(1) + "  a.elf",
                                     sum + "  a.elf.x", sum.substr(1) + "  a.elf"}) {
        CHECK(!readChecksum(wrong, "a.elf"));
    }
}

/* The names in .github/workflows/release.yml. */
TEST(knowsWhereAReleaseIs) {
    const Release found = Release::of(releases, 1'051'002);
    CHECK_EQUAL(found.address, "https://github.com/a/b/releases/download/leonidapro-v1.51.2/LeonidaPro-v1.51.2.elf");
    CHECK_EQUAL(found.name, "LeonidaPro-v1.51.2.elf");
    CHECK_EQUAL(found.version, "1.51.2");
}

TEST(goesOnlyToTheRepositoryAndTheFilesOfGitHub) {
    for (const char *right : {"https://github.com/a/b/releases/download/x", "https://objects.githubusercontent.com/",
                              "https://release-assets.githubusercontent.com/a?b=c"}) {
        CHECK(mayGoTo(right, releases));
    }
    for (const char *wrong :
         {"https://github.com/a/c/releases/download/x", "https://github.com/a/b/releases/download/../../../c/x",
          "http://github.com/a/b/releases/download/x", "https://github.com", "https://github.com.example.com/",
          "https://example.com/.githubusercontent.com/", "https://a@example.com/",
          "https://a.githubusercontent.com:81/", "https://xgithubusercontent.com/", "https://.githubusercontent.com/",
          "https://a.githubusercontent.com", "https://example.com\\.githubusercontent.com/",
          "http://a.githubusercontent.com/", "", "/a"}) {
        CHECK(!mayGoTo(wrong, releases));
    }
    CHECK(!mayGoTo("https://a.githubusercontent.com/", ""));
}

TEST(downloadsARelease) {
    const Download download = get(goodWeb());
    CHECK(download.stage == InstallStage::Starting);
    CHECK(std::ranges::equal(download.room.file(), bytesOfText(payload())));
    Web silent = goodWeb();
    silent.saysLength = false;
    CHECK(get(silent).stage == InstallStage::Starting);
}

TEST(saysWhatIsWrongWithADownload) {
    const auto stageOf = [](const std::function<void(Web &)> &change) {
        Web with = goodWeb();
        change(with);
        return get(with).stage;
    };
    const std::string sumPlace = stored + ".sum";
    CHECK(stageOf([](Web &w) { w.files.erase(release.address + ".sha256"); }) == InstallStage::NotFound);
    CHECK(stageOf([](Web &w) { w.files.erase(release.address); }) == InstallStage::NotFound);
    CHECK(stageOf([&](Web &w) { w.files[sumPlace] = "<html>"; }) == InstallStage::Damaged);
    CHECK(stageOf([&](Web &w) { w.files[sumPlace] = std::string(5'000, 'a'); }) == InstallStage::WrongFile);
    CHECK(stageOf([](Web &w) { w.files[stored][5'000] ^= 1; }) == InstallStage::Damaged);
    CHECK(stageOf([](Web &w) { w.promised[stored] = 100'001; }) == InstallStage::CutOff);
    CHECK(stageOf([](Web &w) { w.promised[stored] = 99'999; }) == InstallStage::WrongFile);
    CHECK(stageOf([](Web &w) { w.promised[stored] = 1ULL << 40; }) == InstallStage::WrongFile);
    CHECK(stageOf([](Web &w) { w.failsReading = 60'000; }) == InstallStage::CutOff);
    CHECK(stageOf([](Web &w) {
              w.saysLength = false;
              w.files[stored].pop_back();
          }) == InstallStage::Damaged);
    for (const char *place : {">https://example.com/x", ">http://github.com/a/b/releases/download/x", ">", ">/x"}) {
        CHECK(stageOf([&](Web &w) { w.files[release.address] = place; }) == InstallStage::NotReached);
        CHECK(web.visited.find("example.com") == std::string::npos);
    }
    CHECK(stageOf([](Web &w) { w.files[release.address] = ">" + release.address; }) == InstallStage::NotReached);
    CHECK_EQUAL(std::ranges::count(web.visited, '\n'), 6); /* two for the checksum, and then it gave up */
    CHECK(get(goodWeb(), {.most = 99'999}).stage == InstallStage::WrongFile);
    CHECK(get(goodWeb(), {.patience = std::chrono::seconds(0)}).stage == InstallStage::TooSlow);
    CHECK(get(goodWeb(payload("1.9.0"))).stage == InstallStage::WrongFile);
}

/* Each of these is a console or a network in which the files are fine and must not be taken. */
struct Danger {
    const char *name;
    InstallStage stage;
    std::function<void(Web &)> change;
};

const std::string filesHost = "release-assets.githubusercontent.com";

const std::vector<Danger> dangers = {
    {"nobody known signed", InstallStage::NotTrusted,
     [](Web &w) { w.servers["github.com"] = refusal::unknownAuthority; }},
    {"the same behind the redirect", InstallStage::NotTrusted,
     [](Web &w) { w.servers[filesHost] = refusal::unknownAuthority; }},
    {"the same for all", InstallStage::NotTrusted,
     [](Web &w) {
         w.servers["github.com"] = w.servers[filesHost] = w.servers["github.map.fastly.net"] =
             refusal::unknownAuthority;
     }},
    {"another name", InstallStage::NotTrusted, [](Web &w) { w.servers["github.com"] = refusal::wrongName; }},
    {"another name behind the redirect", InstallStage::NotTrusted,
     [](Web &w) { w.servers[filesHost] = refusal::wrongName; }},
    {"over", InstallStage::WrongDate, [](Web &w) { w.servers["github.com"] = refusal::over; }},
    {"over behind the redirect", InstallStage::WrongDate, [](Web &w) { w.servers[filesHost] = refusal::over; }},
    {"a clock that is late", InstallStage::WrongDate, [](Web &w) { w.date = refusal::over; }},
    {"a clock that is early", InstallStage::WrongDate, [](Web &w) { w.date = refusal::notBegun; }},
    {"over, and nobody known signed", InstallStage::NotTrusted,
     [](Web &w) { w.servers["github.com"] = refusal::over | refusal::unknownAuthority; }},
    {"a console that takes the checks and makes none", InstallStage::CannotCheck, [](Web &w) { w.looksAt = 0; }},
    {"one that does not look at the name", InstallStage::CannotCheck, [](Web &w) { w.looksAt &= ~refusal::wrongName; }},
    {"one that does not look at who signed", InstallStage::CannotCheck,
     [](Web &w) { w.looksAt &= ~refusal::unknownAuthority; }},
    {"one that does not say why", InstallStage::CannotCheck, [](Web &w) { w.saysReasons = false; }},
    {"one without the checks", InstallStage::CannotCheck, [](Web &w) { w.takesChecks = false; }},
    {"one that does not take the authorities", InstallStage::CannotCheck, [](Web &w) { w.takesAuthorities = false; }},
    {"no network", InstallStage::NotReached, [](Web &w) { w.isOffline = true; }},
};

TEST(takesNothingFromAServerThatIsNotProven) {
    for (const Danger &danger : dangers) {
        Web with = goodWeb();
        danger.change(with);
        const Download download = get(with);
        const bool isRight = download.stage == danger.stage;
        CHECK(isRight);
        if (!isRight) {
            printf("    %s: stage %d\n", danger.name, static_cast<int32_t>(download.stage));
        }
        CHECK(web.visited.find(stored + "\n") == std::string::npos); /* the ELF was not even asked for */
    }
}

/* The checksum is right, but then somebody else answers. */
TEST(checksTheServerOfEachFile) {
    Web with = goodWeb();
    const std::string elsewhere = "https://objects.githubusercontent.com/x";
    with.files[release.address] = ">" + elsewhere;
    with.files[elsewhere] = payload();
    CHECK(get(with).stage == InstallStage::Starting);
    with.servers["objects.githubusercontent.com"] = refusal::unknownAuthority;
    const Download download = get(with);
    CHECK(download.stage == InstallStage::NotTrusted);
    CHECK_EQUAL(download.refusal, refusal::unknownAuthority);
}

TEST(sendsNothingToTheElfLoaderFromAServerThatIsNotProven) {
    ElfLoader console;
    for (const Danger &danger : dangers) {
        web = goodWeb();
        danger.change(web);
        Desk desk(console.port());
        desk.ask(2'000'000);
        CHECK(desk.waitFor(danger.stage));
        for (int32_t i = 0; i < 50; i++) {
            desk.poll();
        }
        CHECK(desk.box.answer.stage == danger.stage);
    }
    CHECK_EQUAL(console.connections, 0);
}

TEST(aLibraryWithoutTheChecksInstallsNothing) {
    ElfLoader console;
    Installer &installer = makeInstaller({.own = 1'050'000,
                                          .releases = releases,
                                          .open = [](WebLibrary &, bool) { return false; },
                                          .port = console.port()});
    InstallBox box = {};
    installer.poll(box, 2'000'000);
    box.wanted = {.version = 2'000'000, .number = 1};
    CHECK(installer.poll(box, 2'000'000)->stage == InstallStage::CannotCheck);
    CHECK_EQUAL(console.connections, 0);
}

TEST(takesOnlyAPayloadOfThatVersion) {
    const auto problem = [](const std::string &file) { return findPayloadProblem(bytesOfText(file), "2.0.0"); };
    CHECK(problem(payload()) == nullptr);
    CHECK(problem(payload("12.0.0")) != nullptr);
    CHECK(problem(payload("2.0.01")) != nullptr);
    const auto isRefused = [&](size_t at, char value) {
        std::string data = payload();
        data[at] = value;
        return problem(data) != nullptr;
    };
    CHECK(isRefused(1, 'e'));
    CHECK(isRefused(4, 1));
    CHECK(isRefused(16, 1));
    CHECK(isRefused(18, 40));
    CHECK(isRefused(39, 1)); /* the table is far away */
    CHECK(isRefused(54, 1));
    CHECK(isRefused(56, 0));
    CHECK(isRefused(64 + 39, 1)); /* and a part of it */
    CHECK(problem(payload().substr(0, 1'000)) != nullptr);
    CHECK(problem("") != nullptr);
}

TEST(handsAllOfIt) {
    std::string large(6'000'000, 'a');
    for (size_t i = 0; i < large.size(); i += 1'000) {
        large[i] = static_cast<char>(i / 1'000);
    }
    ElfLoader console;
    {
        Handing handing(console.port());
        CHECK(handing.send(bytesOfText(large)) == InstallStage::Starting);
        handing.finish();
    }
    console.stop();
    CHECK(console.received == large);
    CHECK(!console.wasBrokenOff);
    Handing nobody(console.port());
    CHECK(nobody.send(bytesOfText(large)) == InstallStage::NoElfLoader);
    CHECK_EQUAL(nobody.error(), ECONNREFUSED);

    ElfLoader leaving(100'000);
    Handing broken(leaving.port());
    CHECK(broken.send(bytesOfText(large)) == InstallStage::NotTaken);
}

/* A part of an ELF must not look like a whole one, also when this process ends in the middle of it. */
TEST(aPartEndsWithAnError) {
    const std::string large(6'000'000, 'a');
    const int server = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof address;
    constexpr int32_t little = 4096;
    setsockopt(server, SOL_SOCKET, SO_RCVBUF, &little, sizeof little);
    CHECK(bind(server, reinterpret_cast<sockaddr *>(&address), size) == 0 && listen(server, 1) == 0);
    getsockname(server, reinterpret_cast<sockaddr *>(&address), &size);
    const pid_t sender = fork();
    if (sender == 0) {
        Handing handing(ntohs(address.sin_port));
        handing.send(bytesOfText(large));
        _exit(0);
    }
    const int connection = accept(server, nullptr, nullptr);
    char part[4096];
    CHECK(read(connection, part, sizeof part) > 0);
    kill(sender, SIGKILL);
    waitpid(sender, nullptr, 0);
    ssize_t got = 1;
    while (got > 0) {
        got = read(connection, part, sizeof part);
    }
    CHECK_EQUAL(got, -1);
    CHECK_EQUAL(errno, ECONNRESET);
    close(connection);
    close(server);
}

TEST(installsWhatThePlayerAskedFor) {
    web = goodWeb();
    ElfLoader console;
    Desk desk(console.port());
    for (int32_t i = 0; i < 100; i++) {
        desk.poll();
    }
    CHECK(desk.told.empty()); /* nothing by itself */
    CHECK(web.visited.empty());
    desk.ask(2'000'000);
    CHECK(desk.box.answer.stage == InstallStage::Downloading);
    desk.ask(2'000'000); /* once more, meanwhile */
    CHECK(desk.waitFor(InstallStage::Starting));
    desk.ask(2'000'000);
    CHECK(desk.waitFor(InstallStage::NotStarted)); /* nobody took over */
    console.stop();
    CHECK_EQUAL(console.connections.load(), 1);
    CHECK(console.received == payload());
}

TEST(canBeTriedAgain) {
    web = goodWeb();
    ElfLoader console;
    const uint16_t port = console.port();
    console.stop();
    Desk desk(port);
    desk.ask(2'000'000);
    CHECK(desk.waitFor(InstallStage::NoElfLoader));
    desk.ask(2'000'000);
    CHECK(desk.box.answer.stage == InstallStage::Downloading);
    CHECK(desk.waitFor(InstallStage::NoElfLoader));
}

TEST(installsOnlyTheNewerVersionThatWasFound) {
    web = goodWeb();
    const auto stageFor = [](int32_t version, int32_t own, std::optional<int32_t> newest) {
        Desk desk(1, own);
        desk.newest = newest;
        desk.ask(version);
        return desk.box.answer.stage;
    };
    CHECK(stageFor(2'000'000, 2'000'000, 2'000'000) == InstallStage::NotNewer);
    CHECK(stageFor(2'000'000, 2'000'001, std::nullopt) == InstallStage::NotNewer);
    CHECK(stageFor(2'000'000, 1'000'000, 2'000'001) == InstallStage::NotNewer);
    CHECK(stageFor(-1, 1'000'000, std::nullopt) == InstallStage::NotNewer);
    CHECK(stageFor(2'000'000, 0, std::nullopt) == InstallStage::NotNewer); /* its own version is not known */
    CHECK(web.visited.empty());
}

/* The same version is something new for a test build of it, but an older one never is. */
TEST(aTestBuildCanBecomeItsRelease) {
    for (const auto &[isRelease, own, expected] :
         {std::tuple(true, 2'000'000, InstallStage::NotNewer), std::tuple(false, 2'000'000, InstallStage::NoElfLoader),
          std::tuple(false, 2'000'001, InstallStage::NotNewer)}) {
        web = goodWeb();
        Desk desk(1, own, isRelease);
        desk.newest = 2'000'000;
        desk.ask(2'000'000);
        CHECK(expected == InstallStage::NotNewer ? desk.box.answer.stage == expected : desk.waitFor(expected));
    }
}

TEST(goesOnForALoaderThatWasClosed) {
    Desk desk(1);
    Installer &next = makeInstaller({.own = 1'050'000, .releases = releases});
    desk.box = {.wanted = {.version = 2'000'000, .number = 3},
                .answer = {.number = 3, .stage = InstallStage::Downloading, .percent = 7}};
    const auto answer = next.poll(desk.box, std::nullopt);
    CHECK(answer && answer->stage == InstallStage::NotStarted && answer->number == 3);
    CHECK(!next.poll(desk.box, std::nullopt)); /* the old wish is not done now */
    desk.box = {};                             /* the game closes */
    CHECK(!next.poll(desk.box, std::nullopt));
}
