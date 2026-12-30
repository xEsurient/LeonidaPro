#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

using namespace ol;

namespace {

/* --- The game's list of who wants to show or hide the HUD ------------------------------------- */

struct FakeHud {
    struct Reason {
        uint32_t name;
        int32_t owners;
    };
    struct Owner {
        uint32_t name;
        uint32_t unknown;
        uint16_t reason;
        uint16_t padding;
    };
    struct List {
        uint64_t unknown1;
        Reason *reasons;
        uint16_t reasonCount;
        uint8_t unknown2[0x1a];
        uint32_t ownerCount;
        Owner *owners;
        uint64_t unknown3;
        uint64_t lock;
    };

    static constexpr uint32_t show = 0x1e98871d;
    static constexpr uint32_t mission = 77; /* somebody else */

    static inline Reason reasons[2];
    static inline Owner owners[8];
    static inline List list;
    static inline const List *pointer;
    static inline int32_t locks; /* taken now */
    static inline int32_t uses;

    static void add(List *to, uint32_t owner, uint32_t reason, int32_t /*unused*/) {
        CHECK_EQUAL(to, &list);
        CHECK_EQUAL(locks, 0); /* it takes the lock itself */
        CHECK_EQUAL(reason, show);
        owners[list.ownerCount++] = {.name = owner, .unknown = 0, .reason = 1, .padding = 0};
        reasons[1].owners++;
    }

    static void use() {
        reasons[0] = {.name = 5, .owners = 1};
        reasons[1] = {.name = show, .owners = 0};
        owners[0] = {.name = mission, .unknown = 0, .reason = 0, .padding = 0};
        list = {};
        list.reasons = reasons;
        list.reasonCount = 2;
        list.ownerCount = 1;
        list.owners = owners;
        pointer = &list;
        locks = uses = 0;
        test::put(menu::addresses::hudReasons, &pointer);
        test::put(menu::addresses::hudAddReason, add);
        test::put(addresses::lockEnter, +[](void *lock) {
            if (lock == &list.lock) {
                locks++;
                uses++;
            }
        });
        test::put(addresses::lockLeave, +[](void *lock) { locks -= lock == &list.lock ? 1 : 0; });
    }
};

using MinimapZoom = test::Recorded<menu::natives::minimapZoom>;

void openHudPage() {
    test::openMenu();
    CHECK(test::choose("Display"));
    CHECK(test::choose("HUD and map"));
}

} // namespace

TEST(keepsTheHudAndGivesItBack) {
    test::start();
    FakeHud::use();
    openHudPage();
    test::frames(60);
    CHECK_EQUAL(FakeHud::list.ownerCount, 1U);
    CHECK(test::choose("Always show the HUD"));
    test::frames(70);
    CHECK_EQUAL(FakeHud::list.ownerCount, 2U);
    CHECK_EQUAL(FakeHud::reasons[1].owners, 1);
    FakeHud::owners[2] = {.name = 78, .unknown = 0, .reason = 0, .padding = 0}; /* another one after ours */
    FakeHud::list.ownerCount = 3;
    CHECK(test::choose("Always show the HUD"));
    test::frame();
    CHECK_EQUAL(FakeHud::list.ownerCount, 2U);
    CHECK_EQUAL(FakeHud::reasons[1].owners, 0);
    CHECK_EQUAL(FakeHud::reasons[0].owners, 1);
    CHECK_EQUAL(FakeHud::owners[0].name, FakeHud::mission);
    CHECK_EQUAL(FakeHud::owners[1].name, 78U);
    CHECK_EQUAL(FakeHud::locks, 0);
}

TEST(theHudStaysWhenTheGameClearsItsList) {
    test::start("hud_always=1\n");
    FakeHud::use();
    test::frame();
    CHECK_EQUAL(FakeHud::list.ownerCount, 2U);
    FakeHud::list.ownerCount = 0;
    test::frames(70);
    CHECK_EQUAL(FakeHud::list.ownerCount, 1U);
}

TEST(theReasonOfAnEarlierMenuIsTakenAway) {
    test::start("hud_always=1\n");
    FakeHud::use();
    test::frame();
    CHECK_EQUAL(FakeHud::list.ownerCount, 2U);
    const FakeHud::Owner left = FakeHud::owners[1];
    test::start();
    FakeHud::use();
    FakeHud::owners[1] = left;
    FakeHud::reasons[1].owners = 1;
    FakeHud::list.ownerCount = 2;
    test::frame();
    CHECK_EQUAL(FakeHud::list.ownerCount, 1U);
    CHECK_EQUAL(FakeHud::owners[0].name, FakeHud::mission);
}

TEST(aBrokenHudListIsLeftAlone) {
    test::start("hud_always=1\n");
    FakeHud::use();
    FakeHud::list.ownerCount = 0x2000;
    test::frames(5);
    CHECK_EQUAL(FakeHud::list.ownerCount, 0x2000U);
    FakeHud::pointer = nullptr;
    test::frames(5);
    test::remove(menu::addresses::hudAddReason);
    FakeHud::use();
    test::remove(menu::addresses::hudAddReason);
    test::frames(5);
    CHECK_EQUAL(FakeHud::uses, 0);
}

TEST(keepsTheMinimapZoom) {
    test::start("minimap_zoom=1\n");
    MinimapZoom::use();
    test::frames(100);
    CHECK(MinimapZoom::count > 1);
    CHECK_EQUAL(MinimapZoom::args[0].u, 0x3589012aU);
}

TEST(theNormalZoomIsLeftToTheGame) {
    test::start();
    MinimapZoom::use();
    test::frames(100);
    CHECK_EQUAL(MinimapZoom::count, 0);
}

TEST(turningEverythingOffGivesTheHudBack) {
    test::start("hud_always=1\nminimap_zoom=2\narea_names=1\n");
    FakeHud::use();
    MinimapZoom::use();
    test::frame();
    CHECK_EQUAL(FakeHud::list.ownerCount, 2U);
    CHECK_EQUAL(MinimapZoom::args[0].u, 0x111bf7a4U);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    test::frame();
    CHECK_EQUAL(FakeHud::list.ownerCount, 1U);
    CHECK_EQUAL(MinimapZoom::args[0].u, 0U);
    MinimapZoom::use();
    test::frames(100);
    CHECK_EQUAL(MinimapZoom::count, 0);
}
