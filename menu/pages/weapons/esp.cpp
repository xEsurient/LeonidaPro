#include "weapons/esp.hpp"

#include "camera/camera.hpp"
#include "common/glow.hpp"
#include "misc/frame_rate.hpp"
#include "weapons/marks.hpp"
#include "weapons/steady.hpp"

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
int32_t style;     /* of the boxes */

/* The game draws a glow itself, so it takes no bars. */
constexpr const char *styleNames[] = {"Boxes", "Glow (lighter)", "Glow, only behind walls", nullptr};
constexpr int32_t boxStyle = 0;
constexpr int32_t hiddenGlow = 2;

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
constexpr int32_t mostBars = 260;
constexpr int32_t barsForOthers = 80;
constexpr float leastHeight = 50.0F; /* on the stage: a skeleton in less is only a blot */

constexpr int32_t outlineBars = 4;

/* Each bar is a drawing of its own for the game (Xbox 0x29e3220), and each text is made anew in every frame. */
struct Limits {
    int32_t bars;
    int32_t texts;
    int32_t detailed; /* people with a skeleton */
};
constexpr Limits limits[] = {{mostBars, 8, 8}, {150, 6, 6}, {100, 4, 4}, {60, 3, 2}};

/* Takes less while the game is too slow, but only as long as that helps: often something else is the reason. */
class Pace {
  public:
    [[nodiscard]] const Limits &now() const { return limits[level_]; }

    /* Once in each frame, with what was drawn in the last one. */
    void update(int32_t bars, int32_t texts) {
        constexpr uint64_t gap = 200'000; /* microseconds: a pause and no frame */
        constexpr int32_t window = 90;    /* frames */
        const uint64_t time = clockMicroseconds();
        const uint64_t took = time - last_;
        last_ = time;
        if (took > gap) {
            restart(level_);
            return;
        }
        const uint64_t slow = 1'050'000U / static_cast<uint32_t>(frameRateLimit()); /* 5 percent too long: 35 ms at 30 FPS */
        slowFrames_ += took > slow ? 1 : 0;
        bars_ = bars > bars_ ? bars : bars_;
        texts_ = texts > texts_ ? texts : texts_;
        if (++frames_ >= window) {
            judge(slowFrames_ * 100 / frames_);
            restart(level_);
        }
    }

  private:
    void restart(int32_t level) {
        level_ = level;
        frames_ = slowFrames_ = bars_ = texts_ = 0;
    }

    /* The next one that would take away something, or this one. */
    [[nodiscard]] int32_t nextLevel() const {
        for (int32_t i = level_ + 1; i < count(limits); i++) {
            if (limits[i].bars < bars_ || limits[i].texts < texts_) {
                return i;
            }
        }
        return level_;
    }

    void judge(int32_t slowShare) {
        constexpr int32_t tooSlow = 20; /* percent of the frames */
        constexpr int32_t fine = 4;
        constexpr int32_t longestRest = 160; /* windows, of 3 seconds at 30 FPS */
        rest_ -= rest_ > 0 ? 1 : 0;
        if (isTrying_) {
            isTrying_ = false;
            if (slowShare * 10 > before_ * 6) {
                level_ = levelBefore_; /* it was something else */
                rest_ = nextRest_;
                nextRest_ = nextRest_ < longestRest ? nextRest_ * 2 : longestRest;
                return;
            }
        }
        fineWindows_ = slowShare <= fine ? fineWindows_ + 1 : 0;
        if (slowShare >= tooSlow && rest_ == 0 && nextLevel() != level_) {
            before_ = slowShare;
            levelBefore_ = level_;
            level_ = nextLevel();
            isTrying_ = true;
        } else if (level_ > 0 && fineWindows_ >= fineNeeded_) {
            level_--;
            fineWindows_ = 0;
            fineNeeded_ = fineNeeded_ < longestRest ? fineNeeded_ * 2 : longestRest; /* or it would go back and forth */
        }
    }

