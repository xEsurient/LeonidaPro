#include "check.hpp"
#include "fake_manager.hpp"
#include "payloads.hpp"

#include "ol_loader/authorities.hpp"
#include "ol_loader/by_hand.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/sha256.hpp"
#include "ol_loader/store.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

using namespace ol;
using namespace ol::loader;
namespace fs = std::filesystem;
using State = StoredOne::State;
using Stage = StoreBox::Stage;

extern std::string lastNotification; /* in fake_process.cpp */

namespace {

constexpr const char *releases = "https://github.com/a/b/releases/download/";
constexpr int32_t own = 1'052'000;
const std::string slotKey = "repo/leonidapro@1a2b3c4d";
const std::string source = "a.github.io/b/payloads.json";

/* A web with only the release that runs. How a download can go wrong is in test_install.cpp. */
struct {
    std::string file;
    std::string address;
    std::string headers;
    size_t at = 0;
    bool isOffline = false;
    bool isMissing = false;
    int32_t downloads = 0;
    std::function<void()> whenRead;
} web;

extern const std::string oldFile;

std::string dataAt(const std::string &address) {
    const std::string &file = address.find("v1.51.5") != std::string::npos ? oldFile : web.file;
    if (address.ends_with(".sha256")) {
        std::string text;
        for (const uint8_t byte : checksumOf(bytesOfPayload(file))) {
            text += "0123456789abcdef"[byte >> 4U];
            text += "0123456789abcdef"[byte & 0xfU];
        }
        return text + "  " + address.substr(address.rfind('/') + 1, address.size() - address.rfind('/') - 8) + "\n";
    }
    return file;
}

int32_t three(int32_t /*id*/) {
    return 3;
}

const WebLibrary library = {
    .netInit = [] { return 0; },
    .poolCreate = [](const char *, int32_t, int32_t) { return 3; },
    .poolDestroy = three,
    .sslInit = [](size_t) { return 3; },
    .sslTerm = three,
    .httpInit = [](int32_t, int32_t, size_t) { return 3; },
    .httpTerm = three,
    .createTemplate = [](int32_t, const char *, int32_t, int32_t) { return 3; },
    .deleteTemplate = three,
    .setSslCallback = [](int32_t, int32_t (*)(), void *) { return 0; },
    .setHeaderSize = [](int32_t, size_t) { return 0; },
    .setResolveTimeout = [](int32_t, uint32_t) { return 0; },
    .setConnectTimeout = [](int32_t, uint32_t) { return 0; },
    .setSendTimeout = [](int32_t, uint32_t) { return 0; },
    .setReceiveTimeout = [](int32_t, uint32_t) { return 0; },
    .createConnection = [](int32_t, const char *, int32_t) { return 3; },
    .deleteConnection = three,
    .createRequest =
        [](int32_t, int32_t, const char *address, uint64_t) {
            web.address = address;
            web.at = 0;
            return 3;
        },
    .deleteRequest = three,
    .send =
        [](int32_t, const void *, size_t) {
            return web.isOffline ? -7 : web.address.starts_with(releases) ? 0 : static_cast<int32_t>(0x80435060);
        },
    .status =
        [](int32_t, int32_t *status) {
            web.downloads += web.address.ends_with(".elf") ? 1 : 0;
            *status = web.isMissing ? 404 : 200;
            return 0;
        },
    .read =
        [](int32_t, void *data, size_t size) {
            if (web.whenRead) {
                web.whenRead();
            }
            const std::string all = dataAt(web.address);
            const size_t part = std::min(size, all.size() - web.at);
            std::memcpy(data, all.data() + web.at, part);
            web.at += part;
            return static_cast<int32_t>(part);
        },
    .loadAuthorities = [](int32_t, int32_t, const WebData *const *, const WebData *, const WebData *) { return 0; },
    .setChecks = [](int32_t, uint32_t) { return 0; },
    .sslError =
        [](int32_t, int32_t *error, uint32_t *reasons) { /* the two servers that have to be refused */
                                                         *error = 0;
                                                         *reasons = web.isOffline ? 0
                                                                    : web.address == wrongNameAddress
                                                                        ? refusal::wrongName
                                                                        : refusal::unknownAuthority;
                                                         return 0;
        },
    .setRedirect = [](int32_t, int32_t) { return 0; },
    .headers = [](int32_t, char **, size_t *) { return -1; },
    .length =
        [](int32_t, int32_t *isMissing, uint64_t *length) {
            *isMissing = 0;
            *length = dataAt(web.address).size();
            return 0;
        },
};

const std::string oldFile = markedPayload("1.51.5", "leonidapro", 'o');
const std::string releaseBuild = "1a2b3c4";
const std::string newFile = markedPayload("1.52.0", "leonidapro", 'n', 120'000, releaseBuild);

/* A console with a folder for payloads. It plays the menu and the loader that looks every 50 ms. */
class Console {
  public:
    explicit Console(int32_t version = own)
        : version_(version), root_(fs::temp_directory_path() / ("store-" + std::to_string(getpid()))) {
        fs::remove_all(root_);
        fs::create_directories(root_ + "/payloads");
        fs::create_directories(root_ + "/usb");
        fs::create_directories(root_ + "/menu");
        web = {};
        web.file = newFile;
        lastNotification.clear();
    }
    ~Console() {
        for (int32_t i = 0; i < 5'000 && storer_ && storer_->isWorking(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        fs::remove_all(root_);
    }
    Console(const Console &) = delete;
    Console &operator=(const Console &) = delete;

    /* Another loader begins, as after a start of the console or an installation. */
    void begin(int32_t version, bool hasReplaced = false) {
        version_ = version;
        make(hasReplaced);
    }
    void begin(bool hasReplaced = false) { make(hasReplaced); }

    void poll() {
        if (const auto answer = storer_->poll(box.wanted, moment)) {
            if (answer->texts) {
                box.texts = *answer->texts;
            }
            box.answer = answer->answer;
        }
    }

    /* Until the work is done that this begins. */
    void work(int32_t polls = 1) {
        for (int32_t i = 0; i < polls; i++) {
            poll();
        }
        for (int32_t i = 0; i < 10'000 && (box.answer.stage == Stage::Looking || box.answer.stage == Stage::Updating);
             i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (!storer_->isWorking()) {
                poll();
            }
        }
        CHECK(!storer_->isWorking());
    }
    void ask(StoreBox::What what, bool keepsFile = false) {
        box.wanted = {.what = what, .keepsFile = keepsFile ? 1U : 0U, .number = box.wanted.number + 1};
        work();
        CHECK_EQUAL(box.answer.number, box.wanted.number);
        CHECK(box.answer.stage == Stage::Known);
    }

    void put(const std::string &name, const std::string &text) const {
        std::ofstream(root_ + "/" + name, std::ios::binary) << text;
    }
    [[nodiscard]] std::string get(const std::string &name) const {
        return readFile((root_ + "/" + name).c_str()).value_or("nothing");
    }
    [[nodiscard]] std::string path(const std::string &name) const { return root_ + "/" + name; }
    [[nodiscard]] bool hasWish() const { return fs::exists(path("menu/loader.store")); }
    [[nodiscard]] size_t files() const {
        size_t count = 0;
        for (const auto &one : fs::recursive_directory_iterator(root_)) {
            count += one.is_regular_file() ? 1 : 0;
        }
        return count;
    }

    FakeManager *manager = nullptr;
    StoreBox box = {};
    Storer::Moment moment;
    KeepStep step;
    int32_t patience = 5'000;
    bool replacesByHand = true;
    std::string build = releaseBuild;

    /* As Payload Manager stores what it gets from a computer. Its lists are there too, to see that they stay. */
    void putByHand(const std::string &file, const std::string &name = "LeonidaPro.elf",
                   const std::string &key = "leonidapro", const std::string &kind = "local") const {
        const std::string slot = "pldmgr/payloads/local/" + key;
        fs::create_directories(path(slot));
        put("pldmgr/autoload.txt", "local/" + key + "\n!3000\n");
        put("pldmgr/favorites.txt", "local/" + key + "\n");
        put(slot + "/" + name, file);
        put(slot + "/meta.json", "{\n  \"schema\": 2,\n  \"kind\": \"" + kind + "\",\n  \"filename\": \"" + name +
                                     "\",\n  \"installed_at\": \"2026-12-26T13:34:14+0000\",\n  \"origin\": "
                                     "\"web_upload\",\n  \"origin_detail\": \"\"\n}\n");
    }
    /* All of its folder: what each file has, and which it is. */
    [[nodiscard]] std::map<std::string, std::string> pldmgr(const std::string &without = "") const {
        std::map<std::string, std::string> all;
        for (const auto &one : fs::recursive_directory_iterator(path("pldmgr"))) {
            const std::string name = fs::relative(one.path(), path("pldmgr")).string();
            if (name != without) {
                all[name] = one.is_regular_file() ? readFile(one.path().c_str()).value_or("") : "";
            }
        }
        return all;
    }

  private:
    void make(bool hasReplaced) {
        static auto &all = *new std::vector<Storer *>; /* they stay, as their threads may still use them */
        box = {};
        moment = {};
        storer_ =
            all.emplace_back(new Storer({.own = version_,
                                         .releases = releases,
                                         .build = build,
                                         .id = "leonidapro",
                                         .ownFile = path("menu/LeonidaPro.elf"),
                                         .wish = path("menu/loader.store"),
                                         .folders = {path("menu"), path("payloads"), path("usb"), path("nowhere")},
                                         .managerFolder = path("pldmgr"),
                                         .replacesByHand = replacesByHand,
                                         .manager = manager ? manager->client(patience) : PayloadManager(1),
                                         .hasReplaced = hasReplaced,
                                         .open =
                                             [](WebLibrary &out, bool) {
                                                 out = library;
                                                 return true;
                                             },
                                         .pollsUntilRetry = 10,
                                         .mostTries = 3,
                                         .step = [this] { step ? step() : void(); }}));
    }

    int32_t version_;
    std::string root_;
    Storer *storer_ = nullptr;
};

bool has(const char *text, const std::string &part) {
    return std::string(text).find(part) != std::string::npos;
}

const std::string handFile = "payloads/local/leonidapro/LeonidaPro.elf"; /* in the folder of Payload Manager */
const std::string handBackup = "menu/payload-manager-leonidapro.elf.bak";

} // namespace

TEST(nothingFoundIsSaid) {
    Console console;
    console.begin();
    console.work(100);
    CHECK(console.box.answer.stage == Stage::None); /* nobody asked */
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "None found");
    CHECK(has(console.box.texts.text, "Press to save one for an autoloader: "));
    CHECK_EQUAL(console.box.texts.places, console.path("menu/LeonidaPro.elf"));
    CHECK_EQUAL(console.box.texts.canUpdate, 0U);
    CHECK_EQUAL(console.box.texts.followers, ""); /* an installation makes none by itself */
    CHECK_EQUAL(console.files(), 0U);
    console.ask(StoreBox::What::Update); /* the player pressed twice */
    CHECK(console.get("menu/LeonidaPro.elf") == newFile);
    CHECK_EQUAL(console.files(), 1U);
    CHECK_EQUAL(console.box.texts.row, "1.52.0, LeonidaPro.elf");
    CHECK_EQUAL(console.box.texts.places, "");
    CHECK_EQUAL(web.downloads, 1);
    CHECK_EQUAL(lastNotification, "");
}

/* A copy that nobody knows about may be there, so there is no second one. */
TEST(aFileIsOnlyOfferedWhenThereIsSurelyNone) {
    Console console;
    fs::create_directories(console.path("pldmgr"));
    console.begin(); /* Payload Manager does not run */
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, "");
    CHECK(has(console.box.texts.text, "does not run"));
    console.ask(StoreBox::What::Update);
    CHECK_EQUAL(console.files(), 0U);

