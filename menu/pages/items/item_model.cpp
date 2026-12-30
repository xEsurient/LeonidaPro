#include "items/item_model.hpp"

#include "common/common.hpp"
#include "common/lens.hpp"
#include "items/items.hpp"

using namespace ol;

namespace {

/* --- Pictures -------------------------------------------------------------------------------------- */

struct SameThing {
    uint32_t item;
    uint32_t other;
};

/* The game names a picture for each of the first four, but it only has COMMODITY_CASH_STACK_001. */
constexpr uint32_t bills = 0x38aa25df;
constexpr SameThing sameThings[] = {
    {.item = 0xfaef2a6a, .other = bills},      /* Marked Bills, COMMODITY_CASH_STACK_005 */
    {.item = 0x4d394efd, .other = bills},      /* _004 */
    {.item = 0x0e75d177, .other = bills},      /* _003 */
    {.item = 0x20b875fc, .other = bills},      /* _002 */
    {.item = 0x661b9048, .other = bills},      /* Cash Stacks, COMMODITY_CASH_STACK */
    {.item = 0x86c4f67d, .other = 0xe60d02f5}, /* Coke Baggie: Cocaine */
    {.item = 0xb705af17, .other = 0xc7e59bac}, /* Gems, VALUABLE_GEMSTONES: COMMODITY_BOX_GEMSTONES_001 */
};

/* Models that the game's list of items names, but that are not in the game. */
constexpr uint64_t missingModels[] = {
    0x63e67ef163119dee, /* Energy Bar and Granola Bar */
};

/* --- The row ---------------------------------------------------------------------------------------- */

const void *lastRow;
uint64_t rowModel; /* 0 for none */
uint32_t rowSince;
bool isRowDone; /* it is there, or it did not work */

bool isItem(const CatalogEntry *entry) {
    for (const CatalogGroup &group : itemGroups) {
        if (entry >= group.entries.begin() && entry < group.entries.end()) {
            return true;
        }
    }
    return false;
}

uint64_t modelOf(const CatalogEntry *entry) {
    if (!isItem(entry)) {
        return 0; /* anything else, which is only compared */
    }
    const auto item = static_cast<ItemId>(entry->id);
    const uint64_t model = itemPicture(item).name == 0 ? ol::modelOf(item) : 0;
    for (const uint64_t missing : missingModels) {
        if (model == missing) {
            return 0;
        }
    }
    return model;
}

/* To look it up takes a while, so only when the player is on another row. */
void readRow() {
    const Item *const item = selectedItem();
    const bool isWanted = item != nullptr && item->kind() == ItemKind::Action && config.theme.showsPictures;
    const void *const now = isWanted && areKnown(needs<itemModelNeeds>) ? item->target() : nullptr;
    if (now == lastRow) {
        return;
    }
    lastRow = now;
    rowModel = modelOf(static_cast<const CatalogEntry *>(now));
    rowSince = pacedFrames();
    isRowDone = false;
}

/* --- The object ------------------------------------------------------------------------------------- */

Entity shown;
uint64_t shownModel;
bool isComing;
bool isLeftBehind; /* by a loading screen: it goes in the first frame of play */
Vec3 facing;
Lens lens;

/* Where the card with the picture would be, from 0 to 1. */
ScreenPoint placeBesideMenu() {
    constexpr float away = 420.0F; /* on the stage, from the menu to the middle of it */
    constexpr float below = 330.0F;
    const List<const Box> boxes = menuBoxes();
    if (boxes.size() == 0) {
        return {.x = 0.5F, .y = 0.5F};
    }
    const Box &menu = boxes[0];
    const float right = menu.x + menu.width + away;
    const float x = right + away < stageWidth ? right : menu.x - away;
    return {.x = x / stageWidth, .y = (menu.y + below) / stageHeight};
}

float smaller(float a, float b) {
    return a < b ? a : b;
}

float larger(float a, float b) {
    return a > b ? a : b;
}

/* Turns a little further each time. */
void turn() {
    constexpr float cosine = 0.99955F; /* of 1.7 degrees */
    constexpr float sine = 0.03F;
    if (hasPaceAdvanced()) {
        facing = Vec3{.x = (facing.x * cosine) - (facing.y * sine), .y = (facing.x * sine) + (facing.y * cosine)}.normalized();
    }
}

/* So near that it is as large as a picture, but never inside of the camera or behind the player. */
bool findPlace(const Bounds &bounds, Vec3 &place) {
    constexpr float height = 0.2F; /* of the screen */
    constexpr float nearest = 0.4F; /* metres */
    constexpr float farthest = 2.0F;
    constexpr float step = 0.05F;
    if (!lens.update()) {
        return false;
    }
    const float size = bounds ? (bounds.max - bounds.min).length() : 0.2F;
    const float depth = larger(nearest, smaller(farthest, lens.heightOf(size, 1.0F) / height));
    const Vec3 forward = cameraForward();
    const Vec3 right = crossOf(forward, {.z = 1.0F}).normalized();
    const Vec3 up = crossOf(right, forward);
    const Vec3 middle = lens.camera() + (forward * depth);
    /* At one depth, the picture is a plane: two steps in it say how far to go. */
    ScreenPoint from;
    ScreenPoint aside;
    ScreenPoint above;
    if (!lens.work(middle, from) || !lens.work(middle + (right * step), aside) || !lens.work(middle + (up * step), above)) {
        return false;
    }
    const float perStep = aside.x - from.x;
    const float perStepUp = above.y - from.y;
    if (perStep == 0.0F || perStepUp == 0.0F) {
        return false; /* it looks straight up or down */
    }
    const ScreenPoint wanted = placeBesideMenu();
    place = middle + (right * (step * (wanted.x - from.x) / perStep)) + (up * (step * (wanted.y - from.y) / perStepUp));
    /* The place of an object is not always its middle. */
    const Vec3 centre = (bounds.min + bounds.max) * 0.5F;
    const Vec3 side = {.x = facing.y, .y = -facing.x};
    place = place - (side * centre.x) - (facing * centre.y) - Vec3{.z = centre.z};
    return true;
}

/* What the game makes of a new object can come some frames after it, and would be solid. */
void makePassable() {
    menu::natives::entityCollision.call(shown, false, 0, 1);
}

void follow() {
    constexpr uint32_t often = 15;
    turn();
    Vec3 place;
    if (findPlace(propBounds(shown), place)) {
        shown.setPosition(place);
        shown.turnTo(facing);
    }
    if (isEvery(often)) {
        makePassable();
    }
}

void takeAway() {
    if (shown) {
        (void)shown.remove();
    }
    shown = {};
    shownModel = 0;
}

void appeared(const Entity &prop) {
    isComing = false;
    if (!prop) {
        isRowDone = isRowDone || rowModel == shownModel; /* the game does not have it */
        shownModel = 0;
        return;
    }
    shown = prop;
    if (rowModel != shownModel || isRowDone) {
        takeAway(); /* they are on another row by now */
        return;
    }
    isRowDone = true;
    shown.setFrozen(true);
    makePassable();
    follow();
}

void start() {
    constexpr uint32_t rest = 10; /* paced frames */
    if (rowModel == 0 || isRowDone || isComing || pacedFrames() - rowSince < rest) {
        return;
    }
    facing = Vec3{.x = 1.0F};
    Vec3 place;
    const ScriptScope script;
    if (!script || !findPlace({}, place)) {
        return;
    }
    if (requestProp({.model = rowModel, .position = place, .forward = facing}, appeared)) { /* or later: something else loads */
        isComing = true;
        shownModel = rowModel;
    }
}

void frame() {
    if (isLeftBehind) {
        isLeftBehind = false;
        takeAway();
    }
    readRow();
    if (!isComing && shownModel != 0 && (rowModel != shownModel || !shown)) {
        takeAway();
    }
    if (shown) {
        follow();
    } else {
        start();
    }
}

void forget() {
    shown = {};
    shownModel = 0;
    isComing = isLeftBehind = isRowDone = false;
    lastRow = nullptr;
    rowModel = 0;
}

/* A request for an object is gone after a loading screen, too. */
constexpr Events events = {.playEnded = [] {
    isLeftBehind = !isComing && shownModel != 0;
    isComing = false;
    lastRow = nullptr;
    rowModel = 0;
}};

} // namespace

Texture itemPicture(ItemId item) {
    const Texture own = pictureOf(item);
    if (own.name != 0) {
        return own;
    }
    for (const SameThing &same : sameThings) {
        if (same.item == static_cast<uint32_t>(item)) {
            return pictureOf(static_cast<ItemId>(same.other));
        }
    }
    return own;
}

const Feature itemModelFeature = {.init = forget,
                                  .frame = frame,
                                  .events = &events,
                                  .isBusy = [] { return isComing || shownModel != 0; },
                                  .stop =
                                      [] {
                                          isRowDone = true;
                                          if (!isComing) {
                                              takeAway();
                                          }
                                      }};
