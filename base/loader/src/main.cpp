/* The payload that brings the menu. The programs that only look or test are in check_programs.cpp. */
#ifndef OL_CHECK_ONLY

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <dlfcn.h>
#include <unistd.h>

#include "ol_loader/banners.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/handover.hpp"
#include "ol_loader/inject.hpp"
#include "ol_loader/install.hpp"
#include "ol_loader/loader_lock.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/shared_trial.hpp"
#include "ol_loader/menu_record.hpp"
#include "ol_loader/own_look.hpp"
#include "ol_loader/store.hpp"
#include "ol_loader/verify.hpp"
#include "ol_loader/wait.hpp"
#include "ol_loader/direct_memory.hpp"
#include "ol_loader/update.hpp"
#include "ol/update.hpp"
#include "ol_build.hpp"
#include "ol_version.hpp"

extern "C" {
int32_t sceKernelGetCpuTemperature(int32_t *degrees);
int32_t sceKernelGetSocSensorTemperature(int32_t sensor, int32_t *degrees);
}

using namespace ol;
using namespace ol::loader;

namespace {

/* In percent. Only one of the system's libraries has the function, and it may not be there. */
std::optional<int32_t> readFanSpeed() {
    using GetDuty = int32_t(uint16_t *duty, void *details);
    constexpr int32_t fullDuty = 1024;
    static auto *const getDuty = [] {
        void *const library = dlopen("libkernel_sys.sprx", RTLD_LAZY);
        return reinterpret_cast<GetDuty *>(library ? dlsym(library, "sceKernelGetCurrentFanDuty") : nullptr);
    }();
    uint16_t duty = 0;
    std::array<uint64_t, 16> details = {}; /* not known what it writes there */
    if (!getDuty || getDuty(&duty, details.data()) != 0 || duty > fullDuty) {
        return std::nullopt;
    }
    return (duty * 100 + (fullDuty / 2)) / fullDuty;
}

/* For some time after a teleport starts, logs once per second how far the game and the menu are. */
class TeleportWatcher {
  public:
    TeleportWatcher(const Game &game, uint64_t shared) : game_(game), shared_(shared) {}

    void start() { polls_ = longest; }

    /* Every 50 ms. */
    void poll() {
        if (polls_ == 0) {
            return;
        }
        const auto frame = game_.process.read<uint32_t>(game_.address(addresses::frameIndex));
        changes_ += frame && *frame != last_ ? 1 : 0;
        last_ = frame.value_or(last_);
        if (--polls_ % pollsPerSecond != 0) {
            return;
        }
        if (!frame) {
            log("watch: the game cannot be read");
            return;
        }
        log("watch: frame changes ", changes_, ", controller ", number(offsetof(SharedBlock, controllerCalls)), ", ticks ",
            number(offsetof(SharedBlock, ticksStarted)), "/", number(offsetof(SharedBlock, ticksDone)), ", loading ",
            variable(addresses::loading), ", focus ", variable(addresses::focus), ", warp ", variable(addresses::warp) & 0xffU);
        changes_ = 0;
    }

  private:
    static constexpr uint32_t pollsPerSecond = 20;
    static constexpr uint32_t longest = 40 * pollsPerSecond;

    [[nodiscard]] uint32_t number(size_t place) const { return game_.process.read<uint32_t>(shared_ + place).value_or(0); }
    [[nodiscard]] uint32_t variable(AddressId id) const {
        return game_.process.read<uint32_t>(game_.address(id)).value_or(0);
    }

    const Game &game_;
    uint64_t shared_;
    uint32_t polls_ = 0;
    uint32_t last_ = 0;
    uint32_t changes_ = 0;
};

/* Logs when the game draws no new frames, to tell a freeze from a long loading time. Leaving the game also counts. */
class StallWatcher {
  public:
    explicit StallWatcher(const Game &game)
        : process_(game.process), frameIndex_(game.address(addresses::frameIndex)) {}

