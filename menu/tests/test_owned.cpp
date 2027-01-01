#include "check.hpp"
#include "fake_traffic.hpp"
#include "recorded.hpp"
#include "core/memory_check.hpp"
#include "core/shared.hpp"
#include "vehicle/fetch.hpp"
#include "vehicle/owned_page.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

/* The cars that Jason and Lucia own in the game. The layouts are those that a memory copy of 01.003.001 has. */

using namespace ol;

namespace {

using Entities = FakeTraffic::Entities;

struct ListHeader {
    const void *cars;
    uint32_t stride;
    uint32_t room;
    uint32_t count;
};

struct MarkPool {
    const void *slots;
    uint32_t stride;
    uint32_t size;
    uint8_t unknown[0x10];
    const void *tags;
    uint32_t inUse;
};

constexpr uint32_t mostCars = 48;
constexpr uint32_t mostMarks = 70; /* more than are read at once */
constexpr uint32_t ownCar = 0xd5287ecc;

alignas(8) uint8_t carData[mostCars][0x88];
alignas(8) uint8_t definitions[mostCars][0x10];
ListHeader carList;
const ListHeader *carListPointer = &carList;

alignas(8) uint8_t markSlots[mostMarks][0x150];
uint32_t markTags[mostMarks];
MarkPool markPool;
const MarkPool *markPoolPointer = &markPool;

constexpr size_t scriptWords = 0xc0000; /* takes about 24 frames */
constexpr int32_t searchFrames = 40;
uint64_t scripts[scriptWords];
const uint64_t *scriptStart = scripts;
uint64_t scriptSize = sizeof scripts;
constexpr size_t deliveryAt = 0xb0100; /* a word */
constexpr size_t savedAt = 0xb0200;

/* What the game was told. */
struct Order {
    uint32_t event;
    uint32_t size;
    uint32_t words[8];
};
std::vector<Order> orders;
std::vector<Vec3> moves;
Handle moved;
bool isBlocked;
bool fallsThrough;

template <typename T> void write(uint8_t *base, size_t place, const T &value) {
    std::memcpy(base + place, &value, sizeof value);
}

const VehicleInfo &granger() {
    return *infoOf(VehicleModel::Granger);
}

void addCar(uint32_t id, uint32_t user, uint32_t garage, uint32_t name) {
    const uint32_t i = carList.count++;
    const uint8_t *const definition = definitions[i];
    write(definitions[i], 0x8, name);
    write(carData[i], 0x38, definition);
    write(carData[i], 0x58, user);
    write(carData[i], 0x5c, id);
    write(carData[i], 0x70, garage);
}

void putMark(uint32_t slot, const Vec3 &place, uint32_t style = ownCar) {
    markTags[slot] = 0x1ffffff;
    write(markSlots[slot], 0x88, style);
    write(markSlots[slot], 0xd0, place);
    write(markSlots[slot], 0x140, (slot << 8U) | 1U);
}

/* Where a script has a car that is in use. */
void putUsed(size_t word, uint32_t user, uint32_t id, const Vec3 &place) {
    auto *const start = reinterpret_cast<uint8_t *>(scripts + word);
    write(start, 0x0, user);
    write(start, 0xc, id);
    write(start, 0xa0, place);
}

/* The lists of the scripts that make the marks. */
void putListed(size_t word, uint32_t id, const Vec3 &place) {
    auto *const start = reinterpret_cast<uint8_t *>(scripts + word);
    write(start, 0x0, place);
    write(start, 0x10, 4.5F);
    write(start, 0x14, id);
}

void putMarked(size_t word, uint32_t id, const Vec3 &place) {
    auto *const start = reinterpret_cast<uint8_t *>(scripts + word);
    write(start, 0x0, id);
    write(start, 0x4, 0xffffffffU);
    write(start, 0x8, id);
    write(start, 0x10, place);
}

void putDelivery(uint32_t freeOnes) {
    static const uint64_t classes[2][3] = {{0, 0, 0x2051f5e3c2e1b958}, {0, 0, 0x56363ce79c66fa4c}};
    scripts[deliveryAt] = reinterpret_cast<uint64_t>(classes[0]);
    scripts[deliveryAt + 5] = reinterpret_cast<uint64_t>(scripts + savedAt);
    scripts[deliveryAt + 0x22] = freeOnes;
    scripts[savedAt] = reinterpret_cast<uint64_t>(classes[1]);
    scripts[savedAt + 3] = reinterpret_cast<uint64_t>(scripts + deliveryAt);
}

void setBusy(bool on) {
    scripts[deliveryAt + 0xd] = on ? 3 : 1;
}

void putInWorld(int32_t slot, const Vec3 &place) {
    FakeTraffic::addCar(slot, static_cast<uint32_t>(100 + slot));
    FakeTraffic::places[slot] = place;
    Entities::set(slot, 0x70, place);
}

Vec3 north(float distance) {
    return Vec3{.y = distance}; /* the player is at 0 there */
}

void begin() {
    test::start("");
    FakeTraffic::use();
    test::put(values::entityPlace, 0x70);
    test::put(values::entityCell, 0x90);
    std::memset(carData, 0, sizeof carData);
    std::memset(markSlots, 0, sizeof markSlots);
    std::ranges::fill(markTags, 0U);
    std::ranges::fill(scripts, 0ULL);
    carList = {.cars = carData, .stride = 0x88, .room = 0x28, .count = 0};
    markPool = {.slots = markSlots, .stride = 0x150, .size = mostMarks, .unknown = {}, .tags = markTags, .inUse = 0xffffff};
    scriptSize = sizeof scripts;
    test::put(menu::addresses::ownedVehicles, &carListPointer);
    test::put(menu::addresses::mapMarks, &markPoolPointer);
    test::put(menu::addresses::scriptMemory, &scriptStart);
    test::put(menu::addresses::scriptMemorySize, &scriptSize);
    test::put(menu::addresses::scriptEvent, +[](uint32_t event, const void *data, uint32_t size) {
        Order order = {.event = event, .size = size, .words = {}};
        std::memcpy(order.words, data, std::min<size_t>(size, sizeof order.words));
        orders.push_back(order);
    });
    orders.clear();
    moves.clear();
    isBlocked = fallsThrough = false;
    test::put(natives::entityMove, +[](NativeContext *context) {
        Vec3 place;
        std::memcpy(&place, &context->args[2], sizeof place);
        std::memcpy(&moved, &context->args[0], sizeof moved);
        moves.push_back(place);
        if (fallsThrough && moves.size() == 1) {
            place.z -= 20.0F;
        }
        FakeTraffic::places[FakeTraffic::slotOf(context) % FakeTraffic::size] = place;
    });
    test::putRest(needs<owned::orderNeeds, rayNeeds, natives::vehicleOnGround, Player::teleportNeeds>);
    test::put(natives::rayResult, +[](NativeContext *context) {
        *static_cast<int32_t *>(context->args[1].p) = isBlocked ? 1 : 0;
        context->result[0].i = 2;
    });
}

void openPage() {
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Cars that Jason and Lucia own"));
}

std::string labelOf(const char *name, const char *who, int32_t metres) {
    return std::string(name) + who + ", " + std::to_string(metres) + " m";
}

/* In one of the last lines of the log. */
bool isLogged(const char *text) {
    return std::ranges::any_of(test::game.host.shared->logLines,
                               [&](const auto &line) { return std::strstr(&line[0], text) != nullptr; });
}

/* From now on what is not in this program is refused, as by the console's system. */
void watchMemory() {
    test::game.host.queryMemory = [](uintptr_t address, uintptr_t *start, uintptr_t *end, uint32_t *protection) {
        constexpr uintptr_t page = 0x4000;
        *start = address / page * page;
        *end = *start + page;
        *protection = 3;
        return address < 0x20000 || (address >> 32U != 0 && address < 0x1000000000) ? -1 : 0;
    };
    startMemoryCheck();
}

bool isTold(const char *text) {
    return test::game.help.find(text) != std::string::npos;
}

} // namespace

