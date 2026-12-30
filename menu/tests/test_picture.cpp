#include "check.hpp"
#include "game.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace ol;

/* --- Picture sliders -------------------------------------------------------------------------- */

namespace {

constexpr uint32_t exposure = 0x21503bc7;
constexpr uint32_t grain = 0xd1f4b132;
constexpr uint32_t bloom = 0x266e317b;

/* The effects of the photo editor that the game shows. */
struct FakeEffects {
    struct Effect {
        float strength = -1.0F;
        float sides[2] = {-1.0F, -1.0F};
    };

    static inline std::map<uint32_t, Effect> shown;
    static inline int32_t calls;
    static inline int32_t starts;

    static uint32_t nameIn(const NativeContext *context) {
        calls++;
        return static_cast<uint32_t>(context->args[0].u);
    }

    static void use() {
        shown.clear();
        calls = starts = 0;
        test::put(menu::natives::pictureEffectOn, +[](NativeContext *context) {
            context->result[0].u = shown.contains(nameIn(context)) ? 1 : 0;
        });
        test::put(menu::natives::pictureEffectStart, +[](NativeContext *context) {
            shown[nameIn(context)] = {};
            starts++;
        });
        test::put(menu::natives::pictureEffectStop, +[](NativeContext *context) { shown.erase(nameIn(context)); });
        test::put(menu::natives::pictureEffectStrength, +[](NativeContext *context) {
            shown.at(nameIn(context)).strength = context->args[1].f;
        });
        test::put(menu::natives::pictureEffectSide, +[](NativeContext *context) {
            shown.at(nameIn(context)).sides[context->args[1].u] = context->args[2].f;
        });
    }
};

/* --- The game's changes, one of which Colours borrows ----------------------------------------- */

constexpr uint32_t colours = 989;
constexpr uint32_t borrowed = 0x4d613fa2;
constexpr uint32_t noBloom = 0x45a1580f;

struct Number {
    uint32_t id;
    float value;
    float unknown;

    friend bool operator==(const Number &, const Number &) = default;
};

struct FakeChanges {
    struct Change {
        uint32_t capacity;
        uint32_t count;
        Number *numbers;
        uint8_t unknown[0x40];
        int32_t priority;
    };
    struct Entry {
        uint64_t name;
        const Change *change;
    };

    static inline std::vector<Number> numbers;
    static inline Change change;
    static inline Entry entry;
    static inline struct {
        const Entry *first;
        uint16_t count;
    } table;
    static inline uint64_t shown;
    static inline int32_t asked;

    static std::vector<Number> own() {
        std::vector<Number> all(7);
        for (uint32_t i = 0; i < 7; i++) {
            all[i] = {.id = 153 + i, .value = 0.5F, .unknown = 1.0F};
        }
        return all;
    }

    static uint64_t show(uint32_t name, bool /*again*/, float /*strength*/) {
        asked++;
        const uint64_t place = name == borrowed ? 1U : name == noBloom ? 2U : 4U;
        shown |= place;
        return place;
    }

    static void use() {
        numbers = own();
        change = {.capacity = 7, .count = 7, .numbers = numbers.data(), .unknown = {}, .priority = 5};
        entry = {.name = borrowed, .change = &change};
        table = {.first = &entry, .count = 1};
        shown = 0;
        asked = 0;
        test::put(menu::addresses::pictureChanges, &table);
        test::put(menu::addresses::pictureChangeAdd, show);
        test::put(menu::addresses::pictureChangesShown, &shown);
        test::put(menu::values::pictureColors, colours);
    }

    /* -1 when it is not set. */
    static float valueOf(uint32_t id) {
        const auto number = std::ranges::find(numbers, id, &Number::id);
        return number == numbers.end() ? -1.0F : number->value;
    }
};

void openSliders() {
    test::openMenu();
    CHECK(test::choose("Display"));
    CHECK(test::choose("Picture sliders"));
}

} // namespace

TEST(slidersStartAnEffectAndEndIt) {
    test::start();
    FakeEffects::use();
    openSliders();
    test::frames(40);
    CHECK_EQUAL(FakeEffects::calls, 0); /* nothing is asked of the game until one is moved */
    CHECK(test::select("Exposure"));
    test::press(buttons::padRight);
    test::frame();
    CHECK_EQUAL(FakeEffects::shown.size(), 1U);
    CHECK_EQUAL(FakeEffects::shown[exposure].sides[0], 0.0F);
    CHECK_EQUAL(FakeEffects::shown[exposure].sides[1], 0.02F);
    test::press(buttons::padLeft);
    test::frame();
    CHECK(FakeEffects::shown.empty());
    test::press(buttons::padLeft);
    test::frame();
    CHECK_EQUAL(FakeEffects::shown[exposure].sides[0], 0.02F);
    CHECK_EQUAL(FakeEffects::shown[exposure].sides[1], 0.0F);
    CHECK(test::choose("Reset the sliders"));
    test::frame();
    CHECK(FakeEffects::shown.empty());
}

TEST(slidersAreSavedAndComeBackAfterALoad) {
    test::start("picture_grain=40\npicture_exposure=-50\n");
    FakeEffects::use();
    test::frame();
    CHECK_EQUAL(FakeEffects::shown[grain].strength, 0.4F);
    CHECK_EQUAL(FakeEffects::shown[exposure].sides[0], 0.5F);
    CHECK_EQUAL(FakeEffects::starts, 2);
    test::frames(100);
    CHECK_EQUAL(FakeEffects::starts, 2);
    FakeEffects::shown.clear(); /* the game starts over */
    test::frames(70);
    CHECK_EQUAL(FakeEffects::starts, 4);
    CHECK_EQUAL(FakeEffects::shown[grain].strength, 0.4F);
}

