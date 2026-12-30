#include "ol_loader/store.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <thread>

#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ol/update.hpp"
#include "ol_loader/by_hand.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/mark.hpp"

namespace ol::loader {

namespace {

using State = StoredOne::State;

constexpr const char *wishStart = "store 1\n";

std::string textOf(int32_t version) {
    char text[24];
    TextWriter out(text);
    appendVersion(out, version);
    return text;
}

bool isThere(const std::string &path) {
    struct stat found = {};
    return lstat(path.c_str(), &found) == 0;
}

std::string placeOf(const StoredOne &copy) {
    return copy.slot.empty() ? copy.path : "Payload Manager";
}

/* Whether the name of a file has three numbers in it, and others than this version. The name stays, as an autoloader
 * may know the file by it. */
bool hasOtherVersion(const std::string &path, const std::string &version) {
    const std::string name = path.substr(path.rfind('/') + 1);
    const auto isDigit = [](char letter) { return letter >= '0' && letter <= '9'; };
    int32_t dots = 0;
    for (size_t i = 1; i + 1 < name.size(); i++) {
        dots += name[i] == '.' && isDigit(name[i - 1]) && isDigit(name[i + 1]) ? 1 : 0;
    }
    return dots >= 2 && name.find(version) == std::string::npos;
}

State stateFor(KeepResult result) {
    switch (result) {
    case KeepResult::Done:
        return State::Updated;
    case KeepResult::Full:
        return State::Full;
    case KeepResult::ReadOnly:
        return State::ReadOnly;
    case KeepResult::Gone:
        return State::Gone;
    case KeepResult::Changed:
        return State::Changed;
    case KeepResult::InTheWay:
        return State::InTheWay;
    case KeepResult::Failed:
        break;
    }
    return State::Failed;
}

State stateFor(InstallStage download) {
    switch (download) {
    case InstallStage::NotReached:
    case InstallStage::TooSlow:
    case InstallStage::CutOff:
    case InstallStage::NoMemory:
        return State::Unreached;
    case InstallStage::NotFound:
        return State::NotReleased;
    default:
        return State::NotTrusted;
    }
}

/* The codes in Payload Manager's documentation. */
State stateFor(std::string_view error) {
    return error == "local_slot"        ? State::Local
           : error == "source_removed"  ? State::SourceGone
           : error == "not_in_catalog"  ? State::NotListed
           : error == "busy"            ? State::Busy
           : error == "download_failed" ? State::Unreached
           : error == "not_installed"   ? State::Gone
                                        : State::Failed;
}

std::string nameOf(const StoredOne &copy) {
    return copy.version == 0 ? "version not known" : textOf(copy.version) + (copy.isTest ? " test build" : "");
}

/* After the place and a colon. */
std::string sentenceFor(const StoredOne &copy, int32_t version, const std::string &ownFile,
                        const std::string &sources) {
    const std::string wanted = textOf(version);
    const std::string has = nameOf(copy);
    const bool isFile = !copy.path.empty();
    switch (copy.state) {
    case State::Current:
        return has + (copy.version > version ? ", newer than this menu." : ", the same as this menu.");
    case State::Updated:
        return wanted + " now." +
               (!isFile              ? ""
                : copy.slot.empty() ? " The one before is beside it as .bak."
                                    : " The one before is in " + ownFile.substr(0, ownFile.rfind('/')) + " as .bak.") +
               (hasOtherVersion(copy.path, wanted) ? " Its name stays, also with an older version in it." : "");
    case State::Older:
        return has + ".";
    case State::Local:
        return "added by hand, and not known as this menu, so it stays as it is. Delete it there, add the source " +
               sources + " and install it from that.";
    case State::SourceGone:
    case State::NotListed:
        return has + ". Its source is gone. Add " + sources + " there and install it again.";
    case State::NewerThere:
        return has + ", but it offers a newer version than this one. Install that one here first.";
    case State::Behind:
        return has + ". It does not know " + wanted + " yet. This menu asks it again every few minutes.";
    case State::Busy:
        return has + ". It is busy. This menu tries it again in a few minutes.";
    case State::Unreached:
        return has + ". The download did not work. This menu tries it again in a few minutes.";
    case State::Full:
        return has + ". Not changed: there is not enough room.";
    case State::ReadOnly:
        return has + ". Not changed: it is write-protected.";
    case State::Gone:
        return "it is not there any more.";
    case State::Changed:
        return "not changed: it is another file by now.";
    case State::InTheWay:
        return has + ". Not changed: the file with .bak after its name is something else.";
    case State::NotTrusted:
        return has + ". Not changed: the download could not be trusted.";
    case State::NotReleased:
        return has + ". Not changed: GitHub does not have " + wanted + ".";
    case State::Failed:
        break;
    }
    return has + (isFile ? ". Not changed: it could not be written." : ". It could not be updated. Try it there.");
}

/* Why there may be a copy in Payload Manager that nobody knows about. */
std::string sentenceFor(const StoreReport &report) {
    switch (report.manager) {
    case ManagerAnswer::Fine:
        return "";
    default:
        break;
    }
    if (report.knowsAll) {
        return "";
    }
    switch (report.manager) {
    case ManagerAnswer::NotThere:
        return report.hasManager ? "Payload Manager does not run, so its copy is not known. Start it and look again."
                                 : "";
    case ManagerAnswer::TooOld:
        return "Payload Manager is too old to be asked. Update it to 0.6.5 or later, or update LeonidaPro there "
               "yourself.";
    case ManagerAnswer::Off:
        return "Payload API is off in the settings of Payload Manager. Turn it on, or update LeonidaPro there "
               "yourself.";
    default:
        return "Payload Manager gave no clear answer. Look again later, or update LeonidaPro there yourself.";
    }
}

std::string rowFor(const StoreReport &report) {
    const std::vector<StoredOne> &copies = report.copies;
    if (copies.empty()) {
        return report.manager == ManagerAnswer::Fine ? "None found"
               : report.manager == ManagerAnswer::NotThere
                   ? (report.hasManager ? "Payload Manager does not run" : "None found")
               : report.manager == ManagerAnswer::TooOld ? "Payload Manager is too old"
               : report.manager == ManagerAnswer::Off    ? "Payload API is off"
                                                         : "No clear answer";
    }
    if (copies.size() > 1) {
        const auto known = [](const StoredOne &copy) { return copy.version != 0 ? copy.version : INT32_MAX; };
        const int32_t oldest = known(*std::ranges::min_element(copies, {}, known));
        return std::to_string(copies.size()) + " copies" + (oldest != INT32_MAX ? ", oldest " + textOf(oldest) : "");
    }
    const StoredOne &only = copies.front();
    const std::string place = placeOf(only).substr(placeOf(only).rfind('/') + 1);
    return only.version != 0 ? nameOf(only) + ", " + place
                             : place + (only.state == State::Local ? ", by hand" : "");
}

/* With the number of those that there is no room for. */
template <size_t size> void writePlaces(char (&out)[size], const std::vector<std::string> &places) {
    constexpr size_t forRest = 16;
    TextWriter writer(out);
    for (size_t i = 0; i < places.size(); i++) {
        if (i > 0 && writer.length() + places[i].size() + forRest > size) {
            writer.append(" and ", places.size() - i, " more");
            return;
        }
        writer.append(i > 0 ? ", " : "").append(places[i].c_str());
    }
}

/* What needs the player comes first, as the room for the text may end. */
constexpr int32_t orders = 3;
int32_t orderOf(State state) {
    return state == State::Current ? 2 : state == State::Older || state == State::Updated ? 1 : 0;
}

} // namespace

/* Not while there may be a copy that is only not known. */
bool StoreReport::offersFile() const {
    const bool isSure = manager == ManagerAnswer::Fine || (manager == ManagerAnswer::NotThere && !hasManager);
    return copies.empty() && isSure && !lacksFile;
}

bool isForLater(State state) {
    return state == State::Behind || state == State::Busy || state == State::Unreached;
}

std::string sourcesOf(std::string_view releases) {
    constexpr std::string_view start = "https://github.com/";
    if (!releases.starts_with(start)) {
        return "of this menu";
    }
    releases.remove_prefix(start.size());
    const size_t owner = releases.find('/');
    const size_t end = owner == std::string_view::npos ? owner : releases.find('/', owner + 1);
    if (end == std::string_view::npos) {
        return "of this menu";
    }
    std::string name(releases.substr(0, owner));
    std::ranges::transform(name, name.begin(),
                           [](char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c); });
    return name + ".github.io" + std::string(releases.substr(owner, end - owner)) + "/payloads.json";
}