    /* Every 50 ms. */
    void poll() {
        constexpr uint32_t pollsPerSecond = 20;
        constexpr uint32_t longest = 3 * pollsPerSecond;
        const auto frame = process_.read<uint32_t>(frameIndex_);
        if (!frame) {
            return;
        }
        if (*frame == last_) {
            if (++still_ == longest) {
                log("game: no new frame for 3 seconds");
            }
            return;
        }
        if (still_ >= longest) {
            log("game: goes on after about ", still_ / pollsPerSecond, " seconds");
        }
        last_ = *frame;
        still_ = 0;
    }

  private:
    Process process_;
    uint64_t frameIndex_;
    uint32_t last_ = 0;
    uint32_t still_ = 0;
};

/* Does the file work for the core, which leaves its log and settings in the shared block. */
class CoreMailbox {
  public:
    CoreMailbox(const Process &process, uint64_t shared) : process_(process), shared_(shared) {}

    /* Returns whether a teleport has started. */
    bool poll() {
        const bool hasStarted = copyLog();
        copySettings();
        if (canTell_ && polls_++ % pollsBetweenReadings == 0) {
            tellReadings();
        }
        return hasStarted;
    }

    /* A version, or one of `newest`. */
    [[nodiscard]] bool tellNewestVersion(int32_t version) const {
        return tell(offsetof(SharedBlock, newestVersion), version);
    }

    [[nodiscard]] bool tellInstall(const InstallBox::Answer &answer) const {
        return tell(offsetof(SharedBlock, install) + offsetof(InstallBox, answer), answer);
    }

    [[nodiscard]] std::optional<InstallBox> readInstall() const {
        return process_.read<InstallBox>(shared_ + offsetof(SharedBlock, install));
    }

    [[nodiscard]] std::optional<StoreBox::Wanted> readStore() const {
        return process_.read<StoreBox::Wanted>(shared_ + offsetof(SharedBlock, store) + offsetof(StoreBox, wanted));
    }

    /* The texts first, so that they are there when the answer says so. */
    [[nodiscard]] bool tellStore(const Storer::Answer &answer) const {
        constexpr size_t place = offsetof(SharedBlock, store);
        return (!answer.texts || tell(place + offsetof(StoreBox, texts), *answer.texts)) &&
               tell(place + offsetof(StoreBox, answer), answer.answer);
    }

    [[nodiscard]] std::optional<BannerBox> readBanner() const {
        const auto box = process_.read<BannerBox>(shared_ + offsetof(SharedBlock, banner));
        const auto menu = process_.read<LeaveBox>(shared_ + offsetof(SharedBlock, leave));
        const bool isRight = box && menu && box->size >= bannerRoom && menu->isAsked == 0 && box->room >= menu->region &&
                             box->room - menu->region <= menu->size && menu->size - (box->room - menu->region) >= box->size &&
                             box->ownRoom <= box->size - footerRoom;
        return isRight ? box : std::nullopt;
    }

    /* The core uses none of it until it is told that all is there. */
    [[nodiscard]] bool bringBanner(const BannerBox &box, std::span<const uint8_t> ownHeader) const {
        constexpr size_t there = offsetof(SharedBlock, banner) + offsetof(BannerBox, there);
        const int32_t banner = box.wanted % BannerBox::ownHeader;
        const std::span<const uint8_t> header = box.wanted == banner ? pictureBytes(artwork::headers[banner]) : ownHeader;
        return tell(there, BannerBox::none) && tellBytes(box.room, header) &&
               tellBytes(footerPlace(box.room, box.size, banner), pictureBytes(artwork::footers[banner])) && tell(there, box.wanted);
    }

    /* For a loader that goes on for another one: the header of the player that the menu shows now, or else the file. */
    [[nodiscard]] std::vector<uint8_t> findOwnHeader(const BannerBox &box) const {
        std::vector<uint8_t> header(box.ownRoom);
        const bool isShown = box.there >= BannerBox::ownHeader && process_.readBytes(box.room, header);
        return isShown || header.empty() ? header : readOwnLook(files::folder, box.ownRoom).header;
    }

    [[nodiscard]] bool tellOwnGone(uint32_t isGone) const {
        return tell(offsetof(SharedBlock, banner) + offsetof(BannerBox, isOwnGone), isGone);
    }

