#include "common/double.hpp"

#include "common/common.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

namespace {

enum class Step : uint8_t {
    Nothing,
    Coming,
    Dressing, /* they get what the player wears */
    There,
};

struct Show {
    Step step = Step::Nothing;
    bool isUnwanted = false; /* sent away before they came */
    bool isSeen = false;     /* the weapon */
    bool isStill = false;
    bool isOfRow = false; /* came by itself, so it says nothing and goes with the row */
    Person person;
    WeaponVariant weapon;
    ClothesPiece wanted; /* or nothing to change */
    bool (*dress)(const Person &person) = nullptr; /* the same for more than one piece */
    bool stays = false;  /* it cannot come off */
    void (*changed)() = nullptr;
    uint32_t since = 0;
};

Show show;

/* Set by a loading screen: after a death they may still stand there, and go in the first frame of play. What is gone ignores
 * it. */
bool isLeftBehind;

/* The row of a list of weapons that the player is on. */
struct Row {
    uint32_t variant = 0;
    uint32_t since = 0;
    bool isDone = false; /* shown, or sent away again */
};

Row row;

/* A row that the player only passes is no reason to bother them. */
void say(const char *text) {
    char line[96];
    TextWriter(line).append("showing: ", text);
    log(line);
    if (!show.isOfRow) {
        showHelp(text);
    }
}

bool isHeld(const Person &person) {
    CarriedWeapon room[8];
    for (const CarriedWeapon &carried : person.inventory().carriedWeapons(room)) {
        if (carried.weapon == show.weapon.weapon) {
            return carried.look == show.weapon.item;
        }
    }
    return false;
}

/* It takes some frames to arrive, and people put their weapon away now and then. */
void keepInHands() {
    constexpr uint32_t often = 15;
    constexpr uint32_t patience = 300;
    if (!isEvery(often)) {
        return;
    }
    const Inventory inventory = show.person.inventory();
    if (inventory.currentWeapon() != show.weapon.weapon) {
        if (inventory.hasWeapon(show.weapon.weapon)) {
            inventory.equip(show.weapon.weapon);
        } else if (pacedFrames() - show.since > patience) {
            say("The weapon did not arrive.");
            showing::sendAway();
        }
    } else if (!show.isSeen) {
        show.isSeen = true;
        log(isHeld(show.person) ? "showing: the weapon with its own look" : "showing: the weapon, WITHOUT its own look");
    }
}

/* All that the player wears instead of what they came in. */
bool dressLikePlayer() {
    static ClothesPiece room[mostClothesOnPerson];
    FixedList<ClothesSlot, mostClothesOnPerson> emptied;
    const Clothes clothes = show.person.clothes();
    for (const ClothesPiece &piece : clothes.garments(room)) {
        emptied.add(piece.slot);
    }
    const List<ClothesPiece> worn = Player::current().clothes().garments(room);
    return worn.size() > 0 && clothes.change(worn, emptied);
}

void tellChanged() {
    if (show.changed) {
        Scheduler::later({.seconds = 1.0F}, show.changed);
    }
}

/* One change at a time, also of the player's own clothes. */
void keepDressed() {
    if (Clothes::isChanging()) {
        return;
    }
    if (show.step == Step::Dressing) {
        log(dressLikePlayer() ? "showing: dressed like the player" : "showing: in clothes of their own");
        show.step = Step::There;
        return;
    }
    if (show.dress) {
        if (!show.dress(show.person)) {
            showHelp("The game refused it.");
        }
        show.dress = nullptr;
        tellChanged();
        return;
    }
    if (!show.wanted) {
        return;
    }
    const ClothesPiece piece = show.wanted;
    show.wanted = {};
    const Clothes clothes = show.person.clothes();
    const bool isOn = clothes.pieceIn(piece.slot) == piece;
    if (isOn && show.stays) {
        return;
    }
    if (!(isOn ? clothes.takeOff(piece.slot) : clothes.putOn(piece))) {
        showHelp("The game refused it.");
        return;
    }
    tellChanged();
}

/* Not before they stand on the ground. */
void keepStanding() {
    constexpr uint32_t timeToLand = 30;
    if (!show.isStill && pacedFrames() - show.since > timeToLand) {
        show.isStill = true;
        show.person.setFrozen(true);
    }
}

void useNew(const Person &person) {
    if (show.step != Step::Coming || show.isUnwanted) {
        show = {};
        person.remove();
        return;
    }
    if (!person) {
        say("The game could not make somebody to show it.");
        show = {};
        return;
    }
    show.person = person;
    show.since = pacedFrames();
    person.setInvincible(true); /* or the weapon would lie there for everybody to take */
    show.step = show.weapon ? Step::There : Step::Dressing;
    if (show.weapon && !person.inventory().giveWeapon(show.weapon)) {
        say("The game refused it.");
        showing::sendAway();
    }
}

/* From the player to where somebody is in the picture, neither behind the player nor behind the menu. */
Vec3 wayToFree(const Player &player) {
    constexpr float ahead = 2.0F; /* metres */
    constexpr float aside = 1.0F;
    const Vec3 seen = addresses::cameraForward.isKnown() ? cameraForward().horizontal() : Vec3();
    if (seen.lengthSquared() < 0.01F) { /* it looks straight down */
        return player.forward().horizontal().normalized() * ahead;
    }
    const Vec3 forward = seen.normalized();
    const List<const Box> boxes = menuBoxes();
    const bool isMenuRight = boxes.size() > 0 && boxes[0].x + (boxes[0].width * 0.5F) > stageWidth * 0.5F;
    const Vec3 right = {.x = forward.y, .y = -forward.x};
    return (forward * ahead) + (right * (isMenuRight ? -aside : aside));
}

/* False while the menu still makes somebody else. */
bool begin(const WeaponVariant &weapon) {
    const Player player = Player::current();
    const Vec3 way = wayToFree(player);
    const PersonRequest request = {
        .model = player.model(),
        .position = alongGround(player.position(), way) + Vec3{.z = 1.0F},
        .forward = way.normalized() * -1.0F,
    };
    if (!requestPerson(request, useNew)) {
        return false;
    }
    show = {.step = Step::Coming, .weapon = weapon};
    return true;
}

void frame() {
    if (isLeftBehind) {
        isLeftBehind = false;
        show.person.remove();
        show = {};
    }
    if (show.step == Step::Nothing || show.isUnwanted) {
        return;
    }
    if (show.step == Step::Coming) {
        if (showing::isOver(Player::current())) {
            showing::sendAway();
        }
    } else if (!show.person || showing::isOver(show.person)) {
        showing::sendAway();
    } else {
        keepStanding();
        if (show.weapon) {
            keepInHands();
        } else {
            keepDressed();
        }
    }
}

/* Why nothing can be shown now, or nullptr. */
const char *whyNot() {
    return !isMenuOpen()       ? "Open the menu for this: it stays for as long as the menu is open."
           : isMissionOn()     ? "Not during a mission."
           : currentVehicle()  ? "Get out of the vehicle first."
           : Player::current().isAnimal() ? "Only for people, not while you are an animal."
                                          : nullptr;
}

/* Returns whether there is somebody who can put it on, or who comes to do so. Says why not. */
bool startClothes(bool stays, void (*changed)()) {
    if (!showing::canStart()) {
        return false;
    }
    const bool isThere = show.step != Step::Nothing && !show.weapon && !show.isUnwanted;
    if (!isThere) {
        if (show.step == Step::Coming) {
            showHelp("Wait for the last one to appear.");
            return false;
        }
        showing::sendAway();
        if (!begin({})) {
            showHelp("Wait for the last one to appear.");
            return false;
        }
    }
    show.wanted = {};
    show.dress = nullptr;
    show.stays = stays;
    show.changed = changed;
    return true;
}

constexpr Events events = {.playEnded = [] { /* the request for somebody is gone too */
    isLeftBehind = show.step != Step::Nothing;
    row = {};
}};

constexpr Setting settings[] = {{"weapon_row_shown", showing::isRowShown, true}};

} // namespace

