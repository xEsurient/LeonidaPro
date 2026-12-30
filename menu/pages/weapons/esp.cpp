#include "weapons/esp.hpp"

#include "camera/camera.hpp"
#include "weapons/marks.hpp"

using namespace ol;

namespace {

bool isOn;

bool showsPeople; /* the boxes */
bool showsSkeletons;
bool showsHeads;
int32_t peopleNames;
bool showsHealth;
bool showsPeopleDistance;
bool showsLines;

bool showsVehicles; /* the boxes */
bool showsVehicleNames;
bool showsVehicleDistance;
bool showsRiders;

int32_t colour;
int32_t thickness; /* on the stage */

constexpr const char *nameNames[] = {"Off", "Kind", "Full name", nullptr};
constexpr int32_t kindOnly = 1;

constexpr const char *colourNames[] = {"By kind", "White", "Red", "Green", "Blue", "Yellow", "Pink", nullptr};
constexpr uint32_t colours[] = {0xF2F2F2, 0xFF4040, 0x40E060, 0x4090FF, 0xFFD040, 0xFF60C0};
static_assert(count(colourNames) == count(colours) + 2, "one name for each colour, after the first");

constexpr uint32_t kindColours[] = {
    0xF2F2F2, /* Person */
    0x40E060, /* Friend */
    0x4090FF, /* Police */
    0xFF9A30, /* Gang */
    0xFF4040, /* Enemy */
    0xFFD040, /* Animal */
    0xB0B8C4, /* Vehicle, while it is empty */
};
static_assert(count(kindColours) == static_cast<int32_t>(MarkKind::Vehicle) + 1, "one colour for each kind");
constexpr uint32_t drivenColour = 0x40D8E8;

/* --- What a mark takes ------------------------------------------------------------------------- */

/* The game has room for 400 bars and pictures of all scripts in a frame, and leaves out the rest. So the marks stop
 * before that: the farthest ones are left out first, then what is inside of the others. */
constexpr int32_t mostBars = 280;
constexpr int32_t barsForOthers = 80;
constexpr int32_t mostTexts = 8;
constexpr int32_t mostDetailed = 8;          /* people with a skeleton */
constexpr float leastHeight = 50.0F;         /* on the stage: a skeleton in less is only a blot */

constexpr int32_t outlineBars = 4;
constexpr int32_t meterBars = 2;

Drawing keptRoom[mostBars];
constinit KeptDrawings kept(keptRoom);

/* How many bars are left in this frame. */
class Room {
  public:
    void start() {
        const int32_t free = freeDrawings() - barsForOthers;
        left_ = free < mostBars ? free : mostBars;
    }

    bool take(int32_t bars) {
        if (bars > left_) {
            return false;
        }
        left_ -= bars;
        return true;
    }

  private:
    int32_t left_ = 0;
};

Room room;
Lens lens;
MarkList marks;
int32_t texts;
bool wasShown;

/* --- Where nothing is drawn -------------------------------------------------------------------- */

/* Bars are above the menu, so a mark that would touch it is left out. */
List<const ScreenBox> menuParts() {
    constexpr float edge = 16.0F; /* on the stage */
    static ScreenBox parts[2];
    int32_t used = 0;
    for (const Box &menu : menuBoxes()) {
        const Box box = menu.grown(edge);
        parts[used++] = {
            .left = box.x / stageWidth,
            .top = box.y / stageHeight,
            .right = box.right() / stageWidth,
            .bottom = box.bottom() / stageHeight,
        };
    }
    return {parts, used};
}

List<const ScreenBox> covered;

bool isCovered(const ScreenBox &box) {
    for (const ScreenBox &part : covered) {
        if (part.overlaps(box)) {
            return true;
        }
    }
    return false;
}

bool crossesMenu(const ScreenPoint &from, const ScreenPoint &to) {
    for (const ScreenBox &part : covered) {
        ScreenPoint start = from;
        ScreenPoint end = to;
        if (cutLine(start, end, part)) {
            return true;
        }
    }
    return false;
}

/* Loading screens and the pause menu need no question here, as `frame` does not run in them. */
bool canShow(const Player &player) {
    const bool isScene = menu::natives::gameCameraShown.isKnown() && !menu::natives::gameCameraShown.call<bool>();
    return !isScene && player && player.isAlive() && !Player::isTeleporting() && !isQuickWheelOpen() && !isTyping();
}

/* Says twice in the log what it takes on a console, and whether the lens fits its picture. */
class Report {
  public:
    void start() { startedAt_ = clockMicroseconds(); }