TEST(theListHasTheCarsOfTheGame) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    addCar(12, 0, 0x3a65e599, granger().textKey);
    addCar(13, 0xffffffff, 0x1234, granger().textKey); /* lost */
    addCar(0, owned::lucia, 0, granger().textKey);
    addCar(14, owned::lucia, 0x77, 0x12345); /* a model that the menu does not know */
    owned::Cars cars;
    CHECK(owned::readCars(cars));
    CHECK_EQUAL(cars.size(), 3);
    CHECK_EQUAL(cars[0].user, owned::jason);
    CHECK(!cars[0].isInGarage);
    CHECK(cars[1].isInGarage);
    CHECK_EQUAL(std::string(owned::nameOf(cars[1])), granger().englishName);
    CHECK(owned::infoOf(cars[2]) == nullptr);
}

TEST(aListOfAnotherShapeIsNotRead) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    putMark(3, north(100.0F));
    owned::Cars cars;
    owned::Marks marks;
    carList.stride = 0x90;
    CHECK(!owned::readCars(cars));
    CHECK(cars.isEmpty());
    carList.stride = 0x88;
    carList.count = 0x29; /* more than there is room for */
    CHECK(!owned::readCars(cars));
    carList.count = 1;
    CHECK(owned::readCars(cars));
    markPool.stride = 0x158;
    CHECK(!owned::readMarks(marks));
    openPage();
    CHECK(test::shows("The game has no list of them right now"));
    markPool.stride = 0x150;
    test::frames(20); /* it is there now, also without opening the page again */
    CHECK(test::shows("On the map"));
}

