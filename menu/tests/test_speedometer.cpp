#include "check.hpp"
#include "core/shared.hpp"
#include "fake_entities.hpp"
#include "fake_gfx.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "real_text.hpp"
#include "recorded.hpp"

#include "vehicle/engine_data.hpp"
#include "vehicle/speedometer.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <tuple>
#include <vector>

/* The instruments that show the speed. */

using namespace ol;

namespace {

using Cars = test::FakeEntities<2>;
using PedVehicle = test::Recorded<natives::pedVehicle>;

constexpr const char *styleNames[] = {"Street", "Slim", "Simple", "Festival", "Classic"};
constexpr int32_t street = 0;
constexpr int32_t slim = 1;
constexpr int32_t simple = 2;
constexpr int32_t festival = 3;
constexpr int32_t classic = 4;
constexpr int32_t drawn[] = {street, slim, festival, classic};

float metres; /* per second */
bool isGameCamera;
int32_t natives_;

/* What the game knows about how a vehicle drives. */
int gearsKind;
struct Gears {
    const void *kind = &gearsKind;
    uint8_t unknown[0x94] = {};
    float topSpeed = 0.0F;
    uint8_t unknown2[0x15] = {};
    uint8_t isElectric = 0;
    uint8_t unknown3[2] = {};
    const float *ratios = nullptr;
};
static_assert(offsetof(Gears, topSpeed) == 0x9c && offsetof(Gears, isElectric) == offsetof(GearsHandling, isElectric) &&
              offsetof(Gears, ratios) == offsetof(GearsHandling, ratios));
Gears gears;
struct Handling {
    uint8_t unknown[0x24] = {};
    uint32_t count = 1;
    const void *sections = nullptr;
};
const void *sections[1] = {&gears};
Handling handling;

/* The engines and gearboxes of all vehicles. */
constexpr int32_t room = 5;
template <typename Entry> struct Parts {
    Entry *first = nullptr;
    uint32_t size = sizeof(Entry);
    uint32_t most = room;
    uint32_t used = 2;
    uint32_t unknown[19] = {};
    Entry entries[room] = {};
};
struct EngineEntry {
    const void *kind;
    uintptr_t vehicle;
    uint8_t unknown1[0x94];
    float nitro;
    float nitroRoom;
    uint8_t unknown2[0x40];
    uint32_t engines;
    const void *firstEngine;
    EngineParts engine;
    uint8_t unknown3[0xa8];
};
static_assert(sizeof(EngineEntry) == 0x218 && offsetof(EngineEntry, nitro) == offsetof(EngineData, nitro) &&
              offsetof(EngineEntry, firstEngine) == offsetof(EngineData, firstEngine));
struct GearboxEntry {
    const void *kind;
    uintptr_t vehicle;
    GearboxData *asData() { return reinterpret_cast<GearboxData *>(this); }
    uint8_t rest[0x108 - 16];
};
static_assert(sizeof(GearboxEntry) == 0x108);
Parts<EngineEntry> engines;
Parts<GearboxEntry> gearboxes;
const void *engineList = &engines;
const void *gearboxList = &gearboxes;

uintptr_t objectOf(int32_t number) {
    return Cars::object(number);
}

constexpr float aMinute = 9.54929658F;

/* What the first vehicle has. Revs are for a minute. */
void setRevs(float revs, float most = 6000.0F, float idle = 750.0F) {
    engines.entries[3].engine.revs = revs / aMinute;
    engines.entries[3].engine.most = most / aMinute;
    engines.entries[3].engine.idle = idle / aMinute;
}

GearboxData &gearbox() {
    return *gearboxes.entries[2].asData();
}

/* Backwards is 0 and the first one is 1, as in the game. */
void setGear(int32_t gear, float clutch = 1.0F) {
    gearbox().gear = gear;
    gearbox().ratio = gear == 0 ? -15.8F : 12.0F / static_cast<float>(gear);
    gearbox().clutch = clutch;
}

void addEngine() {
    EngineEntry &engine = engines.entries[3];
    engine.vehicle = objectOf(0) | 1; /* the game keeps something in the lowest bits */
    engine.engines = 1;
    engine.firstEngine = &engine.engine;
    setRevs(750.0F);
    test::put(menu::addresses::engineList, &engineList);
}

void addGearbox() {
    const uintptr_t object = objectOf(0);
    gearboxes.entries[2].vehicle = object;
    std::memcpy(gearbox().vehicle, &object, sizeof object);
    const void *const handlingPart = &gears;
    std::memcpy(gearbox().handling, &handlingPart, sizeof handlingPart);
    gearbox().gears = 7;
    gearbox().firstForwards = 1;
    setGear(1, 0.0F);
    test::put(menu::addresses::gearboxList, &gearboxList);
}

/* The Raiden of the game: one gear, which is four times as short backwards. */
constexpr float raidenRatios[] = {-4.0F, 1.0F};
constexpr float raidenTop = 70.8F;
constexpr float raidenMost = 17900.0F;
constexpr float raidenIdle = 9000.0F;

void setMotor(float revs) {
    setRevs(revs, raidenMost, raidenIdle);
}

void setWay(bool isForwards, float clutch = 1.0F) {
    gearbox().gear = isForwards ? 1 : 0;
    gearbox().ratio = isForwards ? 10.0F : -40.0F;
    gearbox().clutch = clutch;
}

/* After `start` with its top speed. */
void addMotor(const float *ratios = raidenRatios, int32_t gears_ = 2) {
    addEngine();
    addGearbox();
    gears.isElectric = 1;
    gears.ratios = ratios;
    gearbox().gears = gears_;
    setWay(true, 0.0F);
    setMotor(raidenIdle);
}

/* What the game says at a speed, without any wheel that spins. */
float gameRevs(float kilometres, float ratio = 1.0F) {
    return std::clamp(kilometres * 80.0F * ratio, raidenIdle, raidenMost);
}

void fillTank(float level) {
    engines.entries[3].nitroRoom = 4.0F;
    engines.entries[3].nitro = 4.0F * level;
    test::put(menu::natives::vehicleHasNitrous, +[](NativeContext *context) {
        natives_++;
        context->result[0].u = 1;
    });
}

void run(int32_t frames = 1) {
    for (int32_t i = 0; i < frames; i++) {
        test::game.clock += 33'333;
        natives_ = 0;
        test::frame();
    }
}

void drive(float kilometres, int32_t frames = 40) {
    metres = kilometres / 3.6F;
    run(frames);
}

void start(const std::string &settings, float topSpeed = 230.0F / 3.6F) {
    test::start(("vehicle_shows_speed=1\n" + settings).c_str());
    gears = {};
    gears.topSpeed = topSpeed;
    metres = 0.0F;
    isGameCamera = true;
    engines = {};
    gearboxes = {};
    engines.first = engines.entries;
    gearboxes.first = gearboxes.entries;
    PedVehicle::use();
    Cars::use(EntityKind::Vehicle);
    test::put(values::entityId, 0x9c);
    handling.sections = static_cast<const void *>(sections);
    test::put(menu::addresses::handlingGears, &gearsKind);
    test::put(menu::addresses::vehicleHandling, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(&handling); });
    test::put(natives::entityVelocity, +[](NativeContext *context) {
        natives_++;
        const Vec3 velocity = {.x = metres};
        std::memcpy(context->result, &velocity, sizeof velocity);
    });
    test::put(natives::frameTime, +[](NativeContext *context) {
        natives_++;
        context->result[0].f = 1.0F / 30.0F;
    });
    test::put(menu::natives::gameCameraShown, +[](NativeContext *context) {
        natives_++;
        context->result[0].u = isGameCamera ? 1 : 0;
    });
    PedVehicle::result = Cars::handle(0).lo;
    run(3);
}