    void end(int32_t bars) {
        constexpr int32_t first = 300; /* frames */
        constexpr int32_t last = 3000;
        const auto passed = static_cast<int32_t>(clockMicroseconds() - startedAt_);
        if (frames_ >= last) {
            return;
        }
        frames_++;
        exact_ += lens.isExact() ? 1 : 0;
        time_ += passed;
        longest_ = passed > longest_ ? passed : longest_;
        mostBars_ = bars > mostBars_ ? bars : mostBars_;
        mostMarks_ = espCost.marked > mostMarks_ ? espCost.marked : mostMarks_;
        if (frames_ == first || frames_ == last) {
            char text[160];
            TextWriter(text)
                .append("esp: ", frames_, " frames, ", time_ / frames_, " us each, at most ")
                .append(longest_, " us, ", mostMarks_, " marks and ")
                .append(mostBars_, " bars; own sums in ", exact_);
            log(text);
        }
    }

  private:
    uint64_t startedAt_ = 0;
    int32_t frames_ = 0;
    int32_t exact_ = 0;
    int32_t time_ = 0; /* microseconds, like the others */
    int32_t longest_ = 0;
    int32_t mostBars_ = 0;
    int32_t mostMarks_ = 0;
};

Report report;

/* --- One mark ---------------------------------------------------------------------------------- */

/* A third as bright. */
uint32_t dimmed(uint32_t color) {
    uint32_t dark = 0;
    for (uint32_t shift = 0; shift < 24; shift += 8) {
        dark |= (((color >> shift) & 0xFFU) / 3U) << shift;
    }
    return dark;
}

uint32_t usualColourOf(const Mark &mark) {
    if (colour > 0) {
        return colours[colour - 1];
    }
    if (mark.isVehicle() && mark.riders > 0) {
        return drivenColour;
    }
    return kindColours[static_cast<int32_t>(mark.isAngry() ? MarkKind::Enemy : mark.kind)];
}

uint32_t colourOf(const Mark &mark) {
    const uint32_t color = usualColourOf(mark);
    return markRules.dimsHidden && mark.isHidden() ? dimmed(color) : color;
}

bool hasBones(const Mark &mark) {
    return !mark.isVehicle() && mark.kind != MarkKind::Animal && mark.skeleton.isKnown() &&
           (showsSkeletons || showsHeads);
}

void drawHealth(const ScreenBox &box, const Mark &mark) {
    constexpr uint32_t healthy = 0x40E060;
    constexpr uint32_t hurt = 0xFFD040;
    constexpr uint32_t dying = 0xFF4040;
    const float part =
        clamp(static_cast<float>(mark.health) / static_cast<float>(mark.mostHealth), 0.0F, 1.0F);
    drawMeter(box, part, part > 0.6F ? healthy : (part > 0.3F ? hurt : dying));
}

const char *nameFor(const Mark &mark) {
    const bool isAnimal = mark.kind == MarkKind::Animal; /* all of them are of one kind */
    if (mark.name != nullptr && (peopleNames != kindOnly || isAnimal)) {
        return mark.name;
    }
    return mark.isAngry() ? "Enemy" : mark.kindName;
}

void writeText(const ScreenBox &box, const Mark &mark, uint32_t color) {
    char text[96];
    TextWriter out(text);
    const char *gap = "";
    if (mark.isVehicle() && showsVehicleNames) {
        const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(mark.entity.model()));
        out.append(info ? nameOf(*info) : "Vehicle");
        gap = "  ";
    } else if (!mark.isVehicle() && peopleNames != 0) {
        out.append(nameFor(mark), mark.isAlive ? "" : " (dead)");
        gap = "  ";
    }
    if (mark.isVehicle() ? showsVehicleDistance : showsPeopleDistance) {
        out.append(gap, static_cast<int32_t>(mark.distance + 0.5F)).append(" m");
        gap = "  ";
    }
    if (mark.isVehicle() && showsRiders) {
        out.append(gap);
        if (mark.riders > 0) {
            out.append(mark.riders, " inside");
        } else {
            out.append("empty");
        }
    }
    if (text[0] != '\0' && writeBelow(box, text, color)) {
        texts++;
    }
}

bool findMarkBox(const Mark &mark, const SkeletonPicture *skeleton, ScreenBox &box) {
    if (skeleton != nullptr && skeleton->include(box)) {
        return true; /* it also fits people who sit, crouch or lie there */
    }
    box = {};
    return mark.isVehicle() || mark.kind == MarkKind::Animal
               ? findBox(lens, mark.pose, mark.bounds, box)
               : findPersonBox(lens, mark.pose.place, !mark.isAlive, box);
}