StoreBox::Texts describe(const StoreReport &report, int32_t version, const std::string &ownFile,
                         const std::string &sources) {
    std::string text;
    std::vector<std::string> places;
    std::vector<std::string> followers;
    const auto add = [](std::string &to, const std::string &part, const char *between) {
        to += to.empty() || part.empty() ? part : between + part;
    };
    for (int32_t order = 0; order < orders; order++) {
        for (const StoredOne &copy : report.copies) {
            if (orderOf(copy.state) == order) {
                add(text, placeOf(copy) + ": " + sentenceFor(copy, version, ownFile, sources), " ");
            }
        }
    }
    for (const StoredOne &copy : report.copies) {
        if (copy.state == State::Older || isForLater(copy.state)) {
            places.push_back(placeOf(copy));
        }
        if (copy.state == State::Older || isForLater(copy.state) || copy.state == State::Current ||
            copy.state == State::Updated) {
            followers.push_back(placeOf(copy));
        }
    }
    add(text, sentenceFor(report), " ");
    if (report.lacksFile) {
        places.push_back(ownFile);
        followers.push_back(ownFile);
        add(text, ownFile + " is not there yet.", " ");
    }
    if (report.offersFile()) {
        places.push_back(ownFile);
        text = "There is no copy on this console. Press to save one for an autoloader: " + ownFile + ".";
    } else if (text.empty()) {
        text = "None was found on this console. Keep the new file where you start the menu from.";
    }
    const auto isFine = [](const StoredOne &copy) { return copy.state == State::Current; };
    if (!report.copies.empty() && std::ranges::all_of(report.copies, isFine) && places.empty() &&
        sentenceFor(report).empty()) {
        text += " There is nothing to do.";
    }
    StoreBox::Texts texts = {};
    TextWriter(texts.row).append(rowFor(report).c_str());
    TextWriter(texts.text).append(text.c_str());
    writePlaces(texts.places, places);
    const bool canUpdate = report.lacksFile || std::ranges::any_of(report.copies, [](const StoredOne &copy) {
                               return copy.state == State::Older;
                           });
    texts.canUpdate = canUpdate ? 1 : 0;
    writePlaces(texts.followers, followers);
    return texts;
}