bool showing::isRowShown;

bool showing::isOver(const Entity &shown) {
    constexpr float farAway = 25.0F; /* metres */
    return !isMenuOpen() || isMissionOn() || shown.distanceTo(Player::current()) > farAway;
}

bool showing::canStart() {
    const char *const problem = whyNot();
    if (problem != nullptr) {
        showHelp(problem);
    }
    return problem == nullptr;
}

void showing::weapon(const WeaponVariant &variant) {
    if (!canStart()) {
        return;
    }
    const bool isShown = show.weapon && show.weapon.id == variant.id && !show.isUnwanted;
    if (isShown && show.isOfRow) {
        show.isOfRow = false; /* it is there by itself: now it stays when they go to another row */
        return;
    }
    if (show.step == Step::Coming) {
        showHelp("Wait for the last one to appear.");
        return;
    }
    sendAway();
    if (!isShown && !begin(variant)) {
        showHelp("Wait for the last one to appear.");
    }
}

void showing::clothes(const ClothesPiece &piece, bool stays, void (*changed)()) {
    if (startClothes(stays, changed)) {
        show.wanted = piece;
    }
}

void showing::clothes(bool (*dress)(const Person &person), void (*changed)()) {
    if (startClothes(false, changed)) {
        show.dress = dress;
    }
}

void showing::ofRow(const WeaponVariant &weapon) {
    constexpr uint32_t rest = 12; /* paced frames */
    const WeaponVariant wanted = isRowShown ? weapon : WeaponVariant();
    if (wanted.id != row.variant) {
        row = {.variant = wanted.id, .since = pacedFrames()};
        if (show.isOfRow && !show.isUnwanted) {
            sendAway();
        }
    }
    if (!wanted || row.isDone || pacedFrames() - row.since < rest || show.step == Step::Coming ||
        whyNot() != nullptr) {
        return;
    }
    if (show.step != Step::Nothing && show.weapon && show.weapon.id == wanted.id) {
        row.isDone = true; /* the player asked for it already */
        return;
    }
    sendAway();
    if (begin(wanted)) {
        show.isOfRow = true;
        row.isDone = true;
    }
}

Person showing::model() {
    return show.weapon ? Person() : show.person;
}

void showing::sendAway() {
    if (show.step == Step::Coming) {
        show.isUnwanted = true; /* until they come */
        return;
    }
    if (show.step != Step::Nothing) {
        log(show.person.remove() ? "showing: gone" : "showing: was gone already");
        tellChanged();
    }
    show = {};
}

const Feature showing::feature = {.settings = settings,
                                  .init =
                                      [] {
                                          show = {};
                                          row = {};
                                          isLeftBehind = false;
                                      },
                                  .frame = frame,
                                  .events = &events,
                                  .isBusy = [] { return show.step != Step::Nothing; },
                                  .stop =
                                      [] {
                                          sendAway();
                                          row.isDone = true;
                                      },
                                  .switches = Switches::Stay};