    /* How often the menu has worked in the game. */
    [[nodiscard]] uint32_t ticks() const { return readNumber(offsetof(SharedBlock, ticksDone)).value_or(0); }

  private:
    static constexpr uint32_t pollsBetweenReadings = 40;

    /* Newer systems refuse the usual way of writing to a running game, so there is a second one. */
    template <typename T> [[nodiscard]] bool tell(size_t place, const T &value) const {
        return tellBytes(shared_ + place, bytesOf(value));
    }

    [[nodiscard]] bool tellBytes(uint64_t address, std::span<const uint8_t> bytes) const {
        return process_.write(address, bytes) || writeDirectly(process_, address, bytes);
    }

    /* Not again after a write that was refused more than once: the game may change the page between two looks. */
    void tellReadings() {
        constexpr int32_t firstSensor = 0;
        constexpr int32_t mostRefused = 5;
        int32_t cpu = 0;
        int32_t chip = 0;
        const bool hasCpu = sceKernelGetCpuTemperature(&cpu) == 0;
        const bool hasChip = sceKernelGetSocSensorTemperature(firstSensor, &chip) == 0;
        const std::optional<int32_t> fan = readFanSpeed();
        const bool isTold = (!hasCpu || tell(offsetof(SharedBlock, cpuTemperature), cpu)) &&
                            (!hasChip || tell(offsetof(SharedBlock, chipTemperature), chip)) &&
                            (!fan || tell(offsetof(SharedBlock, fanSpeed), *fan));
        if (isTold && !hasTold_) {
            log("readings: CPU ", hasCpu ? cpu : 0, ", chip ", hasChip ? chip : 0, ", fan ", fan.value_or(0),
                " percent; 0 is not known");
            hasTold_ = true;
        }
        refused_ = isTold ? 0 : refused_ + 1;
        if (refused_ >= mostRefused) {
            log("readings: the system does not let the loader write, so the menu gets no temperatures");
            canTell_ = false;
        }
    }

    [[nodiscard]] std::optional<uint32_t> readNumber(size_t place) const {
        return process_.read<uint32_t>(shared_ + place);
    }

    bool copyLog() {
        bool hasStarted = false;
        using Line = std::array<char, SharedBlock::logLineSize>;
        constexpr uint32_t lineCount = SharedBlock::logLineCount;
        const uint32_t tail = readNumber(offsetof(SharedBlock, logTail)).value_or(0);
        if (tail <= logSeen_) {
            return false;
        }
        for (uint32_t i = std::max(logSeen_, tail > lineCount ? tail - lineCount : 0); i < tail; i++) {
            const uint64_t place = offsetof(SharedBlock, logLines) + ((i % lineCount) * sizeof(Line));
            auto line = process_.read<Line>(shared_ + place);
            if (!line) {
                break;
            }
            line->back() = '\0';
            log("core: ", line->data());
            hasStarted = hasStarted || std::string_view(line->data()).starts_with("[ol] teleport: to ");
        }
        logSeen_ = tail;
        return hasStarted;
    }

    void copySettings() {
        const uint32_t sequence = readNumber(offsetof(SharedBlock, settingsSequence)).value_or(settingsSeen_);
        const uint32_t length = readNumber(offsetof(SharedBlock, settingsLength)).value_or(0);
        if (sequence == settingsSeen_ || length > SharedBlock::settingsCapacity) {
            return;
        }
        std::string text(length, '\0');
        const std::span bytes(reinterpret_cast<uint8_t *>(text.data()), text.size());
        if (!process_.readBytes(shared_ + offsetof(SharedBlock, settings), bytes)) {
            return;
        }
        const SettingsCopy copy = {
            .sequence = sequence,
            .text = text,
            .sequenceAfter = readNumber(offsetof(SharedBlock, settingsSequence)).value_or(0),
            .magic = readNumber(offsetof(SharedBlock, magic)).value_or(0),
        };
        if (!copy.isWhole()) {
            return;
        }
        if (replaceFile(files::settings, text)) {
            log("settings saved (", length, " bytes)");
        } else {
            log("settings: could not write ", files::settings);
        }
        settingsSeen_ = sequence;
    }