TEST(moreCarsThanFitDoNotHurt) {
    begin();
    carList.room = mostCars;
    for (uint32_t i = 0; i < mostCars; i++) {
        addCar(i + 1, 0, 1, granger().textKey);
    }
    for (uint32_t i = 0; i < mostMarks; i++) {
        putMark(i, north(static_cast<float>(i) * 50.0F));
    }
    openPage();
    test::frames(20);
    CHECK_EQUAL(ownedPage.items.size(), 1 + 16 + 1 + owned::Car::most + 3);
}

TEST(onlyMarksOfTheirCarsCount) {
    begin();
    putMark(1, north(10.0F), 0xb10e6543);
    putMark(66, north(20.0F));
    putMark(67, north(30.0F));
    markTags[67] = 0; /* free */
    putMark(68, north(40.0F));
    markSlots[68][0x14a] = 1; /* about to go */
    owned::Marks marks;
    CHECK(owned::readMarks(marks));
    CHECK_EQUAL(marks.size(), 1);
    CHECK_EQUAL(marks[0].number, 0x4201U);
    CHECK_EQUAL(marks[0].position.y, 20.0F);
}

TEST(theScriptsTellWhichCarIsWhich) {
    begin();
    addCar(11, owned::lucia, 0, granger().textKey);
    addCar(12, 0, 0x55, granger().textKey);
    addCar(13, 0, 0, granger().textKey);
    putMark(2, north(2000.0F));
    putMark(5, north(700.0F));
    putUsed(0xa01ff, owned::lucia, 11, north(2001.0F)); /* across two parts */
    openPage();
    CHECK(test::shows("On the map"));
    CHECK(test::shows("A car of theirs, 2000 m"));
    test::frames(searchFrames);
    CHECK(test::shows(labelOf(granger().englishName, " (Lucia)", 2000).c_str()));
    CHECK(test::shows("A car of theirs, 700 m"));
    CHECK(test::shows("In their garage"));
    CHECK(test::shows("Neither there nor named on the map"));
    CHECK_EQUAL(ownedPage.items.size(), 7 + 3);
}

/* As for Jason's Elegy in 1.53.0 test 4: the place that a script keeps of a car in use is an older one, or its user is
 * not known, but the scripts that make the mark have the place of the mark. */