    FakeManager manager; /* and here it says that it has none */
    console.manager = &manager;
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, console.path("menu/LeonidaPro.elf"));
    manager.isOff = true;
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, "");
}

const std::string testFile = markedPayload("1.52.0", "leonidapro", 't', 110'000, "local");
const std::string earlyTestFile = markedPayload("1.52.0", "leonidapro", 'e', 110'000); /* from before it had a build ID */

TEST(aReleaseReplacesATestBuildOfItsVersion) {
    for (const std::string &stored : {testFile, earlyTestFile, markedPayload("1.52.0", "leonidapro", 'p', 110'000, "abcdef0")}) {
        Console console;
        console.put("payloads/menu.elf", stored);
        console.putByHand(stored);
        console.begin();
        console.ask(StoreBox::What::Look);
        CHECK_EQUAL(web.downloads, 0); /* only the checksum */
        CHECK(has(console.box.texts.text, "Payload Manager: 1.52.0 test build."));
        CHECK_EQUAL(console.box.texts.canUpdate, 1U);
        CHECK(console.get("payloads/menu.elf") == stored);
        console.ask(StoreBox::What::Update);
        CHECK(console.get("payloads/menu.elf") == newFile);
        CHECK(console.get("payloads/menu.elf.bak") == stored);
        CHECK(console.get("pldmgr/" + handFile) == newFile);
        CHECK(!has(console.box.texts.text, "test build"));
        CHECK_EQUAL(web.downloads, 1);
    }
}

TEST(theReleaseItselfIsNotReplaced) {
    Console console;
    console.put("payloads/menu.elf", newFile);
    console.begin();
    web.isOffline = true; /* nothing has to be asked */
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, "");
    CHECK(has(console.box.texts.text, "1.52.0, the same as this menu. There is nothing to do."));
    CHECK_EQUAL(web.address, "");

    /* The same file by its checksum, though it does not say its build. */
    web.isOffline = false;
    web.file = earlyTestFile;
    console.put("payloads/menu.elf", earlyTestFile);
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, "");
    CHECK(has(console.box.texts.text, "the same as this menu"));
}

TEST(withoutTheChecksumOnlyAKnownTestBuildIsOlder) {
    for (const bool isKnown : {true, false}) {
        Console console;
        console.put("payloads/menu.elf", isKnown ? testFile : earlyTestFile);
        console.begin();
        web.isOffline = true;
        console.ask(StoreBox::What::Look);
        CHECK_EQUAL(console.box.texts.row, isKnown ? "1.52.0 test build, menu.elf" : "1.52.0, menu.elf");
        CHECK_EQUAL(console.box.texts.canUpdate, isKnown ? 1U : 0U);
        console.ask(StoreBox::What::Update);
        CHECK(console.get("payloads/menu.elf") == (isKnown ? testFile : earlyTestFile));
    }
}

/* It cannot tell which of two test builds is newer, and the release may be the older one. */
TEST(aTestBuildLeavesItsVersionAlone) {
    for (const std::string &stored : {testFile, earlyTestFile, newFile}) {
        Console console;
        console.build = "local";
        console.put("payloads/menu.elf", stored);
        console.begin(true);
        console.moment.isProven = true;
        console.work(50);
        CHECK_EQUAL(lastNotification, "");
        console.ask(StoreBox::What::Look);
        CHECK_EQUAL(console.box.texts.row, stored == testFile ? "1.52.0 test build, menu.elf" : "1.52.0, menu.elf");
        CHECK_EQUAL(console.box.texts.places, "");
        CHECK_EQUAL(web.address, "");
        console.ask(StoreBox::What::Update);
        CHECK(console.get("payloads/menu.elf") == stored);
        CHECK_EQUAL(web.downloads, 0);
    }
}

/* Such as one that GitHub built for a pull request. */
TEST(aBuildThatIsNotTheReleaseReplacesNoTestBuild) {
    Console console;
    console.build = "abcdef0";
    console.put("payloads/menu.elf", testFile);
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.canUpdate, 1U); /* only the release itself tells that it is another one */
    console.ask(StoreBox::What::Update);
    CHECK_EQUAL(web.downloads, 1);
    CHECK(console.get("payloads/menu.elf") == testFile);
    CHECK_EQUAL(console.box.texts.places, "");
}

/* The player installs the release from its own test build, and the console may be turned off before it has run. */
TEST(aReleaseThatFollowsATestBuildUpdatesTheStoredCopy) {
    Console console;
    console.build = "local";
    console.put("payloads/menu.elf", testFile);
    console.put("payloads/old.elf", oldFile);
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK(has(console.box.texts.followers, console.path("payloads/menu.elf")));
    console.moment = {.install = InstallStage::Starting, .installs = own};
    console.work();
    CHECK(console.hasWish());

    console.begin(); /* the test build again */
    console.moment.isProven = true;
    console.work(50);
    CHECK_EQUAL(web.downloads, 0);
    CHECK(console.hasWish());
    CHECK(console.get("payloads/menu.elf") == testFile && console.get("payloads/old.elf") == oldFile);

    console.build = releaseBuild;
    console.begin(own, true);
    console.moment.isProven = true;
    console.work();
    CHECK(console.get("payloads/menu.elf") == newFile && console.get("payloads/old.elf") == newFile);
    CHECK(!console.hasWish());
}

TEST(payloadManagerUpdatesItsCopy) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.51.5", .fresh = "v1.52.0"}};
    Console console;
    console.manager = &manager;
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "1.51.5, Payload Manager");
    CHECK_EQUAL(console.box.texts.places, "Payload Manager");
    CHECK_EQUAL(manager.count("GET /api/v1/status?id=leonidapro&refresh=1"), 0U);
    CHECK_EQUAL(manager.count("POST"), 0U);
    console.ask(StoreBox::What::Update);
    CHECK_EQUAL(console.box.texts.row, "1.52.0, Payload Manager");
    CHECK_EQUAL(console.box.texts.text, "Payload Manager: 1.52.0 now.");
    CHECK_EQUAL(console.box.texts.places, "");
    CHECK_EQUAL(manager.count("GET /api/v1/status?id=leonidapro&refresh=1"), 1U);
    CHECK_EQUAL(manager.count("POST"), 1U);
    CHECK_EQUAL(web.downloads, 0); /* it gets the file itself */
    CHECK_EQUAL(console.files(), 0U);
}