std::optional<StoreWish> readWish(const std::string &path) {
    constexpr size_t longest = 8192;
    constexpr size_t mostFiles = 64;
    const std::optional<std::string> all = readFile(path.c_str());
    if (!all || all->size() > longest || !all->starts_with(wishStart) || !all->ends_with("end\n")) {
        return std::nullopt;
    }
    StoreWish wish;
    std::string_view rest(*all);
    rest.remove_prefix(std::string_view(wishStart).size());
    while (rest != "end\n") {
        const std::string_view line = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(line.size() + 1);
        const size_t middle = line.find('=');
        if (rest.empty() || middle == std::string_view::npos) {
            return std::nullopt;
        }
        const std::string_view name = line.substr(0, middle);
        const std::string_view value = line.substr(middle + 1);
        if (name == "version") {
            wish.version = versionNumber(value.data(), value.size());
        } else if (name == "proven") {
            wish.isProven = value == "1";
        } else if (name == "manager") {
            wish.usesManager = value == "1";
        } else if (name == "keep") {
            wish.keepsFile = value == "1";
        } else if (name == "file" && wish.files.size() < mostFiles) {
            wish.files.emplace_back(value);
        }
    }
    return wish.version > 0 ? std::optional(wish) : std::nullopt;
}

bool writeWish(const std::string &path, const StoreWish &wish) {
    std::string text = wishStart;
    text += "version=" + textOf(wish.version) + "\n";
    text += std::string("proven=") + (wish.isProven ? "1" : "0") + "\n";
    text += std::string("manager=") + (wish.usesManager ? "1" : "0") + "\n";
    text += std::string("keep=") + (wish.keepsFile ? "1" : "0") + "\n";
    for (const std::string &file : wish.files) {
        if (file.find('\n') == std::string::npos) {
            text += "file=" + file + "\n";
        }
    }
    return replaceFile(path, text + "end\n");
}

