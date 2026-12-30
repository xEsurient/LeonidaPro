#include "weapons/weapons.hpp"

#include "common/common.hpp"
#include "common/double.hpp"
#include "teleport/look_at_weapon.hpp"
#include "weapons/bullets.hpp"
#include "weapons/drop.hpp"
#include "weapons/esp.hpp"
#include "weapons/loadouts.hpp"
#include "weapons/recoil.hpp"
#include "weapons/special.hpp"

using namespace ol;

namespace {

constexpr int32_t thrownAmount = 25;

bool endlessAmmo;
bool neverReloads;
int32_t explosion; /* the first one is "Off" */

EntitySwitch ammo(endlessAmmo, [](const Entity &entity, bool on) { menu::natives::pedInfiniteAmmo.call(entity, on); });
EntitySwitch clip(neverReloads, [](const Entity &entity, bool on) { menu::natives::pedInfiniteClip.call(entity, on); });

/* An explosion where the camera looks, with each shot that is aimed. */
void explodeAim() {
    constexpr float reach = 300.0F;
    constexpr float nearest = 6.0F; /* so that the player is not in it */
    const Input &pad = padInput();
    if (explosion == 0 || isMenuOpen() || !pad.isHeld(buttons::l2) || !pad.isPressed(buttons::r2) || currentVehicle()) {
        return;
    }
    RayEnd end;
    if (cameraRay(reach, end) && end.hit && Player::current().distanceTo(end.position) > nearest) {
        explodeAt(end.position, chosenExplosion(explosion), 1.0F);
    }
}

void frame() {
    const Player player = Player::current();
    ammo.update(player);
    clip.update(player);
    explodeAim();
}

int32_t amountFor(const WeaponInfo &info) {
    return info.kind == WeaponKind::Thrown ? thrownAmount : 0;
}

void give(const WeaponInfo &info) {
    const Inventory inventory = Player::current().inventory();
    if (info.kind != WeaponKind::Thrown && inventory.hasWeapon(info.weapon)) {
        inventory.equip(info.weapon);
        return;
    }
    if (!inventory.giveWeapon(info.weapon, amountFor(info))) {
        showHelp("The game refused it. There may be no room for it.");
        return;
    }
    Scheduler::later({.seconds = 0.5F, .cancelOnLoad = true},
                     [weapon = info.weapon] { Player::current().inventory().equip(weapon); });
}

/* One weapon at a time, so that the game keeps up. */
class GivesAll {
  public:
    void start(bool gunsOnly) {
        if (task_) {
            return;
        }
        next_ = 0;
        given_ = 0;
        gunsOnly_ = gunsOnly;
        task_ = Scheduler::every({.frames = 3}, [] { giver.step(); });
    }

    void stop() { task_.cancel(); }

  private:
    static bool isGun(const WeaponInfo &info) { return info.kind <= WeaponKind::Thrown; }

    void step() {
        const List<const WeaponInfo> all = allWeapons();
        const Inventory inventory = Player::current().inventory();
        while (next_ < all.size()) {
            const WeaponInfo &info = all[next_++];
            if ((gunsOnly_ && !isGun(info)) || inventory.hasWeapon(info.weapon)) {
                continue;
            }
            given_ += inventory.giveWeapon(info.weapon, amountFor(info)) ? 1 : 0;
            return;
        }
        task_.cancel();
        static char text[48];
        showHelp(TextWriter(text).append("Weapons added: ", given_).text());
    }

    static GivesAll giver;
    Task task_;
    int32_t next_ = 0;
    int32_t given_ = 0;
    bool gunsOnly_ = false;