TEST(everyCopyInPayloadManagerIsUpdated) {
    FakeManager manager;
    manager.slots = {{.key = "repo/leonidapro@1", .version = "v1.51.5", .latest = "v1.52.0"},
                     {.key = "local/leonidapro", .kind = "local"},
                     {.key = "repo/leonidapro@2", .version = "v1.43.1", .latest = "v1.52.0"},
                     {.key = "repo/leonidapro@3", .version = "v1.43.1", .reason = "source_removed"}};
    Console console;
    console.manager = &manager;
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "4 copies, oldest 1.43.1");
    console.ask(StoreBox::What::Update);
    CHECK_EQUAL(manager.count("POST"), 2U);
    CHECK_EQUAL(manager.count("POST /api/v1/update?id="), 0U); /* that would be ambiguous */
    manager.stop();
    CHECK_EQUAL(manager.slots[0].version, "v1.52.0");
    CHECK_EQUAL(manager.slots[2].version, "v1.52.0");
    CHECK_EQUAL(manager.slots[3].version, "v1.43.1");
}

/* Without a file of ours behind it, all that is known is that it has our name. */
TEST(aCopyByHandThatIsNotKnownAsOursIsExplained) {
    FakeManager manager;
    manager.slots = {{.key = "local/leonidapro", .kind = "local"}};
    Console console;
    console.manager = &manager;
    console.begin();
    for (const StoreBox::What what : {StoreBox::What::Look, StoreBox::What::Update}) {
        console.ask(what);
        CHECK_EQUAL(console.box.texts.row, "Payload Manager, by hand");
        CHECK(has(console.box.texts.text, "it stays as it is"));
        CHECK(has(console.box.texts.text, source));
        CHECK_EQUAL(console.box.texts.places, "");
        CHECK_EQUAL(console.box.texts.followers, "");
    }
    CHECK_EQUAL(manager.count("POST"), 0U);
}

