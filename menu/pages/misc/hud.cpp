#include "common/common.hpp"
#include "misc/area_names.hpp"
#include "misc/minimap_shape.hpp"
#include "misc/misc.hpp"

using namespace ol;

/* From OpenLeonidaMenu (MIT). */

namespace {

/* --- The HUD --------------------------------------------------------------------------------- */

bool alwaysHud;
bool isHudKept;

/* The game's list of who wants to show or hide the HUD, and why. */
struct HudList {
    struct Reason {
        uint32_t name;
        int32_t owners;
    };

    struct Owner {
        uint32_t name;
        uint32_t unknown;
        uint16_t reason; /* its place in the other list */
        uint16_t padding;
    };

    static constexpr uint32_t most = 0x1000;

    uint8_t unknown1[8];
    Reason *reasons;
    uint16_t reasonCount;
    uint8_t unknown2[0x1a];
    uint32_t ownerCount;
    Owner *owners;
    uint8_t unknown3[8];
    uint8_t lock[8];

    [[nodiscard]] bool isGood() const {
        return ownerCount <= most &&
               (ownerCount == 0 ||
                memory::isReadable(reinterpret_cast<uintptr_t>(owners), sizeof(Owner) * ownerCount));
    }

    /* The place of an owner, or -1. */
    [[nodiscard]] int32_t find(uint32_t name) const {
        for (uint32_t i = 0; i < ownerCount; i++) {
            if (owners[i].name == name) {
                return static_cast<int32_t>(i);
            }
        }
        return -1;
    }

    void remove(int32_t owner) {
        const uint16_t reason = owners[owner].reason;
        if (reason >= reasonCount ||
            !memory::isReadable(reinterpret_cast<uintptr_t>(&reasons[reason]), sizeof(Reason))) {
            return;
        }
        reasons[reason].owners--;
        ownerCount--;
        for (auto i = static_cast<uint32_t>(owner); i < ownerCount; i++) {
            owners[i] = owners[i + 1];
        }
    }
};

static_assert(offsetof(HudList, reasonCount) == 0x10, "the list must match the game");
static_assert(offsetof(HudList, ownerCount) == 0x2c, "the list must match the game");
static_assert(offsetof(HudList, owners) == 0x30, "the list must match the game");
static_assert(offsetof(HudList, lock) == 0x40, "the list must match the game");
static_assert(sizeof(HudList::Owner) == 0xc, "the list must match the game");

constexpr const OffsetId *hudNeeds = needs<menu::addresses::hudReasons, menu::addresses::hudAddReason,
                                           addresses::lockEnter, addresses::lockLeave>;

/* Returns false when the game is not ready for it. */
bool keepHud(bool on) {
    constexpr uint32_t ourName = 0x4c505248; /* anything that nobody else uses */
    constexpr uint32_t showReason = 0x1e98871d;
    using Lock = void(void *lock);
    using AddReason = void(HudList * list, uint32_t owner, uint32_t reason, int32_t unused);
    const uintptr_t place = memory::readPointer(menu::addresses::hudReasons.get());
    if (!memory::isReadable(place, sizeof(HudList))) {
        return false;
    }
    auto *const list = reinterpret_cast<HudList *>(place);
    addresses::lockEnter.function<Lock>()(list->lock);
    const bool isGood = list->isGood();
    const int32_t own = isGood ? list->find(ourName) : -1;
    if (own >= 0 && !on) {
        list->remove(own);
    }
    addresses::lockLeave.function<Lock>()(list->lock);
    if (isGood && own < 0 && on) {
        menu::addresses::hudAddReason.function<AddReason>()(list, ourName, showReason, 0);
    }
    return isGood;
}

/* The game clears its list now and then. */
void updateHud() {
    constexpr uint32_t checkFrames = 30;
    if (!areKnown(hudNeeds)) {
        return;
    }
    if ((alwaysHud != isHudKept || (alwaysHud && isEvery(checkFrames))) && keepHud(alwaysHud)) {
        isHudKept = alwaysHud;
    }
}

/* --- How close the minimap is ---------------------------------------------------------------- */

constexpr uint32_t zooms[] = {0, 0x3589012a, 0x111bf7a4}; /* the game's own names for 60 and 30% */
static_assert(count(minimapZoomNames) == count(zooms) + 1, "one name for each zoom");
static_assert(count(minimapScales) == count(zooms), "one scale for each zoom");

constexpr int32_t unknownZoom = -1;
int32_t appliedZoom;

/* Missions may change it too, so it is set again and again, but only while it is not the normal one. */
void keepZoom() {
    constexpr uint32_t applyFrames = 30;
    if (!menu::natives::minimapZoom.isKnown()) {
        return;
    }
    if (isMinimapRound()) {
        appliedZoom = unknownZoom; /* the circle has changed the scale */
        return;
    }
    const bool isTime = minimapZoom != 0 && isEvery(applyFrames);
    if (minimapZoom != appliedZoom || isTime) {
        menu::natives::minimapZoom.call(zooms[minimapZoom]);
        appliedZoom = minimapZoom;
    }
}

/* --- The page -------------------------------------------------------------------------------- */

constexpr Setting settings[] = {
    {"hud_always", alwaysHud, false},
    {"minimap_zoom", minimapZoom, minimapZoomNames, 0},
};

constexpr Item items[] = {
    Toggle("Always show the HUD", alwaysHud)
        .needs(hudNeeds)
        .about("The minimap and the rest stay on the screen when the game would hide them."),
    minimapShapeItem,
    Choice("Minimap zoom", minimapZoom, minimapZoomNames)
        .needs(needs<menu::natives::minimapZoom>)
        .about("Far shows more of the map."),
    Toggle("Show the name of each area", showsAreaNames)
        .needs(needs<areaNamesNeeds>)
        .about("In large letters, when you get to another part of the map."),
};

} // namespace

void resetMinimap() {
    minimapShape = 0;
    minimapZoom = 0;
}

const Feature hudFeature = {
    .settings = settings,
    .init =
        [] {
            isHudKept = !alwaysHud; /* so the first frame sets it: an earlier menu may have left its reason there */
            appliedZoom = 0;
        },
    .frame =
        [] {
            updateHud();
            keepZoom();
        },
    .stop = resetMinimap,
    .switches = Switches::EndLooks,
};

const Page hudPage = {.title = "HUD and map", .items = items};