/* Returns false when it had no room. */
bool draw(const Mark &mark, int32_t &detailed) {
    const auto line = static_cast<float>(thickness);
    const uint32_t color = colourOf(mark);
    const float depth = lens.depthOf(mark.pose.place);
    const bool isDetailed = hasBones(mark) && detailed < mostDetailed && depth > 0.0F &&
                            lens.heightOf(1.9F, depth) * stageHeight > leastHeight;
    SkeletonPicture skeleton;
    if (isDetailed) {
        skeleton.find(lens, mark.entity, mark.skeleton, mark.pose, showsSkeletons);
    }
    ScreenBox box;
    if (!findMarkBox(mark, isDetailed && showsSkeletons ? &skeleton : nullptr, box) || !box.overlaps(wholeScreen) || isCovered(box) ||
        box.right - box.left > 1.5F) {
        return true;
    }
    const bool hasBox = mark.isVehicle() ? showsVehicles : showsPeople;
    const bool hasMeter = !mark.isVehicle() && showsHealth && mark.mostHealth > 0 && mark.isAlive;
    const ScreenPoint from = {.x = 0.5F, .y = 1.0F};
    const ScreenPoint to = {.x = (box.left + box.right) * 0.5F, .y = box.bottom};
    const bool hasLine = !mark.isVehicle() && showsLines && !crossesMenu(from, to);
    if (!room.take((hasBox ? outlineBars : 0) + (hasMeter ? meterBars : 0) + (hasLine ? 1 : 0))) {
        return false;
    }
    if (hasBox) {
        drawOutline(box, color, line);
    }
    if (hasMeter) {
        drawHealth(box, mark);
    }
    if (hasLine) {
        drawLine(from, to, color, line * 0.5F);
    }
    if (isDetailed) {
        detailed++;
        if (showsSkeletons && room.take(SkeletonPicture::lines)) {
            skeleton.draw(color, line);
        }
        if (showsHeads && room.take(SkeletonPicture::mostHeadLines)) {
            skeleton.drawHead(lens, color, line);
        }
    }
    if (texts < mostTexts) {
        writeText(box, mark, color);
    }
    return true;
}

/* --- Every frame ------------------------------------------------------------------------------- */

bool showsAnyPeople() {
    return showsPeople || showsSkeletons || showsHeads || peopleNames != 0 || showsHealth || showsPeopleDistance ||
           showsLines;
}

bool showsAnyVehicles() {
    return showsVehicles || showsVehicleNames || showsVehicleDistance || showsRiders;
}

void hide() {
    if (wasShown) {
        kept.clear();
        marks.clear();
        wasShown = false;
    }
}

void frame() {
    if (!isOn || !(showsAnyPeople() || showsAnyVehicles())) {
        hide();
        return;
    }
    report.start();
    const Player player = Player::current();
    if (!canShow(player) || !lens.update()) {
        hide();
        return;
    }
    wasShown = true;
    markRules.people = showsAnyPeople();
    markRules.vehicles = showsAnyVehicles();
    markRules.skeletons = (showsSkeletons || showsHeads) && areKnown(needs<skeletonNeeds>);
    markRules.health = showsHealth;
    marks.update(lens, isFlyingCamera() ? lens.camera() : objectPosition(player.object()), frameSeconds());

    const int32_t free = freeDrawings();
    kept.begin();
    room.start();
    covered = menuParts();
    texts = 0;
    espCost = {};
    int32_t detailed = 0;
    for (const Mark &mark : marks.all()) {
        if (!mark.isWanted()) {
            continue;
        }
        if (espCost.marked == markRules.most || !draw(mark, detailed)) {
            espCost.leftOut++;
            continue;
        }
        espCost.marked++;
    }
    kept.end();
    report.end(free - freeDrawings());
}

/* With nothing chosen, the main switch alone would show nothing. */
void chooseSomething() {
    if (isOn && !showsAnyPeople() && !showsAnyVehicles()) {
        showsPeople = true;
        showHelp("Boxes around people are on. Choose more in Weapons, ESP.");
    }
}

/* --- The page ---------------------------------------------------------------------------------- */

constexpr IntRange reachRange = {.min = 25, .max = 300, .step = 25, .initial = 100};
constexpr IntRange mostRange = {.min = 4, .max = MarkList::most, .step = 4, .initial = 16};
constexpr IntRange thicknessRange = {.min = 2, .max = 12, .step = 1, .initial = 4};