TEST(aCopyAddedByHandIsReplacedInItsPlace) {
    for (const int32_t how : {0, 1, 2, 3}) { /* it runs, does not run, its API is off, it is too old */
        FakeManager manager;
        manager.slots = {{.key = "local/leonidapro", .kind = "local"}};
        manager.isOff = how == 2;
        if (how == 3) {
            manager.answers = [](const std::string &) { return FakeManager::http(404, "x"); };
        }
        Console console;
        console.manager = how == 1 ? nullptr : &manager;
        console.putByHand(oldFile);
        const auto others = console.pldmgr(handFile);
        console.begin();
        console.ask(StoreBox::What::Look);
        CHECK_EQUAL(console.box.texts.row, "1.51.5, Payload Manager");
        CHECK_EQUAL(console.box.texts.text, "Payload Manager: 1.51.5.");
        CHECK_EQUAL(console.box.texts.places, "Payload Manager");
        CHECK_EQUAL(console.box.texts.followers, "Payload Manager");
        CHECK(console.get("pldmgr/" + handFile) == oldFile);
        console.ask(StoreBox::What::Update);
        CHECK(console.get("pldmgr/" + handFile) == newFile);
        CHECK(console.get(handBackup) == oldFile);
        CHECK(console.pldmgr(handFile) == others); /* nothing else changed, and nothing new is there */
        CHECK_EQUAL(console.box.texts.row, "1.52.0, Payload Manager");
        CHECK(has(console.box.texts.text, "1.52.0 now. The one before is in " + console.path("menu") + " as .bak."));
        CHECK_EQUAL(console.box.texts.places, "");
        CHECK_EQUAL(manager.count("POST"), 0U);
        CHECK_EQUAL(web.downloads, 1);
        CHECK(!console.hasWish());
        console.ask(StoreBox::What::Update); /* nothing left */
        CHECK_EQUAL(web.downloads, 1);
    }
}

TEST(aCopyByHandFollowsAnInstallation) {
    for (const bool isTold : {true, false}) {
        Console console;
        if (isTold) {
            console.putByHand(oldFile);
        }
        console.begin(1'051'005);
        console.ask(StoreBox::What::Look);
        CHECK_EQUAL(console.box.texts.followers, isTold ? "Payload Manager" : "");
        console.putByHand(oldFile); /* or only after the player looked, so they did not agree to it */
        console.moment = {.install = InstallStage::Starting, .installs = own};
        console.work();
        console.begin(own, true);
        console.work(50);
        CHECK(console.get("pldmgr/" + handFile) == oldFile); /* it did not prove itself yet */
        console.moment.isProven = true;
        console.work();
        CHECK(console.get("pldmgr/" + handFile) == (isTold ? newFile : oldFile));
        CHECK_EQUAL(web.downloads, isTold ? 1 : 0);
        CHECK(!console.hasWish());
    }
}