    uint64_t last_ = 0;
    int32_t level_ = 0;
    int32_t frames_ = 0;
    int32_t slowFrames_ = 0;
    int32_t bars_ = 0; /* the most of them in a frame */
    int32_t texts_ = 0;
    bool isTrying_ = false;
    int32_t before_ = 0; /* how many were slow, before the try */
    int32_t levelBefore_ = 0;
    int32_t rest_ = 0; /* windows without a try */
    int32_t nextRest_ = 20;
    int32_t fineWindows_ = 0;
    int32_t fineNeeded_ = 10;
};

Drawing keptRoom[mostBars];
constinit KeptDrawings kept(keptRoom);

Pace pace;

/* How many bars are left in this frame. */
class Room {
  public:
    void start() {
        const int32_t free = freeDrawings() - barsForOthers;
        const int32_t most = pace.now().bars;
        left_ = free < most ? free : most;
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
Glow glow;
Lens lens;
MarkList marks;
int32_t texts;
bool canGlow; /* in this frame */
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
        espUse.add(espCost, texts, passed);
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

float healthOf(const Mark &mark) {
    return clamp(static_cast<float>(mark.health) / static_cast<float>(mark.mostHealth), 0.0F, 1.0F);
}

void drawHealth(const ScreenBox &box, const Mark &mark) {
    constexpr uint32_t healthy = 0x40E060;
    constexpr uint32_t hurt = 0xFFD040;
    constexpr uint32_t dying = 0xFF4040;
    const float part = healthOf(mark);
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

/* Whether they may be in the picture. The bones of somebody beside it would take 15 natives for nothing. */
bool isInPicture(const Mark &mark) {
    constexpr ScreenBox nearly = {.left = -0.05F, .top = -0.1F, .right = 1.05F, .bottom = 1.1F};
    ScreenBox box;
    return findPersonBox(lens, mark.pose.place, true, box) && box.overlaps(nearly);
}

/* Returns false when it had no room. */
bool draw(const Mark &mark, int32_t &detailed) {
    const auto line = static_cast<float>(thickness);
    const uint32_t color = colourOf(mark);
    /* Whoever cannot shine now gets a box: the game takes only four colours at once. */
    const bool isFramed = mark.isVehicle() ? showsVehicles : showsPeople;
    const bool isGlowing = isFramed && canGlow && glow.show(mark.entity, usualColourOf(mark), style == hiddenGlow);
    espCost.glowing += isGlowing ? 1 : 0;
    const float depth = lens.depthOf(mark.pose.place);
    const bool isDetailed = hasBones(mark) && detailed < pace.now().detailed && depth > 0.0F &&
                            lens.heightOf(1.9F, depth) * stageHeight > leastHeight && isInPicture(mark);
    SkeletonPicture skeleton;
    if (isDetailed) {
        skeleton.find(lens, mark.entity, mark.skeleton, mark.pose, showsSkeletons);
    }
    ScreenBox box;
    if (!findMarkBox(mark, isDetailed && showsSkeletons ? &skeleton : nullptr, box) || !box.overlaps(wholeScreen) || isCovered(box) ||
        box.right - box.left > 1.5F) {
        return true;
    }
    const bool hasBox = isFramed && !isGlowing;
    const bool hasMeter = !mark.isVehicle() && showsHealth && mark.mostHealth > 0 && mark.isAlive;
    const ScreenPoint from = steady::lineStart;
    const ScreenPoint to = {.x = (box.left + box.right) * 0.5F, .y = box.bottom};
    const bool hasLine = !mark.isVehicle() && showsLines && !crossesMenu(from, to);
    if (!room.take((hasBox ? outlineBars : 0) + (hasMeter ? meterBars(healthOf(mark)) : 0) + (hasLine ? 1 : 0))) {
        return false;
    }
    steady::Piece piece = {.object = mark.object, .place = mark.pose.place, .box = box, .first = kept.drawn()};
    if (hasBox) {
        drawOutline(box, color, line);
    }
    if (hasMeter) {
        drawHealth(box, mark);
    }
    if (hasLine) {
        const int32_t before = kept.drawn();
        drawLine(from, to, color, line * 0.5F);
        piece.line = kept.drawn() > before ? before : -1;
    }
    if (isDetailed) {
        detailed++;
        if (showsSkeletons && room.take(skeleton.findLines(line))) {
            skeleton.draw(color, line);
        }
        if (showsHeads && room.take(skeleton.headLines(lens))) {
            skeleton.drawHead(lens, color, line);
        }
    }
    steady::add(piece);
    if (texts < pace.now().texts) {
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
        steady::forget();
        kept.clear();
        marks.clear();
        wasShown = false;
    }
}

void frame() {
    if (!isOn || !(showsAnyPeople() || showsAnyVehicles())) {
        hide();
        steady::stop();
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
    markRules.skeletons = (showsSkeletons || showsHeads) && areKnown(needs<skeletonNeeds>) ? limits[0].detailed : 0;
    markRules.health = showsHealth;
    marks.update(lens, isFlyingCamera() ? lens.camera() : objectPosition(player.object()), frameSeconds());

    pace.update(espCost.bars, texts);
    canGlow = style != boxStyle && areKnown(needs<glowNeeds>);
    const int32_t free = freeDrawings();
    covered = menuParts();
    if (!steady::begin(lens, kept, covered, static_cast<float>(thickness))) {
        return;
    }
    kept.begin();
    room.start();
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
    steady::end();
    espCost.bars = free - freeDrawings();
    report.end(espCost.bars);
}

/* With nothing chosen, the main switch alone would show nothing. */
void chooseSomething() {
    if (isOn && !showsAnyPeople() && !showsAnyVehicles()) {
        showsPeople = true;
        showHelp("Boxes around people are on. Choose more in Weapons, ESP.");
    }
}

void chooseWhoGlows() {
    if (style != boxStyle && !showsPeople && !showsVehicles) {
        showsPeople = true;
        showHelp("People shine now. Vehicles do so with Boxes around vehicles.");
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
    {"esp_style", style, styleNames, boxStyle},
};

constexpr const OffsetId *espNeeds = needs<markNeeds, drawingNeeds>;

constexpr Item items[] = {
    Toggle("ESP", isOn)
        .icon(icons::crosshair)
        .needs(espNeeds)
        .onChange(chooseSomething)
        .about("Marks people and vehicles, also behind walls. Choose below what it shows."),
    Choice("Style of the boxes", style, styleNames)
        .needs(needs<markNeeds, drawingNeeds, glowNeeds>)
        .onChange(chooseWhoGlows)
        .about("Glow: whoever would get a box shines, drawn by the game itself. In 4 colours at once, the rest get boxes. It rests while you use Focus."),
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
        .about("The nearest ones. With everything on it may be fewer, and also for a while when the game gets slow."),
    Choice("Colour of the marks", colour, colourNames)
        .needs(espNeeds)
        .about("By kind: red enemies, orange gangs, blue police, green friends, yellow animals."),
    Number("Thickness of the lines", thickness, thicknessRange).needs(espNeeds),
};

/* Everybody is gone with the old world. Nothing is asked here. */
constexpr Events events = {.playEnded = [] {
    hide();
    steady::stop();
    glow.forgetEntities();
}};

} // namespace

EspCost espCost;
EspUse espUse;

void stopEsp() {
    isOn = false;
}

int32_t espLook() {
    if (!isOn) {
        return 0;
    }
    const bool shown[] = {showsPeople,       showsSkeletons,      showsHeads,           peopleNames != 0,
                          showsHealth,       showsPeopleDistance, showsLines,           showsVehicles,
                          showsVehicleNames, showsRiders,         showsVehicleDistance, markRules.animals,
                          markRules.dead,    markRules.inVehicles};
    int32_t look = 1 + style;
    for (const bool is : shown) {
        look = (look * 2) + (is ? 1 : 0);
    }
    return look;
}

const char *espStyle() {
    return styleNames[style];
}

const Feature espFeature = {
    .settings = settings,
    .init =
        [] {
            wasShown = true;
            hide();
            steady::reset();
            report = {};
            pace = {};
            glow = {};
            espCost = {};
        },
    .background = [] { glow.update(); }, /* also in a loading screen, to give the effect back */
    .frame = frame,
    .events = &events,
    .render = [] { kept.restore(); },
    .isBusy = [] { return !glow.isGone(); },
    .stop = stopEsp,
    .switches = Switches::Stay, /* what it shows stays chosen */
    .clear = stopEsp,
};

const Page espPage = {.title = "ESP", .items = items};