std::string styleSetting(int32_t style) {
    return "speedometer_style=" + std::to_string(style) + "\n";
}

/* The one with the instrument in it, or 0 while it cannot be seen: the last one with as many children as a
 * style has. Classic has the most, and the others keep what it made. What is behind the menu is in the first layer of the HUD. */
uint64_t layer() {
    uint64_t found = 0;
    if (fakeGfx.objects[0].children.empty()) {
        return 0;
    }
    for (const uint64_t child : fakeGfx.objects[fakeGfx.objects[0].children.front()].children) {
        const size_t count = fakeGfx.objects[child].children.size();
        found = count == 4 || count == 5 || count == 16 ? child : found;
    }
    return found != 0 && fakeGfx.objects[found].isVisible ? found : 0;
}

std::string lettersOf(const std::string &html) {
    std::string letters;
    bool isTag = false;
    for (const char letter : html) {
        isTag = isTag || letter == '<';
        letters.append(isTag ? 0 : 1, letter);
        isTag = isTag && letter != '>';
    }
    return letters;
}

struct Letters {
    std::string text;
    Box box;
};

std::vector<Letters> texts() {
    std::vector<Letters> all;
    for (const uint64_t child : fakeGfx.objects[layer()].children) {
        const FakeObject &object = fakeGfx.objects[child];
        if (!object.isVisible || object.html.empty()) {
            continue;
        }
        const auto numberOf = [&](const char *name) { return static_cast<float>(object.numbers.at(name)); };
        const std::string text = lettersOf(object.html);
        const int32_t size = std::atoi(object.html.c_str() + object.html.find("size=\"") + 6);
        const auto width = static_cast<float>(test::realWidth(text, size));
        const float room = numberOf("width") - width;
        const bool isRight = object.html.find("\"right\"") != std::string::npos;
        const bool isCenter = object.html.find("\"center\"") != std::string::npos;
        const auto high = static_cast<float>(size);
        all.push_back({.text = text,
                       .box = {.x = numberOf("x") + (room * (isRight ? 1.0F : (isCenter ? 0.5F : 0.0F))),
                               .y = numberOf("y") + (high * 0.375F),
                               .width = width,
                               .height = high * 0.7F}});
    }
    return all;
}

/* Of the filled part of a line of Slim, from 0 to 400. */
float lineLength(double color = 0) {
    float length = 0.0F;
    for (const uint64_t child : fakeGfx.objects[layer()].children) {
        double last = -1.0;
        double alpha = 0.0;
        for (const FakeCall &call : fakeGfx.objects[child].calls) {
            if (call.name == "beginFill") {
                last = call.numbers[0];
                alpha = call.numbers[1];
            }
            const bool isWanted = color != 0 ? last == color : (last == 0xFFFFFF || last == 0xFF4B4B);
            if (call.name == "drawRoundRect" && isWanted && alpha == 1.0) {
                length = static_cast<float>(call.numbers[2]);
            }
        }
    }
    return length;
}

/* How often it fills something with a colour that nothing is seen through. */
int32_t fills(uint32_t color, const char *with = nullptr) {
    int32_t found = 0;
    for (const uint64_t child : fakeGfx.objects[layer()].children) {
        const std::vector<FakeCall> &calls = fakeGfx.objects[child].calls;
        for (size_t i = 0; i + 1 < calls.size(); i++) {
            const bool isWanted = calls[i].name == "beginFill" && calls[i].numbers[0] == color && calls[i].numbers[1] == 1.0;
            found += isWanted && (!with || calls[i + 1].name == with) ? 1 : 0;
        }
    }
    return found;
}

bool has(const std::string &text) {
    return layer() != 0 && std::ranges::any_of(texts(), [&](const Letters &one) { return one.text == text; });
}

/* Around everything that it draws. */
Box extent() {
    float left = stageWidth;
    float top = stageHeight;
    float right = 0.0F;
    float bottom = 0.0F;
    const auto include = [&](const Box &box) {
        left = std::min(left, box.x);
        top = std::min(top, box.y);
        right = std::max(right, box.right());
        bottom = std::max(bottom, box.bottom());
    };
    for (const uint64_t child : fakeGfx.objects[layer()].children) {
        for (const FakeCall &call : fakeGfx.objects[child].calls) {
            const std::vector<double> &n = call.numbers;
            if (call.name == "moveTo" || call.name == "lineTo") {
                include({.x = static_cast<float>(n[0]), .y = static_cast<float>(n[1])});
            } else if (call.name == "drawRoundRect" || call.name == "drawEllipse") {
                include({.x = static_cast<float>(n[0]),
                         .y = static_cast<float>(n[1]),
                         .width = static_cast<float>(n[2]),
                         .height = static_cast<float>(n[3])});
            }
        }
    }
    for (const Letters &one : texts()) {
        include(one.box);
    }
    return {.x = left, .y = top, .width = right - left, .height = bottom - top};
}