/* One from a catalog goes through Payload Manager, and the one added by hand through its folder. */
TEST(bothKindsInPayloadManagerAreUpdated) {
    FakeManager manager;
    manager.slots = {{.key = "local/leonidapro", .kind = "local"},
                     {.key = slotKey, .version = "v1.43.1", .latest = "v1.52.0"}};
    Console console;
    console.manager = &manager;
    console.putByHand(oldFile);
    const std::string ofCatalog = "pldmgr/payloads/repo/leonidapro@1a2b3c4d/LeonidaPro.elf";
    fs::create_directories(console.path("pldmgr/payloads/repo/leonidapro@1a2b3c4d"));
    console.put(ofCatalog, oldFile);
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "2 copies, oldest 1.43.1");
    console.ask(StoreBox::What::Update);
    CHECK_EQUAL(manager.count("POST /api/v1/update?slot=repo"), 1U);
    CHECK_EQUAL(manager.count("POST"), 1U);
    CHECK(console.get("pldmgr/" + handFile) == newFile);
    CHECK(console.get(ofCatalog) == oldFile);

    /* When it does not run, the other one is not known, and that is said. */
    console.manager = nullptr;
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK(has(console.box.texts.text, "does not run"));
}

TEST(onlyWhatIsOursInPayloadManagerIsTouched) {
    Console console;
    console.putByHand(markedPayload("1.0.0", "other"), "LeonidaPro.elf", "other");
    console.putByHand(oldFile, "LeonidaPro.elf", "from-catalog", "repo");
    console.putByHand(oldFile, "LeonidaPro.elf", ".txn-old");
    console.putByHand(oldFile, "LeonidaPro.elf", "outside");
    console.putByHand(oldFile, "LeonidaPro.elf", "damaged");
    console.putByHand(oldFile, "LeonidaPro.elf", "without");
    console.putByHand(oldFile, "LeonidaPro.elf", "second");
    const std::string local = "pldmgr/payloads/local/";
    console.put(local + "outside/meta.json", R"({"kind": "local", "filename": "../damaged/LeonidaPro.elf"})");
    console.put(local + "damaged/meta.json", R"({"kind": "local", "filename": "LeonidaPro.elf")");
    fs::remove(console.path(local + "without/meta.json"));
    console.put(local + "second/meta.json", R"({"kind": "local", "filename": "Other.elf"})");
    fs::create_directories(console.path("elsewhere"));
    console.put("elsewhere/LeonidaPro.elf", oldFile);
    console.put("elsewhere/meta.json", R"({"kind": "local", "filename": "LeonidaPro.elf"})");
    fs::create_directory_symlink(console.path("elsewhere"), console.path(local + "link"));
    fs::create_directories(console.path(local + "linked"));
    console.put(local + "linked/meta.json", R"({"kind": "local", "filename": "LeonidaPro.elf"})");
    fs::create_symlink(console.path("elsewhere/LeonidaPro.elf"), console.path(local + "linked/LeonidaPro.elf"));
    const auto before = console.pldmgr();
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, "");
    console.ask(StoreBox::What::Update);
    CHECK(console.pldmgr() == before);
    CHECK(console.get("elsewhere/LeonidaPro.elf") == oldFile);
    CHECK_EQUAL(web.downloads, 0);

    /* And not at all when its whole folder is somewhere else. */
    fs::remove_all(console.path("pldmgr"));
    console.putByHand(oldFile);
    fs::rename(console.path("pldmgr"), console.path("moved"));
    fs::create_directory_symlink(console.path("moved"), console.path("pldmgr"));
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, "");
}

/* Its own work goes first. It never waits for us, as nothing tells it to. */
TEST(aCopyByHandWaitsWhilePayloadManagerStores) {
    for (const std::string sign : {"pldmgr/payloads/local/.txn-a1b2c3", "pldmgr/payloads/.upload-a1b2c3"}) {
        for (const bool isBefore : {true, false}) { /* the download */
            Console console;
            console.putByHand(oldFile);
            console.begin();
            console.ask(StoreBox::What::Look);
            const auto work = [&] { fs::create_directories(console.path(sign)); };
            if (isBefore) {
                work();
            } else {
                web.whenRead = work;
            }
            console.ask(StoreBox::What::Update);
            web.whenRead = nullptr;
            CHECK(has(console.box.texts.text, "It is busy"));
            CHECK(console.get("pldmgr/" + handFile) == oldFile);
            CHECK(console.hasWish());
            CHECK_EQUAL(web.downloads, isBefore ? 0 : 1);
            fs::remove_all(console.path(sign));
            console.work(11);
            CHECK(console.get("pldmgr/" + handFile) == newFile);
            CHECK(!console.hasWish());
        }
        /* What a crash left there long ago. */
        Console console;
        console.putByHand(oldFile);
        fs::create_directories(console.path(sign));
        fs::last_write_time(console.path(sign), fs::file_time_type::clock::now() - std::chrono::hours(1));
        console.begin();
        console.ask(StoreBox::What::Look);
        console.ask(StoreBox::What::Update);
        CHECK(console.get("pldmgr/" + handFile) == newFile);
    }
}