    Process process_;
    uint64_t shared_;
    uint32_t logSeen_ = 0;
    uint32_t settingsSeen_ = 0;
    uint32_t polls_ = 0;
    bool canTell_ = true;
    bool hasTold_ = false;
    int32_t refused_ = 0;
};

const char *textOf(LoadResult result) {
    switch (result) {
    case LoadResult::Loaded:
        return "The menu is in the game.";
    case LoadResult::NotTried:
        return "The menu was not loaded. Restart the game and send it again.";
    case LoadResult::Failed:
        return "The menu could not be loaded. The game is unchanged.";
    case LoadResult::LeftOver:
        break;
    }
    return "The menu could not be loaded. Restart the game.";
}

/* Tells the player that there is a menu already. */
void tellMenu(const std::optional<MenuRecord> &menu) {
    if (!menu) { /* one of ours from before 1.48.2 says nothing about itself */
        log("a menu is in the game that this loader knows nothing about; nothing was written");
        notify("Another menu is in the game, or an older ", version::menuName, ". Restart the game, then send this one.");
        return;
    }
    const std::string running = menu->version.data();
    log(version::menuName, " ", running, " is in the game already; nothing was written");
    if (running == version::menu) {
        notify(version::menuName, " ", running, " is already running.");
    } else {
        notify(version::menuName, " ", running, " is already running. Restart the game to use ", version::menu, ".");
    }
}

/* What this menu's loaders wrote about the menu that is in the game. */
std::optional<MenuRecord> findOwnMenu(const Game &game) {
    const std::optional<MenuRecord> record = readMenuRecord(files::folder);
    return game.build && game.base != 0 && record && record->isIn(game) ? record : std::nullopt;
}

/* When another loader is running. */
void tellBusy() {
    const Game game = checkGame().game;
    const bool isKnown = game.build && game.base != 0;
    const std::optional<MenuRecord> menu = findOwnMenu(game);
    if (menu || (isKnown && hasMenu(game))) {
        tellMenu(menu);
        return;
    }
    log("another loader is already running, and has no menu in the game yet; exiting");
    notify(version::menuName, " is already running. The menu appears in story mode.");
}

const char *textOf(Handover result) {
    switch (result) {
    case Handover::NotOurs:
        return "Another menu is in the game. Restart the game to use this one.";
    case Handover::NotReady:
        return "The menu in the game stays. Restart the game to use this one.";
    case Handover::NoAnswer:
        return "The menu in the game did not make room. Be in story mode, not in a menu, and send it again.";
    case Handover::Slow:
        return "The menu in the game is still leaving. Go back to playing and send it again.";
    case Handover::LoaderStays:
        return "The old menu left, but not its loader. Restart the game.";
    case Handover::GameGone:
        return "The game closed. Send the menu again.";
    case Handover::Kept:
    case Handover::Parked:
    case Handover::Done:
        break;
    }
    return "The old menu left, but the game still uses it. Restart the game.";
}

/* Looks once whether there is a newer version, and tells the player and the menu. */
class Updater {
  public:
    void start() {
        if (version::updateUrl[0] == '\0') {
            log("update: not looked for, this build does not know where");
        } else if (!isUpdateCheckOn(readFile(files::settings).value_or(""))) {
            log("update: not looked for, it is turned off");
        } else if (check_.start(version::updateUrl)) {
            log("update: looking at ", version::updateUrl);
            toTell_.reset();
        } else {
            toTell_ = newest::notReached;
        }
    }

    void poll(const CoreMailbox &mailbox) {
        if (const std::optional<WebAnswer> answer = check_.poll()) {
            receive(*answer);
        }
        constexpr int32_t mostTries = 5;
        if (toTell_ && (mailbox.tellNewestVersion(*toTell_) || ++tries_ >= mostTries)) {
            toTell_.reset();
        }
    }

    /* What the check found, when it did. */
    [[nodiscard]] std::optional<int32_t> newest() const { return newest_; }

