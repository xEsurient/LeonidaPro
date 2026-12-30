#include "people/people.hpp"

#include "common/common.hpp"
#include "people/hunting.hpp"
#include "people/model_list.hpp"

using namespace ol;

namespace {

enum Role : int32_t { Bystander, Bodyguard, Enemy };

constexpr const char *roleNames[] = {"Bystander", "Bodyguard", "Enemy", nullptr};
constexpr const char *weaponNames[] = {"None", "Pistol", "Assault rifle", "Shotgun", "Crowbar", nullptr};
constexpr Weapon weapons[] = {Weapon::None, Weapon::GirardiES9, Weapon::ArcadeAssaultRifle, Weapon::ArcadeShotgun,
                              Weapon::Crowbar};
static_assert(count(weapons) == count(weaponNames) - 1);

int32_t role;
int32_t weapon;
bool guardsAreSafe;

constexpr int32_t mostGuards = 7;
Person guards[mostGuards];
Role newRole; /* of the one that is being made */

int32_t guardCount() {
    int32_t found = 0;
    for (const Person &guard : guards) {
        found += guard && guard.isAlive() ? 1 : 0;
    }
    return found;
}

void addGuard(const Person &person) {
    for (Person &guard : guards) {
        if (!guard || !guard.isAlive()) {
            if (guard) {
                guard.remove(); /* a marked one would lie there for ever */
            }
            guard = person;
            break;
        }
    }
    person.setAccuracy(80);
    person.followPlayer();
    if (guardsAreSafe) {
        person.setInvincible(true);
    }
}

void useNew(const Person &person) {
    if (!person) {
        showHelp("The game could not make this one.");
        return;
    }
    if (!person.isAnimal() && weapons[weapon] != Weapon::None) {
        person.inventory().giveWeapon(weapons[weapon]);
        Scheduler::later({.seconds = 1.0F, .cancelOnLoad = true}, [person, given = weapons[weapon]] {
            if (person) {
                person.inventory().equip(given);
            }
        });
    }
    if (newRole == Bodyguard) {
        addGuard(person);
    } else if (newRole == Enemy) {
        person.attack(Player::current());
    }
}

void make(uint64_t model, Role as) {
    constexpr float ahead = 3.0F;
    const Player player = Player::current();
    const Vec3 forward = player.forward().horizontal().normalized();
    if (as == Bodyguard && guardCount() >= mostGuards) {
        showHelp("You have as many bodyguards as the game allows.");
        return;
    }
    const PersonRequest request = {
        .model = model,
        .position = alongGround(player.position(), forward * ahead) + Vec3{.z = 1.0F},
        .forward = forward * -1.0F,
    };
    if (!requestPerson(request, useNew)) {
        showHelp("Wait for the last one to appear.");
        return;
    }
    newRole = as;
}

void dismissGuards() {
    for (Person &guard : guards) {
        if (guard) {
            guard.stopFollowing();
            guard.setInvincible(false);
            guard.remove();
        }
        guard = {};
    }
}

/* Again and again, as the game forgets it now and then. Also once after the switch went off, by whatever turned it off. */
void updateSafety() {
    constexpr uint32_t often = 15; /* paced frames */
    static bool wereSafe;
    if (guardsAreSafe ? !isEvery(often) : !wereSafe) {
        return;
    }
    wereSafe = guardsAreSafe;
    for (const Person &guard : guards) {
        if (guard) {
            guard.setInvincible(guardsAreSafe);
        }
    }
}

void removeMade() {
    for (const Entity &entity : madeEntities()) {
        if (entity.kind() == EntityKind::Person) {
            entity.remove();
        }
    }
}

extern Page modelsPage;

void openModels(const Page & /*page*/) {
    static Catalog catalog;
    catalog = {
        .groups = modelGroups,
        .choose = [](const CatalogEntry &entry) { make(entry.id, static_cast<Role>(role)); },
        .needs = needs<personNeeds>,
    };
    catalog.open(modelsPage);
}

Page modelsPage = {.title = "People and animals", .opened = openModels, .keepsRows = true};

constexpr IntRange colourRange = {.min = 0, .max = 8, .step = 1, .initial = 3}; /* green */

constexpr Setting settings[] = {
    {"people_role", role, roleNames, Bystander},
    {"people_weapon", weapon, weaponNames, 1},
    {"people_safe_guards", guardsAreSafe, false},
    {"people_guards_on_map", showsGuards, true},
    {"people_guard_colour", guardColour, colourRange},
    {"people_convoy_car", convoyCar, convoyCarNames, 0},
};

constexpr Item guardItems[] = {
    Action("Call a bodyguard", [] { make(Player::current().model(), Bodyguard); })
        .icon(icons::people)
        .about("Somebody who looks like you, follows you and gets into your vehicle. Up to seven.")
        .needs(needs<personNeeds, Person::followNeeds>),
    Info("Bodyguards", [](TextWriter &out) { out.append(guardCount(), " / ", mostGuards); }),
    Toggle("Bodyguards cannot be hurt", guardsAreSafe)
        .needs(needs<Entity::invincibleNeeds>),
    Toggle("Bodyguards on the map", showsGuards)
        .icon(icons::pin)
        .about("A mark for each of them on the map and the radar.")
        .needs(needs<guardMarkNeeds>),
    Choice("Colour on the map", guardColour, guardColours)
        .about("Teal, light blue and white show a friend. The others have another picture.")
        .onChange(recolourGuards)
        .needs(needs<guardMarkNeeds>),
    Action("Send all bodyguards away", dismissGuards).needs(needs<Entity::removeNeeds, Person::followNeeds>),
    Toggle("Bodyguards drive behind me", hasConvoy)
        .icon(icons::carSide)
        .onChange(changeConvoy)
        .about("While you are in a vehicle, two in each car. Call some bodyguards first.")
        .needs(needs<convoyNeeds>),
    Choice("Convoy car", convoyCar, convoyCarNames)
        .about("The kind the game makes for them from now on. Cars that are already driving keep going.")
        .needs(needs<convoyNeeds>),
};

constexpr Page guardsPage = {.title = "Bodyguards", .items = guardItems};

constexpr Item items[] = {
    Submenu("Bodyguards", guardsPage).icon(icons::people).about("They follow you, ride with you or drive behind you."),
    Submenu("People and animals", modelsPage).icon(icons::person).about("Anybody from the game, and every animal, right in front of you."),
    Section("Whom you get next"),
    Choice("They come as", role, roleNames)
        .icon(icons::mask)
        .about("For whom you get under People and animals: somebody in the street, a bodyguard of yours, or an enemy."),
    Choice("Weapon", weapon, weaponNames).icon(icons::gun).about("For bodyguards, and for whoever else you get."),
    Section("Those who are here"),
    Action("Remove everybody I got", removeMade).icon(icons::cross).about("Also your bodyguards.").needs(needs<Entity::removeNeeds>),
};

void forgetPeople() {
    for (Person &guard : guards) {
        guard = {};
    }
    forgetConvoy();
    forgetGuardMarks();
}

/* Set by a loading screen. Another save has none of the bodyguards and their cars, but after a death they may still be
 * there: then they are sent away, or they would stand around for ever. That waits for the first frame of play, when the
 * world is there again. What is gone ignores it. */
bool areLeftBehind;

void sendLeftBehindAway() {
    if (!areLeftBehind) {
        return;
    }
    areLeftBehind = false;
    removeGuardMarks();
    removeConvoy();
    dismissGuards();
}

constexpr Events events = {.playEnded = [] { areLeftBehind = true; }};

} // namespace

const Feature peopleFeature = {.settings = settings,
                               .init =
                                   [] {
                                       areLeftBehind = false;
                                       forgetPeople();
                                   },
                               .frame =
                                   [] {
                                       sendLeftBehindAway();
                                       updateSafety();
                                       updateConvoy(guards);
                                       updateGuardMarks(guards);
                                   },
                               .events = &events,
                               .isBusy = [] { return isConvoyThere() || isAnyGuardMarked(); },
                               .stop =
                                   [] {
                                       hasConvoy = false;
                                       changeConvoy();
                                   }};

const Page peoplePage = {.title = "People", .items = items};