/* Payload Manager moves the whole folder away and puts another in its place, at each moment of our work. */
TEST(whatPayloadManagerStoresMeanwhileStays) {
    const std::string sent = markedPayload("1.51.4", "leonidapro", 's', 130'000);
    const std::string slot = "pldmgr/payloads/local/leonidapro";
    for (const bool isRemoved : {false, true}) {
        for (int32_t last = 1; last <= 7; last++) {
            Console console;
            console.putByHand(oldFile);
            console.begin();
            console.ask(StoreBox::What::Look);
            int32_t steps = 0;
            console.step = [&] {
                if (++steps == last) {
                    fs::remove_all(console.path(slot));
                    if (!isRemoved) {
                        console.putByHand(sent);
                    }
                }
            };
            console.ask(StoreBox::What::Update);
            console.step = nullptr;
            if (isRemoved) {
                CHECK(!fs::exists(console.path(slot)));
            } else {
                CHECK(console.get("pldmgr/" + handFile) == sent || steps < last);
            }
        }
    }
}

/* The console is turned off before each step. Its folder never has anything but a whole payload under its own name. */
TEST(aCopyByHandIsWholeWheneverItStops) {
    struct Off {};
    for (int32_t last = 1; last <= 7; last++) {
        Console console;
        console.putByHand(oldFile);
        const auto others = console.pldmgr(handFile);
        std::vector<HandCopy> copies = findByHand(console.path("pldmgr"), console.path("menu"), "leonidapro");
        CHECK_EQUAL(copies.size(), 1U);
        CHECK_EQUAL(copies[0].slot, "local/leonidapro");
        int32_t steps = 0;
        try {
            replaceFound(copies[0].file, bytesOfPayload(newFile), "leonidapro", [&] {
                if (++steps == last) {
                    throw Off();
                }
            });
        } catch (const Off &) {
        }
        const std::string now = console.get("pldmgr/" + handFile);
        CHECK(now == oldFile || now == newFile);
        CHECK(console.pldmgr(handFile) == others);
        copies = findByHand(console.path("pldmgr"), console.path("menu"), "leonidapro");
        CHECK(replaceFound(copies[0].file, bytesOfPayload(newFile), "leonidapro").result == KeepResult::Done);
        CHECK(console.get("pldmgr/" + handFile) == newFile);
        CHECK(console.pldmgr(handFile) == others);
    }
}

TEST(aDownloadThatFailsChangesNothingInPayloadManager) {
    Console console;
    console.putByHand(oldFile);
    const auto before = console.pldmgr();
    console.begin();
    console.ask(StoreBox::What::Look);
    web.isMissing = true;
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "GitHub does not have 1.52.0"));
    CHECK(console.pldmgr() == before);
    CHECK_EQUAL(console.get(handBackup), "nothing");
}

TEST(aNameWithAnOlderVersionStaysInPayloadManager) {
    Console console;
    console.putByHand(oldFile, "LeonidaPro-1.51.5.elf");
    console.begin();
    console.ask(StoreBox::What::Look);
    console.ask(StoreBox::What::Update);
    CHECK(console.get("pldmgr/payloads/local/leonidapro/LeonidaPro-1.51.5.elf") == newFile);
    CHECK(has(console.box.texts.text, "Its name stays"));
}

/* All of it can be turned off in one place. */
TEST(copiesByHandCanBeLeftAlone) {
    FakeManager manager;
    manager.slots = {{.key = "local/leonidapro", .kind = "local"}};
    Console console;
    console.manager = &manager;
    console.replacesByHand = false;
    console.putByHand(oldFile);
    const auto before = console.pldmgr();
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "Payload Manager, by hand");
    console.ask(StoreBox::What::Update);
    CHECK(console.pldmgr() == before);
}

TEST(aListThatIsLateIsAskedAgain) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.51.5"}};
    Console console;
    console.manager = &manager;
    console.begin();
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "does not know 1.52.0 yet"));
    CHECK(console.hasWish());
    CHECK_EQUAL(manager.count("POST"), 0U);
    manager.slots[0].fresh = "v1.52.0";
    console.work(11);
    CHECK_EQUAL(console.box.texts.row, "1.52.0, Payload Manager");
    CHECK(has(lastNotification.c_str(), "1.52.0 now"));
    CHECK(!console.hasWish());

    /* Not for ever. */
    manager.slots[0] = {.key = slotKey, .version = "v1.51.5", .latest = "v1.51.5"};
    console.ask(StoreBox::What::Update);
    for (int32_t i = 0; i < 10; i++) {
        console.work(11);
    }
    CHECK_EQUAL(manager.count("GET /api/v1/status?id=leonidapro&refresh=1"), 2U + 3U);
    CHECK(!console.hasWish());
}

TEST(aBusyPayloadManagerIsAskedAgain) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.52.0"}};
    manager.busyTimes = 1;
    Console console;
    console.manager = &manager;
    console.begin();
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "busy"));
    console.work(11);
    CHECK_EQUAL(console.box.texts.row, "1.52.0, Payload Manager");
}

TEST(everyErrorOfAnUpdateIsSaid) {
    FakeManager manager;
    Console console;
    console.manager = &manager;
    console.begin();
    for (const auto &[error, words] :
         std::vector<std::pair<std::string, std::string>>{{"local_slot", "added by hand"},
                                                          {"source_removed", "Its source is gone"},
                                                          {"not_in_catalog", "Its source is gone"},
                                                          {"download_failed", "The download did not work"},
                                                          {"internal_error", "could not be updated"},
                                                          {"not_installed", "not there any more"},
                                                          {"something new", "could not be updated"}}) {
        manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.52.0", .fails = error}};
        console.ask(StoreBox::What::Look);
        console.ask(StoreBox::What::Update);
        CHECK_EQUAL(std::string(console.box.texts.text).find(words) != std::string::npos ? words
                                                                                         : console.box.texts.text,
                    words);
        CHECK_EQUAL(console.hasWish(), error == "download_failed");
    }
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .isStale = true}};
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "The download did not work"));
}

/* It would become the stored one without having run here. */
TEST(aNewerVersionThanTheRunningOneIsNotTaken) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.53.0"}};
    Console console;
    console.manager = &manager;
    console.begin();
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "Install that one here first"));
    CHECK_EQUAL(manager.count("POST"), 0U);
}

TEST(anUpdateThatTakesTooLongIsLookedAtAgain) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.52.0"}};
    manager.answers = [&manager](const std::string &path) {
        if (path.find("update") != std::string::npos) {
            manager.slots[0].version = "v1.52.0"; /* it is done, but the answer does not come */
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            return std::string("x");
        }
        return std::string();
    };
    Console console;
    console.manager = &manager;
    console.patience = 300;
    console.begin();
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.row, "1.52.0") ||
          has(console.box.texts.text, "busy")); /* the fake one may still sleep */
    console.work(11);
    console.work(11);
    CHECK_EQUAL(console.box.texts.row, "1.52.0, Payload Manager");
}