void checkNear(int line, float value, float wanted, float most) {
    if (!(std::fabs(value - wanted) <= most)) {
        check::fail(__FILE__, line, "it is " + std::to_string(value) + " and not " + std::to_string(wanted));
    }
}

bool overlap(const Box &a, const Box &b) {
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

/* Everything in it as text, with what the gradients have, for _claude/previews/speedometer/source/draw_speed.py. */
void draw(const std::string &name) {
    const char *const folder = std::getenv("SPEED_PICTURES");
    if (!folder) {
        return;
    }
    std::ofstream file(std::string(folder) + "/" + name + ".txt");
    file.precision(9);
    const auto last = [](double object, const char *function) {
        std::vector<double> numbers;
        for (const FakeCall &call : fakeGfx.objects[static_cast<uint64_t>(object)].calls) {
            if (call.name == function) {
                numbers = call.numbers;
            }
        }
        return numbers;
    };
    for (const uint64_t child : fakeGfx.objects[layer()].children) {
        const FakeObject &object = fakeGfx.objects[child];
        if (!object.isVisible) {
            continue;
        }
        for (const FakeCall &call : object.calls) {
            file << call.name;
            for (const double number : call.numbers) {
                file << ' ' << number;
            }
            if (call.name == "beginGradientFill") {
                for (const double number : last(call.numbers[1], "splice")) {
                    file << ' ' << number;
                }
                for (const double number : last(call.numbers[4], "createGradientBox")) {
                    file << ' ' << number;
                }
            }
            file << '\n';
        }
        if (!object.html.empty()) {
            file << "text " << object.numbers.at("x") << ' ' << object.numbers.at("y") << ' ' << object.numbers.at("width") << ' '
                 << object.html << '\n';
        }
    }
}

} // namespace

TEST(picturesOfTheSpeedometer) {
    if (!std::getenv("SPEED_PICTURES")) {
        return;
    }
    const test::RealTexts real(true);
    struct Moment {
        const char *name;
        float speed;
        float revs;
        int32_t gear;
        float clutch;
    };
    for (const int32_t style : drawn) {
        const std::string name = styleNames[style];
        for (const bool isHorizon : {false, true}) {
        for (const Moment &moment : {Moment{"idle", 0.0F, 900.0F, 1, 0.0F}, {"mid", 87.5F, 4250.0F, 3, 1.0F}, {"redline", 188.5F, 6950.0F, 5, 1.0F}, {"back", 12.5F, 2300.0F, 0, 1.0F}}) {
            for (const char *const kind : {"gear", "nogear", "norevs", "nitro"}) {
                const std::string which = kind;
                start(styleSetting(style) + (isHorizon ? "speedometer_colours=2\n" : ""));
                if (which != "norevs") {
                    addEngine();
                    setRevs(moment.revs, 7300.0F); /* as a car on a console has */
                }
                if (which == "gear" || which == "nitro") {
                    addGearbox();
                    setGear(moment.gear, moment.clutch);
                }
                if (which == "nitro") {
                    fillTank(0.6F);
                }
                drive(moment.speed, 60);
                draw(name + (isHorizon ? "Horizon-" : "-") + moment.name + "-" + which);
            }
        }
        }
        for (const auto &[moment, speed, isForwards] : {std::tuple{"stand", 0.0F, true}, {"slow", 50.5F, true}, {"fast", 200.5F, true}, {"back", 12.5F, false}}) {
            start(styleSetting(style), raidenTop);
            addMotor();
            setWay(isForwards);
            setMotor(gameRevs(speed, isForwards ? 1.0F : 4.0F));
            drive(speed, 60);
            draw(name + "-electric-" + moment);
        }
        for (const auto &[setting, more] : {std::pair{"colours", "speedometer_colours=1\n"}, {"horizon", "speedometer_colours=2\n"}, {"small", "speedometer_size=0\n"},
                                            {"large", "speedometer_size=2\n"}, {"mph", "vehicle_speed_unit=1\n"}}) {
            start(styleSetting(style) + more);
            addEngine();
            addGearbox();
            setRevs(5100.0F, 7300.0F);
            setGear(4);
            drive(137.5F, 60);
            draw(name + "-with-" + setting);
        }
    }
}

TEST(streetIsTheFirstStyleAndSimpleIsALineOfText) {
    for (const char *const saved : {"", "speedometer_style=5\n", "speedometer_style=-1\n"}) { /* not one of them */
        start(saved);
        drive(100.5F);
        CHECK(layer() != 0);
        test::frames(400);
        CHECK(test::game.saved.find("speedometer_style=0\n") != std::string::npos || test::game.saved.empty());
    }
    start(styleSetting(simple));
    drive(100.5F, 3);
    CHECK_EQUAL(layer(), 0U);
    CHECK(test::shows("size=\"64\" color=\"#FFFFFF\">100</font>"));
    CHECK(test::shows("size=\"30\" color=\"#D2D2D2\"> km/h</font>"));
}

/* The number of a style is what a save has. */
TEST(savedStylesKeepTheirPlaces) {
    for (int32_t style = 0; style <= classic; style++) {
        CHECK_EQUAL(std::string(speedometerStyles[style]), styleNames[style]);
        start(styleSetting(style));
        run(3);
        CHECK_EQUAL(speedometer.style, style);
        CHECK_EQUAL(layer() != 0, style != simple);
    }
    CHECK(speedometerStyles[classic + 1] == nullptr);
}

TEST(aStyleIsChosenBesideTheSwitchAndSaved) {
    start("");
    test::putRest(needs<Entity::velocityNeeds>);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Driving"));
    CHECK(test::choose("Speedometer style"));
    drive(100.5F);
    CHECK(layer() != 0);
    CHECK(has("100"));
    CHECK(!test::shows("size=\"64\""));
    CHECK(test::choose("Speedometer size"));
    CHECK(test::choose("Speedometer position"));
    CHECK(test::choose("Speedometer colours"));
    test::press(test::openCombo);
    for (const char *const line : {"vehicle_shows_speed=1\n", "vehicle_speed_unit=0\n", "speedometer_style=1\n", "speedometer_place=1\n",
                                   "speedometer_size=2\n", "speedometer_colours=1\n"}) {
        CHECK(test::game.saved.find(line) != std::string::npos);
    }
    test::openMenu();
    CHECK(test::choose("Show the speed"));
    run(4);
    CHECK_EQUAL(layer(), 0U);
}

