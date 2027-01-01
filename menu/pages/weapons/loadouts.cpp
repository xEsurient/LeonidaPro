#include "weapons/loadouts.hpp"

#include "common/common.hpp"
#include "common/fixed_list.hpp"
#include "common/named_slots.hpp"
#include "weapons/weapons.hpp"

using namespace ol;

namespace {

/* --- A loadout in numbers ----------------------------------------------------------------------------- */

constexpr int32_t loadoutCount = 4;
constexpr int32_t mostCarried = 64;
constexpr int32_t mostNumbers = 700; /* 45 guns with 12 parts each */

/* For each weapon: its id, the look that it had, the ammo with the number of parts, and the ids of the parts. At most
 * 4 KB each in the settings. */
uint32_t loadouts[loadoutCount][mostNumbers];
char names[loadoutCount][NamedSlots::nameSize];

constexpr int32_t headSize = 3;
constexpr uint32_t partsShift = 24;
constexpr uint32_t ammoMask = (1U << partsShift) - 1;

struct Saved {
    Weapon weapon = Weapon::None;
    uint32_t look = 0;
    int32_t ammo = 0;
    List<const uint32_t> parts;

    explicit operator bool() const { return weapon != Weapon::None; }
};

/* The one that starts at a place, or an empty one after the last. */
Saved readAt(int32_t loadout, int32_t place) {
    const List<const uint32_t> all(loadouts[loadout], mostNumbers);
    if (place + headSize > all.size() || all[place] == 0) {
        return {};
    }
    const auto parts = static_cast<int32_t>(all[place + 2] >> partsShift);
    if (parts > mostPartsOnGun || place + headSize + parts > all.size()) {
        return {};
    }
    return {.weapon = static_cast<Weapon>(all[place]),
            .look = all[place + 1],
            .ammo = static_cast<int32_t>(all[place + 2] & ammoMask),
            .parts = {&all[place] + headSize, parts}};
}

int32_t placeAfter(int32_t place, const Saved &saved) {
    return place + headSize + saved.parts.size();
}

bool isIn(int32_t loadout, Weapon weapon) {
    int32_t place = 0;
    while (const Saved saved = readAt(loadout, place)) {
        if (saved.weapon == weapon) {
            return true;
        }
        place = placeAfter(place, saved);
    }
    return false;
}

int32_t weaponsIn(int32_t loadout) {
    int32_t place = 0;
    int32_t found = 0;
    while (const Saved saved = readAt(loadout, place)) {
        place = placeAfter(place, saved);
        found++;
    }
    return found;
}

void writeRows();

NamedSlots slots("loadout", loadouts, names, writeRows);

/* --- What the player has ------------------------------------------------------------------------------ */

CarriedWeapon carriedRoom[mostCarried];
WeaponPart partRoom[mostPartsOnGun];

/* Nothing without a weapon. */
CarriedWeapon carriedOf(Weapon weapon) {
    for (const CarriedWeapon &carried : Player::current().inventory().carriedWeapons(carriedRoom)) {
        if (carried.weapon == weapon) {
            return carried;
        }
    }
    return {};
}

uint32_t ammoKindOf(Weapon weapon) {
    return menu::natives::pedAmmoType.call<uint32_t>(Player::current(), weapon);
}

/* What is thrown is its own ammo for the game, at least for some. */
int32_t ammoFor(Weapon weapon) {
    const Inventory inventory = Player::current().inventory();
    const uint32_t kind = ammoKindOf(weapon);
    const int32_t ammo = kind != 0 ? inventory.amountOf(static_cast<ItemId>(kind)) : 0;
    const WeaponInfo *const info = infoOf(weapon);
    const bool isThrown = info != nullptr && info->kind == WeaponKind::Thrown;
    const int32_t own = isThrown ? inventory.amountOf(static_cast<ItemId>(weapon)) : 0;
    return clamp(own > ammo ? own : ammo, 0, static_cast<int32_t>(ammoMask));
}

/* Weapons of the same size share the places that the player has for them. */
enum class Size : uint8_t { None, SmallGun, LargeGun, Melee };

/* From OpenLeonidaMenu (MIT). */
Size sizeOf(Weapon weapon) {
    const WeaponInfo *const info = infoOf(weapon);
    if (info == nullptr || weapon == Weapon::FishingRod) {
        return Size::None;
    }
    switch (info->kind) {
    case WeaponKind::Tool:
    case WeaponKind::Thrown:
        return Size::None;
    case WeaponKind::Melee:
    case WeaponKind::Sports:
        return Size::Melee;
    case WeaponKind::Pistol:
    case WeaponKind::Revolver:
        return Size::SmallGun;
    case WeaponKind::SubmachineGun:
        return weapon == Weapon::DeeverTechDSG || weapon == Weapon::WorthamW10 || weapon == Weapon::ZhangWuType9
                   ? Size::SmallGun
                   : Size::LargeGun;
    default:
        return Size::LargeGun;
    }
}

/* The player's own goes to where the game stores them, a borrowed one is gone. */
void putAway(const CarriedWeapon &carried) {
    constexpr uint32_t removed = 0x3b8f078a; /* the reason for the change */
    static Handle id;
    const Player player = Player::current();
    id = carried.id;
    if (carried.isOwned) {
        menu::natives::inventoryPutAway.call(player.inventory().data()->owner, &id);
    } else {
        menu::natives::pedRemoveItem.call(player, &id, removed);
    }
}

/* --- Saving -------------------------------------------------------------------------------------------- */

/* Returns false after saying why not. What was there stays then. */
bool keepCarried(int32_t loadout) {
    static uint32_t numbers[mostNumbers];
    const Inventory inventory = Player::current().inventory();
    const List<CarriedWeapon> all = inventory.carriedWeapons(carriedRoom);
    if (all.size() == 0) {
        showHelp("You have no weapons with you.");
        return false;
    }
    int32_t used = 0;
    for (const CarriedWeapon &carried : all) {
        List<WeaponPart> parts;
        if (carried.hasParts) {
            parts = inventory.gun(carried.weapon).parts(partRoom);
        }
        if (used + headSize + parts.size() > mostNumbers) {
            showHelp("You have too many weapons with you to save them.");
            return false;
        }
        numbers[used++] = static_cast<uint32_t>(carried.weapon);
        numbers[used++] = carried.look;
        numbers[used++] = static_cast<uint32_t>(ammoFor(carried.weapon)) |
                          (static_cast<uint32_t>(parts.size()) << partsShift);
        for (const WeaponPart &part : parts) {
            numbers[used++] = part.id;
        }
    }
    return slots.keep(loadout, {numbers, used}, loadout + 1);
}

/* --- Giving -------------------------------------------------------------------------------------------- */

/* The game carries out each change some frames later, so this does one thing at a time and waits for it. */
class Giver {
  public:
    void start(int32_t loadout, bool isAlone) {
        *this = {};
        loadout_ = loadout;
        step_ = isAlone ? Step::TakeAway : Step::Give;
        variants_ = weaponVariants(variantRoom);
        task_ = Scheduler::every({.frames = 3}, [] { giver.work(); });
    }