TEST(theScriptsOfTheMarksTellWhichCarIsWhich) {
    const VehicleInfo &elegy = *infoOf(VehicleModel::Elegy90);
    for (const bool isListed : {true, false}) {
        begin();
        addCar(11, owned::lucia, 0, infoOf(VehicleModel::Thrax)->textKey);
        addCar(12, isListed ? owned::jason : 0, 0, elegy.textKey);
        putMark(2, north(2000.0F));
        putMark(5, north(700.0F));
        putUsed(0x4000, owned::lucia, 11, north(2001.0F));
        putUsed(0x5000, owned::jason, 12, north(300.0F));
        if (isListed) {
            putListed(0x9000, 11, north(2000.0F)); /* one after the other */
            putListed(0x9004, 12, north(700.0F));
        } else {
            putMarked(0x9000, 12, north(700.0F));
        }
        putListed(0xa000, 11, north(5000.0F)); /* not at a mark */
        openPage();
        test::frames(searchFrames);
        CHECK(test::shows(labelOf("Thrax", " (Lucia)", 2000).c_str()));
        CHECK(test::shows(labelOf("'90 Elegy", isListed ? " (Jason)" : "", 700).c_str()));
        CHECK(!test::shows("Neither there nor named on the map"));
        CHECK_EQUAL(ownedPage.items.size(), 5 + 3);
    }
}

/* As on a console with 1.54.0 test 3, where the Elegy was there six times. */
TEST(aCarHasOneRowOnly) {
    const auto rowsOfIt = [&] {
        int32_t count = 0;
        for (const Item &row : ownedPage.items) {
            count += std::strstr(row.label(), granger().englishName) != nullptr ? 1 : 0;
        }
        return count;
    };
    begin();
    addCar(12, owned::jason, 0, granger().textKey);
    for (uint32_t i = 0; i < 6; i++) { /* a car park: all of them are near to where the scripts have the car */
        putMark(2 + i, north(700.0F + (static_cast<float>(i) * 3.0F)));
    }
    putUsed(0x5000, owned::jason, 12, north(706.2F));
    openPage();
    test::frames(searchFrames);
    CHECK_EQUAL(rowsOfIt(), 1);
    CHECK(test::shows(labelOf(granger().englishName, " (Jason)", 706).c_str()));
    CHECK(test::shows("A car of theirs, 700 m"));

    putMark(3, north(706.0F)); /* a second mark for the same place */
    test::frames(searchFrames);
    CHECK_EQUAL(rowsOfIt(), 1);
    CHECK(!test::shows("A car of theirs, 706 m"));

    putInWorld(3, north(712.0F)); /* what is really there counts more */
    test::frames(searchFrames);
    CHECK_EQUAL(rowsOfIt(), 1);
    CHECK(test::shows(labelOf(granger().englishName, " (Jason)", 712).c_str()));
}

TEST(aModelThatWasSeenIsRemembered) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    putMark(2, north(80.0F));
    putMark(5, north(700.0F));
    putInWorld(3, north(83.0F)); /* not quite at the mark, but it is one of theirs */
    openPage();
    CHECK(test::shows(labelOf(granger().englishName, " (Jason)", 80).c_str()));
    CHECK(test::shows("A car of theirs, 700 m"));
    putMark(2, north(2000.0F));
    putInWorld(3, north(-900.0F)); /* it is far away now, and this is another one */
    test::press(buttons::circle);
    CHECK(test::choose("Cars that Jason and Lucia own"));
    CHECK(test::shows(labelOf(granger().englishName, " (Jason)", 2000).c_str()));
    test::game.loading = 1; /* another world, where the number may be of another car */
    test::frame();
    test::game.loading = 0;
    CHECK_EQUAL(owned::seenAt((2U << 8U) | 1U), 0U);
}

TEST(withTwoOfAModelOnlyTheModelIsNamed) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    addCar(12, owned::lucia, 0, granger().textKey);
    putMark(2, north(80.0F));
    putInWorld(3, north(80.0F));
    openPage();
    CHECK(test::shows(labelOf(granger().englishName, "", 80).c_str()));
}

/* What the search takes for the script that delivers is mostly something else, with small numbers where that has a
 * pointer. Nothing asks for the memory there, as the log would have a line about it. Those of 1.53.0 test 4. */
TEST(numbersInTheScriptsAreNotReadAsPointers) {
    begin();
    addCar(7, 0, 0x1234, granger().textKey);
    watchMemory();
    const uint64_t numbers[] = {0x300000020, 0x600000006, 0x300000003, 0x700000007};
    for (size_t i = 0; i < 4; i++) {
        const size_t place = 0x2000 + (i * 0x100);
        scripts[place + 5] = reinterpret_cast<uint64_t>(scripts + place + 0x40);
        scripts[place + 0x40 + 3] = numbers[i];
    }
    putDelivery(1);
    setBusy(false);
    openPage();
    for (int32_t i = 0; i < searchFrames; i++) {
        test::frame();
        CHECK(!isLogged("memory: refused"));
    }
    CHECK(test::choose(granger().englishName)); /* the real one is still found */
    test::frames(3);
    CHECK_EQUAL(orders.size(), 1U);
    CHECK_EQUAL(memory::readPointer(reinterpret_cast<uintptr_t>(&numbers[1])), 0U);
    CHECK(isLogged("memory: refused to read 0x600000006")); /* a real one is told */
}

