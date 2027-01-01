#include "check.hpp"
#include "fake_script_objects.hpp"
#include "game.hpp"

#include "ol/ol.hpp"

using namespace ol;

/* Calling the methods of the game's scripts. */

namespace {

using Objects = fake::ScriptObjects;

constexpr uint32_t name = 0x1234;
constexpr ScriptObject::Kind shop = {.id = 0x1111222233334444, .methods = 20};
constexpr ScriptObject::Kind till = {.id = 0x5555666677778888, .methods = 4};

/* Any value will do for the place in the program. */
constexpr ScriptObject::Method add = {.slot = 9, .code = values::cashReward, .starts = 0x1020304050607080};

Objects::Object *object;
std::vector<uint64_t> given;

void start() {
    test::start();
    Objects::use();
    given.clear();
    object = &Objects::add(shop);
    Objects::offer(0x99, Objects::add(till));
    Objects::offer(name, *object);
    Objects::method(*object, add, 0x40, [](const std::vector<uint64_t> &arguments) {
        given = arguments;
        return arguments[1] + arguments[2];
    });
}

bool callsIt() {
    const uint64_t numbers[] = {4, 5};
    uint64_t sum = 0;
    return ScriptObject::service(name, shop).call(add, numbers, &sum) && sum == 9;
}

} // namespace

TEST(callsAMethodOfAnotherScript) {
    start();
    const ScriptObject found = ScriptObject::service(name, shop);
    CHECK_EQUAL(found.address(), object->address());
    CHECK(found.has(add));
    CHECK(found.isReady());
    CHECK(callsIt());
    CHECK_EQUAL(given.size(), 3U);
    CHECK_EQUAL(given[0], object->address());
    CHECK_EQUAL(Objects::released, 0);
    CHECK(Objects::isPutBack());
}

TEST(findsOnlyObjectsOfTheRightKind) {
    start();
    CHECK(!ScriptObject::service(0x77, shop));
    CHECK(!ScriptObject::service(name, till));
    CHECK(!ScriptObject::service(name, {.id = shop.id, .methods = 21}));
    CHECK(!ScriptObject());

    Objects::Object &inside = Objects::add(till);
    object->keep(0x20, inside);
    const ScriptObject found = ScriptObject::service(name, shop);
    CHECK_EQUAL(found.member(0x20, till).address(), inside.address());
    CHECK(!found.member(0x20, shop));
    CHECK(!found.member(0x28, till));
}

TEST(doesNotCallAMethodThatIsNotAsExpected) {
    start();
    Objects::changeCode(0x40);
    CHECK(!ScriptObject::service(name, shop).has(add));
    CHECK(!callsIt());
    Objects::changeCode(0x40);
    CHECK(callsIt());

    test::put(add.code, 0x48);
    CHECK(!callsIt());
    test::remove(add.code);
    CHECK(!callsIt());
    CHECK_EQUAL(Objects::calls, 1);

    start();
    ScriptObject::Method last = add;
    last.slot = shop.methods;
    CHECK(!ScriptObject::service(name, shop).has(last));
}

TEST(waitsUntilTheScriptCanRun) {
    start();
    Objects::setState(Objects::owner, 7);
    CHECK(!callsIt());
    Objects::setState(Objects::owner, 2);
    CHECK(callsIt());
    Objects::detachThread();
    CHECK(!callsIt());
    CHECK_EQUAL(Objects::calls, 1);
}

/* The first script of the game has its turn just before the menu, and it is the one with the most useful objects. */
TEST(callsAMethodOfTheScriptThatHadItsTurn) {
    start();
    Objects::run(Objects::owner);
    CHECK(ScriptObject::service(name, shop).isReady());
    CHECK(callsIt());
    CHECK(Objects::isPutBack());
}

TEST(needsAScriptOfTheGameToCallFrom) {
    start();
    Objects::runNone();
    CHECK(!ScriptObject::service(name, shop).isReady());
    CHECK(!callsIt());
    CHECK_EQUAL(Objects::calls, 0);
}

TEST(tellsWhenAMethodDidNotEnd) {
    start();
    Objects::comesToAnEnd = false;
    CHECK(!callsIt());
    CHECK_EQUAL(Objects::calls, 1);
    CHECK(Objects::isPutBack());
}

TEST(needsAllOfTheGamesPlacesForScripts) {
    start();
    test::remove(addresses::scriptEnter);
    CHECK(!ScriptObject::service(name, shop));
}