    void stop() { task_.cancel(); }

    [[nodiscard]] bool isBusy() const { return static_cast<bool>(task_); }

  private:
    enum class Step : uint8_t { TakeAway, Give, Leave, Arrive, Look, Fit, TakeOff, UseParts, Ammo };

    static constexpr int32_t mostWaits = 20; /* two seconds */

    static Giver giver;
    static WeaponVariant variantRoom[mostWeaponVariants];

    void work() {
        if (step_ == Step::TakeAway) {
            takeAway();
            return;
        }
        const Saved saved = readAt(loadout_, place_);
        if (!saved) {
            finish();
            return;
        }
        switch (step_) {
        case Step::Give:
            give(saved);
            break;
        case Step::Leave:
            waitForRoom(saved);
            break;
        case Step::Arrive:
            waitFor(saved);
            break;
        case Step::Look:
            changeLook(saved);
            break;
        case Step::Fit:
            fit(saved);
            break;
        case Step::TakeOff:
            takeOff(saved);
            break;
        case Step::UseParts:
            useParts(saved);
            break;
        default:
            fill(saved);
            skip(saved);
            break;
        }
    }

    void next(Step step) {
        step_ = step;
        waits_ = 0;
    }

    /* Whether to go on without what it waits for. */
    bool isTooLate() { return ++waits_ > mostWaits; }