TEST(aCarNearbyIsMovedToThePlayer) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    putMark(2, north(80.0F));
    putInWorld(3, north(81.0F));
    putInWorld(4, north(50.0F)); /* the same model, but it is somebody else's */
    openPage();
    CHECK(test::choose(labelOf(granger().englishName, " (Jason)", 80).c_str()));
    CHECK_EQUAL(moves.size(), 1U);
    CHECK_EQUAL(moved.lo, Entities::handle(3).lo);
    CHECK_EQUAL(moves[0].y, 7.0F);
    test::frames(80);
    CHECK_EQUAL(moves.size(), 1U); /* it stayed */
    CHECK(orders.empty());
}

TEST(aCarThatFallsGoesBackToWhereItWas) {
    begin();
    putMark(2, north(80.0F));
    putInWorld(3, north(80.0F));
    fallsThrough = true;
    openPage();
    CHECK(test::choose(labelOf(granger().englishName, "", 80).c_str()));
    test::frames(5);
    CHECK_EQUAL(moves.size(), 2U);
    CHECK_EQUAL(moves[1].y, 80.0F);
    CHECK_EQUAL(moves[1].z, 0.0F);
    CHECK(isTold("back where it was"));
    test::frames(80);
    CHECK_EQUAL(moves.size(), 2U);
}

TEST(withoutRoomTheCarStaysWhereItIs) {
    begin();
    putMark(2, north(80.0F));
    putInWorld(3, north(80.0F));
    isBlocked = true;
    openPage();
    CHECK(test::choose(labelOf(granger().englishName, "", 80).c_str()));
    CHECK(moves.empty());
    CHECK(isTold("no room for it"));
}