TEST(everyStyleShowsTheSpeedInBothUnits) {
    const test::RealTexts real(true);
    for (const int32_t style : drawn) {
        const bool drawsDigits = style == street;
        start(styleSetting(style));
        drive(100.5F);
        CHECK(has("km/h"));
        CHECK(drawsDigits || has("100"));
        start(styleSetting(style) + "vehicle_speed_unit=1\n");
        drive(100.5F);
        CHECK(has("mph"));
        CHECK(drawsDigits || has("62"));
    }
}

TEST(withoutAnEngineTheLineFollowsTheSpeed) {
    const test::RealTexts real(true);
    start(styleSetting(slim), 180.0F / 3.6F); /* the gears are made for 162, so it ends at 200 */
    drive(50.0F);
    checkNear(__LINE__, lineLength(), 100.0F, 1.0F);
    start(styleSetting(slim) + "vehicle_speed_unit=1\n", 180.0F / 3.6F); /* 101 mph, so it ends at 120 */
    drive(48.28F); /* 30 mph */
    checkNear(__LINE__, lineLength(), 100.0F, 1.0F);
    start(styleSetting(slim), 180.0F / 3.6F);
    drive(270.0F); /* it goes faster than it should */
    drive(140.0F);
    checkNear(__LINE__, lineLength(), 200.0F, 1.0F); /* of 280 */
    for (const float wrong : {0.0F, -5.0F, 1.0e9F, std::nanf("")}) { /* no top speed */
        start(styleSetting(slim), wrong);
        drive(60.0F);
        checkNear(__LINE__, lineLength(), 100.0F, 1.0F); /* of 240 */
    }
    start(styleSetting(slim));
    test::remove(menu::addresses::handlingGears);
    run(70);
    drive(60.0F);
    checkNear(__LINE__, lineLength(), 100.0F, 1.0F);
}

TEST(withAnEngineItFollowsTheRevs) {
    const test::RealTexts real(true);
    start(styleSetting(slim));
    addEngine();
    setRevs(3000.0F);
    drive(0.0F);
    checkNear(__LINE__, lineLength(), 200.0F, 1.0F);
    setRevs(4500.0F); /* it gets there within a few frames, and not at once */
    run(1);
    CHECK(lineLength() > 202.0F && lineLength() < 298.0F);
    run(12);
    checkNear(__LINE__, lineLength(), 300.0F, 1.0F);
    setRevs(7000.0F); /* more than it can */
    run(20);
    checkNear(__LINE__, lineLength(), 400.0F, 1.0F);
}

TEST(theLastPartIsHot) {
    const test::RealTexts real(true);
    for (const int32_t style : drawn) {
        start(styleSetting(style));
        addEngine();
        addGearbox();
        const uint32_t hot = style == classic ? 0xF0352B : (style == slim ? 0xFF4B4B : 0xFF3D3D);
        const auto isRed = [&] { return fills(hot, style == classic ? "drawRoundRect" : nullptr) > 0; }; /* the window of its gear */
        setRevs(4900.0F);
        run(20);
        CHECK(!isRed());
        setRevs(5300.0F);
        run(20);
        CHECK(isRed());
    }
}

/* A needle and a ring show the same as the blocks: only what the vehicle has. */
TEST(theLaterStylesShowWhatTheVehicleHas) {
    const test::RealTexts real(true);
    for (const int32_t style : {festival, classic}) {
        start(styleSetting(style));
        addEngine();
        addGearbox();
        setRevs(6700.0F, 7300.0F);
        setGear(5);
        fillTank(0.5F);
        drive(188.5F);
        const uint32_t red = style == classic ? 0xF0352B : 0xFF3D3D;
        CHECK(has("188") && has("5"));
        CHECK_EQUAL(has("6700 rpm"), style == festival);
        CHECK_EQUAL(has("rpm x1000"), style == classic);
        CHECK(fills(red) > 0 && fills(0x5DD5F0) == 1);
        setGear(0);
        run(2);
        CHECK(has("R"));
        setGear(1, 0.0F);
        drive(0.0F);
        CHECK(has("N"));

        start(styleSetting(style), 180.0F / 3.6F); /* a bicycle, a boat, or a version where nothing is known */
        drive(188.5F);
        CHECK(has("188") && has("km/h"));
        CHECK(!has("N") && !has("R") && !has("1") && !has("rpm x1000") && !has("0 rpm"));
        CHECK(fills(red) == 0 && fills(0x5DD5F0) == 0);
    }
}

/* From the first colour to the last one of the ring of Festival. */
std::vector<double> ringColours() {
    for (const uint64_t child : fakeGfx.objects[layer()].children) {
        for (const FakeCall &call : fakeGfx.objects[child].calls) {
            if (call.name == "beginGradientFill") {
                const FakeObject &colours = fakeGfx.objects[static_cast<uint64_t>(call.numbers[1])];
                for (size_t i = colours.calls.size(); i-- > 0;) {
                    if (colours.calls[i].name == "splice") {
                        return colours.calls[i].numbers;
                    }
                }
            }
        }
    }
    return {};
}

bool hasColour(const std::vector<double> &colours, uint32_t color) {
    return std::find(colours.begin(), colours.end(), static_cast<double>(color)) != colours.end();
}

TEST(festivalIsWhiteAndHorizonIsAChoice) {
    const test::RealTexts real(true);
    const auto show = [](int32_t style, const char *colours, float revs) {
        start(styleSetting(style) + colours);
        addEngine();
        addGearbox();
        setRevs(revs, 7300.0F);
        setGear(3);
        drive(88.5F, 20);
    };
    show(festival, "", 6900.0F);
    CHECK(hasColour(ringColours(), 0xFFFFFF) && !hasColour(ringColours(), 0xFF2D87) && !hasColour(ringColours(), 0xFFB13D));
    CHECK(fills(0xFF3D3D) > 0); /* the end stays red */
    show(festival, "speedometer_colours=2\n", 6900.0F);
    CHECK(hasColour(ringColours(), 0xFF2D87) && hasColour(ringColours(), 0xFFB13D));
    CHECK(fills(0xFF3D3D) > 0);
    show(street, "speedometer_colours=2\n", 6900.0F);
    CHECK(fills(0xFF2D87) > 0 && fills(0xFF3D3D) > 0 && fills(0xFFB13D) == 0);
    show(street, "", 6900.0F);
    CHECK(fills(0xFF2D87) == 0);
}