/* --- On the thread --- */

void Storer::lookAtManager(bool isFresh) {
    struct stat folder = {};
    report_.hasManager = lstat(setup_.managerFolder.c_str(), &folder) == 0;
    report_.manager = setup_.manager.check();
    managerCopies_.clear();
    if (report_.manager != ManagerAnswer::Fine) {
        return;
    }
    ManagerStatus status = setup_.manager.status(setup_.id, isFresh);
    report_.manager = status.answer;
    managerCopies_ = std::move(status.copies);
    if (!status.error.empty()) {
        notes_.push_back("Payload Manager says " + status.error.substr(0, 40));
    }
    for (const ManagerCopy &seen : managerCopies_) {
        StoredOne copy = {.slot = seen.slot, .version = seen.installed};
        copy.state = seen.isLocal                                       ? State::Local
                     : seen.installed != 0 && seen.installed >= target_ ? State::Current
                     : !seen.isUpdatable                                ? stateFor(seen.reason)
                                                                        : State::Older;
        report_.copies.push_back(copy);
    }
}

/* Of the release with the version that runs, or nullptr. Asks GitHub once in a job, until it knows it. */
const Checksum *Storer::releaseChecksum() {
    if (!releaseSum_ && !hasAskedForSum_ && hasWeb_) {
        hasAskedForSum_ = true;
        const ReleaseChecksum sum =
            getChecksum(web_, setup_.releases, Release::of(setup_.releases, setup_.own), setup_.limits);
        releaseSum_ = sum.value;
        if (!sum.value) {
            notes_.push_back(std::string("the checksum of the release is not known, ") +
                             (sum.problem ? sum.problem : "?") + ", error " + std::to_string(sum.error));
        }
    }
    return releaseSum_ ? &*releaseSum_ : nullptr;
}

/* Most of the time nothing has to be asked: the same build ID is the same menu. */
StoredOne Storer::copyOf(const FoundFile &file, const std::string &slot) {
    StoredOne copy = {.slot = slot, .path = file.path, .version = file.version};
    copy.isTest = !file.build.empty() && !isReleaseBuild(file.build.c_str());
    copy.state = file.version >= target_ ? State::Current : State::Older;
    const bool isInQuestion = file.version == setup_.own && target_ == setup_.own &&
                              isReleaseBuild(setup_.build.c_str()) && file.build != setup_.build;
    if (isInQuestion) {
        const Checksum *const release = releaseChecksum();
        copy.isTest = release ? file.checksum != *release : copy.isTest;
        copy.state = copy.isTest ? State::Older : State::Current;
    }
    return copy;
}

void Storer::look(bool isFresh) {
    report_ = {};
    hasAskedForSum_ = false;
    lookAtManager(isFresh);
    FoundFiles found = findFiles(setup_.folders, setup_.id);
    files_ = std::move(found.ours);
    report_.strangers = std::move(found.strangers);
    for (const FoundFile &file : files_) {
        report_.copies.push_back(copyOf(file, ""));
    }
    if (setup_.replacesByHand) {
        lookByHand();
    }
    report_.lacksFile = keepsFile_ && !isThere(setup_.ownFile);
}

/* Also when Payload Manager does not run or does not answer. When it does, it listed them without their version. */
void Storer::lookByHand() {
    const std::string own = setup_.ownFile.substr(0, setup_.ownFile.rfind('/'));
    const std::vector<HandCopy> hands = findByHand(setup_.managerFolder, own, setup_.id);
    for (const HandCopy &hand : hands) {
        const StoredOne copy = copyOf(hand.file, hand.slot);
        files_.push_back(hand.file);
        if (const auto same = std::ranges::find(report_.copies, hand.slot, &StoredOne::slot);
            same != report_.copies.end()) {
            *same = copy;
        } else {
            report_.copies.push_back(copy);
        }
    }
    report_.knowsAll = !hands.empty() && !hasCatalogCopy(setup_.managerFolder, setup_.id);
}

