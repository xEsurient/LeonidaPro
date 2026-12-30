#include "about/about.hpp"

#include "common/second_press.hpp"
#include "ol_build.hpp"

using namespace ol;

namespace {

bool looksForUpdates;
bool keepsFile;
bool isTold; /* that there is a newer version */

InstallStage toldStage; /* the last one that the help box had */
bool waitsForStored;    /* the player asked to update the stored copy, and was not told how it ended */
uint64_t lookedAt;      /* on the clock of the game, or 0 */

/* Whether this is a test build of a version that is out by now. */
bool isReleased() {
    return !isReleaseBuild(version::build) && newestVersion() == versionNumber(version::menu);
}

/* Whether there is something newer, and this build knows where to get it. */
bool canInstall() {
    return version::releaseUrl[0] != '\0' && (newestVersion() > versionNumber(version::menu) || isReleased());
}

/* What the page and the help box say about a stage. */
struct StageTexts {
    InstallStage stage;
    const char *shortOne;
    const char *longOne;
};

constexpr StageTexts stageTexts[] = {
    {InstallStage::Asked, "Starting the download...", nullptr},
    {InstallStage::Downloading, "Downloading", nullptr},
    {InstallStage::Starting, "Starting, keep playing",
     "The new version starts. Keep playing: this menu closes, and the new one tells you when it is there. Half a "
     "minute later it also updates the stored copy, so that it is there the next time."},
    {InstallStage::NoAnswer, "The loader does not answer",
     "The loader of this menu does not answer. Send the new version to the console yourself."},
    {InstallStage::NotReached, "GitHub did not answer",
     "GitHub could not be reached, so nothing was changed. Check the connection and try again, or send the new version "
     "yourself."},
    {InstallStage::NotTrusted, "Stopped, not proven to be GitHub",
     "The server did not prove that it is GitHub, so nothing was used or changed. Send the new version to the console "
     "yourself."},
    {InstallStage::WrongDate, "Stopped, check the date",
     "GitHub's certificate does not fit the date of this console. Nothing was changed. Set the date, or send the new "
     "version yourself."},
    {InstallStage::CannotCheck, "Stopped, cannot check GitHub",
     "This console could not check that the server is GitHub, so nothing was changed. Send the new version to the "
     "console "
     "yourself."},
    {InstallStage::NotFound, "Not on GitHub yet",
     "GitHub does not have the file of this version. Nothing was changed. Try again later."},
    {InstallStage::TooSlow, "The download was too slow",
     "The download took too long and was stopped. Nothing was changed. Try again."},
    {InstallStage::CutOff, "The download broke off", "The download broke off. Nothing was changed. Try again."},
    {InstallStage::Damaged, "Stopped, wrong checksum",
     "The file does not have the checksum of the release, so it was not used. Nothing was changed. Try again."},
    {InstallStage::WrongFile, "Stopped, wrong file",
     "The file is not this version of the menu, so it was not used. Nothing was changed. Get it on GitHub."},
    {InstallStage::NotNewer, "Not newer than yours", "That version is not newer than this one. Nothing was changed."},
    {InstallStage::NoMemory, "Not enough memory",
     "The console has no memory left for the download. Nothing was changed. Send the new version yourself."},
    {InstallStage::NoElfLoader, "No ELF loader on port 9021",
     "No ELF loader listens on port 9021. Start yours and try again, or send the new version yourself, "
     "as you did with this one."},
    {InstallStage::NotTaken, "The ELF loader broke off",
     "The ELF loader did not take the whole file, so this version goes on. Send the new version yourself."},
    {InstallStage::NotStarted, "It did not take over",
     "The new version did not take the place of this one. A message of the console may say why. "
     "You can send it yourself."},
};

const StageTexts *textsOf(InstallStage stage) {
    for (const StageTexts &texts : stageTexts) {
        if (texts.stage == stage) {
            return &texts;
        }
    }
    return nullptr;
}

void writeNewest(TextWriter &out) {
    constexpr int32_t own = versionNumber(version::menu);
    const InstallState state = installState();
    if (const StageTexts *const texts = textsOf(state.stage)) {
        out.append(texts->shortOne);
        if (state.stage == InstallStage::Downloading) {
            out.append(", ", state.percent, " %");
        }
        return;
    }
    const int32_t newestOne = newestVersion();
    if (newestOne <= 0) {
        out.append(newestOne == newest::notKnownYet  ? "Looking..."
                   : newestOne == newest::notReached ? "GitHub did not answer"
                   : version::updateUrl[0] == '\0'   ? "Not in this build"
                                                     : "Not looked for");
        return;
    }
    appendVersion(out, newestOne);
    out.append(newestOne < own   ? ", yours is newer"
               : canInstall()    ? ", see above"
               : newestOne == own ? ", you have it"
                                 : ", get it on GitHub");
}

/* Once per load. The answer comes some seconds after the menu, and the game may not show a text right away. */
void tellAboutNewer() {
    const int32_t newestOne = newestVersion();
    if (isTold || newestOne <= versionNumber(version::menu)) {
        return;
    }
    char text[160];
    TextWriter out(text);
    out.append("~b~", version::menuName, "~s~ ");
    appendVersion(out, newestOne)
        .append(" is out.~n~You have ", version::menu,
                canInstall() ? ".~n~Install it in About." : ".~n~Get it on GitHub.");
    isTold = showHelp(text);
}

/* How an installation goes on, also when the menu is closed by now. */
void tellAboutInstalling() {
    const InstallStage stage = installState().stage;
    if (stage == toldStage) {
        return;
    }
    const StageTexts *const texts = textsOf(stage);
    if (!texts || !texts->longOne || showHelp(texts->longOne)) {
        toldStage = stage;
    }
}

SecondPress installPress;
char installLabel[48] = "Install the newest version";
char installAbout[300] = "";
bool isLabelAsking;

SecondPress storePress;
char storeLabel[32] = "Stored copy";
char storeAbout[400] = "";

/* What else a new version changes is part of the question, as the second press agrees to it. */
void writeInstallAbout() {
    const StoredCopy stored = storedCopy();
    TextWriter out(installAbout);
    if (isReleased()) {
        out.append("You have a test build of it. ");
    }
    out.append("The game goes on, and your settings stay. ");
    if (isBusy(stored.stage)) {
        out.append("Still looking for the copy that starts next time.");
    } else if (stored.followers[0] != '\0') {
        out.append("It also replaces the copy that starts next time: ", stored.followers);
    } else {
        out.append("It lasts until you close the game: see Stored copy.");
    }
}

/* One row for all of it: what is there, whether something is to be done, and the press that does it. */
void writeStoreTexts() {
    const StoredCopy stored = storedCopy();
    const bool hasPlaces = stored.places[0] != '\0';
    TextWriter(storeLabel).append(hasPlaces && storePress.isWaiting() ? "Press again" : "Stored copy");
    TextWriter about(storeAbout);
    if (hasPlaces && storePress.isWaiting()) {
        about.append("Puts ", version::menu, " here: ", stored.places, ".");
        return;
    }
    constexpr size_t roomBeside = 100; /* a long explanation gets small, and then its end is cut off */
    const bool offersOne = hasPlaces && stored.followers[0] == '\0'; /* as there is none */
    if (!offersOne && (stored.stage != StoreStage::Known || textLength(stored.text) < roomBeside)) {
        about.append("The copy of the menu that starts next time. ");
    }
    switch (stored.stage) {
    case StoreStage::Known:
        about.append(stored.text, stored.canUpdate ? " Press to update it." : "");
        break;
    case StoreStage::NoAnswer:
        about.append("Send this menu to the console again to see it.");
        break;
    case StoreStage::NotAsked:
        about.append("Press to look for it.");
        break;
    case StoreStage::Looking:
    case StoreStage::Updating:
        break;
    }
}

void writeStored(TextWriter &out) {
    const StoredCopy stored = storedCopy();
    switch (stored.stage) {
    case StoreStage::NotAsked:
        out.append("Not looked for");
        break;
    case StoreStage::Looking:
        out.append("Looking...");
        break;
    case StoreStage::Updating:
        out.append("Updating, keep playing");
        break;
    case StoreStage::Known:
        out.append(stored.row);
        break;
    case StoreStage::NoAnswer:
        out.append("The loader does not answer");
        break;
    }
}

/* Not each time, as it reads every payload on the drives. */
void lookNow() {
    constexpr uint64_t patience = 60'000'000;
    const StoreStage stage = storedCopy().stage;
    const bool isRecent = stage == StoreStage::Known && lookedAt != 0 && clockMicroseconds() - lookedAt < patience;
    if (!isRecent && !isBusy(installState().stage) && lookForStoredCopy(keepsFile)) {
        lookedAt = clockMicroseconds();
    }
}

void updateStored() {
    const StoredCopy stored = storedCopy();
    if (isBusy(installState().stage)) {
        showHelp("The new version comes first. It also updates the stored copy.");
        return;
    }
    if (isBusy(stored.stage)) {
        showHelp(stored.stage == StoreStage::Looking ? "Still looking for the stored copy. Try again in a moment."
                                                     : "The stored copy is being updated already.");
        return;
    }
    if (stored.stage != StoreStage::Known) { /* from quick access, or the loader was gone */
        lookForStoredCopy(keepsFile);
        showHelp("Looking for the stored copy. Press again in a moment.");
        return;
    }
    if (stored.places[0] == '\0') {
        showHelp(stored.text);
        return;
    }
    const bool isSecond = storePress.isSecond();
    writeStoreTexts();
    if (!isSecond) {
        if (!isMenuOpen()) { /* where nothing else names the places */
            char text[200];
            TextWriter(text).append("Press again to put ", version::menu, " here: ", stored.places);
            showHelp(text);
        }
        return;
    }
    if (updateStoredCopy(keepsFile)) {
        waitsForStored = true;
        showHelp("Updating the stored copy. You can go on playing.");
    }
}

/* How it ended, also when the menu is closed by now. */
void tellAboutStored() {
    const StoredCopy stored = storedCopy();
    if (!waitsForStored || isBusy(stored.stage)) {
        return;
    }
    waitsForStored =
        !showHelp(stored.stage == StoreStage::Known ? stored.text : "The loader of this menu does not answer.");
}

/* The row asks for the second press itself: a text of the game would stay for long after it. */
void writeInstallLabel() {
    isLabelAsking = installPress.isWaiting();
    TextWriter out(installLabel);
    appendVersion(out.append(isLabelAsking  ? "Press again to install "
                             : isReleased() ? "Install the released "
                                            : "Install version "),
                  newestVersion())
        .append(isLabelAsking || isReleased() ? "" : " now");
}

void installNewest() {
    if (isBusy(installState().stage)) {
        showHelp("The new version is on its way already.");
        return;
    }
    if (storedCopy().stage == StoreStage::Updating) {
        showHelp("The stored copy is being updated. Try again in a moment.");
        return;
    }
    if (!canInstall()) { /* from quick access, where the row stays */
        showHelp("There is no newer version to install.");
        return;
    }
    const bool isSecond = installPress.isSecond();
    writeInstallLabel();
    if (!isSecond && !isMenuOpen()) { /* from a hotkey */
        const char *const followers = storedCopy().followers;
        char text[200];
        TextWriter(text).append("Press again to install the new version.",
                                followers[0] != '\0' ? " It also replaces " : "", followers);
        showHelp(text);
    }
    if (isSecond && installVersion(newestVersion(), keepsFile)) {
        toldStage = InstallStage::None; /* it may end the same way as the last time */
        showHelp("Downloading the new version. You can go on playing.");
    }
}

/* The loader reads the first one before the menu is in the game. The second one was a switch in test builds of 1.52.0: a
 * file of our own is kept for who has it on. Now the player gets one with a press, when nothing else is there. */
constexpr Setting settings[] = {{"update_check", looksForUpdates, true}, {"update_keep_file", keepsFile, false}};

/* The first row is only there when there is something to install. */
constexpr Item items[] = {
    Action("Install the newest version", installNewest).named(installLabel).about(installAbout).id("install_newest"),
    Info(version::menuName, [](TextWriter &out) { out.append(version::menu); }),
    Info("Author", [](TextWriter &out) { out.append("xEsurient"); }),
    Info("Newest version", writeNewest),
    Toggle("Look for a new version", looksForUpdates)
        .about("Asks GitHub each time the menu is loaded. Counts from the next time."),
    Info("Stored copy", writeStored)
        .named(storeLabel)
        .about(storeAbout)
        .onConfirm(updateStored)
        .foundBy("Update Autoloader Payload Manager")
        .id("update_stored_copy"),
    Info("Build ID", [](TextWriter &out) { out.append(version::build); }),
    Info("Base", [](TextWriter &out) { out.append(version::base); }),
    Info("Game", [](TextWriter &out) { out.append(gameVersion()); }),
    Info("License", [](TextWriter &out) { out.append("MIT"); }),
    Info("Made with", [](TextWriter &out) { out.append("OpenLeonidaMenu, LeonidaX"); }),
};

constexpr int32_t usualRows = count(items) - 1;

void showRows(const Page & /*page*/) {
    lookNow();
    writeStoreTexts();
    writeInstallAbout();
    if (!canInstall()) {
        aboutPage.items = {items + 1, usualRows};
        return;
    }
    writeInstallLabel();
    aboutPage.items = items;
}

} // namespace

const Feature aboutFeature = {
    .settings = settings,
    .init =
        [] {
            isTold = false;
            installPress = {};
            toldStage = InstallStage::None;
            storePress = {};
            waitsForStored = false;
            lookedAt = 0;
        },
    .frame =
        [] {
            tellAboutNewer();
            tellAboutInstalling();
            tellAboutStored();
            if (isMenuOpen()) { /* the loader answers while the page is shown */
                writeStoreTexts();
                writeInstallAbout();
            }
            if (isLabelAsking && !installPress.isWaiting()) {
                writeInstallLabel();
            }
        },
};

Page aboutPage = {
    .title = "About",
    .items = {items + 1, usualRows},
    .opened = showRows,
    .hasFixedRows = true,
    .note = [](TextWriter &out) { out.append("v", version::menu); },
};