/* Of the needle of Classic, in degrees from the top. */
float needle() {
    const FakeObject &front = fakeGfx.objects[fakeGfx.objects[layer()].children.back()];
    const auto middleOf = [&](size_t first, size_t second, size_t axis) {
        return (front.calls[first].numbers[axis] + front.calls[second].numbers[axis]) * 0.5;
    };
    const size_t start = front.calls.size() - 12; /* one fill of 4 corners, and two circles */
    const double across = middleOf(start + 2, start + 3, 0) - middleOf(start + 1, start + 4, 0);
    const double down = middleOf(start + 2, start + 3, 1) - middleOf(start + 1, start + 4, 1);
    return static_cast<float>(std::atan2(across, -down) * 180.0 / 3.14159265358979);
}

TEST(theDialEndsAfterTheEngine) {
    const test::RealTexts real(true);
    struct Engine {
        float most;
        int32_t last;
        int32_t step;
    };
    for (const Engine &engine : {Engine{7300.0F, 8, 1}, {6000.0F, 6, 1}, {9100.0F, 10, 2}, {2005.0F, 3, 1}, {28600.0F, 32, 4}}) {
        start(styleSetting(classic));
        addEngine();
        setRevs(engine.most * 0.5F, engine.most, engine.most * 0.1F);
        run(20);
        for (int32_t label = engine.step; label <= engine.last; label += engine.step) {
            CHECK(has(std::to_string(label)));
        }
        CHECK(!has(std::to_string(engine.last + engine.step)));
        checkNear(__LINE__, needle(), -120.0F + (240.0F * engine.most * 0.0005F / static_cast<float>(engine.last)), 1.0F);
        setRevs(0.0F, engine.most, engine.most * 0.1F);
        run(40);
        checkNear(__LINE__, needle(), -120.0F, 1.0F);
    }
    start(styleSetting(classic), 180.0F / 3.6F); /* it follows the speed up to 200 */
    drive(100.0F);
    CHECK(has("40") && has("160") && has("200") && !has("240"));
    checkNear(__LINE__, needle(), 0.0F, 1.0F);
}

TEST(anotherStyleLeavesNothingOnTheScreen) {
    const test::RealTexts real(true);
    start("");
    test::putRest(needs<Entity::velocityNeeds>);
    addEngine();
    addGearbox();
    run(3);
    CHECK_EQUAL(fakeGfx.objects[layer()].children.size(), 4U); /* no more than it needs */
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("Driving"));
    for (const char *const wanted : {"Slim", "Simple", "Festival", "Classic", "Street"}) {
        CHECK(test::choose("Speedometer style"));
        run(4);
        const std::string style = wanted;
        CHECK_EQUAL(layer() != 0, style != "Simple");
        if (style != "Simple") {
            CHECK_EQUAL(has("rpm x1000"), style == "Classic");
            CHECK_EQUAL(has("800 rpm"), style == "Festival");
            CHECK_EQUAL(texts().size(), style == "Classic" ? 11U : (style == "Festival" ? 4U : (style == "Street" ? 1U : 3U)));
            CHECK_EQUAL(fills(0xFF7A2E) > 0, style == "Classic"); /* the needle is on a shape of its own */
        }
    }
}

TEST(theGearIsShown) {
    const test::RealTexts real(true);
    start(styleSetting(slim));
    addEngine();
    addGearbox();
    run(3);
    CHECK(has("N"));
    drive(20.0F);
    CHECK(has("1"));
    CHECK(!has("N"));
    setGear(4);
    run(2);
    CHECK(has("4"));
    setGear(4, 0.0F); /* rolls */
    run(2);
    CHECK(has("4"));
    drive(0.0F);
    CHECK(has("4"));
    setGear(0);
    run(2);
    CHECK(has("R"));
    setGear(0, 0.0F);
    run(2);
    CHECK(has("N"));
}

/* Revs a minute, from the line of Slim. */
float shownRevs(float most = raidenMost) {
    return lineLength() / 400.0F * most;
}

/* From the log of a Raiden on the console: what the game said, and at how many km/h. */
TEST(anElectricCarStartsAtNothingAndFollowsItsSpeed) {
    const test::RealTexts real(true);
    struct Measured {
        float speed;
        float revs;
        float shown;
    };
    for (const Measured &one : {Measured{0.0F, 0.0F, 0.0F},        {0.0F, 9000.0F, 0.0F},      {12.0F, 9000.0F, 940.0F},
                                {33.0F, 9000.0F, 2580.0F},         {60.0F, 9000.0F, 4680.0F},  {82.0F, 9000.0F, 6400.0F},
                                {105.0F, 9000.0F, 8200.0F},        {150.0F, 9000.0F, 9000.0F}, {113.0F, 9378.0F, 8970.0F},
                                {116.0F, 9658.0F, 9350.0F},        {139.0F, 11451.0F, 11451.0F}, {156.0F, 12513.0F, 12513.0F},
                                {178.0F, 14297.0F, 14297.0F},      {192.0F, 15237.0F, 15237.0F}, {210.0F, 16906.0F, 16906.0F}}) {
        start(styleSetting(slim), raidenTop);
        addMotor();
        setWay(true);
        setMotor(one.revs);
        drive(one.speed);
        checkNear(__LINE__, shownRevs(), one.shown, 60.0F);
        CHECK(has("D") && !has("N") && !has("1"));
    }
}