  private:
    void receive(const WebAnswer &answer) {
        if (answer.version == 0) {
            log("update: no answer, failed at ", answer.problem ? answer.problem : "?", ", error ",
                Hex{static_cast<uint32_t>(answer.error)});
            toTell_ = newest::notReached;
            return;
        }
        char text[24];
        TextWriter out(text);
        appendVersion(out, answer.version);
        constexpr int32_t own = versionNumber(version::menu);
        const bool isNewer = own != 0 && answer.version > own;
        log("update: the newest version is ", text, isNewer ? ", which is newer" : ", nothing newer");
        if (isNewer) {
            constexpr bool canInstall = version::releaseUrl[0] != '\0';
            notify("Version ", text, canInstall ? " is out. Install it in About." : " is out. Get it on GitHub.");
        }
        newest_ = answer.version;
        toTell_ = answer.version;
    }

    UpdateCheck check_;
    std::optional<int32_t> newest_;
    std::optional<int32_t> toTell_ = newest::notAsked;
    int32_t tries_ = 0;
};

/* Installs a newer version when the player asks for it in the menu. */
class InstallDesk {
  public:
    void poll(const CoreMailbox &mailbox, std::optional<int32_t> newest) {
        constexpr int32_t mostTries = 5;
        if (const std::optional<InstallBox> box = mailbox.readInstall()) {
            version_ = box->wanted.version;
            keepsFile_ = box->wanted.isKept != 0;
            if (const std::optional<InstallBox::Answer> answer = installer_->poll(*box, newest)) {
                toTell_ = answer;
                stage_ = answer->stage;
                tries_ = 0;
            }
        }
        if (toTell_ && (mailbox.tellInstall(*toTell_) || ++tries_ >= mostTries)) {
            toTell_.reset();
        }
    }

    /* For the desk below. */
    [[nodiscard]] Storer::Moment moment() const { return {.install = stage_, .installs = version_, .keepsFile = keepsFile_}; }

  private:
    /* Never deleted, as its thread may outlast everything else. */
    Installer *const installer_ = new Installer({.own = versionNumber(version::menu),
                                                 .releases = version::releaseUrl,
                                                 .isRelease = isReleaseBuild(version::build)});
    std::optional<InstallBox::Answer> toTell_;
    InstallStage stage_ = InstallStage::None;
    int32_t version_ = 0;
    bool keepsFile_ = false;
    int32_t tries_ = 0;
};

#ifndef OL_SECONDS_TO_PROVE /* the tests have less time */
#define OL_SECONDS_TO_PROVE 30
#endif

/* Brings a version that works to where the next start gets it from, see store.hpp. */
class StoreDesk {
  public:
    explicit StoreDesk(bool hasReplaced)
        : storer_(new Storer({.own = versionNumber(version::menu),
                              .releases = version::releaseUrl,
                              .build = version::build,
                              .id = version::menuId,
                              .ownFile = std::string(files::folder) + "/" + version::menuName + ".elf",
                              .wish = std::string(files::folder) + "/loader.store",
                              .folders = payloadFolders(files::folder),
                              .hasReplaced = hasReplaced})) {}

    /* Every 50 ms. */
    void poll(const CoreMailbox &mailbox, Storer::Moment moment) {
        constexpr int32_t mostTries = 5;
        constexpr int32_t pollsPerSecond = 20;
        if (seconds_ < OL_SECONDS_TO_PROVE && ++polls_ % pollsPerSecond == 0) {
            const uint32_t ticks = mailbox.ticks();
            seconds_ += ticks != ticks_ ? 1 : 0;
            ticks_ = ticks;
        }
        moment.isProven = seconds_ >= OL_SECONDS_TO_PROVE;
        if (const std::optional<StoreBox::Wanted> wanted = mailbox.readStore()) {
            if (std::optional<Storer::Answer> answer = storer_->poll(*wanted, moment)) {
                if (!answer->texts && toTell_ && toTell_->texts) {
                    answer->texts = toTell_->texts;
                }
                toTell_ = answer;
                tries_ = 0;
            }
        }
        if (toTell_ && (mailbox.tellStore(*toTell_) || ++tries_ >= mostTries)) {
            toTell_.reset();
        }
    }