    /* The player's own weapons go to where the game stores them, the others are gone. Tools stay. */
    void takeAway() {
        const Player player = Player::current();
        const CarriedWeapon *first = nullptr;
        for (const CarriedWeapon &carried : player.inventory().carriedWeapons(carriedRoom)) {
            const WeaponInfo *const info = infoOf(carried.weapon);
            if (info != nullptr && info->kind != WeaponKind::Tool && !isIn(loadout_, carried.weapon) &&
                !kept_.has(carried.weapon)) {
                first = &carried;
                break;
            }
        }
        if (first == nullptr) {
            next(Step::Give);
            return;
        }
        if (first->weapon == leaving_) {
            if (isTooLate() && !kept_.add(first->weapon)) {
                next(Step::Give); /* rather than to try for ever */
            }
            return;
        }
        leaving_ = first->weapon;
        waits_ = 0;
        putAway(*first);
    }

    void give(const Saved &saved) {
        if (carriedOf(saved.weapon).weapon != Weapon::None) {
            next(Step::Look);
            return;
        }
        const WeaponInfo *const info = infoOf(saved.weapon);
        const Inventory inventory = Player::current().inventory();
        const WeaponVariant special = isOrdinary_ ? WeaponVariant() : variantWith(saved);
        int32_t amount = 0;
        if (info != nullptr && info->kind == WeaponKind::Thrown) {
            amount = saved.ammo > 0 ? saved.ammo : 1;
        }
        const bool isGiven = special ? inventory.giveWeapon(special)
                                     : inventory.giveWeapon(saved.weapon, amount);
        if (isGiven) {
            wasGiven_ = true;
            next(Step::Arrive);
        } else if ((!hasMadeRoom_ && !isSwapped_) || isTooLate()) { /* the room may be there a little later */
            refuse(saved);
        }
    }

    void refuse(const Saved &saved) {
        if (isSwapped_ && !isOrdinary_) { /* the player had one, and shall not be without */
            isOrdinary_ = true;
            next(Step::Give);
        } else if (!hasMadeRoom_ && makeRoom(saved)) {
            hasMadeRoom_ = true;
            next(Step::Leave);
        } else {
            missing_++;
            skip(saved);
        }
    }

    /* Puts one away that takes the same room and is not in the loadout. A borrowed one goes first, and the one in the
     * hands last. */
    bool makeRoom(const Saved &saved) {
        const Size size = sizeOf(saved.weapon);
        if (size == Size::None || isMissionOn()) {
            return false;
        }
        const Inventory inventory = Player::current().inventory();
        const Weapon held = inventory.currentWeapon();
        const CarriedWeapon *best = nullptr;
        for (const CarriedWeapon &carried : inventory.carriedWeapons(carriedRoom)) {
            if (sizeOf(carried.weapon) != size || isIn(loadout_, carried.weapon) || kept_.has(carried.weapon)) {
                continue;
            }
            if (best == nullptr || (carried.isOwned != best->isOwned ? best->isOwned : best->weapon == held)) {
                best = &carried;
            }
        }
        if (best == nullptr) {
            return false;
        }
        leaving_ = best->weapon;
        isLeavingOwn_ = best->isOwned;
        putAway(*best);
        return true;
    }

    /* The ordinary one goes before the special one of the same weapon can come: the player has only one of each. */
    bool swap(const Saved &saved) {
        if (wasGiven_ || isSwapped_ || !variantWith(saved) || isMissionOn()) {
            return false;
        }
        const CarriedWeapon ordinary = carriedOf(saved.weapon);
        if (ordinary.weapon == Weapon::None) {
            return false;
        }
        isSwapped_ = true;
        leaving_ = ordinary.weapon;
        ammoBefore_ = ammoFor(saved.weapon);
        putAway(ordinary);
        next(Step::Leave);
        return true;
    }