TEST(theRevsOfAnElectricCarNeverJump) {
    const test::RealTexts real(true);
    const auto goThrough = [](auto revsAt, float ratio) {
        float last = 0.0F;
        for (float speed = 0.0F; speed <= 220.0F / ratio; speed += 1.0F / ratio) {
            setMotor(revsAt(speed));
            drive(speed, 12);
            const float now = shownRevs();
            const bool isTooShort = last == 0.0F && now < 640.0F; /* a line begins as long as it is high */
            CHECK(isTooShort || (now >= last - 1.0F && now - last < 260.0F)); /* 80 are normal for this step */
            last = now;
        }
    };
    start(styleSetting(slim), raidenTop);
    addMotor();
    setWay(true);
    goThrough([](float speed) { return gameRevs(speed); }, 1.0F);
    for (const float wrong : {60.0F, 85.0F}) { /* the gears are made for another speed than it says */
        start(styleSetting(slim), wrong);
        addMotor();
        setWay(true);
        float last = 0.0F;
        for (float revs = raidenIdle; revs < 12000.0F; revs += 100.0F) {
            setMotor(revs);
            drive(revs / 80.0F, 12);
            CHECK(last == 0.0F || (shownRevs() >= last - 1.0F && shownRevs() - last < 400.0F));
            last = shownRevs();
        }
    }
    start(styleSetting(slim), raidenTop); /* wheels that spin while it hardly moves, and then hold */
    addMotor();
    setWay(true);
    setMotor(14000.0F);
    drive(10.0F, 20);
    checkNear(__LINE__, shownRevs(), 14000.0F, 60.0F);
    float last = shownRevs();
    for (float revs = 14000.0F; revs >= raidenIdle; revs -= 100.0F) {
        setMotor(revs);
        drive(10.0F, 12);
        CHECK(shownRevs() <= last + 1.0F && last - shownRevs() < 900.0F);
        last = shownRevs();
    }
    checkNear(__LINE__, shownRevs(), 780.0F, 60.0F);
}

TEST(anElectricCarShowsDriveAndReverse) {
    const test::RealTexts real(true);
    for (const int32_t style : drawn) {
        start(styleSetting(style), raidenTop);
        addMotor();
        run(20);
        const auto shows = [&](const char *letter) { return style == street || has(letter); }; /* it draws its own */
        CHECK(shows("D") && !has("N") && !has("R"));
        setWay(false);
        setMotor(gameRevs(20.0F, 4.0F));
        drive(20.0F);
        CHECK(shows("R") && !has("D"));
        drive(0.0F);
        setWay(false, 0.0F);
        run(2);
        CHECK(shows("R")); /* until it goes forwards again */
        setWay(true);
        run(2);
        CHECK(shows("D") && !has("R"));
        CHECK_EQUAL(has("0 rpm"), style == festival);
        CHECK_EQUAL(has("18") && has("16") && has("2"), style == classic);
    }
    start(styleSetting(slim), raidenTop); /* four times as many revs backwards */
    addMotor();
    setWay(false);
    drive(10.0F);
    checkNear(__LINE__, shownRevs(), 3120.0F, 60.0F);
    setMotor(gameRevs(40.0F, 4.0F));
    drive(40.0F);
    checkNear(__LINE__, shownRevs(), 12800.0F, 60.0F);
}

/* The Neon has two gears forwards, a mobility scooter has its last one at 2.4, and an electric Caddy has no idle speed. */
TEST(otherElectricVehiclesFollowTheirSpeedToo) {
    const test::RealTexts real(true);
    static constexpr float neon[] = {-3.0F, 2.5F, 1.0F};
    static constexpr float scooter[] = {-4.5F, 2.4F};
    start(styleSetting(slim), 74.7F);
    addMotor(neon, 3);
    setWay(true);
    setRevs(900.0F, 9000.0F, 900.0F);
    drive(5.0F);
    checkNear(__LINE__, shownRevs(9000.0F), 465.0F, 40.0F);
    setRevs(4650.0F, 9000.0F, 900.0F);
    drive(50.0F);
    checkNear(__LINE__, shownRevs(9000.0F), 4650.0F, 40.0F);
    CHECK(has("D"));
    gearbox().gear = 2; /* it is still D */
    run(2);
    CHECK(has("D") && !has("2"));
    start(styleSetting(slim), 6.0F);
    addMotor(scooter);
    setWay(true);
    setRevs(700.0F, 1300.0F, 700.0F);
    drive(6.0F);
    checkNear(__LINE__, shownRevs(1300.0F), 401.0F, 10.0F);
    start(styleSetting(slim), 20.0F);
    addMotor();
    setRevs(0.0F, 4400.0F, 0.0F);
    run(10);
    checkNear(__LINE__, shownRevs(4400.0F), 0.0F, 1.0F);
    setRevs(2000.0F, 4400.0F, 0.0F);
    drive(30.0F);
    checkNear(__LINE__, shownRevs(4400.0F), 2000.0F, 30.0F);
    CHECK(has("D"));
}

/* Only the flag of the game counts: a petrol scooter with one gear, and everything whose numbers do not fit, stay as they were. */
TEST(aPetrolEngineWithOneGearIsNotElectric) {
    const test::RealTexts real(true);
    const auto shown = [](auto change) {
        start(styleSetting(slim), raidenTop);
        addMotor();
        setWay(true);
        change();
        drive(50.5F);
        CHECK(has("50"));
        return shownRevs();
    };
    CHECK(shown([] {}) < 4000.0F && has("D"));
    for (const uint8_t flag : {0, 2, 255}) {
        CHECK(shown([&] { gears.isElectric = flag; }) > 8950.0F && !has("D") && !has("1") && !has("R") && !has("N"));
    }
    CHECK(shown([] { gears.topSpeed = 0.0F; }) > 8950.0F && has("D")); /* not worked out */
    CHECK(shown([] { gears.topSpeed = std::nanf(""); }) > 8950.0F && has("D"));
    CHECK(shown([] { gears.ratios = nullptr; }) > 8950.0F && has("D"));
    static constexpr float nothing[] = {0.0F, 0.0F};
    static const float odd[] = {std::nanf(""), std::nanf("")};
    CHECK(shown([] { gears.ratios = nothing; }) > 8950.0F);
    CHECK(shown([] { gears.ratios = odd; }) > 8950.0F);
    CHECK(shown([] { gearbox().gear = 5; }) > 8950.0F && !has("D"));
    CHECK(shown([] { gearboxes.entries[2].vehicle = 0; }) > 8950.0F && !has("D"));
    CHECK(shown([] { test::remove(menu::addresses::gearboxList); }) > 8950.0F && !has("D"));
}