TEST(theCarThatThePlayerIsInIsLeftAlone) {
    begin();
    putMark(2, north(0.0F));
    putInWorld(3, north(0.0F));
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(3);
    openPage();
    const std::string label = labelOf(granger().englishName, "", 0);
    CHECK(test::choose(label.c_str()));
    CHECK(isTold("You are in it"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    CHECK(moves.empty());
    CHECK(!Player::isTeleporting());
}

TEST(goesToACarAndRemembersTheChoice) {
    begin();
    putMark(2, north(2000.0F));
    openPage();
    CHECK(test::select("A car of theirs, 2000 m"));
    CHECK(test::shows("Bring it"));
    test::press(buttons::padRight);
    CHECK(test::shows("Go to it"));
    putMark(2, north(1500.0F));
    test::frames(20);
    CHECK(test::shows("A car of theirs, 1500 m"));
    CHECK(test::shows("Go to it"));
    test::press(buttons::cross);
    CHECK(Player::isTeleporting());
    CHECK(orders.empty());
    test::press(buttons::cross);
    CHECK(isTold("Wait until you are there"));
}

TEST(aMarkThatWentIsNotUsed) {
    begin();
    putMark(2, north(2000.0F));
    openPage();
    CHECK(test::select("A car of theirs, 2000 m"));
    test::press(buttons::padRight);
    write(markSlots[2], 0x140, 0x202U); /* another one in the same place */
    test::press(buttons::cross);
    CHECK(!Player::isTeleporting());
    CHECK(isTold("Choose it again"));
}

TEST(theGameBringsACarFromTheGarage) {
    begin();
    addCar(7, owned::lucia, 0x1234, granger().textKey);
    putDelivery(1);
    setBusy(false);
    openPage();
    CHECK(test::choose(granger().englishName)); /* before the script is found */
    CHECK(orders.empty());
    test::frames(searchFrames);
    CHECK_EQUAL(orders.size(), 1U);
    CHECK_EQUAL(orders[0].event, 0x8ae82c70U);
    CHECK_EQUAL(orders[0].size, 0x20U);
    CHECK_EQUAL(orders[0].words[0], 7U);
    CHECK_EQUAL(orders[0].words[1], owned::lucia);
    CHECK_EQUAL(orders[0].words[2] | (static_cast<uint64_t>(orders[0].words[3]) << 32U),
                static_cast<uint64_t>(VehicleModel::Granger));
    for (int32_t i = 4; i < 8; i++) {
        CHECK_EQUAL(orders[0].words[i], 0U);
    }
    CHECK(test::choose(granger().englishName));
    CHECK(isTold("Wait for the last car"));
    setBusy(true);
    test::frames(3);
    CHECK(isTold("on its way"));
    CHECK(test::choose(granger().englishName));
    test::frames(3);
    CHECK_EQUAL(orders.size(), 1U);
    CHECK(isTold("Another car is on its way"));
}

TEST(saysWhenTheGameDoesNotTakeTheOrder) {
    begin();
    addCar(7, 0, 0x1234, granger().textKey);
    putDelivery(1);
    setBusy(false);
    openPage();
    test::frames(searchFrames);
    CHECK(test::choose(granger().englishName));
    test::frames(100);
    CHECK_EQUAL(orders.size(), 1U);
    CHECK(!isTold("did not take"));
    test::frames(300);
    CHECK(isTold("did not take"));
    CHECK_EQUAL(orders.size(), 1U);
}

TEST(withoutTheScriptNothingIsOrdered) {
    begin();
    addCar(7, 0, 0x1234, granger().textKey);
    putDelivery(0);
    scripts[savedAt + 3] = 0; /* not as in the known version */
    openPage();
    CHECK(test::choose(granger().englishName));
    test::frames(40);
    CHECK(orders.empty());
    CHECK(isTold("not there right now"));
}

TEST(aLoadForgetsTheOrder) {
    begin();
    addCar(7, 0, 0x1234, granger().textKey);
    putDelivery(0);
    openPage();
    CHECK(test::choose(granger().englishName));
    test::game.loading = 1;
    test::frame();
    test::game.loading = 0;
    test::frames(60);
    CHECK(orders.empty());
}

TEST(aMissionKeepsTheirCars) {
    static const uint8_t isOn = 1;
    begin();
    addCar(7, 0, 0x1234, infoOf(VehicleModel::Thrax)->textKey);
    putMark(2, north(80.0F));
    putInWorld(3, north(80.0F));
    putDelivery(0);
    test::put(menu::addresses::missionFlag, &isOn);
    openPage();
    test::frames(searchFrames);
    CHECK(test::choose(labelOf(granger().englishName, "", 80).c_str()));
    CHECK(moves.empty());
    CHECK(test::choose("Thrax"));
    test::frames(5);
    CHECK(orders.empty());
    CHECK(isTold("Not during a mission"));
}

TEST(aFarCarWithANameIsOrdered) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    putMark(2, north(2000.0F));
    putUsed(0x100, owned::jason, 11, north(2000.0F));
    putDelivery(0);
    setBusy(false);
    openPage();
    test::frames(searchFrames);
    CHECK(test::choose(labelOf(granger().englishName, " (Jason)", 2000).c_str()));
    test::frames(3);
    CHECK_EQUAL(orders.size(), 1U);
    CHECK_EQUAL(orders[0].words[0], 11U);
    CHECK_EQUAL(orders[0].words[1], owned::jason);
    CHECK(moves.empty());
    CHECK(!Player::isTeleporting());
}

TEST(everythingOffForgetsTheOrder) {
    begin();
    addCar(7, 0, 0x1234, granger().textKey);
    putDelivery(0);
    openPage();
    CHECK(test::choose(granger().englishName));
    turnFeaturesOff();
    test::frames(searchFrames);
    CHECK(orders.empty());
}

/* --- Fetching one that is far away and has no name ----------------------------------------------- */

namespace {

constexpr int32_t farCar = 3;
constexpr Vec3 atHome = {.y = 7.0F}; /* where findFreeSpace says that there is room */
bool canSit;
bool isParkedThere;
int32_t stars;
int32_t outs; /* told to get out */
Vec3 self;    /* where the player is */

bool isSeated() {
    return FakeTraffic::rides[FakeTraffic::player] == Entities::handle(farCar);
}

/* The world is flat, at 0, and the player's middle is 1 above it. */
void beginTrip(bool isThere = true) {
    begin();
    addCar(11, owned::jason, 0, granger().textKey);
    putMark(2, north(2000.0F));
    FakeTraffic::places[farCar] = north(2000.5F);
    isParkedThere = isThere;
    canSit = true;
    stars = outs = 0;
    self = {.z = 1.0F};
    test::put(natives::surfaceHeight, +[](NativeContext *context) {
        const float height = 0.0F;
        std::memcpy(context->args[3].p, &height, sizeof height);
        context->result[0].u = 1;
    });
    test::put(natives::entityPosition, +[](NativeContext *context) {
        const int32_t slot = FakeTraffic::slotOf(context);
        const Vec3 place = slot == FakeTraffic::player ? self : FakeTraffic::places[slot];
        std::memcpy(context->result, &place, sizeof place);
    });
    test::put(natives::entityMove, +[](NativeContext *context) {
        Vec3 place;
        std::memcpy(&place, &context->args[2], sizeof place);
        moves.push_back(place);
        const int32_t slot = FakeTraffic::slotOf(context);
        if (slot != FakeTraffic::player) {
            FakeTraffic::places[slot] = place;
            Entities::set(slot, 0x70, place);
        }
        if (slot == FakeTraffic::player || isSeated()) {
            self = place;
        }
        if (isParkedThere && self.y > 1900.0F) { /* only what is near the player is in the world */
            isParkedThere = false;
            putInWorld(farCar, north(2000.5F));
        }
    });
    test::put(natives::pedSeat, +[](NativeContext *context) {
        if (canSit) {
            FakeTraffic::rides[FakeTraffic::player] = {.lo = context->args[2].u, .hi = context->args[3].u};
            self = FakeTraffic::places[farCar];
        }
    });
    test::put(menu::natives::pedLeaveVehicle, +[](NativeContext *) {
        outs++;
        FakeTraffic::rides[FakeTraffic::player] = {};
    });
    test::put(natives::wantedLevel, +[](NativeContext *context) { context->result[0].i = stars; });
    test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = 200; });
    static uint32_t riders[0x40];
    std::ranges::fill(riders, 0xffffffffU); /* nobody */
    test::put(values::vehicleSeats, 0x84);
    test::put(addresses::vehicleRiders, +[](uint32_t) { return reinterpret_cast<uintptr_t>(riders); });
    test::putRest(needs<fetch::tripNeeds>);
}