    /* A moment to end what has begun. Stopping it harms nothing, and the next start goes on with it. */
    void finish() const {
        constexpr int32_t mostWaits = 50;
        for (int32_t i = 0; i < mostWaits && storer_->isWorking(); i++) {
            usleep(100'000);
        }
    }

  private:
    Storer *const storer_; /* never deleted, as its thread may outlast everything else */
    std::optional<Storer::Answer> toTell_;
    uint32_t ticks_ = 0;
    int32_t seconds_ = 0; /* in which the menu worked */
    int32_t polls_ = 0;
    int32_t tries_ = 0;
};

/* Brings the pictures of the banner that the menu shows. */
class BannerDesk {
  public:
    /* The header of the player as it was when the menu came, also when its file changes later. Without a value it has to be found. */
    explicit BannerDesk(std::optional<std::vector<uint8_t>> ownHeader) : ownHeader_(std::move(ownHeader)) {}

    /* Every 50 ms. */
    void poll(const CoreMailbox &mailbox) {
        constexpr int32_t mostTries = 5;
        const std::optional<BannerBox> box = mailbox.readBanner();
        if (!box) {
            return;
        }
        if (!ownHeader_) {
            ownHeader_ = mailbox.findOwnHeader(*box);
        }
        const uint32_t isOwnGone = box->ownRoom != 0 && ownHeader_->empty() ? 1 : 0;
        const bool isOwn = box->wanted >= BannerBox::ownHeader && !ownHeader_->empty();
        const int32_t banner = box->wanted - (isOwn ? BannerBox::ownHeader : 0);
        const bool isMissing = box->wanted != box->there && banner >= 0 && banner < bannerCount;
        if (!isMissing && box->isOwnGone == isOwnGone) {
            return;
        }
        if (box->wanted != last_) {
            last_ = box->wanted;
            tries_ = 0;
        }
        if (tries_ >= mostTries) {
            return;
        }
        if ((box->isOwnGone == isOwnGone || mailbox.tellOwnGone(isOwnGone)) && (!isMissing || mailbox.bringBanner(*box, *ownHeader_))) {
            if (isMissing) {
                log("banner: ", banner, isOwn ? " with the header of the player" : "", " is in the game, ",
                    isOwn ? ownHeader_->size() + artwork::footers[banner].size : bannerSize(banner), " bytes");
            }
            tries_ = 0;
        } else if (++tries_ == mostTries) {
            log("banner: ", box->wanted, " could not be written");
        }
    }

