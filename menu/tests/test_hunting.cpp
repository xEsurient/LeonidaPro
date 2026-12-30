#include "check.hpp"
#include "fake_entities.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "people/hunting.hpp"
#include "people/model_list.hpp"
#include "teleport/place_list.hpp"

#include "ol/ol.hpp"

#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace ol;

/* The animals that Bret asks for. */

namespace {

using Entities = test::FakeEntities<4>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using OutfitLoaded = test::Recorded<natives::outfitLoaded>;
using Freeze = test::Recorded<natives::entityFreeze>;
using Calm = test::Recorded<menu::natives::pedIgnoreEvents>;
using Health = test::Recorded<natives::entityHealth>;

/* The game's hash table of models: one bucket with those of the second deck. */
struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = 3;
    const uint64_t *models = nullptr;
    uint64_t unknown3 = 0;
    const uint32_t *places = nullptr;
    uint8_t unknown4[0x38] = {};
} table;

struct Wanted {
    uint64_t model;
    uint32_t look;
};

std::vector<Wanted> wanted;
std::vector<float> across; /* where each one was put, along x */
uint64_t models[3];
const uint32_t places[3] = {11, 12, 13};
uint32_t outside;

Outfit findOutfit(uint64_t /*model*/, uint32_t look) {
    return {.id = look != 0 ? look : 1, .variant = look};
}

void loadOutfit(const Outfit * /*clothes*/) {}

uintptr_t create(const uint8_t *options) {
    float x = 0.0F;
    uint32_t place = 0;
    uint32_t look = 0;
    std::memcpy(&place, options + 0xc, sizeof place);
    std::memcpy(&x, options + 0x40, sizeof x);
    std::memcpy(&look, options + 0x5c, sizeof look);
    const auto slot = static_cast<int32_t>(wanted.size());
    CHECK(slot < 3);
    wanted.push_back({.model = models[place - 11], .look = look});
    across.push_back(x);
    Entities::set(slot, 0x10, 1);
    return Entities::object(slot);
}

void add(uintptr_t /*object*/) {}

void begin() {
    test::start("");
    wanted.clear();
    across.clear();
    for (int32_t i = 0; i < 3; i++) {
        models[i] = decks[1].animals[i].model;
    }
    table = {};
    table.models = models;
    table.places = places;
    Entities::use(EntityKind::Person);
    ModelLoaded::use();
    ModelLoaded::result = 1;
    OutfitLoaded::use();
    OutfitLoaded::result = 1;
    Freeze::use();
    Calm::use();
    Health::use();
    Health::result = 100;
    test::put(addresses::outfitFind, findOutfit);
    test::put(addresses::outfitLoad, loadOutfit);
    test::put(addresses::outfitRelease, loadOutfit);
    test::put(addresses::personCreate, create);
    test::put(addresses::personAdd, add);
    test::put(addresses::modelTable, &table.buckets);
    test::put(addresses::outside, &outside);
    test::putRest(needs<personNeeds, natives::pedStopTasks, natives::surfaceHeight, Entity::removeNeeds>);
}

} // namespace

TEST(everyDeckAnimalIsOneTheGameHas) {
    std::set<uint64_t> known;
    for (const CatalogGroup &group : modelGroups) {
        for (const CatalogEntry &entry : group.entries) {
            known.insert(entry.id);
        }
    }
    CHECK_EQUAL(decks.size(), 15);
    std::set<std::pair<uint64_t, uint32_t>> all;
    int32_t animals = 0;
    for (const Deck &deck : decks) {
        CHECK(deck.animals.size() >= 1 && deck.animals.size() <= 3);
        for (const DeckAnimal &animal : deck.animals) {
            if (!known.contains(animal.model)) {
                std::printf("not in the list of models: %s\n", animal.name);
            }
            CHECK(known.contains(animal.model));
            all.insert({animal.model, animal.outfit});
            animals++;
        }
    }
    CHECK_EQUAL(animals, 38);
    CHECK_EQUAL(static_cast<int32_t>(all.size()), animals); /* the same model twice has two different looks */
}

