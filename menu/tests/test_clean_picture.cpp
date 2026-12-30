#include "check.hpp"
#include "fake_natives.hpp"
#include "game.hpp"

#include "ol/ol.hpp"

#include <map>

using namespace ol;

/* --- Clean Picture --------------------------------------------------------------------------- */

namespace {

constexpr uint32_t borrowedChange = 0x3a41c0b1;
constexpr uint32_t noBloom = 0x45a1580f;

struct Change {
    struct Number {
        uint32_t id;
        float value;
        float unknown;
    };

    uint32_t capacity;
    uint32_t count;
    Number *numbers;
    uint8_t unknown[0x40];
    int32_t priority;
};

struct NamedChange {
    uint64_t name;
    Change *change;
};

/* The game's changes to the picture, and which of them it shows. */
struct FakePicture {
    static inline uint64_t shown;
    static inline uint8_t motionBlur[2];
    static inline Change::Number number;
    static inline Change change = {.capacity = 1, .count = 1, .numbers = &number, .unknown = {}, .priority = 12000};
    static inline NamedChange names[] = {{.name = 5, .change = nullptr},
                                         {.name = borrowedChange, .change = &change},
                                         {.name = noBloom, .change = nullptr}};
    static inline struct {
        NamedChange *names;
        uint16_t count;
    } table = {.names = names, .count = 3};
    static inline std::map<uint32_t, uint64_t> places;

    static uint64_t add(uint32_t name, bool /*again*/, float /*strength*/) {
        const uint64_t place = places.emplace(name, 1ULL << places.size()).first->second;
        shown |= place;
        return place;
    }

    static bool shows(uint32_t name) { return (shown & places[name]) != 0; }

    static void use() {
        shown = 0;
        places.clear();
        number = {.id = 833, .value = 0.0F, .unknown = 0.0F};
        change.priority = 12000;
        motionBlur[0] = motionBlur[1] = 1;
        test::put(menu::addresses::pictureChanges, &table);
        test::put(menu::addresses::pictureChangeAdd, add);
        test::put(menu::addresses::pictureChangesShown, &shown);
        test::put(menu::values::pictureVignette, 746);
        test::put(menu::values::pictureBorrowed, 833);
        test::put(menu::addresses::motionBlurOn, &motionBlur);
    }
};

void openCleanPicture() {
    FakePicture::use();
    test::openMenu();
    CHECK(test::choose("Display"));
    CHECK(test::choose("Clean picture"));
}

} // namespace

TEST(takesBloomAwayAndPutsItBack) {
    test::start();
    openCleanPicture();
    test::frame();
    CHECK_EQUAL(FakePicture::shown, 0U);
    CHECK(test::choose("No bloom"));
    test::frame();
    CHECK(FakePicture::shows(noBloom));
    CHECK(!FakePicture::shows(borrowedChange));
    CHECK(test::choose("No bloom"));
    test::frame();
    CHECK_EQUAL(FakePicture::shown, 0U);
}

TEST(takesDepthOfFieldAwayAndPutsItBack) {
    constexpr size_t normalLevel = 0xa4 / sizeof(int32_t);
    constexpr size_t levelInUse = 0x1b8 / sizeof(int32_t);
    alignas(8) static int32_t focus[levelInUse + 1];
    static const void *const pointer = focus;
    focus[normalLevel] = focus[levelInUse] = 2;
    test::start();
    test::put(menu::addresses::depthOfField, &pointer);
    openCleanPicture();
    CHECK(test::choose("No depth of field"));
    test::frame();
    CHECK_EQUAL(focus[levelInUse], 0);
    CHECK_EQUAL(focus[normalLevel], 2);
    CHECK(test::choose("No depth of field"));
    test::frame();
    CHECK_EQUAL(focus[levelInUse], 2);
}

TEST(borrowsAChangeForTheVignette) {
    test::start();
    openCleanPicture();
    CHECK(test::choose("No vignette"));
    test::frame();
    CHECK(FakePicture::shows(borrowedChange));
    CHECK_EQUAL(FakePicture::number.id, 746U);
    CHECK(FakePicture::change.priority > 13100); /* the highest of an effect */
    CHECK(FakePicture::change.priority < 14000);
    CHECK(test::choose("No vignette"));
    test::frame();
    CHECK(!FakePicture::shows(borrowedChange));
    CHECK_EQUAL(FakePicture::number.id, 833U);
    CHECK_EQUAL(FakePicture::change.priority, 12000);
}

TEST(stopsMotionBlur) {
    test::start("no_motion_blur=1");
    FakePicture::use();
    test::frame();
    CHECK_EQUAL(FakePicture::motionBlur[0], 0);
    CHECK_EQUAL(FakePicture::motionBlur[1], 0);
}

TEST(whatIsOnIsLeftToTheGame) {
    test::start();
    FakePicture::use();
    FakePicture::motionBlur[0] = 0; /* the game has it off by itself */
    FakePicture::change.priority = 7;
    test::frames(5);
    CHECK_EQUAL(FakePicture::motionBlur[0], 0);
    CHECK_EQUAL(FakePicture::change.priority, 7);
    CHECK_EQUAL(FakePicture::places.size(), 0U); /* the game is not asked for anything */
}

TEST(turningEverythingOffGivesThePictureBack) {
    test::start("no_motion_blur=1\nno_vignette=1\nno_bloom=1\n");
    FakePicture::use();
    test::frame();
    CHECK(FakePicture::shown != 0);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frame();
    CHECK_EQUAL(FakePicture::shown, 0U);
    CHECK_EQUAL(FakePicture::motionBlur[0], 1);
    CHECK_EQUAL(FakePicture::number.id, 833U);
    CHECK_EQUAL(FakePicture::change.priority, 12000);
}

TEST(theCleanPictureNeedsItsAddresses) {
    test::start("no_vignette=1\nno_dark_edges=1\nno_lens_flare=1\nno_bloom=1\nno_motion_blur=1\nno_depth_of_field=1\n");
    test::frames(5); /* without any of them */
    FakePicture::use();
    test::remove(menu::values::pictureVignette);
    test::frames(5);
    CHECK_EQUAL(FakePicture::number.id, 833U);
    CHECK(FakePicture::shows(noBloom));
}

TEST(aLoadKeepsThePictureClean) {
    test::start("no_bloom=1\n");
    FakePicture::use();
    test::frame();
    test::game.loading = 1;
    test::frames(3);
    FakePicture::shown = 0; /* the game starts over */
    test::game.loading = 0;
    while (!isInPlay()) {
        test::frame();
    }
    test::frames(2);
    CHECK(FakePicture::shows(noBloom));
}