/* It takes what its list has, so it is only asked when that is the version that has run here. */
void Storer::updateManagerCopy(StoredOne &copy, const ManagerCopy &seen) {
    if (seen.latest != target_) {
        copy.state = seen.isStale || seen.latest == 0 ? State::Unreached
                     : seen.latest > target_          ? State::NewerThere
                                                      : State::Behind;
        return;
    }
    const ManagerUpdate update = setup_.manager.update(copy.slot);
    if (update.answer == ManagerAnswer::Fine) {
        copy.version = update.version;
        copy.state = update.version >= target_ ? State::Updated : State::Behind;
        return;
    }
    if (update.answer == ManagerAnswer::Refused) {
        notes_.push_back("Payload Manager says " + update.error.substr(0, 40));
        copy.state = stateFor(update.error);
        return;
    }
    /* It may still finish it. */
    const ManagerStatus status = setup_.manager.status(setup_.id, false);
    const auto now = std::ranges::find(status.copies, copy.slot, &ManagerCopy::slot);
    const bool isUpdated = now != status.copies.end() && now->installed >= target_;
    copy.state = isUpdated ? State::Updated : State::Busy;
    copy.version = isUpdated ? now->installed : copy.version;
}

void Storer::updateFiles() {
    const auto mustWait = [this](const StoredOne &copy) {
        return !copy.slot.empty() && isStoring(setup_.managerFolder);
    };
    const auto mayUpdate = [this](const StoredOne &copy) {
        return !copy.path.empty() && copy.state == State::Older &&
               std::ranges::find(wish_.files, copy.path) != wish_.files.end();
    };
    for (const std::string &path : wish_.files) {
        if (std::ranges::find(report_.copies, path, &StoredOne::path) == report_.copies.end()) {
            report_.copies.push_back({.path = path, .state = isThere(path) ? State::Changed : State::Gone});
        }
    }
    for (StoredOne &copy : report_.copies) {
        copy.state = mayUpdate(copy) && mustWait(copy) ? State::Busy : copy.state;
    }
    if (!report_.lacksFile && std::ranges::none_of(report_.copies, mayUpdate)) {
        return;
    }
    Download download;
    download.stage = InstallStage::CannotCheck;
    download.problem = "the web library is not there";
    if (hasWeb_) {
        download = downloadRelease(web_, setup_.releases, Release::of(setup_.releases, target_), setup_.limits);
    }
    const std::span<const uint8_t> payload = download.room.file();
    std::optional<State> problem;
    if (download.stage != InstallStage::Starting) {
        problem = stateFor(download.stage);
        notes_.push_back(std::string("not downloaded, ") + (download.problem ? download.problem : "?") + ", error " +
                         std::to_string(download.error));
    } else if (versionOf(payload, setup_.id) != target_) { /* or it would not be found the next time */
        problem = State::NotTrusted;
        notes_.emplace_back("the release has no mark of its version");
    }
    /* Only the release itself may take the place of a test build with its version. */
    const bool isOwnRelease = target_ != setup_.own || buildOf(payload, setup_.id) == setup_.build;
    const auto endWith = [this, &problem](StoredOne &copy, auto keep) {
        if (problem) {
            copy.state = *problem;
            return;
        }
        const Kept kept = keep();
        copy.state = stateFor(kept.result);
        copy.version = kept.result == KeepResult::Done ? target_ : copy.version;
        copy.isTest = copy.isTest && kept.result != KeepResult::Done;
        if (kept.problem) {
            notes_.push_back(copy.path + ": " + kept.problem + ", error " + std::to_string(kept.error));
        }
    };
    for (StoredOne &copy : report_.copies) {
        const auto file = std::ranges::find(files_, copy.path, &FoundFile::path);
        if (!mayUpdate(copy) || file == files_.end()) {
            continue;
        }
        if (!problem && copy.version == target_ && !isOwnRelease) {
            copy.state = State::Current;
            notes_.push_back(copy.path + ": left alone, as the menu that runs is not the release");
        } else if (mustWait(copy)) { /* since the download */
            copy.state = State::Busy;
        } else {
            endWith(copy, [&] { return replaceFound(*file, payload, setup_.id, setup_.step); });
        }
    }
    if (report_.lacksFile) {
        StoredOne copy = {.path = setup_.ownFile};
        endWith(copy, [&] { return createFile(copy.path, payload, setup_.step); });
        report_.lacksFile = false;
        report_.copies.push_back(copy);
    }
}