TEST(theLogHasBothRevsOfAnElectricCar) {
    start("", raidenTop);
    addMotor();
    setWay(true);
    drive(60.5F, 300);
    CHECK(std::ranges::any_of(test::game.host.shared->logLines, [](const char *line) {
        return std::strstr(line, "of 17900 revs, the game says 9000, electric, gear D, 60 km/h") != nullptr;
    }));
}

TEST(aGearThatDoesNotFitIsNotShown) {
    const test::RealTexts real(true);
    const auto shown = [](auto change) {
        start(styleSetting(slim));
        addEngine();
        addGearbox();
        setGear(4);
        change();
        drive(50.5F);
        CHECK(has("50"));
        return has("4") || has("3") || has("R") || has("N");
    };
    CHECK(shown([] {}));
    CHECK(!shown([] { gearbox().gear = 7; }));
    CHECK(!shown([] { gearbox().gear = -1; }));
    CHECK(!shown([] { gearbox().gears = 2; setGear(1); })); /* only one: scooters and boats */
    CHECK(!shown([] { gearbox().gears = 1'000'000; }));
    CHECK(!shown([] { gearbox().firstForwards = 5; }));
    CHECK(!shown([] { gearbox().ratio = -3.0F; }));
    CHECK(!shown([] { gearbox().ratio = std::nanf(""); }));
    CHECK(!shown([] { gearbox().clutch = 7.0F; }));
    CHECK(!shown([] { gearbox().clutch = std::nanf(""); }));
    CHECK(!shown([] { gearbox().vehicle[0]++; }));
    CHECK(!shown([] { std::memset(gearbox().handling, 0, sizeof(uintptr_t)); }));
    CHECK(!shown([] { gearboxes.entries[2].vehicle = 0; }));
    CHECK(!shown([] { gearboxes.size = 0x110; }));
    CHECK(!shown([] { gearboxes.most = 0; }));
    CHECK(!shown([] { gearboxes.most = 1'000'000; }));
    CHECK(!shown([] { gearboxes.used = room + 1; }));
    CHECK(!shown([] { gearboxes.first = nullptr; }));
    CHECK(!shown([] { test::remove(menu::addresses::gearboxList); }));
    CHECK(!shown([] { test::remove(menu::addresses::handlingGears); }));
}

TEST(anEngineThatDoesNotFitIsNotShown) {
    const test::RealTexts real(true);
    const auto follows = [](auto change) { /* or else it shows the speed: 60 of 240 */
        start(styleSetting(slim), 0.0F);
        addEngine();
        setRevs(4500.0F);
        change();
        drive(60.0F);
        return lineLength() > 101.0F;
    };
    EngineEntry &engine = engines.entries[3];
    CHECK(follows([] {}));
    CHECK(!follows([&] { engine.engine.most = 0.0F; }));
    CHECK(!follows([&] { engine.engine.most = 1.0e6F; }));
    CHECK(!follows([&] { engine.engine.most = std::nanf(""); }));
    CHECK(!follows([&] { engine.engine.idle = engine.engine.most; }));
    CHECK(!follows([&] { engine.engine.idle = std::nanf(""); }));
    CHECK(!follows([&] { engine.engine.revs = std::nanf(""); }));
    CHECK(!follows([&] { engine.engine.revs = 1.0e9F; }));
    CHECK(!follows([&] { engine.engine.revs = -400.0F; }));
    CHECK(!follows([&] { engine.engines = 0; }));
    CHECK(!follows([&] { engine.engines = 200; }));
    CHECK(!follows([&] { engine.firstEngine = nullptr; }));
    CHECK(!follows([&] { engine.vehicle = 0; }));
    CHECK(!follows([] { engines.size = 0; }));
    CHECK(!follows([] { test::remove(menu::addresses::engineList); }));
    /* A version with only the function. */
    CHECK(follows([] {
        test::remove(menu::addresses::engineList);
        test::put(menu::addresses::vehicleEngines, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(&engines.entries[3]); });
    }));
}

TEST(anotherVehicleHasItsOwnEngine) {
    const test::RealTexts real(true);
    start(styleSetting(slim), 0.0F);
    addEngine();
    addGearbox();
    setRevs(4500.0F);
    setGear(4);
    drive(60.0F);
    checkNear(__LINE__, lineLength(), 300.0F, 1.0F);
    PedVehicle::result = Cars::handle(1).lo; /* its engine is not there yet */
    run(20);
    checkNear(__LINE__, lineLength(), 100.0F, 1.0F);
    CHECK(!has("4"));
    EngineEntry &engine = engines.entries[0];
    engine = engines.entries[3];
    engine.vehicle = objectOf(1);
    engine.firstEngine = &engine.engine;
    engine.engine.revs = 1500.0F / aMinute;
    run(40);
    checkNear(__LINE__, lineLength(), 100.0F, 1.0F);
    engine.engine.revs = 3000.0F / aMinute;
    run(20);
    checkNear(__LINE__, lineLength(), 200.0F, 1.0F);
    engine.vehicle = 0; /* the game takes the place back */
    drive(24.0F);
    checkNear(__LINE__, lineLength(), 40.0F, 1.0F);
}

TEST(theNitroHasALineOfItsOwn) {
    const test::RealTexts real(true);
    start(styleSetting(slim));
    addEngine();
    run(10);
    checkNear(__LINE__, lineLength(0x5DD5F0), 0.0F, 0.1F);
    fillTank(0.5F);
    run(10);
    checkNear(__LINE__, lineLength(0x5DD5F0), 200.0F, 1.0F);
    engines.entries[3].nitro = 1.0F;
    run(40);
    checkNear(__LINE__, lineLength(0x5DD5F0), 100.0F, 1.0F);
}

TEST(theLogHasWhatTheDashboardShows) {
    start("");
    addEngine();
    addGearbox();
    setRevs(3000.0F);
    setGear(3);
    drive(80.5F, 700); /* 23 seconds */
    const auto lines = std::ranges::count_if(test::game.host.shared->logLines, [](const char *line) {
        return std::strstr(line, "dash: 3000 of 6000 revs, gear 3 of 6, 80 km/h") != nullptr;
    });
    CHECK(lines >= 3 && lines <= 5);
}