void order() {
    openPage();
    CHECK(test::choose(labelOf(granger().englishName, "", 2000).c_str()) || test::choose("A car of theirs, 2000 m"));
}

/* Until it is over. */
void waitForTrip(int32_t most = 1500) {
    for (int32_t i = 0; i < most && fetch::isOn(); i++) {
        test::frame();
    }
    CHECK(!fetch::isOn());
    test::frame();
}

bool isHome() {
    return self.horizontalLength() < 1.0F;
}

} // namespace

TEST(fetchesAFarCarWithoutAName) {
    beginTrip();
    order();
    CHECK(orders.empty());
    CHECK(fetch::isOn());
    CHECK(Player::isTeleporting());
    waitForTrip();
    CHECK(isSeated());
    CHECK((self - atHome).horizontalLength() < 1.0F);
    CHECK((FakeTraffic::places[farCar] - atHome).horizontalLength() < 1.0F);
    CHECK_EQUAL(outs, 0);
    CHECK(isTold("Here it is"));
}

/* As at -6248, 3181 in 1.53.0 test 4: a car on a parking lot has a mark, and a garage in the list. */
TEST(fetchesACarThatTheListHasInAGarage) {
    beginTrip();
    write(carData[0], 0x70, 0x846ae545U);
    order();
    waitForTrip();
    CHECK(isSeated());
    CHECK((self - atHome).horizontalLength() < 1.0F);
    CHECK(isTold("Here it is"));
}