    void waitForRoom(const Saved &saved) {
        const bool isSame = leaving_ == saved.weapon;
        if (carriedOf(leaving_).weapon == Weapon::None) {
            if (!isSame) {
                (isLeavingOwn_ ? stored_ : gone_).add(leaving_);
            }
            next(Step::Give);
        } else if (isTooLate()) {
            if (isSame) {
                lookless_++;
                next(Step::Ammo);
                return;
            }
            kept_.add(leaving_);
            missing_++;
            skip(saved);
        }
    }

    void waitFor(const Saved &saved) {
        if (carriedOf(saved.weapon).weapon != Weapon::None) {
            next(Step::Look);
        } else if (isTooLate()) {
            if (isSwapped_ || sizeOf(saved.weapon) == Size::Melee) { /* the game takes these, but they need the room first */
                refuse(saved);
                return;
            }
            missing_++;
            skip(saved);
        }
    }

    void skip(const Saved &saved) {
        place_ = placeAfter(place_, saved);
        wasGiven_ = false;
        hasMadeRoom_ = false;
        isSwapped_ = false;
        isOrdinary_ = false;
        ammoBefore_ = 0;
        next(Step::Give);
    }

    void changeLook(const Saved &saved) {
        bool isThere = false;
        const bool isDone = saved.look == 0 || Player::current().inventory().useLook(saved.weapon, saved.look, isThere);
        if (isDone) {
            next(saved.parts.size() > 0 ? Step::Fit : Step::Ammo);
        } else if (!isThere && swap(saved)) {
            return;
        } else if (!isThere || isTooLate()) {
            lookless_++;
            next(Step::Ammo);
        }
    }

    [[nodiscard]] WeaponVariant variantWith(const Saved &saved) const {
        for (const WeaponVariant &variant : variants_) {
            if (variant.weapon == saved.weapon && variant.item == saved.look) {
                return variant;
            }
        }
        return {};
    }

    static bool has(List<const uint32_t> parts, uint32_t id) {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const uint32_t part : parts) {
            if (part == id) {
                return true;
            }
        }
        return false;
    }

    static int32_t missingParts(const Saved &saved) {
        const List<WeaponPart> worn = Player::current().inventory().gun(saved.weapon).parts(partRoom);
        int32_t missing = 0;
        for (const uint32_t id : saved.parts) {
            bool isWorn = false;
            for (const WeaponPart &part : worn) {
                isWorn = isWorn || part.id == id;
            }
            missing += isWorn ? 0 : 1;
        }
        return missing;
    }

    /* The parts that a gun shall get, each in a slot of its own. */
    struct Wanted {
        List<const uint32_t> saved;
        WeaponPart parts[mostPartsOnGun];
        int32_t used = 0;

        void addNew(const WeaponPart &part) {
            bool isFree = used < mostPartsOnGun && has(saved, part.id);
            for (int32_t i = 0; isFree && i < used; i++) {
                isFree = parts[i].id != part.id && parts[i].slot != part.slot;
            }
            if (isFree) {
                parts[used++] = part;
            }
        }
    };

    /* The game tells where a part goes. One that fits in several places gets the first that no other one has. */
    void fit(const Saved &saved) {
        Wanted wanted = {.saved = saved.parts};
        const Gun gun = Player::current().inventory().gun(saved.weapon);
        if (missingParts(saved) > 0) {
            for (const WeaponPart &part : gun.parts(partRoom)) { /* what is right already keeps its place */
                if (has(saved.parts, part.id) && wanted.used < mostPartsOnGun) {
                    wanted.parts[wanted.used++] = part;
                }
            }
            const int32_t right = wanted.used;
            gun.eachFittingPart([](void *to, const WeaponPart &part) { static_cast<Wanted *>(to)->addNew(part); }, &wanted);
            if (wanted.used > right) {
                gun.fit({wanted.parts + right, wanted.used - right});
            }
        }
        next(Step::TakeOff);
    }

    /* What the saved gun did not have, once the new parts are there. */
    void takeOff(const Saved &saved) {
        if (missingParts(saved) > 0 && !isTooLate()) {
            return;
        }
        WeaponSlot others[mostPartsOnGun];
        int32_t used = 0;
        const Gun gun = Player::current().inventory().gun(saved.weapon);
        for (const WeaponPart &part : gun.parts(partRoom)) {
            if (part.isOptional && !has(saved.parts, part.id)) {
                others[used++] = part.slot;
            }
        }
        if (used > 0) {
            gun.takeOff({others, used});
        }
        partless_ += missingParts(saved);
        next(Step::UseParts);
    }