void Storer::work() {
    look(job_ == Job::Update && wish_.usesManager);
    if (job_ == Job::Update) {
        for (size_t i = 0; wish_.usesManager && i < managerCopies_.size(); i++) { /* the first ones of the report */
            if (report_.copies[i].path.empty() && report_.copies[i].state == State::Older) {
                updateManagerCopy(report_.copies[i], managerCopies_[i]);
            }
        }
        updateFiles();
    }
    isDone_.store(true, std::memory_order_release);
}

void *Storer::run(void *self) {
    static_cast<Storer *>(self)->work();
    return nullptr;
}

/* --- On the thread that works with the game --- */

bool Storer::start(Job job, int32_t target) {
    constexpr size_t stackSize = size_t{1024} * 1024;
    job_ = job;
    target_ = target;
    notes_.clear();
    keepsFile_ = job == Job::Update ? wish_.keepsFile : keepsFile_;
    const bool mayCompare = !hasWeb_ && isReleaseBuild(setup_.build.c_str());
    if (mayCompare || (job == Job::Update && (!wish_.files.empty() || wish_.keepsFile))) {
        hasWeb_ = setup_.releases[0] != '\0' && setup_.open(web_, true); /* only on this thread */
    }
    isDone_ = false;
    pthread_t thread = {};
    pthread_attr_t options;
    if (pthread_attr_init(&options) != 0) {
        return false;
    }
    pthread_attr_setstacksize(&options, stackSize);
    pthread_attr_setdetachstate(&options, PTHREAD_CREATE_DETACHED);
    const int error = pthread_create(&thread, &options, run, this);
    pthread_attr_destroy(&options);
    if (error != 0) {
        log("store: no thread for it, error ", error);
        return false;
    }
    log("store: ", job == Job::Look ? "looking for stored copies" : "updating the stored copies to ",
        job == Job::Look ? "" : textOf(target));
    isWorking_ = true;
    return true;
}

/* The version before this one writes down what is left to do, as soon as the new one is on its way. */
void Storer::followInstallation(const Moment &moment) {
    if (moment.install == InstallStage::Starting && !hasPromised_) {
        const StoreWish wish = {.version = moment.installs,
                                .usesManager = mayHaveManager_,
                                .keepsFile = moment.keepsFile,
                                .files = toldFiles_};
        hasPromised_ = true;
        if (!writeWish(setup_.wish, wish)) {
            log("store: could not write down that the stored copy has to follow");
        }
    } else if (hasPromised_ && moment.install != InstallStage::Starting) { /* the new version did not come */
        hasPromised_ = false;
        unlink(setup_.wish.c_str());
    }
}

/* Once, when this version has shown that it works. */
void Storer::begin() {
    hasBegun_ = true;
    if (std::optional<StoreWish> wish = readWish(setup_.wish)) {
        /* A wish is about a release. A test build with its version says nothing about it. */
        const bool isOurs = setup_.own > wish->version ||
                            (setup_.own == wish->version && (wish->isProven || isReleaseBuild(setup_.build.c_str())));
        if (!isOurs && !wish->isProven) { /* that version never ran, or not for long */
            return;
        }
        wish_ = *wish;
        if (isOurs && (!wish_.isProven || wish_.version != setup_.own)) {
            wish_.version = setup_.own;
            wish_.isProven = true;
            writeWish(setup_.wish, wish_);
        }
        isAsked_ = false;
        start(Job::Update, wish_.version);
    } else if (setup_.hasReplaced) {
        isAsked_ = false;
        start(Job::Look, setup_.own);
    }
}