TEST(aFetchedCarHasItsNameAfterwards) {
    beginTrip();
    order();
    waitForTrip();
    putMark(2, north(3000.0F)); /* left somewhere, and far away again */
    putInWorld(farCar, north(-900.0F));
    self = {.z = 1.0F};
    test::frames(20);
    CHECK(test::shows(labelOf(granger().englishName, " (Jason)", 2999).c_str()) ||
          test::shows(labelOf(granger().englishName, " (Jason)", 3000).c_str()));
}

TEST(aFarCarThatIsNotThereEndsTheTripAtHome) {
    beginTrip(false);
    order();
    waitForTrip();
    CHECK(isHome());
    CHECK(!isSeated());
    CHECK(isTold("was not there"));
    CHECK(isLogged("fetch: not at 0.0, 2000.0"));
}

TEST(anotherCarAtTheMarkIsNotTaken) {
    beginTrip();
    std::memset(carData[0] + 0x38, 0, 8); /* what is theirs is not of that model */
    carList.count = 0;
    addCar(12, owned::jason, 0, infoOf(VehicleModel::BoatTrailer)->textKey | 1U);
    order();
    waitForTrip();
    CHECK(isHome());
    CHECK(!isSeated());
    CHECK_EQUAL(FakeTraffic::places[farCar].y, 2000.5F);
}

TEST(aSeatThatIsRefusedEndsTheTripAtHome) {
    beginTrip();
    canSit = false;
    order();
    waitForTrip();
    CHECK(isHome());
    CHECK_EQUAL(FakeTraffic::places[farCar].y, 2000.5F);
    CHECK(isTold("could not get into"));
}

TEST(aTripCanBeStoppedAtAnyStep) {
    for (int32_t at = 1; at < 200; at += 9) {
        beginTrip();
        order();
        test::frames(at);
        if (!fetch::isOn()) {
            break;
        }
        const bool wasSeated = isSeated();
        fetch::cancel();
        waitForTrip();
        test::frames(150); /* nothing puts the player into the car later */
        if (wasSeated && isSeated()) {
            CHECK((self - atHome).horizontalLength() < 1.0F); /* came along */
        } else {
            CHECK(isHome());
            CHECK(!isSeated());
            CHECK_EQUAL(FakeTraffic::places[farCar].y, 2000.5F);
        }
    }
}

TEST(crossOnTheRowAgainStopsTheTrip) {
    beginTrip();
    order();
    test::press(buttons::cross);
    CHECK(isTold("Going back"));
    waitForTrip();
    CHECK(isHome());
}

TEST(thePoliceEndATrip) {
    beginTrip();
    order();
    stars = 1;
    waitForTrip();
    CHECK(isHome());
    CHECK_EQUAL(FakeTraffic::places[farCar].y, 2000.5F);
}

TEST(aTripDoesNotBeginAtABadMoment) {
    static const uint8_t isOn = 1;
    beginTrip();
    stars = 2;
    order();
    CHECK(!fetch::isOn());
    CHECK(isTold("police"));

    beginTrip();
    test::put(menu::addresses::missionFlag, &isOn);
    order();
    CHECK(!fetch::isOn());
    CHECK(isTold("Not during a mission"));

    beginTrip();
    FakeTraffic::rides[FakeTraffic::player] = Entities::handle(5);
    putInWorld(5, {});
    order();
    CHECK(!fetch::isOn());
    CHECK(isTold("Get out of your vehicle"));

    beginTrip();
    test::put(natives::surfaceHeight, +[](NativeContext *context) { /* a roof */
        const float height = context->args[1].f > 100.0F ? 9.0F : 0.0F;
        std::memcpy(context->args[3].p, &height, sizeof height);
        context->result[0].u = 1;
    });
    order();
    CHECK(moves.empty());
}

TEST(aLoadForgetsTheTrip) {
    beginTrip();
    order();
    test::frames(5);
    test::game.loading = 1;
    test::frame();
    test::game.loading = 0;
    CHECK(!fetch::isOn());
    const size_t before = moves.size();
    test::frames(100);
    CHECK_EQUAL(moves.size(), before);
}

TEST(everythingOffBringsThePlayerHome) {
    beginTrip();
    order();
    test::frames(5);
    turnFeaturesOff();
    CHECK(fetch::isOn()); /* another version of the menu waits for it */
    waitForTrip();
    CHECK(isHome());
}