    void useParts(const Saved &saved) {
        if (!Player::current().inventory().gun(saved.weapon).useParts() || isTooLate()) {
            next(Step::Ammo);
        }
    }

    /* Never takes ammo away. */
    void fill(const Saved &saved) const {
        const uint32_t kind = ammoKindOf(saved.weapon);
        const int32_t ammo = ammoBefore_ > saved.ammo ? ammoBefore_ : saved.ammo;
        if (kind != 0 && ammo > ammoFor(saved.weapon)) {
            menu::natives::pedSetAmmo.call(Player::current(), kind, ammo, 0);
        }
    }

    using Names = FixedList<Weapon, 8>;

    static void writeNames(TextWriter &out, const char *before, const Names &weapons) {
        const char *between = before;
        for (const Weapon weapon : weapons) {
            const WeaponInfo *const info = infoOf(weapon);
            out.append(between, info != nullptr ? nameOf(*info) : "a weapon");
            between = ", ";
        }
        if (!weapons.isEmpty()) {
            out.append(".");
        }
    }

    void finish() {
        task_.cancel();
        char text[400];
        TextWriter out(text);
        out.append(slots.nameOf(loadout_), " is with you.");
        if (missing_ > 0) {
            out.append(" The game did not add ", missing_, missing_ == 1 ? " weapon." : " weapons.");
        }
        if (lookless_ > 0) {
            out.append(" ", lookless_, lookless_ == 1 ? " looks different." : " look different.");
        }
        if (partless_ > 0) {
            out.append(" ", partless_, partless_ == 1 ? " part is missing." : " parts are missing.");
        }
        writeNames(out, " Put into storage to make room: ", stored_);
        writeNames(out, " Borrowed and gone to make room: ", gone_);
        if (!kept_.isEmpty()) {
            out.append(" You kept others that the game did not take.");
        }
        showHelp(text);
    }

    Task task_;
    List<const WeaponVariant> variants_;
    int32_t loadout_ = 0;
    int32_t place_ = 0;
    int32_t waits_ = 0;
    int32_t missing_ = 0;
    int32_t lookless_ = 0;
    int32_t partless_ = 0;
    int32_t ammoBefore_ = 0; /* of the ordinary one that went */
    Weapon leaving_ = Weapon::None;
    bool isLeavingOwn_ = false;
    /* These are about the weapon that it is at. */
    bool wasGiven_ = false;
    bool hasMadeRoom_ = false;
    bool isSwapped_ = false;  /* the ordinary one went for the special one */
    bool isOrdinary_ = false; /* the special one did not come, so the ordinary one comes back */
    Names stored_;
    Names gone_;
    Step step_ = Step::Give;
    FixedList<Weapon, 16> kept_; /* that the game did not take */

  public:
    static Giver &only() { return giver; }
};

constinit Giver Giver::giver;
WeaponVariant Giver::variantRoom[mostWeaponVariants];

/* --- The page of one loadout --------------------------------------------------------------------------- */

int32_t shown;

void giveShown(bool isAlone) {
    if (slots.isEmpty(shown)) {
        showHelp("This loadout is gone.");
    } else if (Giver::only().isBusy()) {
        showHelp("Still giving you the last one.");
    } else if (isAlone && isMissionOn()) {
        showHelp("Not during a mission, which may need the others.");
    } else if (!isAlone || slots.confirms(shown, "leave your other weapons and take")) {
        Giver::only().start(shown, isAlone);
    }
}

constexpr auto giveNeeds = listOf<Inventory::weaponNeeds, Gun::partNeeds, addresses::inventoryAmount,
                                  menu::natives::pedAmmoType, menu::natives::pedSetAmmo>;