  private:
    std::optional<std::vector<uint8_t>> ownHeader_; /* empty for none */
    int32_t last_ = BannerBox::none;
    int32_t tries_ = 0;
};

/* Does the file work for the menu until the game ends or the menu left it. */
void serve(const Game &game, uint64_t shared, const std::optional<MenuPlace> &place, Updater *updater, bool hasReplaced,
           std::optional<std::vector<uint8_t>> ownHeader, bool isInSharedMemory) {
    constexpr useconds_t betweenPolls = 50'000;
    CoreMailbox mailbox(game.process, shared);
    StallWatcher watcher(game);
    TeleportWatcher teleports(game, shared);
    InstallDesk installs;
    StoreDesk store(hasReplaced);
    BannerDesk banners(std::move(ownHeader));
    SharedTrialEnd trial(files::folder, isInSharedMemory);
    while (!game.process.isGone()) {
        if (mailbox.poll()) {
            teleports.start();
        }
        if (updater) {
            updater->poll(mailbox);
        }
        installs.poll(mailbox, updater ? updater->newest() : std::nullopt);
        store.poll(mailbox, installs.moment());
        banners.poll(mailbox);
        trial.poll(mailbox.ticks());
        watcher.poll();
        teleports.poll();
        if (place && hasLeft(game.process, *place)) {
            mailbox.poll(); /* its last lines */
            trial.leave();
            log("the menu made room for another version; exiting");
            return;
        }
        usleep(betweenPolls);
    }
    log("game exited");
    store.finish();
}

enum class Way : uint8_t {
    Blocked, /* this menu cannot go in now */
    Free,
    Beside, /* it can, next to the memory of an earlier one */
};

/* Takes the menu of another version out of the game, if it is there. */
Way makeRoom(const Game &game, const std::optional<MenuRecord> &own, LoaderLock &lock) {
    constexpr std::chrono::seconds patience{3};
    const std::optional<MenuPlace> place = readMenuPlace(files::folder);
    if (own && place) {
        log(version::menuName, " ", own->version.data(), " is in the game at ", Hex{place->region}, ", to be replaced");
        const Handover result = takeOut(game, *place, lock);
        if (result == Handover::Done) {
            return Way::Free;
        }
        if (result == Handover::Parked) {
            log("the memory of the earlier menu stays, and this one goes beside it");
            return Way::Beside;
        }
        log("the menu was not replaced, result ", static_cast<int32_t>(result));
        notify(textOf(result));
        return Way::Blocked;
    }
    if (!lock.waitUntilAlone(patience)) {
        tellBusy();
        return Way::Blocked;
    }
    const std::optional<MenuRecord> last = readMenuRecord(files::folder);
    if (last && place && isLeftOver(game, *last, *place)) {
        log("the memory of an earlier menu is still in the game at ", Hex{place->region}, ", and this one goes beside it");
        return Way::Beside;
    }
    return Way::Free;
}

/* Whether this menu can go in the place of the one that is in the game. The same one has nothing new. */
bool canReplace(const MenuRecord &own) {
    return !own.isSame() && readMenuPlace(files::folder);
}

} // namespace

int main() {
    log(version::menuName, " ", version::menu, " (base ", version::base, ")");
    constexpr std::chrono::seconds patience{1}; /* a loader ends shortly after its game */
    gainDebuggerRights(); /* to look at the other loaders */
    static LoaderLock lock(files::folder, files::lock); /* until the process ends */
    const LoaderLock::Turn turn = lock.begin();
    const std::optional<MenuRecord> running = turn == LoaderLock::Turn::Second ? findOwnMenu(checkGame().game) : std::nullopt;
    const bool isReplacing = running && canReplace(*running);
    if (turn == LoaderLock::Turn::Busy || (!isReplacing && !lock.waitUntilAlone(running ? std::chrono::seconds{0} : patience))) {
        tellBusy();
        return 0;
    }

    std::optional<Game> game;
    std::optional<MenuRecord> own;
    StoryWait story = StoryWait::GameClosed;
    for (bool hasClosed = false; story == StoryWait::GameClosed; hasClosed = true) { /* it may start again */
        game = waitForGame(hasClosed);
        if (!game) {
            return 0;
        }
        own = findOwnMenu(*game);
        if ((own && !canReplace(*own)) || (!own && hasMenu(*game))) {
            tellMenu(own);
            if (own && own->isOwn(*game) && lock.waitUntilAlone({})) { /* its loader was closed, and without one nothing is saved */
                log("going on for the loader that put it there");
                serve(*game, own->shared, readMenuPlace(files::folder), nullptr, false, std::nullopt, false);
            }
            return 0;
        }
        story = waitForStoryMode(*game);
    }
    if (story == StoryWait::TimedOut) {
        notify("Story mode did not start. Send the menu again.");
        return 0;
    }

    settleNatives(*game);
    const Way way = makeRoom(*game, own, lock);
    if (way == Way::Blocked) {
        return 1;
    }
    LoadedMenu menu = loadMenu(*game, way == Way::Beside);
    if (menu.result != LoadResult::Loaded) {
        notify(textOf(menu.result));
        return 1;
    }

    if (!writeMenuRecord(files::folder, MenuRecord::of(*game, menu.shared), menu.place)) {
        log("the menu could not be written down, so a later one cannot replace it");
    }

    static Updater updater; /* its thread may outlast this function */
    updater.start();
    serve(*game, menu.shared, menu.place, &updater, own.has_value(), std::move(menu.ownHeader), menu.isInSharedMemory);
    return 0;
}

#endif