TEST(bretsShopIsInTheListOfPlaces) {
    std::string name;
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            for (const CatalogEntry &entry : group.entries) {
                name = entry.id == 3335 ? entry.name : name;
            }
        }
    }
    CHECK(name.find("Bret") != std::string::npos);
}

TEST(putsAWholeDeckThatStandsStillUntilItIsDead) {
    begin();
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Hunting for Bret"));
    CHECK(test::select("Deck"));
    test::press(buttons::padRight);
    CHECK(test::shows("Hog Endocrine Glands"));
    CHECK(test::choose("The whole deck"));
    test::frames(20);
    CHECK_EQUAL(static_cast<int32_t>(wanted.size()), 3);
    for (int32_t i = 0; i < 3 && i < static_cast<int32_t>(wanted.size()); i++) {
        CHECK_EQUAL(wanted[i].model, decks[1].animals[i].model);
        CHECK_EQUAL(wanted[i].look, decks[1].animals[i].outfit);
    }
    CHECK_EQUAL(Calm::count, 3);
    CHECK_EQUAL(Freeze::count, 0); /* they land first */
    test::frames(80);
    CHECK_EQUAL(Freeze::count, 3);
    test::frames(80);
    CHECK_EQUAL(Freeze::count, 3); /* once is enough */
    Health::result = 0;
    test::frames(2);
    CHECK_EQUAL(Freeze::count, 6); /* a carcass can be picked up */
    CHECK_EQUAL(Freeze::args[2].i & 1, 0);
    test::frames(80);
    CHECK_EQUAL(Freeze::count, 6);
}

TEST(theDeckIsKept) {
    test::start("hunting_deck=1\n");
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Hunting for Bret"));
    CHECK(test::shows("Hog Endocrine Glands"));
    CHECK(test::select("Deck"));
    test::press(buttons::padRight);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("hunting_deck=2\n") != std::string::npos);
}

TEST(oneThatWasRemovedBeforeItAppearedDoesNotStay) {
    begin();
    ModelLoaded::result = 0; /* still loading */
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Hunting for Bret"));
    CHECK(test::choose("The whole deck"));
    test::frames(3);
    CHECK(test::choose("Remove the living ones"));
    ModelLoaded::result = 1;
    test::frames(100);
    CHECK(wanted.size() <= 1); /* the rest of the deck is not made */
    CHECK_EQUAL(Calm::count, 0); /* and the one that was on its way is not kept */
    CHECK_EQUAL(Freeze::count, 0);
}

TEST(turningEverythingOffEndsTheDeck) {
    begin();
    ModelLoaded::result = 0; /* still loading */
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Hunting for Bret"));
    CHECK(test::choose("The whole deck"));
    test::frames(3);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    ModelLoaded::result = 1;
    test::frames(100);
    CHECK(wanted.size() <= 1);
    CHECK_EQUAL(Calm::count, 0);
}

TEST(anotherSaveGetsNoneOfTheDeck) {
    begin();
    ModelLoaded::result = 0; /* still loading */
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Hunting for Bret"));
    CHECK(test::select("Deck"));
    test::press(buttons::padRight); /* the one whose models are there */
    CHECK(test::choose("The whole deck"));
    test::frames(3);
    test::game.loading = 1;
    test::frames(3);
    test::game.loading = 0;
    ModelLoaded::result = 1;
    test::frames(200);
    CHECK(wanted.size() <= 1); /* what the game had begun may still come, and is taken away */
    CHECK_EQUAL(Calm::count, 0);
    test::openMenu(); /* and the next deck does not wait for it */
    CHECK(test::choose("Only the first"));
    test::frames(100);
    CHECK_EQUAL(Calm::count, 1);
}

TEST(loadingCancelsTheWholeHuntingOrder) {
    begin();
    ModelLoaded::result = 0;
    test::openMenu();
    CHECK(test::choose("Missions"));
    CHECK(test::choose("Hunting for Bret"));
    CHECK(test::select("Deck"));
    test::press(buttons::padRight);
    CHECK(test::choose("The whole deck"));
    test::frames(3);
    test::game.loading = 1;
    test::frame();
    ModelLoaded::result = 1;
    test::game.loading = 0;
    test::frames(100);
    CHECK(wanted.empty());
    CHECK_EQUAL(Freeze::count, 0);
}
