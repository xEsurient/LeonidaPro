#include "teleport/scanning.hpp"

#include "common/common.hpp"
#include "teleport/aim.hpp"
#include "teleport/check_marks.hpp"
#include "teleport/collecting.hpp"
#include "teleport/finds.hpp"
#include "teleport/place_search.hpp"
#include "teleport/travel.hpp"

using namespace ol;

namespace places {

int32_t scanKind;
uint32_t scanNow[scanKinds];
int32_t scanWait;
int32_t phoneButton;

const ScanTarget *scanTarget() {
    const List<const ScanTarget> &list = scanLists[scanKind];
    const auto index = static_cast<int32_t>(scanNow[scanKind]) - 1;
    return list.contains(index) ? &list[index] : nullptr;
}

namespace {

constexpr uint32_t phoneButtons[] = {0,
                                     buttons::padUp,
                                     buttons::padRight,
                                     buttons::padDown,
                                     buttons::padLeft,
                                     buttons::touchpad};

void goToScan() {
    const ScanTarget *const target = scanTarget();
    if (target == nullptr) {
        showHelp("Choose the next one first.");
        return;
    }
    const bool goes = goToTarget(*target, scanKind == 0);
    if (goes) {
        tellSoon(nullptr);
    }
}

/* With `onlyOpen`, never one that is done, whatever the player chose to skip. Returns false when there is no other. */
bool changeScan(int32_t by, bool onlyOpen = false) {
    const int32_t size = scanLists[scanKind].size();
    int32_t next = static_cast<int32_t>(scanNow[scanKind]) + by;
    next = onlyOpen && next < 1 ? 1 : next;
    while ((by != 0 || onlyOpen) && next >= 1 && next <= size) {
        const CatalogEntry *const entry = entryOf(scanLists[scanKind][next - 1]);
        if (entry == nullptr || (!isSkipped(*entry) && !(onlyOpen && isDone(*entry)))) {
            break;
        }
        next += by < 0 ? -1 : 1;
    }
    if (Player::isTeleporting()) {
        showHelp("Still on the way to the last place.");
        return false;
    }
    if (next > size) {
        if (!onlyOpen) {
            showHelp("That was the last one. Choose the previous one to go back.");
        }
        return false;
    }
    scanNow[scanKind] = static_cast<uint32_t>(next < 1 ? 1 : next);
    goToScan();
    return true;
}

/* --- Scanning a list with the player's phone ---------------------------------------------------- */

enum class Scan : uint8_t { Off, Closing, Travel, Open, Wait, Turn, Hold, Done };
constexpr const char *scanStepNames[] = {"off", "closing", "travel", "open the phone", "wait", "turn", "hold R1", "done"};

struct Scanner {
    Scan step = Scan::Off;
    float seconds = 0.0F; /* in this step */
    uint64_t clock = 0;   /* of the last frame */
    int32_t kind = 0; /* the list that it goes through */
    const CatalogEntry *entry = nullptr;
    bool wasFound = false; /* before the menu came */
    bool isFound = false;
    bool triedAgain = false;
    int32_t look = 0;
    float lookedFor = 0.0F; /* seconds, in this look */
    float aimedFor = 0.0F;  /* of them with the thing in the middle */
    bool opens = false;      /* the phone, or it is up already */
    bool isPhoneUp = false;  /* as far as the menu knows: the app stays open on the way to the next place */
    uint32_t heldButton = 0; /* by the player */
    float heldFor = 0.0F;
    uint32_t lastLong = 0; /* the last one held for long */
} scanner;
Aim aim; /* keeps which way the sticks go */

/* For the log only: it is about the same with the phone up. */
float cameraAway() {
    return (cameraPosition() - Player::current().position()).length();
}

void setScan(Scan step) {
    char text[200];
    TextWriter(text)
        .append("scan: ", scanStepNames[static_cast<int32_t>(scanner.step)], " -> ", scanStepNames[static_cast<int32_t>(step)])
        .append(" after ", static_cast<int32_t>(scanner.seconds * 10.0F), " tenths, off by ", aim.degreesOff())
        .append(" degrees, camera away ", static_cast<int32_t>(cameraAway() * 10.0F), " tenths, found ", scanner.isFound ? 1 : 0);
    log(text);
    scanner.step = step;
    scanner.seconds = 0.0F;
    scanner.look = 0;
    scanner.lookedFor = scanner.aimedFor = 0.0F;
}

void stopScanning(const char *why) {
    setScan(Scan::Off);
    showHelp(why);
}

/* The player went to another one while the menu scans, so that is the one to scan and to mark. */
void scanThisOne() {
    if (scanner.step > Scan::Closing) {
        scanner.kind = scanKind;
        scanner.entry = nullptr;
        tellNothing(); /* the scanning tells it */
        setScan(Scan::Travel);
    }
}

void scanList() {
    if (scanner.step != Scan::Off) {
        stopScanning("Scanning stopped.");
        return;
    }
    endCollecting();
    scanner = {};
    setScan(Scan::Closing);
    showHelp(isMenuOpen() ? "Close the menu to start." : "Starting.");
}

/* About the middle of the thing, but not so high that only the sky is seen. */
Vec3 lookAt(const ScanTarget &target) {
    constexpr float standingHeight = 1.0F; /* the middle of a person */
    constexpr float least = 1.2F;
    constexpr float steepest = 0.35F;
    constexpr float sky = 1000.0F;
    const Vec3 player = Player::current().position();
    const float ground = player.z - standingHeight;
    Vec3 place = {.x = target.x, .y = target.y};
    if (isArt(target)) { /* its height is known, and a roof over it does not matter */
        constexpr float low = 0.6F;
        place.z = target.z > ground + low ? target.z : ground + low;
        return place;
    }
    float top = ground;
    if (target.isInside || !surfaceBelow({.x = place.x, .y = place.y, .z = sky}, top)) {
        top = ground;
    }
    const float most = (place - player).horizontalLength() * steepest;
    const float middle = (top - ground) / 2.0F;
    place.z = ground + (middle > most ? most : middle);
    place.z = place.z < ground + least && top > ground - least ? ground + least : place.z;
    return place;
}

void askForScan(const ScanTarget &target) {
    char text[320];
    TextWriter out(text);
    out.append(target.name, phoneButtons[phoneButton] == 0 ? ": hold the phone button to open WAiNK, then press R1 once. "
                                                           : ": press R1 once when WAiNK is open. ");
    out.append("The menu aims and scans. ", target.hint);
    showHelp(text);
}

/* The one that was held for long before R1 is the one that opened the app. */
void learnPhoneButton(const Input &pad, float passed) {
    constexpr float isLong = 0.35F;
    uint32_t held = 0;
    for (const uint32_t button : phoneButtons) {
        held = held == 0 ? pad.held & button : held;
    }
    scanner.heldFor = held != 0 && held == scanner.heldButton ? scanner.heldFor + passed : 0.0F;
    scanner.heldButton = held;
    const bool isLongNow = scanner.heldFor > isLong;
    if (isLongNow && scanner.heldFor - passed <= isLong && held == phoneButtons[phoneButton]) {
        scanner.isPhoneUp = !scanner.isPhoneUp; /* by the player */
    }
    if (isLongNow) {
        scanner.lastLong = held;
    }
    if (pad.isPressed(buttons::r1)) { /* the player sees the app */
        scanner.isPhoneUp = true;
    } else if (pad.isPressed(buttons::circle)) {
        scanner.isPhoneUp = false;
    }
    if (phoneButton != 0 || !pad.isPressed(buttons::r1) || scanner.lastLong == 0) {
        return;
    }
    for (int32_t i = 1; phoneNames[i] != nullptr; i++) {
        if (phoneButtons[i] == scanner.lastLong) {
            phoneButton = i;
            char text[96];
            TextWriter(text).append("scan: the phone button is ", phoneNames[i]);
            log(text);
        }
    }
}

void startAiming(const ScanTarget &target) {
    aim.start(lookAt(target));
    setScan(Scan::Turn);
}

void finishScan() {
    const bool hasRecords = countFinds().all > 0;
    const bool isKnown = hasRecords && scanner.entry != nullptr && hasFind(*scanner.entry);
    const bool isMissed = hasRecords && !scanner.isFound && !scanner.wasFound; /* it does not count twice */
    scanner.isPhoneUp = scanner.isPhoneUp || scanner.isFound;
    if (isMissed && !scanner.triedAgain && phoneButton != 0) { /* the app was closed, or we just closed it */
        scanner.triedAgain = true;
        setScan(Scan::Open);
        return;
    }
    if (isKnown && isMissed && scanWait == 0) {
        showHelp("The game does not count it as scanned. Get it into the picture yourself, or press R1 to try again.");
        setScan(Scan::Wait);
        return;
    }
    if (scanner.entry != nullptr && !isMissed) {
        setDone(*scanner.entry, true);
    }
    showHelp(isMissed && !isKnown
                 ? "The game did not count a new scan. If you have this one already, press Square to mark it as done."
             : isMissed          ? "The game did not count a new scan. Next one in 3 seconds. Open the menu to stay."
             : scanner.isFound ? "Scanned. Next one in 3 seconds. Open the menu to stay."
                               : "Next one in 3 seconds. Press R1 to try this one again, or open the menu to stay.");
    setScan(Scan::Done);
}

} // namespace

void scan() {
    constexpr float settling = 3.0F;
    constexpr float mostTurning = 8.0F;
    constexpr float holdingEach = 3.0F;
    constexpr float longestLook = 6.0F;
    constexpr float lettingGo = 0.3F; /* so that each try is a new press */
    constexpr float openingFor = 0.9F;
    constexpr float opened = 2.5F;
    constexpr float untouched = 5.0F;
    constexpr float longestFrame = 0.1F;
    constexpr float perSecond = 1'000'000.0F;
    constexpr float highers[] = {0.0F, 5.0F * degree, -4.0F * degree}; /* the height of a thing is not known */
    constexpr int32_t looks = sizeof highers / sizeof highers[0];
    if (scanner.step == Scan::Off) {
        return;
    }
    const uint64_t now = clockMicroseconds();
    const float sinceLast = static_cast<float>(now - scanner.clock) / perSecond;
    const float passed = sinceLast < longestFrame ? sinceLast : longestFrame;
    scanner.clock = now;
    const Input &pad = padInput();
    if (!Player::current().isAlive()) {
        stopScanning("Scanning stopped.");
        return;
    }
    if (isMenuOpen()) {
        if (scanner.step >= Scan::Open && scanner.step != Scan::Wait) {
            setScan(Scan::Wait);
        }
        scanner.seconds = 0.0F;
        return;
    }
    if (Player::isTeleporting()) {
        scanner.seconds = 0.0F;
        return;
    }
    scanner.seconds += passed;
    const ScanTarget *const target = scanTarget();
    if (scanner.step == Scan::Closing) {
        if (scanner.seconds > 1.0F && pad.held == 0) {
            markFinds(); /* also what was found without the menu */
            if (!changeScan(0, true)) {
                stopScanning("Everything from here on is done. \"Start over\" goes back to the first one.");
                return;
            }
            tellNothing();
            scanner.kind = scanKind;
            setScan(Scan::Travel);
        }
        return;
    }
    if (scanner.kind != scanKind) { /* the player is not at anything of that list */
        stopScanning("Scanning stopped, as you chose another list.");
        return;
    }
    if (target == nullptr) {
        stopScanning("Scanning stopped.");
        return;
    }
    if (scanner.step == Scan::Travel && scanner.entry == nullptr) {
        scanner.entry = entryOf(*target);
        scanner.wasFound = scanner.entry != nullptr && isFound(*scanner.entry);
        scanner.isFound = false;
        scanner.triedAgain = false;
        findsSeen = 0;
    }
    learnPhoneButton(pad, passed);
    if (scanner.step != Scan::Done && !scanner.isFound && !scanner.wasFound && scanner.entry != nullptr &&
        (hasFind(*scanner.entry) ? isFound(*scanner.entry) : findsSeen > 0)) { /* by the menu or by the player */
        scanner.isFound = true;
        finishScan();
        return;
    }
    const bool isDisturbed = (pad.pressed & ~buttons::r1) != 0;
    if (isDisturbed && (scanner.step == Scan::Open || scanner.step == Scan::Turn || scanner.step == Scan::Hold)) {
        showHelp(scanWait == 0 ? "Scanning waits. Press R1 to go on." : "Scanning goes on when you leave the buttons alone.");
        setScan(Scan::Wait);
        return;
    }
    switch (scanner.step) {
    case Scan::Travel: /* arrived; the first message says where the thing is */
        if (pad.isPressed(buttons::r1)) { /* no need to wait for the message */
            startAiming(*target);
        } else if (scanner.seconds > settling) {
            if (phoneButton != 0) {
                setScan(Scan::Open);
            } else {
                askForScan(*target); /* also when it goes on by itself: the button has to be learned once */
                setScan(Scan::Wait);
            }
        }
        break;
    case Scan::Open:
        if (scanner.seconds <= passed) {
            /* The button opens and closes it, so when a scan did not count, the other way is tried. */
            scanner.opens = !scanner.isPhoneUp || scanner.triedAgain;
            scanner.isPhoneUp = !scanner.isPhoneUp || !scanner.opens;
            char text[96];
            TextWriter(text).append(scanner.triedAgain ? "Trying the phone button once more: "
                                    : scanner.opens    ? "Opening WAiNK with this button: "
                                                       : "WAiNK should still be open. Button: ", phoneNames[phoneButton]);
            log(text);
            showHelp(text);
        }
        if (scanner.opens && scanner.seconds < openingFor) {
            pretendButtons(phoneButtons[phoneButton]);
        } else if (scanner.seconds > opened) {
            if (scanWait == 0 && !scanner.triedAgain) {
                askForScan(*target);
                setScan(Scan::Wait);
            } else {
                startAiming(*target);
            }
        }
        break;
    case Scan::Wait:
        if (pad.held != 0 && !pad.isPressed(buttons::r1)) {
            scanner.seconds = 0.0F;
        }
        if (pad.isPressed(buttons::r1)) {
            startAiming(*target);
        } else if (scanWait != 0 && phoneButton != 0 && scanner.seconds > untouched) {
            setScan(Scan::Open);
        }
        break;
    case Scan::Turn:
        if (aim.update(0.0F) || scanner.seconds > mostTurning) {
            setScan(Scan::Hold);
        }
        break;
    case Scan::Hold: {
        const bool isAimed = aim.update(highers[scanner.look]);
        scanner.lookedFor += passed;
        scanner.aimedFor += isAimed ? passed : 0.0F;
        if (scanner.lookedFor > lettingGo) {
            pretendButtons(buttons::r1);
        }
        if (scanner.aimedFor < holdingEach && scanner.lookedFor < longestLook) {
            break;
        }
        char text[96];
        TextWriter(text)
            .append("scan: look ", scanner.look + 1, " had it in the middle for ", static_cast<int32_t>(scanner.aimedFor * 10.0F))
            .append(" of ", static_cast<int32_t>(scanner.lookedFor * 10.0F), " tenths");
        log(text);
        scanner.lookedFor = scanner.aimedFor = 0.0F;
        if (++scanner.look >= looks) {
            finishScan();
        }
        break;
    }
    case Scan::Done:
        if (pad.isPressed(buttons::square) && scanner.entry != nullptr && !isDone(*scanner.entry)) {
            setDone(*scanner.entry, true); /* the game has it, but the menu does not know under which number */
            showHelp("Marked as done. Next one in 3 seconds.");
            scanner.seconds = 0.0F;
        }
        if (pad.isPressed(buttons::r1)) {
            startAiming(*target);
        } else if (scanner.seconds > settling) {
            if (!changeScan(1, true)) {
                stopScanning("That was the last one in this list.");
                break;
            }
            tellNothing();
            scanner.entry = nullptr;
            setScan(Scan::Travel);
        }
        break;
    case Scan::Off:
    case Scan::Closing:
        break;
    }
}

void leaveScanning() {
    scanner = {};
}

void resetScanning() {
    scanner = {};
    aim = {};
}

/* --- The page -------------------------------------------------------------------------------------- */

namespace {

void goToNextScan() {
    if (changeScan(1)) {
        scanThisOne();
    }
}

void goToPreviousScan() {
    if (changeScan(-1)) {
        scanThisOne();
    }
}

void goToScanAgain() {
    goToScan();
    scanThisOne();
}

void startScansAgain() {
    scanNow[scanKind] = 0;
    showHelp("The next one is the first again.");
}

void writeScan(TextWriter &out) {
    const ScanTarget *const target = scanTarget();
    out.append(static_cast<int32_t>(scanNow[scanKind])).append(" of ", scanLists[scanKind].size());
    if (target != nullptr) {
        out.append(": ", target->name);
    }
}

constexpr Item scanItems[] = {
    Choice("List", scanKind, scanNames).withoutPosition().about("What the WAiNK app on your phone can scan."),
    Info("Now", writeScan),
    Section("With the menu's help"),
    Action("Scan with my phone", scanList)
        .about("At the first one, hold the phone button to open WAiNK, then press R1 once. The menu learns the button, aims, and holds R1.")
        .needs(needs<Player::teleportNeeds, Aim::needs>),
    Choice("After each one", scanWait, waitNames)
        .about("Go on by itself also opens the app and does not wait for R1. It goes on when you leave the buttons alone."),
    Choice("Phone button", phoneButton, phoneNames).about("The one that opens WAiNK while you hold it."),
    Section("I scan them myself"),
    Action("Next one", goToNextScan)
        .about("Scan it with your phone, then come back here for the next one. The menu remembers where you are.")
        .needs(needs<Player::teleportNeeds>),
    Action("This one again", goToScanAgain).needs(needs<Player::teleportNeeds>),
    Action("Previous one", goToPreviousScan).needs(needs<Player::teleportNeeds>),
    Action("Start over", startScansAgain).about("Goes back to the first one of this list. The check marks stay."),
};

} // namespace

const Page scanPage = {.title = "Phone scans (WAiNK)", .items = scanItems, .hasFixedRows = true};

} // namespace places