TEST(theLastDigitDoesNotGoBackAndForth) {
    start(styleSetting(slim));
    drive(100.1F);
    CHECK(has("100"));
    drive(99.9F);
    CHECK(has("100"));
    drive(99.4F);
    CHECK(has("99"));
    drive(99.98F);
    CHECK(has("99"));
}

TEST(itIsOnlyThereWhileDriving) {
    for (const int32_t style : drawn) {
        start(styleSetting(style));
        run(3);
        CHECK(layer() != 0);
        PedVehicle::result = 0; /* on foot */
        run(4);
        CHECK_EQUAL(layer(), 0U);
        PedVehicle::result = Cars::handle(0).lo;
        run(2);
        CHECK(layer() != 0);
        isGameCamera = false; /* a scene */
        run(4);
        CHECK_EQUAL(layer(), 0U);
        isGameCamera = true;
        run(2);
        CHECK(layer() != 0);
        test::game.loading = 1;
        run(4);
        CHECK_EQUAL(layer(), 0U);
        test::game.loading = 0;
        run(60);
        CHECK(layer() != 0);
        test::game.clock += 400'000; /* a pause: the game draws, but its scripts stand still */
        test::game.hud->render(1);
        CHECK_EQUAL(layer(), 0U);
        run(2);
        CHECK(layer() != 0);
    }
}

TEST(itStaysOnTheScreenAndAwayFromTheMinimap) {
    constexpr Box minimap = {.x = 192.0F, .y = 1440.0F, .width = 620.0F, .height = 612.0F};
    const test::RealTexts real(true);
    for (const int32_t style : drawn) {
        for (int32_t place = 0; place < 5; place++) {
            for (int32_t size = 0; size < 3; size++) {
                start(styleSetting(style) + "speedometer_place=" + std::to_string(place) + "\nspeedometer_size=" + std::to_string(size) + "\n",
                      130.0F);
                addEngine();
                addGearbox();
                fillTank(0.5F);
                for (const float speed : {0.0F, 188.8F, 399.0F}) {
                    drive(speed);
                    const Box box = extent();
                    CHECK(box.x >= 180.0F && box.right() <= stageWidth - 180.0F);
                    CHECK(box.y >= 96.0F && box.bottom() <= stageHeight - 96.0F);
                    CHECK(!overlap(box, minimap));
                }
            }
        }
    }
}

TEST(itStaysInItsPlaceBehindTheMenu) {
    const test::RealTexts real(true);
    for (const char *const menu : {"", "anchor=1\n", "menu_style=1\n", "menu_scale=150\nmenu_width=1000\n", "menu_design=1\n"}) {
        for (const int32_t style : drawn) {
            for (int32_t place = 0; place < 5; place++) {
                start(styleSetting(style) + menu + "speedometer_place=" + std::to_string(place) + "\n");
                run(3);
                const Box before = extent();
                test::openMenu();
                run(3);
                CHECK(isMenuOpen());
                CHECK(layer() != 0);
                const Box box = extent();
                CHECK_EQUAL(box.x, before.x);
                CHECK_EQUAL(box.y, before.y);
                const std::vector<uint64_t> &all = fakeGfx.objects[0].children;
                CHECK(all.size() > 1 && fakeGfx.objects[all.front()].children.back() == layer());
            }
        }
    }
}

/* Letters only on what belongs behind them, and none on another. */
TEST(noTextCoversAnother) {
    const test::RealTexts real(true);
    for (const int32_t style : drawn) {
        for (const float topSpeed : {20.0F, 45.0F, 64.0F, 88.0F, 111.0F, 134.0F, 300.0F}) {
            start(styleSetting(style), topSpeed);
            addEngine();
            addGearbox();
            for (const float speed : {0.0F, 88.8F, 288.8F, 1100.0F}) {
                drive(speed);
                const std::vector<Letters> all = texts();
                for (size_t i = 0; i < all.size(); i++) {
                    for (size_t j = i + 1; j < all.size(); j++) {
                        if (overlap(all[i].box, all[j].box)) {
                            CHECK_EQUAL(std::string(styleNames[style]) + ": " + all[i].text + " | " + all[j].text, "apart");
                        }
                    }
                }
            }
        }
    }
}

/* The ESP asks the game up to 258 times a frame with only its boxes, and the open menu calls the engine about 360 times and sets 560
 * members. */
TEST(anInstrumentCostsLittle) {
    for (int32_t style = 0; style <= classic; style++) {
        int32_t calls = 0;
        int32_t sets = 0;
        int32_t asked = 0;
        start("vehicle_shows_speed=0\n");
        run(5);
        const int32_t callsBefore = fakeGfx.calls;
        const int32_t setsBefore = fakeGfx.sets;
        const int32_t askedBefore = natives_; /* by the rest of the menu */
        for (const float topSpeed : {44.0F, 64.0F, 88.0F, 111.0F}) {
            start(styleSetting(style), topSpeed);
            addEngine();
            addGearbox();
            fillTank(0.5F);
            setGear(4);
            for (float speed = 0.0F; speed < 420.0F; speed += 7.0F) {
                setRevs(speed * 14.0F);
                drive(speed, 4);
                calls = std::max(calls, fakeGfx.calls - callsBefore);
                sets = std::max(sets, fakeGfx.sets - setsBefore);
                asked = std::max(asked, natives_ - askedBefore);
            }
        }
        std::printf("    %s: at most %d natives, no bars, %d calls and %d members of the engine\n", styleNames[style], asked, calls, sets);
        CHECK(asked <= 4); /* one of them for the nitro, in every fourth frame */
        CHECK(calls < 258);
        CHECK(sets < 130);
    }
}

TEST(theInstrumentLeavesNothingBehind) {
    for (const int32_t style : drawn) {
        start(styleSetting(style));
        addEngine();
        addGearbox();
        run(5);
        CHECK_EQUAL(fakeGfx.movedValues, 0);
        CHECK_EQUAL(fakeGfx.unreleasedTexts, 0);
        CHECK(layer() != 0);
        FakeMovie next(FakeMovie::hudPath, 12); /* another save */
        FakeMovie *const old = test::game.hud;
        old->replaceWith(&next);
        test::frames(FakeMovie::readyRenders);
        run(3);
        CHECK(layer() != 0);
        CHECK_EQUAL(fakeGfx.movedValues, 0);
        old->replaceWith(old);
    }
}