TEST(resettingLeavesTheEffectsOfTheGame) {
    test::start("picture_grain=40\n");
    FakeEffects::use();
    FakeEffects::shown[bloom] = {}; /* from the photo editor */
    test::frame();
    openSliders();
    CHECK(test::choose("Reset the sliders"));
    test::frame();
    CHECK_EQUAL(FakeEffects::shown.size(), 1U);
    CHECK(FakeEffects::shown.contains(bloom));
}

TEST(cleanPictureComesBeforeTheSliders) {
    test::start("picture_bloom=90\n");
    FakeEffects::use();
    FakeChanges::use();
    test::frame();
    CHECK(FakeEffects::shown.contains(bloom));
    test::openMenu();
    CHECK(test::choose("Display"));
    CHECK(test::choose("Clean picture"));
    CHECK(test::choose("No bloom"));
    test::frame();
    CHECK(!FakeEffects::shown.contains(bloom));
    CHECK_EQUAL(FakeChanges::shown, 2U);
    CHECK(test::choose("No bloom"));
    test::frame();
    CHECK_EQUAL(FakeEffects::shown[bloom].sides[1], 0.8F); /* the slider kept its value */
    CHECK_EQUAL(FakeChanges::shown, 0U);
}

TEST(slidersNeedTheirNatives) {
    test::start("picture_grain=40\n");
    FakeEffects::use();
    test::remove(menu::natives::pictureEffectSide);
    test::frames(40);
    CHECK_EQUAL(FakeEffects::calls, 0);
}

/* --- Colours --------------------------------------------------------------------------------- */

TEST(changesTheColours) {
    test::start("picture_colour_red=150\n");
    FakeChanges::use();
    test::frame();
    CHECK_EQUAL(FakeChanges::shown, 1U);
    CHECK_EQUAL(FakeChanges::valueOf(colours), 1.0F);
    CHECK_EQUAL(FakeChanges::valueOf(colours + 0x8), 1.5F);
    CHECK_EQUAL(FakeChanges::valueOf(colours + 0x9), 1.0F);
    CHECK_EQUAL(FakeChanges::valueOf(colours + 0x13), -1.0F); /* left to its own slider */

    openSliders();
    test::press(buttons::circle);
    CHECK(test::choose("Colours"));
    CHECK(test::select("Look"));
    test::press(buttons::padRight);
    test::frame();
    CHECK_EQUAL(FakeChanges::valueOf(colours + 0x13), 0.0F);

    CHECK(test::choose("Reset the colours"));
    test::frame();
    CHECK_EQUAL(FakeChanges::shown, 0U);
    CHECK(FakeChanges::numbers == FakeChanges::own());
}

TEST(coloursAskNothingOfTheGameUntilUsed) {
    test::start();
    FakeChanges::use();
    FakeChanges::shown = 1; /* the game shows it itself */
    test::frames(5);
    CHECK_EQUAL(FakeChanges::asked, 0);
    CHECK_EQUAL(FakeChanges::shown, 1U);
    CHECK(FakeChanges::numbers == FakeChanges::own());
}

TEST(takesAwayColoursOfAnEarlierMenu) {
    test::start();
    FakeChanges::use();
    FakeChanges::numbers.assign(7, {.id = colours, .value = 1.0F, .unknown = 1.0F});
    FakeChanges::numbers[1] = {.id = colours + 0x8, .value = 2.0F, .unknown = 0.0F};
    FakeChanges::shown = 1;
    test::frame();
    CHECK_EQUAL(FakeChanges::shown, 0U);
    CHECK_EQUAL(FakeChanges::valueOf(colours), 0.0F);
    CHECK_EQUAL(FakeChanges::valueOf(colours + 0x8), -1.0F);
}

TEST(coloursLeaveAChangeOfAnotherSize) {
    test::start("picture_colour_look=1\n");
    FakeChanges::use();
    FakeChanges::change.count = 6;
    test::frames(3);
    CHECK_EQUAL(FakeChanges::shown, 0U);
    CHECK(FakeChanges::numbers == FakeChanges::own());
}

TEST(theColoursNeedTheirNumber) {
    test::start("picture_colour_look=1\n");
    FakeChanges::use();
    test::remove(menu::values::pictureColors);
    test::frames(3);
    CHECK_EQUAL(FakeChanges::asked, 0);
}

/* --- Everything off -------------------------------------------------------------------------- */

TEST(turningEverythingOffEndsTheSliders) {
    test::start("picture_grain=40\npicture_colour_look=2\n");
    FakeEffects::use();
    FakeChanges::use();
    test::frame();
    CHECK_EQUAL(FakeEffects::shown.size(), 1U);
    CHECK_EQUAL(FakeChanges::shown, 1U);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frame();
    CHECK(FakeEffects::shown.empty());
    CHECK_EQUAL(FakeChanges::shown, 0U);
    CHECK(FakeChanges::numbers == FakeChanges::own());
}

TEST(slidersStayWhenTheMenuStartsWithEverythingOff) {
    test::start("start_all_off=1\npicture_grain=40\npicture_colour_look=2\n");
    FakeEffects::use();
    FakeChanges::use();
    test::frame();
    CHECK(FakeEffects::shown.contains(grain));
    CHECK_EQUAL(FakeChanges::shown, 1U);
}