TEST(saysWhyPayloadManagerDoesNotAnswer) {
    Console console;
    fs::create_directories(console.path("pldmgr"));
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK(has(console.box.texts.row, "does not run"));
    CHECK(has(console.box.texts.text, "Start it"));
    FakeManager manager;
    console.manager = &manager;
    manager.isOff = true;
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "Payload API is off");
    manager.isOff = false;
    manager.answers = [](const std::string &) { return FakeManager::http(404, "x"); };
    console.ask(StoreBox::What::Look);
    CHECK(has(console.box.texts.text, "0.6.5"));
    manager.answers = [](const std::string &path) {
        return path.find("status") != std::string::npos ? FakeManager::http(200, "{") : "";
    };
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "No clear answer");
    CHECK_EQUAL(manager.count("POST"), 0U);
}

TEST(replacesTheFilesThatWereShown) {
    Console console;
    console.put("payloads/Menu-v1.51.5.elf", oldFile);
    console.put("payloads/other.elf", markedPayload("1.0.0", "other"));
    console.begin();
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.row, "1.51.5, Menu-v1.51.5.elf");
    CHECK_EQUAL(console.box.texts.places, console.path("payloads/Menu-v1.51.5.elf"));
    CHECK_EQUAL(web.downloads, 0);
    CHECK_EQUAL(console.files(), 2U);
    console.put("usb/menu.elf", oldFile); /* after the player looked */
    console.ask(StoreBox::What::Update);
    CHECK(console.get("payloads/Menu-v1.51.5.elf") == newFile);
    CHECK(console.get("payloads/Menu-v1.51.5.elf.bak") == oldFile);
    CHECK(console.get("usb/menu.elf") == oldFile);
    CHECK_EQUAL(console.box.texts.places, console.path("usb/menu.elf")); /* that is for the next press */
    CHECK_EQUAL(web.downloads, 1);
    CHECK(has(console.box.texts.text, "Its name stays"));
    console.ask(StoreBox::What::Update);
    CHECK(!has(console.box.texts.text, "Its name stays")); /* that was the other one */
    CHECK(console.get("usb/menu.elf") == newFile);
    CHECK_EQUAL(console.files(), 5U);
    console.ask(StoreBox::What::Update); /* nothing left */
    CHECK_EQUAL(web.downloads, 2);
    CHECK(!console.hasWish());
}

TEST(aDownloadThatFailsChangesNoFile) {
    Console console;
    console.put("payloads/menu.elf", oldFile);
    console.begin();
    console.ask(StoreBox::What::Look);
    web.isMissing = true;
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "GitHub does not have 1.52.0"));
    CHECK(!console.hasWish());
    web.isMissing = false;
    web.file = markedPayload("1.52.0", "other"); /* the right version and checksum, but not our menu */
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "could not be trusted"));
    web.file = newFile;
    web.isOffline = true;
    console.ask(StoreBox::What::Update);
    CHECK(has(console.box.texts.text, "tries it again"));
    CHECK(console.hasWish());
    CHECK(console.get("payloads/menu.elf") == oldFile);
    CHECK_EQUAL(console.files(), 2U);
    web.isOffline = false;
    console.work(11);
    CHECK(console.get("payloads/menu.elf") == newFile);
}

TEST(aFileOfOurOwnIsAnOption) {
    Console console;
    console.begin();
    console.ask(StoreBox::What::Look, true);
    CHECK_EQUAL(console.box.texts.places, console.path("menu/LeonidaPro.elf"));
    CHECK_EQUAL(console.files(), 0U);
    console.ask(StoreBox::What::Update, true);
    CHECK(console.get("menu/LeonidaPro.elf") == newFile);
    CHECK_EQUAL(console.files(), 1U);
    console.ask(StoreBox::What::Look, false); /* from now on it is a copy like any other */
    CHECK_EQUAL(console.box.texts.row, "1.52.0, LeonidaPro.elf");
}

/* The whole way: the old version installs the new one, which then updates the stored copies. */
TEST(theStoredCopyFollowsAnInstallation) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.51.5", .fresh = "v1.52.0"}};
    Console console;
    console.manager = &manager;
    console.put("payloads/menu.elf", oldFile);
    console.begin(1'051'005);
    console.ask(StoreBox::What::Look);
    CHECK_EQUAL(console.box.texts.places, ""); /* they are as the running one */
    CHECK_EQUAL(console.box.texts.followers, "Payload Manager, " + console.path("payloads/menu.elf"));
    console.put("usb/menu.elf", oldFile); /* not shown, so not agreed to */
    console.moment = {.install = InstallStage::Downloading, .installs = own};
    console.work(20);
    CHECK(!console.hasWish());
    console.moment.install = InstallStage::Starting;
    console.work();
    CHECK(console.hasWish());

    console.begin(own, true);
    console.work(100);
    CHECK_EQUAL(manager.count("POST"), 0U); /* it did not prove itself yet */
    CHECK(console.get("payloads/menu.elf") == oldFile);
    console.moment.isProven = true;
    console.work();
    CHECK_EQUAL(manager.count("POST"), 1U);
    CHECK(console.get("payloads/menu.elf") == newFile);
    CHECK(console.get("usb/menu.elf") == oldFile);
    CHECK(!console.hasWish());
    CHECK(has(lastNotification.c_str(), "1.52.0 now"));
    const size_t requests = manager.count("");
    console.work(100);
    CHECK_EQUAL(manager.count(""), requests); /* once */
}

TEST(aVersionThatDoesNotComeChangesNothing) {
    Console console;
    console.put("payloads/menu.elf", oldFile);
    console.begin(1'051'005);
    console.ask(StoreBox::What::Look);
    console.moment = {.install = InstallStage::Starting, .installs = own};
    console.work();
    CHECK(console.hasWish());
    console.moment.install = InstallStage::NotStarted;
    console.work();
    CHECK(!console.hasWish());

    /* It came, but the game crashed before it proved itself. The next start has the old version. */
    console.moment.install = InstallStage::Starting;
    console.work();
    console.begin(own, true);
    console.work(50);
    console.begin(1'051'005);
    console.moment.isProven = true;
    console.work(50);
    CHECK(console.get("payloads/menu.elf") == oldFile);
    CHECK_EQUAL(web.downloads, 0);
}