  public:
    static GivesAll &all() { return giver; }
};

constinit GivesAll GivesAll::giver;

void fillAmmo() {
    /* The kinds of ammo that LeonidaX knows. */
    constexpr uint32_t kinds[] = {0x743d4f54, 0x64356159, 0x6c7d23b8, 0x0d05319f, 0x6aa1343f, 0x90083d3b,
                                  0x4c98087b, 0x7bcb8955, 0x9fc5c882, 0x5633f9d5, 0x7e2caa45};
    constexpr int32_t plenty = 9999;
    const Player player = Player::current();
    for (const uint32_t kind : kinds) {
        menu::natives::pedSetAmmo.call(player, kind, plenty, 0);
    }
    menu::natives::pedRefillClip.call(player);
}

/* --- The list of weapons ----------------------------------------------------------------------- */

constexpr int32_t mostWeapons = 200;
CatalogEntry entries[mostWeapons];
CatalogGroup groups[weaponKinds];

const WeaponInfo *infoOf(const CatalogEntry &entry) {
    return ol::infoOf(static_cast<Weapon>(entry.id));
}

void choose(const CatalogEntry &entry) {
    if (const WeaponInfo *info = infoOf(entry)) {
        give(*info);
    }
}

const char *gameNameOf(const CatalogEntry &entry) {
    const WeaponInfo *info = infoOf(entry);
    return info ? nameOf(*info) : nullptr;
}

Texture pictureOf(const Item &item) {
    const WeaponInfo *info = infoOf(item.context<CatalogEntry>());
    return info ? info->picture : Texture{};
}

void chooseToDrop(const CatalogEntry &entry) {
    if (const WeaponInfo *info = infoOf(entry)) {
        dropWeapon(info->weapon, amountFor(*info));
    }
}

extern Page listPage;
extern Page dropPage;

void fillList(Page &page, void (*chosen)(const CatalogEntry &entry), const OffsetId *needed) {
    static Catalog catalog;
    int32_t used = 0;
    for (int32_t kind = 0; kind < weaponKinds; kind++) {
        const int32_t first = used;
        for (const WeaponInfo &info : weaponsOf(static_cast<WeaponKind>(kind))) {
            if (used < mostWeapons) {
                entries[used++] = {.name = info.englishName, .id = static_cast<uint64_t>(info.weapon)};
            }
        }
        groups[kind] = {
            .name = nameOf(static_cast<WeaponKind>(kind)), .icon = icons::gun, .entries = {&entries[first], used - first}};
    }
    catalog = {.groups = groups, .choose = chosen, .needs = needed, .gameNameOf = gameNameOf, .pictureOf = pictureOf};
    catalog.open(page);
}

Page listPage = {.title = "All weapons",
                 .opened = [](const Page & /*page*/) { fillList(listPage, choose, needs<Inventory::weaponNeeds>); },
                 .keepsRows = true};

Page dropPage = {.title = "Put on the ground",
                 .opened = [](const Page & /*page*/) { fillList(dropPage, chooseToDrop, needs<dropNeeds>); },
                 .keepsRows = true};

extern Page specialPage;
Page specialPage = {.title = "Special weapons", .opened = [](const Page & /*page*/) { openSpecialWeapons(specialPage); }};

/* --- The page ---------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"weapon_ammo", endlessAmmo, false},
    {"weapon_clip", neverReloads, false},
    {"weapon_explosion", explosion, explosionNames, 0},
};

constexpr Item items[] = {
    Section("Get weapons"),
    Submenu("All weapons", listPage).icon(icons::gunCabinet).about("Cross gives you one, or takes it in your hands."),
    Submenu("Special weapons", specialPage)
        .icon(icons::star)
        .about("Guns of characters, and those that are found or won. Drop your ordinary one of that type first.")
        .needs(needs<weaponVariantNeeds, Inventory::weaponNeeds>),
    Toggle("Show real looks in the lists", showing::isRowShown)
        .icon(icons::person)
        .needs(needs<weaponVariantNeeds, Inventory::weaponNeeds, showing::needs>)
        .about("Stay on a special weapon in a list, on foot, and somebody beside the menu holds the real one. They go when you go on."),
    Submenu("Look at a unique weapon (test)", lookAtWeaponPage)
        .icon(icons::eye)
        .about("Somebody shows you the real one, with its own paint and parts. You do not get it. They go when you close the menu."),
    Action("Give all guns", [] { GivesAll::all().start(true); }).icon(icons::gun).needs(needs<Inventory::weaponNeeds>),
    Action("Give all guns and tools", [] { GivesAll::all().start(false); }).icon(icons::toolbox).needs(needs<Inventory::weaponNeeds>),
    Submenu("Saved loadouts", loadoutsPage)
        .icon(icons::star)
        .about("Keeps the weapons that you have with you, to get them again later."),
    Action("Give a parachute", [] { Player::current().inventory().giveItem(ItemId::Parachute); })
        .icon(icons::backpack)
        .needs(needs<Inventory::itemNeeds>),
    Section("Ammo"),
    Toggle("Endless ammo", endlessAmmo).icon(icons::gunSmall).needs(needs<menu::natives::pedInfiniteAmmo>),
    Toggle("Never reload", neverReloads).icon(icons::gunSmall).needs(needs<menu::natives::pedInfiniteClip>),
    Action("Fill up all ammo", fillAmmo).icon(icons::plus).needs(needs<menu::natives::pedSetAmmo, menu::natives::pedRefillClip>),
    Choice("Explosive shots", explosion, explosionNames)
        .icon(icons::bomb)
        .foundBy("fire bullets")
        .about("Hold L2 and press R2 on foot. Molotov and Big fire make fire bullets.")
        .needs(needs<natives::pedExplosion, cameraRayNeeds>),
    Submenu("Bullets", bulletsPage)
        .icon(icons::bolt)
        .about("One shot kill, sleep bullets, rapid fire, forcefield bullets and guided rockets."),
    Section("Aiming"),
    Submenu("Aimbot", aimbotPage)
        .id("aimbot_and_recoil")
        .icon(icons::crosshair)
        .about("Aims for you, or lets every shot find its target. You choose whom and where."),
    Submenu("ESP and skeletons", espPage)
        .icon(icons::crosshair)
        .about("Boxes, names and more on people and vehicles, also behind walls."),
    Toggle("No recoil", noRecoil).icon(icons::gun).needs(needs<recoilNeeds>).about("Shots do not move your aim."),
    Toggle("No sway", noSway).icon(icons::crosshair).needs(needs<shakeNeeds>).about("Your aim does not move by itself."),
    Choice("Laser sight", laser, laserNames)
        .icon(icons::crosshair)
        .needs(needs<laserNeeds>)
        .about("A dot and a small light on the place you aim at with L2 and a gun."),
    Choice("Slow motion while aiming", slowAim, slowAimNames)
        .icon(icons::clock)
        .needs(needs<menu::natives::timeScale>)
        .about("While you aim with L2 and a gun, or only while you hold L2 and R2 together. How slow is in the next row."),
    Choice("Slow motion speed", slowAimSpeed, slowAimSpeeds)
        .icon(icons::clock)
        .foundBy("slow motion while aiming")
        .needs(needs<menu::natives::timeScale>)
        .about("For slow motion while aiming: x0.5 is half speed, x0.1 is almost standing still."),
    Section("On the ground"),
    Submenu("Put a weapon on the ground", dropPage)
        .icon(icons::arrowDown)
        .about("You get it, take it in your hands and drop it. One that you carry already is dropped too."),
    Action("Drop the weapon in my hands", dropWeaponInHands).icon(icons::arrowDown).needs(needs<dropNeeds>),
};

} // namespace

bool isGun(Weapon weapon) {
    const WeaponInfo *const info = ol::infoOf(weapon);
    return info && info->kind < WeaponKind::Thrown;
}

bool canShoot(Weapon weapon) {
    return weapon != Weapon::None && (isGun(weapon) || !ol::infoOf(weapon));
}

namespace {

/* The game takes its sign for a shot away again within the frame. */
struct SeenShot {
    uint32_t at = 0; /* the frame before which a script would have seen it */
    bool isKnown = false;
} seenShot;

bool isSignOn() {
    return (menu::natives::pedShooting.call<uint32_t>(Player::current()) & 1U) != 0;
}

/* Where the game's scripts look for it. */
void lookForShot() {
    if (isSignOn()) {
        seenShot = {.at = frameNumber(), .isKnown = true};
    }
}

} // namespace

bool isPlayerShooting() {
    runAfterScript(lookForShot);
    return isSignOn() || (seenShot.isKnown && frameNumber() - seenShot.at == 1);
}

/* The next save must not get the rest. */
constexpr Events weaponEvents = {.playEnded = [] { GivesAll::all().stop(); }};

const Feature weaponsFeature = {.settings = settings, .init = [] { seenShot = {}; }, .frame = frame, .events = &weaponEvents,
                                .stop = weaponEvents.playEnded, .clear = [] { explosion = 0; }};

const Page weaponsPage = {.title = "Weapons", .items = items};
