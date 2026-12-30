#include "check.hpp"
#include "fake_entities.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "core/play.hpp"
#include "ol/ol.hpp"

#include <vector>

using namespace ol;

/* The bodyguards of the page. */

namespace {

using Entities = test::FakeEntities<2>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using OutfitLoaded = test::Recorded<natives::outfitLoaded>;
using Health = test::Recorded<natives::entityHealth>;
using Invincible = test::Recorded<natives::entityInvincible>;

constexpr uint64_t lucia = 0x6b13b6b43f959856;
const uint32_t place = 11;
uint32_t outside;

/* The game's hash table of models: one bucket with one model. */
struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = 1;
    const uint64_t *models = &lucia;
    uint64_t unknown3 = 0;
    const uint32_t *places = &place;
    uint8_t unknown4[0x38] = {};
} table;

Outfit findOutfit(uint64_t /*model*/, uint32_t look) {
    return {.id = 1, .variant = look};
}

void loadOutfit(const Outfit * /*clothes*/) {}

uintptr_t create(const uint8_t * /*options*/) {
    Entities::set(0, 0x30, EntityKind::Person);
    return Entities::object(0);
}

void add(uintptr_t /*object*/) {}

void begin(const char *settings) {
    test::start(settings);
    Entities::use(EntityKind::Person);
    test::put(values::entityKind, 0x30);
    test::put(values::entityArchetype, 0x20);
    ModelLoaded::use();
    ModelLoaded::result = 1;
    OutfitLoaded::use();
    OutfitLoaded::result = 1;
    Health::use();
    Health::result = 100;
    Invincible::use();
    test::put(addresses::outfitFind, findOutfit);
    test::put(addresses::outfitLoad, loadOutfit);
    test::put(addresses::outfitRelease, loadOutfit);
    test::put(addresses::personCreate, create);
    test::put(addresses::personAdd, add);
    test::put(addresses::modelTable, &table.buckets);
    test::put(addresses::outside, &outside);
    test::putRest(needs<personNeeds, Entity::removeNeeds, Person::followNeeds>);
}

} // namespace

TEST(bodyguardsStaySafeUntilEverythingIsOff) {
    begin("people_role=1\npeople_weapon=0\npeople_safe_guards=1\npeople_guards_on_map=0\n");
    test::openMenu();
    CHECK(test::choose("People"));
    CHECK(test::choose("People and animals"));
    CHECK(test::choose("Main Characters (2)"));
    CHECK(test::choose("Lucia Caminos"));
    test::frames(20);
    const int32_t atFirst = Invincible::count;
    CHECK(atFirst >= 1);
    test::frames(60);
    CHECK(Invincible::count > atFirst); /* again and again, as the game forgets it */
    CHECK_EQUAL(Invincible::args[0].u, Entities::handle(0).lo);
    CHECK_EQUAL(Invincible::args[2].i, 1);
    for (int32_t i = 0; i < 3; i++) {
        test::press(buttons::circle);
    }
    CHECK(test::choose("Turn everything off"));
    test::frames(2);
    CHECK_EQUAL(Invincible::args[2].i, 0);
    const int32_t atLast = Invincible::count;
    test::frames(60);
    CHECK_EQUAL(Invincible::count, atLast); /* once is enough */
    CHECK(test::choose("People"));
    CHECK(test::choose("Bodyguards"));
    CHECK(test::choose("Send all bodyguards away")); /* the next test has none */
}

namespace {

std::vector<uintptr_t> removed;

void callABodyguard() {
    begin("people_role=1\npeople_weapon=0\npeople_safe_guards=1\npeople_guards_on_map=0\n");
    removed.clear();
    test::put(addresses::entityDelete, +[](uintptr_t object) { removed.push_back(object); });
    test::openMenu();
    CHECK(test::choose("People"));
    CHECK(test::choose("People and animals"));
    CHECK(test::choose("Main Characters (2)"));
    CHECK(test::choose("Lucia Caminos"));
    test::frames(45);
    CHECK(Invincible::count > 0);
    CHECK_EQUAL(madeEntities().size(), 1);
}

} // namespace

TEST(anotherSaveForgetsTheBodyguards) {
    callABodyguard();
    const int32_t before = Invincible::count;
    test::game.loading = 1;
    test::frame();
    test::put(addresses::entityObject, fake::entityObject);
    test::game.loading = 0;
    test::frames(100);
    CHECK_EQUAL(Invincible::count, before);
    CHECK(removed.empty());
    CHECK_EQUAL(madeEntities().size(), 0);
}

/* It is not known whether a death takes a loading screen, so both have to be right. */
TEST(aDeathWithALoadingScreenSendsTheBodyguardsAway) {
    callABodyguard();
    const int32_t before = Invincible::count;
    test::game.loading = 1;
    test::frames(10);
    test::game.loading = 0;
    test::frame();
    CHECK(!isInPlay());
    CHECK(removed.empty()); /* the world may not be there yet */
    CHECK_EQUAL(Invincible::count, before);
    test::frames(100);
    CHECK((removed == std::vector<uintptr_t>{Entities::object(0)}));
    CHECK_EQUAL(Invincible::count, before + 1);
    CHECK_EQUAL(Invincible::args[2].i, 0);
}

TEST(aDeathWithoutALoadingScreenKeepsTheBodyguards) {
    callABodyguard();
    Health::result = 0;
    test::frames(10);
    CHECK(removed.empty());
    Health::result = 100;
    const int32_t before = Invincible::count;
    test::frames(60);
    CHECK(removed.empty());
    CHECK(Invincible::count > before);
    CHECK_EQUAL(Invincible::args[2].i, 1);
    for (int32_t k = 0; k < 3; k++) {
        test::press(buttons::circle);
    }
    CHECK(test::choose("People"));
    CHECK(test::choose("Bodyguards"));
    CHECK(test::choose("Send all bodyguards away")); /* the next test has none */
}