constexpr Setting settings[] = {
    {"esp", isOn, false},
    {"esp_people", showsPeople, false},
    {"esp_skeletons", showsSkeletons, false},
    {"esp_heads", showsHeads, false},
    {"esp_names", peopleNames, nameNames, 0},
    {"esp_health", showsHealth, false},
    {"esp_distance", showsPeopleDistance, false},
    {"esp_lines", showsLines, false},
    {"esp_animals", markRules.animals, false},
    {"esp_dead", markRules.dead, false},
    {"esp_in_vehicles", markRules.inVehicles, false},
    {"esp_vehicles", showsVehicles, false},
    {"esp_vehicle_names", showsVehicleNames, false},
    {"esp_vehicle_distance", showsVehicleDistance, false},
    {"esp_vehicle_riders", showsRiders, false},
    {"esp_only_seen", markRules.onlySeen, false},
    {"esp_range", markRules.reach, reachRange},
    {"esp_most", markRules.most, mostRange},
    {"esp_colour", colour, colourNames, 0},
    {"esp_thickness", thickness, thicknessRange},
    {"esp_dim_hidden", markRules.dimsHidden, false},
};

constexpr const OffsetId *espNeeds = needs<markNeeds, drawingNeeds>;

constexpr Item items[] = {
    Toggle("ESP", isOn)
        .icon(icons::crosshair)
        .needs(espNeeds)
        .onChange(chooseSomething)
        .about("Marks people and vehicles, also behind walls. Choose below what it shows."),
    Section("People"),
    Toggle("Boxes around people", showsPeople).needs(espNeeds),
    Toggle("Skeletons", showsSkeletons)
        .needs(needs<markNeeds, drawingNeeds, skeletonNeeds>)
        .about("For the 8 nearest people. Not for animals."),
    Toggle("Circles around heads", showsHeads)
        .needs(needs<markNeeds, drawingNeeds, skeletonNeeds>)
        .about("For the 8 nearest people. Not for animals."),
    Choice("Names of people", peopleNames, nameNames)
        .needs(espNeeds)
        .about("Kind: police, gang, civilian, enemy. For the 8 nearest marks."),
    Toggle("Health bars", showsHealth).needs(needs<markNeeds, drawingNeeds, natives::pedMaxHealth>),
    Toggle("Distance to people", showsPeopleDistance).needs(espNeeds).about("For the 8 nearest marks."),
    Toggle("Lines to people", showsLines).needs(espNeeds).about("From the bottom of the screen."),
    Toggle("Mark animals too", markRules.animals).needs(espNeeds),
    Toggle("Mark the dead too", markRules.dead).needs(espNeeds),
    Toggle("Mark people in vehicles too", markRules.inVehicles).needs(espNeeds),
    Section("Vehicles"),
    Toggle("Boxes around vehicles", showsVehicles).needs(espNeeds).about("Not around your own."),
    Toggle("Names of vehicles", showsVehicleNames).needs(espNeeds).about("For the 8 nearest marks."),
    Toggle("Distance to vehicles", showsVehicleDistance).needs(espNeeds).about("For the 8 nearest marks."),
    Toggle("Whether someone is inside", showsRiders)
        .needs(needs<markNeeds, drawingNeeds, Vehicle::seatNeeds>)
        .about("How many people sit in it. For the 8 nearest marks."),
    Section("Which ones, and how"),
    Toggle("Only what is in view", markRules.onlySeen)
        .needs(needs<markNeeds, drawingNeeds, rayNeeds>)
        .about("Nothing behind walls."),
    Toggle("Darker behind walls", markRules.dimsHidden)
        .needs(needs<markNeeds, drawingNeeds, rayNeeds>)
        .about("Bright marks can be seen, dark ones are behind something."),
    Number("Range of the ESP (m)", markRules.reach, reachRange).needs(espNeeds),
    Number("How many marks at once", markRules.most, mostRange)
        .needs(espNeeds)
        .about("The nearest ones. The game can only draw so much, so with everything on it may be fewer."),
    Choice("Colour of the marks", colour, colourNames)
        .needs(espNeeds)
        .about("By kind: red enemies, orange gangs, blue police, green friends, yellow animals."),
    Number("Thickness of the lines", thickness, thicknessRange).needs(espNeeds),
};

/* Everybody is gone with the old world. Nothing is asked here. */
constexpr Events events = {.playEnded = hide};

} // namespace

EspCost espCost;

void stopEsp() {
    isOn = false;
}

const Feature espFeature = {
    .settings = settings,
    .init =
        [] {
            wasShown = true;
            hide();
            report = {};
        },
    .frame = frame,
    .events = &events,
    .render = [] { kept.restore(); },
    .stop = stopEsp,
    .switches = Switches::Stay, /* what it shows stays chosen */
    .clear = stopEsp,
};

const Page espPage = {.title = "ESP", .items = items};