constexpr Item loadoutItems[] = {
    Info("In this loadout",
         [](TextWriter &out) {
             const int32_t weapons = weaponsIn(shown);
             out.append(weapons, weapons == 1 ? " weapon" : " weapons");
         }),
    Action("Give me this loadout", [] { giveShown(false); })
        .icon(icons::gun)
        .needs(needs<giveNeeds, menu::natives::inventoryPutAway, menu::natives::pedRemoveItem>)
        .about("With the parts, look and ammo of that time. When there is no room, another weapon makes some: your own goes "
               "into storage, a borrowed one is gone. Not during a mission."),
    Action("Only this loadout", [] { giveShown(true); })
        .icon(icons::gunSwap)
        .needs(needs<giveNeeds, menu::natives::inventoryPutAway, menu::natives::pedRemoveItem>)
        .about("Asks once more. Your own other weapons go into storage, borrowed ones are gone. Tools stay."),
    Action("Rename this loadout",
           [] {
               if (!slots.isEmpty(shown)) {
                   slots.askName(shown);
               }
           })
        .needs(needs<typingNeeds>),
    Action("Replace it with my weapons now",
           [] {
               if (Giver::only().isBusy()) {
                   showHelp("Still giving you the last one.");
               } else if (!slots.isEmpty(shown) && slots.confirms(shown, "replace") && keepCarried(shown)) {
                   showHelp("Loadout saved.");
               }
           })
        .needs(needs<giveNeeds>)
        .about("Asks once more before it does."),
    Action("Delete this loadout",
           [] {
               if (!slots.isEmpty(shown) && slots.confirms(shown, "delete")) {
                   stopLoadout();
                   slots.clear(shown);
                   showHelp("The loadout is gone.");
                   requestBack();
               }
           })
        .icon(icons::cross)
        .about("Asks once more before it does. You keep the weapons."),
};

/* --- The page of all ----------------------------------------------------------------------------------- */

void saveNew() {
    for (int32_t i = 0; i < loadoutCount; i++) {
        if (!slots.isEmpty(i)) {
            continue;
        }
        if (keepCarried(i)) {
            char text[128];
            TextWriter(text).append("Saved as ", slots.nameOf(i), ".");
            showHelp(text);
            slots.askName(i);
        }
        return;
    }
    showHelp("All places are taken. Replace or delete a loadout first.");
}

constexpr int32_t fixedRows = 2;
Item items[fixedRows + loadoutCount];
Page loadoutPages[loadoutCount];

void writeRows() {
    const List<Item> rows = items;
    int32_t used = 0;
    rows[used++] = Action("Save the weapons I have now", saveNew)
                       .icon(icons::plus)
                       .about("Weapons with their parts, look and ammo. Room for 4 loadouts.")
                       .needs(needs<giveNeeds>);
    rows[used++] = Section("Loadouts");
    for (int32_t i = 0; i < loadoutCount; i++) {
        if (!slots.isEmpty(i)) {
            loadoutPages[i] = {.title = slots.nameOf(i), .items = loadoutItems, .opened = [](const Page &page) {
                                   shown = static_cast<int32_t>(&page - loadoutPages);
                               }};
            rows[used++] = Submenu(slots.nameOf(i), loadoutPages[i]);
        }
    }
    loadoutsPage.items = {items, used};
}

/* --- Settings ------------------------------------------------------------------------------------------ */

constexpr NumberedKeys<loadoutCount> weaponKeys("loadout");
constexpr NumberedKeys<loadoutCount> nameKeys("loadout_name");

constexpr Setting settings[] = {
    {weaponKeys.text[0], loadouts[0]}, {weaponKeys.text[1], loadouts[1]}, {weaponKeys.text[2], loadouts[2]},
    {weaponKeys.text[3], loadouts[3]}, {nameKeys.text[0], names[0]},      {nameKeys.text[1], names[1]},
    {nameKeys.text[2], names[2]},      {nameKeys.text[3], names[3]},
};
static_assert(count(settings) == loadoutCount * 2);

/* The next save must not get the rest. */
constexpr Events events = {.playEnded = stopLoadout};

} // namespace

void stopLoadout() {
    Giver::only().stop();
}

Page loadoutsPage = {.title = "Saved loadouts", .opened = [](const Page & /*page*/) { writeRows(); }};

const Feature loadoutsFeature = {.settings = settings, .events = &events, .stop = stopLoadout};