void Storer::end() {
    isWorking_ = false;
    if (job_ == Job::Look || wish_.version <= setup_.own) {
        toldFiles_.clear();
        for (const StoredOne &copy : report_.copies) {
            if (!copy.path.empty()) { /* all, as a newer version can come for the current ones too */
                toldFiles_.push_back(copy.path);
            }
        }
    }
    const bool isUnclear = report_.manager == ManagerAnswer::NoAnswer || report_.manager == ManagerAnswer::Unclear ||
                           report_.manager == ManagerAnswer::Refused;
    mayHaveManager_ = isUnclear || std::ranges::any_of(report_.copies, [](const StoredOne &copy) {
                          return !copy.slot.empty() && copy.path.empty() && copy.state != State::Local;
                      });
    for (const StoredOne &copy : report_.copies) {
        log("store: ", copy.slot.empty() ? copy.path : "Payload Manager, " + copy.slot, ", ", textOf(copy.version),
            ", state ", static_cast<int32_t>(copy.state));
    }
    for (const std::string &path : report_.strangers) {
        log("store: ", path, " has our name, but is not one of our releases; left alone");
    }
    for (const std::string &note : notes_) {
        log("store: ", note);
    }
    log("store: Payload Manager's answer ", static_cast<int32_t>(report_.manager), ", ", report_.copies.size(),
        " copies");

    offersFile_ = report_.offersFile();
    texts_ = describe(report_, target_, setup_.ownFile, sourcesOf(setup_.releases));
    if (job_ == Job::Look) {
        const auto isOlder = [](const StoredOne &copy) { return copy.state == State::Older; };
        if (!isAsked_ && std::ranges::any_of(report_.copies, isOlder)) {
            notify("The next start would have the older version again. ", texts_.text,
                   " Press Stored copy in About.");
        }
        return;
    }
    const bool isLater =
        (wish_.usesManager && isUnclear) ||
        std::ranges::any_of(report_.copies, [](const StoredOne &copy) { return isForLater(copy.state); });
    waits_ = isLater && ++tries_ < setup_.mostTries ? setup_.pollsUntilRetry : 0;
    if (waits_ == 0 && !hasPromised_) { /* a newer promise stays */
        unlink(setup_.wish.c_str());
    }
    if (!isAsked_ && !(isLater && hasToldLater_)) {
        notify("Stored copy. ", texts_.text);
    }
    hasToldLater_ = isLater;
}

std::optional<Storer::Answer> Storer::poll(const StoreBox::Wanted &wanted, const Moment &moment) {
    const bool isInstalling = isBusy(moment.install);
    bool hasTexts = false;
    bool canStart = true;
    if (isWorking_ && isDone_.load(std::memory_order_acquire)) {
        end();
        hasTexts = true;
    }
    followInstallation(moment);
    if (wanted.number != number_ && wanted.number != 0 && !isWorking_) { /* 0 while the game closes */
        number_ = wanted.number;
        isAsked_ = true;
        keepsFile_ = wanted.keepsFile != 0;
        if (wanted.what == StoreBox::What::Update && !isInstalling) {
            wish_ = {.version = setup_.own,
                     .isProven = true,
                     .usesManager = mayHaveManager_,
                     .keepsFile = keepsFile_ || offersFile_,
                     .files = toldFiles_};
            writeWish(setup_.wish, wish_);
            tries_ = 0;
            waits_ = 0;
            hasBegun_ = true;
            canStart = start(Job::Update, setup_.own);
        } else {
            canStart = start(Job::Look, setup_.own);
        }
        if (!canStart) {
            TextWriter(texts_.text).append("The loader of this menu could not look. Try again.");
        }
    } else if (!isWorking_ && !isInstalling && !hasBegun_ && moment.isProven) {
        begin();
    } else if (!isWorking_ && !isInstalling && waits_ > 0 && --waits_ == 0) {
        isAsked_ = false;
        start(Job::Update, wish_.version);
    }
    const auto stage = isWorking_ ? (job_ == Job::Look ? StoreBox::Stage::Looking : StoreBox::Stage::Updating)
                       : hasTexts || told_.stage != StoreBox::Stage::None || number_ != 0 ? StoreBox::Stage::Known
                                                                                          : StoreBox::Stage::None;
    const StoreBox::Answer now = {.number = isWorking_ && wanted.number != 0 ? wanted.number : number_, .stage = stage};
    if (!hasTexts && now.number == told_.number && now.stage == told_.stage) {
        return std::nullopt;
    }
    told_ = now;
    Answer answer = {.texts = {}, .answer = now};
    if (stage == StoreBox::Stage::Known) {
        answer.texts = texts_;
    }
    return answer;
}

} // namespace ol::loader