/* The console was turned off while the new version worked on it, so the old one starts again. */
TEST(theOldVersionEndsWhatANewOneBegan) {
    Console console;
    console.put("payloads/menu.elf", oldFile);
    writeWish(console.path("menu/loader.store"),
              {.version = own, .isProven = true, .files = {console.path("payloads/menu.elf")}});
    console.begin(1'051'005);
    console.work(10);
    CHECK(console.get("payloads/menu.elf") == oldFile);
    console.moment.isProven = true;
    console.work();
    CHECK(console.get("payloads/menu.elf") == newFile);
    CHECK(!console.hasWish());
}

TEST(anInstallationIsNotDisturbed) {
    Console console;
    console.put("payloads/menu.elf", oldFile);
    writeWish(console.path("menu/loader.store"), {.version = own, .files = {console.path("payloads/menu.elf")}});
    console.begin();
    console.moment = {.install = InstallStage::Downloading, .installs = 1'053'000, .isProven = true};
    console.work(50);
    CHECK_EQUAL(web.downloads, 0);
    console.moment.install = InstallStage::NotReached;
    console.work();
    CHECK(console.get("payloads/menu.elf") == newFile);
}

/* Such as from 1.51.5, which writes nothing down, or from a computer. */
TEST(aVersionThatReplacedAnotherTellsAboutAnOlderCopy) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.52.0"}};
    Console console;
    console.manager = &manager;
    console.begin(true);
    console.moment.isProven = true;
    console.work();
    CHECK(has(lastNotification.c_str(), "Payload Manager: 1.51.5"));
    CHECK_EQUAL(manager.count("POST"), 0U);
    CHECK_EQUAL(console.files(), 0U);
    lastNotification.clear();
    manager.slots[0].version = "v1.52.0";
    console.begin(true);
    console.moment.isProven = true;
    console.work();
    CHECK_EQUAL(lastNotification, "");
}

TEST(theWishIsReadStrictly) {
    const Console console;
    const std::string path = console.path("menu/loader.store");
    const StoreWish wish = {
        .version = own, .isProven = true, .usesManager = true, .keepsFile = true, .files = {"/a b", "/c=d"}};
    CHECK(writeWish(path, wish));
    const std::string text = console.get("menu/loader.store");
    const std::optional<StoreWish> back = readWish(path);
    CHECK(back && back->version == own && back->isProven && back->usesManager && back->keepsFile &&
          back->files == wish.files);
    for (size_t size = 0; size < text.size(); size++) {
        console.put("menu/loader.store", text.substr(0, size));
        CHECK(!readWish(path));
    }
    for (const std::string &wrong :
         {"x" + text, text + "x", std::string("store 1\nversion=a\nend\n"), std::string("store 1\nabc\nend\n"),
          std::string("store 1\nend\n"), "store 1\nfile=" + std::string(9'000, 'a') + "\nend\n"}) {
        console.put("menu/loader.store", wrong);
        CHECK(!readWish(path));
    }
    fs::remove(path);
    CHECK(!readWish(path));
}

/* A wish can only lead to files that are ours. */
TEST(aWrongWishHarmsNothing) {
    Console console;
    console.put("payloads/other.elf", markedPayload("1.0.0", "other"));
    console.put("secret.elf", oldFile); /* ours, but not in a folder for payloads */
    writeWish(console.path("menu/loader.store"),
              {.version = own,
               .isProven = true,
               .files = {console.path("payloads/other.elf"), console.path("secret.elf"), "/etc/passwd"}});
    console.begin();
    console.moment.isProven = true;
    console.work();
    CHECK(console.get("payloads/other.elf") == markedPayload("1.0.0", "other"));
    CHECK(console.get("secret.elf") == oldFile);
    CHECK_EQUAL(web.downloads, 0);
}

TEST(theTextsFitAndNameEveryPlace) {
    CHECK_EQUAL(sourcesOf("https://github.com/xEsurient/LeonidaPro/releases/download/"),
                "xesurient.github.io/LeonidaPro/payloads.json");
    CHECK_EQUAL(sourcesOf(""), "of this menu");
    StoreReport report;
    for (int32_t i = 0; i < 12; i++) {
        report.copies.push_back({.path = "/mnt/usb" + std::to_string(i) + "/payloads/LeonidaPro-v1.51.5.elf",
                                 .version = 1'051'005,
                                 .state = State::Older});
    }
    const StoreBox::Texts texts = describe(report, own, "/data/x", source);
    CHECK(has(texts.places, "/mnt/usb0/payloads/LeonidaPro-v1.51.5.elf, "));
    CHECK(has(texts.places, " more"));
    CHECK(texts.text[sizeof texts.text - 1] == '\0' && texts.places[sizeof texts.places - 1] == '\0');
    for (int32_t state = 0; state <= static_cast<int32_t>(State::Failed); state++) {
        for (const auto &[slot, path] :
             {std::pair("repo/leonidapro@1", ""), std::pair("", "/data/nexHEN/payloads/LeonidaPro-v1.51.5.elf"),
              std::pair("local/leonidapro", "/data/pldmgr/payloads/local/leonidapro/LeonidaPro-v1.51.5.elf")}) {
            report.copies = {{.slot = slot, .path = path, .version = 1'051'005, .state = static_cast<State>(state)}};
            const std::string text =
                describe(report, own, "/data/leonidapro/LeonidaPro.elf", "xesurient.github.io/LeonidaPro/payloads.json").text;
            const bool isNever = static_cast<State>(state) == State::Local && path[0] != '\0';
            CHECK_EQUAL(isNever || (text.size() < 200 && text.ends_with(".")) ? "" : text,
                        ""); /* it is also shown under the menu, which has room for that */
        }
    }
}
