#include "vehicle/speedometer.hpp"

#include "vehicle/engine_data.hpp"
#include "vehicle/handling.hpp"
#include "vehicle/nitro.hpp"

#include "ol/gfx.hpp"

using namespace ol;

/* The instruments are drawn by the game's own user interface, as the menu is. The tick works out what they show, and the render
 * thread draws it. Nothing is shown that the game does not tell: without the engine, the instrument follows the speed. */

Speedometer speedometer;

namespace {

using Style = Speedometer::Style;
using gfx::Point;

/* --- What is shown ----------------------------------------------------------------------------- */

/* All speeds are in the unit that the player chose. */
struct Reading {
    Style style = Style::Simple;
    bool hasRevs = false;
    bool hasGear = false;
    bool hasNitro = false;
    float speed = 0.0F;
    float part = 0.0F;  /* of the whole instrument, from 0 to 1: the engine, or else the speed */
    float end = 0.0F;   /* what the whole instrument stands for: revs a minute, or else a speed */
    float nitro = 0.0F; /* the same for the tank */
    int32_t gear = 0;   /* as in Dashboard */
    int32_t number = 0; /* the speed, without the last digit going back and forth */
    int32_t unit = 0;
    float x = 0.0F; /* on the stage */
    float y = 0.0F;
    float size = 1.0F;
    uint32_t left = 0; /* the colours */
    uint32_t right = 0;
    uint32_t frame = 0;
    uint64_t time = 0;
};

/* The tick writes one of them while the render thread reads the other. */
Reading readings[2];
int32_t latest;

void publish(const Reading &reading) {
    const int32_t next = 1 - __atomic_load_n(&latest, __ATOMIC_RELAXED);
    readings[next] = reading;
    __atomic_store_n(&latest, next, __ATOMIC_RELEASE);
}

/* Not in a loading screen, a pause or a scene, where nothing new comes. */
bool isFresh(const Reading &reading) {
    constexpr uint32_t mostFrames = 2;
    constexpr uint64_t longestFrame = 300'000; /* microseconds */
    return reading.style != Style::Simple && frameNumber() - reading.frame <= mostFrames &&
           clockMicroseconds() - reading.time <= longestFrame;
}

/* --- Measuring --------------------------------------------------------------------------------- */

constexpr float toUnit[] = {3.6F, 2.23694F};

/* From here on the instrument has its second colour. The game only tells how fast an engine can go, not where its dashboard has
 * the red part, so this is about where that starts in most cars. */
constexpr float hotPart = 0.85F;

/* What the instrument ends with when it follows the speed: a round number that is not below the top speed. */
float roundScale(float speed) {
    constexpr float least = 80.0F;
    constexpr float step = 40.0F;
    const auto steps = static_cast<int32_t>((speed + step - 1.0F) / step);
    const float scale = static_cast<float>(steps) * step;
    return scale > least ? scale : least;
}

/* Goes the way to `now` in about this time, in seconds. */
float ease(float shown, float now, float seconds, float time) {
    return shown + ((now - shown) * clamp(seconds / time, 0.0F, 1.0F));
}

/* What the engine shows goes to the log now and then, to see on a console that it is right. */
uint64_t noted;
int32_t notes;

/* For the vehicle that the player is in, in metres and seconds. */
class Drive {
  public:
    void update(const Vehicle &vehicle, int32_t unit) {
        const bool isNew = vehicle != vehicle_ || frameNumber() - frame_ > longestGap;
        const float now = vehicle.speed();
        if (vehicle != vehicle_) {
            *this = {};
            vehicle_ = vehicle;
        }
        frame_ = frameNumber();
        const float seconds = isNew ? 1.0F : clamp(frameSeconds(), 0.0F, 0.1F);
        speed_ = ease(speed_, now, seconds, speedTime);
        fastest_ = speed_ > fastest_ ? speed_ : fastest_;
        /* The parts and the handling page change it, and the first time it may not be there yet. */
        if (age_ % framesBetween == 0) {
            top_ = topSpeedOf(vehicle);
        }
        const float shown = speed_ * toUnit[unit];
        const float difference = shown - static_cast<float>(number_);
        if (unit != unit_ || difference >= 1.0F || difference < -0.3F) {
            number_ = static_cast<int32_t>(shown);
        }
        unit_ = unit;
        updateEngine(vehicle, now, seconds);
        updateNitro(vehicle, seconds);
        age_++;
    }

    void write(Reading &reading) const {
        constexpr float usual = 66.0F; /* where the game tells no top speed: 240 km/h, 150 mph */
        const float factor = toUnit[unit_];
        const float top = top_ > 0.0F ? top_ : usual;
        reading.unit = unit_;
        reading.number = number_;
        reading.hasRevs = board_.hasRevs;
        reading.hasGear = board_.hasGear;
        reading.gear = board_.gear;
        reading.hasNitro = hasNitro_;
        reading.nitro = nitro_;
        reading.end = board_.hasRevs ? board_.most : roundScale((fastest_ > top ? fastest_ : top) * factor);
        reading.part = clamp(board_.hasRevs ? revs_ : speed_ * factor / reading.end, 0.0F, 1.0F);
    }

  private:
    static constexpr uint32_t longestGap = 30; /* frames */
    static constexpr uint32_t framesBetween = 60;
    static constexpr float speedTime = 0.08F; /* seconds */
    static constexpr float revsTime = 0.05F;

    void updateEngine(const Vehicle &vehicle, float speed, float seconds) {
        const bool hadRevs = board_.hasRevs;
        board_ = dashboardOf(vehicle, speed);
        const float now = board_.hasRevs ? board_.revs / board_.most : 0.0F;
        revs_ = hadRevs ? ease(revs_, now, seconds, revsTime) : now;
        note(speed);
    }

    void updateNitro(const Vehicle &vehicle, float seconds) {
        constexpr uint32_t framesBetweenLooks = 4;
        if (age_ % framesBetweenLooks == 0) {
            const bool hadNitro = hasNitro_;
            hasNitro_ = nitro::readLevel(vehicle, level_);
            nitro_ = hadNitro ? nitro_ : level_;
        }
        nitro_ = ease(nitro_, level_, seconds, 0.15F);
    }

    void note(float speed) const {
        constexpr uint64_t between = 5'000'000; /* microseconds */
        constexpr int32_t most = 100;
        if (notes >= most || clockMicroseconds() - noted < between) {
            return;
        }
        noted = clockMicroseconds();
        notes++;
        char text[120];
        TextWriter out(text);
        out.append("dash: ");
        if (board_.hasRevs) {
            out.append(static_cast<int32_t>(board_.revs + 0.5F), " of ", static_cast<int32_t>(board_.most + 0.5F), " revs, ");
            if (board_.isElectric) { /* to see how well both fit */
                out.append("the game says ", static_cast<int32_t>(board_.told + 0.5F), ", ");
            }
        } else {
            out.append("no revs, ");
        }
        if (board_.isElectric) {
            out.append("electric, gear ", board_.gear == Dashboard::reverse ? "R, " : "D, ");
        } else if (board_.hasGear) {
            out.append("gear ", board_.gear, " of ", board_.gears, ", ");
        } else {
            out.append("no gear, ");
        }
        out.append(static_cast<int32_t>(speed * toUnit[0]), " km/h");
        log(text);
    }

    Vehicle vehicle_;
    Dashboard board_;
    bool hasNitro_ = false;
    float speed_ = 0.0F;
    float fastest_ = 0.0F;
    float top_ = 0.0F;
    float revs_ = 0.0F; /* a part of the most */
    float level_ = 0.0F; /* of the nitro */
    float nitro_ = 0.0F; /* the same, as it is shown */
    int32_t number_ = 0;
    int32_t unit_ = 0;
    uint32_t frame_ = 0;
    uint32_t age_ = 0;
};

Drive drive;

/* --- Where it is ------------------------------------------------------------------------------- */

/* Of each style, at the normal size. */
constexpr Box extents[] = {
    {.width = 648.0F, .height = 324.0F},
    {.width = 480.0F, .height = 208.0F},
    {}, /* Simple has none */
    {.width = 500.0F, .height = 500.0F},
    {.width = 520.0F, .height = 520.0F},
};
static_assert(count(extents) == count(speedometerStyles) - 1, "every style needs its size");

constexpr float sizes[] = {0.8F, 1.0F, 1.25F};
static_assert(count(sizes) == count(speedometerSizes) - 1);
constexpr int32_t normalSize = 1;

/* The game keeps its own HUD inside of these. */
constexpr float safeLeft = 192.0F;
constexpr float safeRight = stageWidth - safeLeft;
constexpr float safeTop = 108.0F;
constexpr float safeBottom = stageHeight - safeTop;
constexpr float aboveMinimap = 1420.0F; /* also the large one and the circle */

Box placeOf(float width, float height) {
    const float middle = (stageWidth - width) * 0.5F;
    const float right = safeRight - width;
    const Box places[] = {
        {.x = right, .y = safeBottom - height},       {.x = middle, .y = safeBottom - height},
        {.x = safeLeft, .y = aboveMinimap - height}, {.x = safeLeft, .y = safeTop},
        {.x = right, .y = safeTop},
    };
    static_assert(count(places) == count(speedometerPlaces) - 1);
    Box place = places[speedometer.place];
    place.width = width;
    place.height = height;
    return place;
}

bool overlap(const Box &a, const Box &b) {
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

/* To the side of the menu with more room. Returns false when there is none. */
bool keepAwayFromMenu(Box &place) {
    constexpr float gap = 40.0F;
    float left = stageWidth;
    float right = 0.0F;
    bool isCovered = false;
    for (const Box &menu : menuBoxes()) {
        const Box all = menu.grown(gap);
        isCovered = isCovered || overlap(place, all);
        left = all.x < left ? all.x : left;
        right = all.right() > right ? all.right() : right;
    }
    if (isCovered) {
        place.x = left > stageWidth - right ? left - place.width : right;
    }
    return place.x >= safeLeft && place.right() <= safeRight;
}

/* --- Colours ----------------------------------------------------------------------------------- */

constexpr uint32_t white = 0xFFFFFF;
constexpr uint32_t soft = 0xD2D2D2;
constexpr uint32_t dark = 0x0C0C12;
constexpr uint32_t nitroColour = 0x5DD5F0; /* the game's own for boost, COLOR_METER_FILL_VEHICLE_BOOST */
constexpr uint32_t danger = 0xFF3D3D; /* the red part where both colours are in use for the rest */
constexpr float halfCapital = 0.35F; /* half of the height of a capital letter or a digit, in sizes */

struct Pair {
    uint32_t left;
    uint32_t right;
};

constexpr Pair ownColours[] = {
    {white, 0xFF3D3D},
    {white, 0xFF4B4B},
    {},
    {white, white}, /* its red part has `danger` */
    {0xFF7A2E, 0xF0352B},
};
static_assert(count(ownColours) == count(extents));

/* From pink to amber, for the ring of Festival. The others have one colour up to their red part, which stays red. */
constexpr Pair horizonColours = {0xFF2D87, 0xFFB13D};

Pair coloursOf(Style style) {
    constexpr float enough = 4.0F; /* a theme can have dark ones */
    enum : int32_t { Own, MenuTheme, Horizon }; /* as in speedometerColours */
    const Pair &own = ownColours[static_cast<int32_t>(style)];
    if (speedometer.colours == Horizon) {
        return {horizonColours.left, style == Style::Festival ? horizonColours.right : own.right};
    }
    if (speedometer.colours != MenuTheme) {
        return own;
    }
    const Theme &theme = config.theme;
    return {readable(colorOf(theme, ColoredPart::ControlsLeft), dark, enough),
            readable(colorOf(theme, ColoredPart::ControlsRight), dark, enough)};
}

/* --- Drawing ----------------------------------------------------------------------------------- */

/* A bar from one distance from the middle to another, at an angle like that of a clock. */
struct Ray {
    float angle;
    float from;
    float to;
    float halfFrom; /* half of its width there */
    float halfTo;
};

/* A part of a ring, also clockwise from the top. */
struct Arc {
    float inner;
    float outer;
    float from;
    float to;
};

/* The game destroys them together with the movie. */
class Instrument {
  public:
    void render(const Reading &reading);

    void hide() const {
        if (isReady_) {
            layer_.setVisible(false);
        }
    }

    void forget() { __builtin_memset(static_cast<void *>(this), 0, sizeof *this); }

    void leave() {
        if (isReady_) {
            root_.removeChild(layer_);
            release();
        }
        forget();
    }

  private:
    static constexpr int32_t mostTexts = 14; /* for Classic */

    /* The others make do with fewer, and only what a style needs is made. */
    static constexpr int32_t textsOf(Style style) {
        return style == Style::Classic ? mostTexts : (style == Style::Festival ? 4 : 3);
    }

    bool prepare(Style style);
    bool build(Style style);
    void release();

    /* Places and lengths are those of the style at its normal size. */
    [[nodiscard]] float x(float place) const { return reading_.x + (place * reading_.size); }
    [[nodiscard]] float y(float place) const { return reading_.y + (place * reading_.size); }
    [[nodiscard]] float length(float size) const { return size * reading_.size; }
    [[nodiscard]] Point at(float across, float down) const { return {.x = x(across), .y = y(down)}; }
    [[nodiscard]] Box at(const Box &box) const {
        return {.x = x(box.x), .y = y(box.y), .width = length(box.width), .height = length(box.height)};
    }

    [[nodiscard]] bool isHot() const { return reading_.hasRevs && reading_.part >= hotPart; }

    struct Line {
        float x;
        float middle; /* of the capital letters and digits */
        float size;
        Align align = Align::Center;
        uint32_t color = white;
    };

    void write(const char *text, const Line &line);
    void writeNumber(int32_t number, const Line &line);

    void writeGearLetter(const Line &line);

    void drawDigit(int32_t digit, float left, float top, float unit, float slant) const;
    void addRay(const gfx::Shape &shape, const Ray &ray) const;
    void drawArc(const Arc &arc, uint32_t color, double alpha = 1.0) const;

    void drawSlim();
    void drawStreet();
    void drawGear() const;
    void drawFestival();
    void drawClassic();

    gfx::Object root_;
    gfx::Object layer_;
    gfx::Shape back_;
    gfx::Shape front_; /* above the texts, for Classic */
    gfx::Gradient gradient_; /* for Festival */
    gfx::TextShadow shadow_;
    gfx::Text texts_[mostTexts];
    int32_t made_ = 0; /* of the texts */
    int32_t used_ = 0; /* of them in this render */
    bool hasFront_ = false;
    bool hasGradient_ = false;
    bool isReady_ = false;
    int32_t tries_ = 0;
    Reading reading_;
};

bool Instrument::build(Style style) {
    if (!isReady_) {
        isReady_ = root_.openRoot() && layer_.create("flash.display.Sprite") && root_.addChild(layer_) && back_.create(layer_) &&
                   shadow_.create();
        if (!isReady_) {
            return false;
        }
    }
    for (; made_ < textsOf(style); made_++) {
        if (!texts_[made_].create(layer_, shadow_)) {
            return false;
        }
    }
    hasFront_ = hasFront_ || (style == Style::Classic && front_.create(layer_));
    hasGradient_ = hasGradient_ || (style == Style::Festival && gradient_.create());
    return (hasFront_ || style != Style::Classic) && (hasGradient_ || style != Style::Festival);
}

bool Instrument::prepare(Style style) {
    constexpr int32_t mostTries = 3;
    if (tries_ >= mostTries) {
        return false;
    }
    if (build(style)) {
        return true;
    }
    log("speedometer: the game does not make its objects");
    const int32_t tries = tries_ + 1;
    leave();
    tries_ = tries;
    return false;
}

void Instrument::release() {
    front_.releaseShape();
    gradient_.release();
    for (gfx::Text &text : texts_) {
        text.release();
    }
    shadow_.release();
    back_.releaseShape();
    layer_.release();
    root_.release();
}

void Instrument::write(const char *text, const Line &line) {
    constexpr float middleOfField = 0.725F; /* of the letters, in sizes */
    constexpr float fieldHeight = 1.5F;
    constexpr float width = 500.0F;
    if (used_ >= made_) {
        return;
    }
    const float left = line.align == Align::Left ? 0.0F : width * (line.align == Align::Right ? 1.0F : 0.5F);
    const TextBox box = {
        .x = x(line.x - left),
        .y = y(line.middle - (line.size * middleOfField)),
        .width = length(width),
        .height = length(line.size * fieldHeight),
        .align = line.align,
    };
    texts_[used_++].placeLine(box, {.text = text, .size = static_cast<int32_t>(length(line.size) + 0.5F), .color = line.color});
}

void Instrument::writeNumber(int32_t number, const Line &line) {
    char text[16];
    TextWriter(text).append(number);
    write(text, line);
}

/* --- Slim: the number, the gear and a line ------------------------------------------------------- */

/* A letter backwards and in neutral, and for the only way forwards of an electric car. */
void writeGear(TextWriter &out, int32_t gear) {
    switch (gear) {
    case Dashboard::reverse: out.append("R"); break;
    case Dashboard::neutral: out.append("N"); break;
    case Dashboard::drive: out.append("D"); break;
    default: out.append(gear); break;
    }
}

void Instrument::writeGearLetter(const Line &line) {
    char text[16];
    TextWriter out(text);
    writeGear(out, reading_.gear);
    write(text, line);
}

void Instrument::drawSlim() {
    constexpr Box card = {.width = 480.0F, .height = 208.0F};
    constexpr Box line = {.x = 40.0F, .y = 160.0F, .width = 400.0F, .height = 12.0F};
    constexpr Box tank = {.x = 40.0F, .y = 182.0F, .width = 400.0F, .height = 8.0F};
    constexpr float round = 6.0F;
    constexpr float size = 162.0F;
    constexpr float unitSize = 56.0F;
    constexpr float middle = 86.0F;
    back_.drawRound(at(card), length(28.0F), dark, 0.78);
    writeNumber(reading_.number, {.x = line.x, .middle = middle, .size = size, .align = Align::Left});
    write(speedUnitNames[reading_.unit], {.x = line.right(),
                                          .middle = middle + ((size - unitSize) * halfCapital),
                                          .size = unitSize,
                                          .align = Align::Right,
                                          .color = soft});
    if (reading_.hasGear) {
        constexpr float gearSize = 86.0F;
        writeGearLetter({.x = line.right(),
                         .middle = middle - ((size - gearSize) * halfCapital),
                         .size = gearSize,
                         .align = Align::Right,
                         .color = isHot() ? reading_.right : reading_.left});
    }
    const auto drawLine = [&](const Box &box, float part, uint32_t color) {
        Box filled = box;
        filled.width = box.width * part;
        back_.drawRound(at(box), length(round), white, 0.24);
        if (filled.width >= box.height) {
            back_.drawRound(at(filled), length(round), color);
        }
    };
    drawLine(line, reading_.part, isHot() ? reading_.right : reading_.left);
    if (reading_.hasNitro) {
        drawLine(tank, reading_.nitro, nitroColour);
    }
}

/* --- Street: slanted digits under blocks that rise ----------------------------------------------- */

/* The digits, 12 wide and 20 high. Each is one line around it; what is open inside is walked around the other way. */
struct Corner {
    int8_t x;
    int8_t y;
};

// clang-format off
constexpr Corner zero[] = {{4, 4}, {4, 16}, {8, 16}, {8, 4}, {4, 4}, {3, 0}, {9, 0}, {12, 3}, {12, 17}, {9, 20}, {3, 20}, {0, 17}, {0, 3}, {3, 0}};
constexpr Corner one[] = {{2, 4}, {6, 0}, {9, 0}, {9, 20}, {5, 20}, {5, 6}, {2, 7}};
constexpr Corner two[] = {{0, 3}, {3, 0}, {9, 0}, {12, 3}, {12, 9}, {9, 12}, {4, 12}, {4, 16}, {12, 16}, {12, 20}, {0, 20}, {0, 11}, {3, 8}, {8, 8}, {8, 4}, {4, 4}, {4, 6}, {0, 6}};
constexpr Corner three[] = {{0, 3}, {3, 0}, {9, 0}, {12, 3}, {12, 8}, {10, 10}, {12, 12}, {12, 17}, {9, 20}, {3, 20}, {0, 17}, {0, 14}, {4, 14}, {4, 16}, {8, 16}, {8, 12}, {3, 12}, {3, 8}, {8, 8}, {8, 4}, {4, 4}, {4, 6}, {0, 6}};
constexpr Corner four[] = {{0, 0}, {4, 0}, {4, 9}, {8, 9}, {8, 0}, {12, 0}, {12, 20}, {8, 20}, {8, 13}, {0, 13}};
constexpr Corner five[] = {{0, 0}, {12, 0}, {12, 4}, {4, 4}, {4, 8}, {9, 8}, {12, 11}, {12, 17}, {9, 20}, {3, 20}, {0, 17}, {0, 14}, {4, 14}, {4, 16}, {8, 16}, {8, 12}, {0, 12}};
constexpr Corner six[] = {{4, 12}, {4, 16}, {8, 16}, {8, 12}, {4, 12}, {4, 8}, {9, 8}, {12, 11}, {12, 17}, {9, 20}, {3, 20}, {0, 17}, {0, 3}, {3, 0}, {9, 0}, {12, 3}, {12, 6}, {8, 6}, {8, 4}, {4, 4}};
constexpr Corner seven[] = {{0, 0}, {12, 0}, {12, 4}, {7, 20}, {3, 20}, {8, 4}, {0, 4}};
constexpr Corner eight[] = {{4, 4}, {4, 8}, {4, 12}, {4, 16}, {8, 16}, {8, 12}, {4, 12}, {4, 8}, {8, 8}, {8, 4}, {4, 4}, {3, 0}, {9, 0}, {12, 3}, {12, 8}, {10, 10}, {12, 12}, {12, 17}, {9, 20}, {3, 20}, {0, 17}, {0, 12}, {2, 10}, {0, 8}, {0, 3}, {3, 0}};
constexpr Corner reverse[] = {{4, 4}, {4, 9}, {8, 9}, {8, 4}, {4, 4}, {0, 0}, {9, 0}, {12, 3}, {12, 10}, {10, 12}, {12, 20}, {8, 20}, {6, 13}, {4, 13}, {4, 20}, {0, 20}, {0, 0}};
constexpr Corner neutral[] = {{0, 0}, {4, 0}, {8, 10}, {8, 0}, {12, 0}, {12, 20}, {8, 20}, {4, 10}, {4, 20}, {0, 20}};
constexpr Corner forwards[] = {{4, 4}, {4, 16}, {7, 16}, {8, 15}, {8, 5}, {7, 4}, {4, 4}, {0, 0}, {8, 0}, {12, 4}, {12, 16}, {8, 20}, {0, 20}, {0, 0}};
// clang-format on
constexpr List<const Corner> digits[] = {zero, one, two, three, four, five, six, seven, eight, six, reverse, neutral, forwards};
constexpr int32_t letterReverse = 10; /* their places in the list */
constexpr int32_t letterNeutral = 11;
constexpr int32_t letterDrive = 12;
constexpr float digitWidth = 12.0F;
constexpr float digitHeight = 20.0F;

/* Between beginPolygons and endPolygons. */
void Instrument::drawDigit(int32_t digit, float left, float top, float unit, float slant) const {
    constexpr int32_t most = 32;
    constexpr int32_t nine = 9; /* a six upside down */
    Point corners[most];
    int32_t used = 0;
    for (const Corner &corner : digits[digit]) {
        const auto across = static_cast<float>(digit == nine ? static_cast<int32_t>(digitWidth) - corner.x : corner.x);
        const auto down = static_cast<float>(digit == nine ? static_cast<int32_t>(digitHeight) - corner.y : corner.y);
        corners[used++] = at(left + (((digitHeight - down) * slant) + across) * unit, top + (down * unit));
    }
    back_.addPolygon({corners, used});
}

constexpr float slant = 0.24F;
constexpr float digitSize = 6.0F; /* of the units above */
constexpr float digitsTop = 185.0F;

/* Its place in the list above, for one that is a single digit or letter. */
constexpr int32_t digitOf(int32_t gear) {
    switch (gear) {
    case Dashboard::reverse: return letterReverse;
    case Dashboard::neutral: return letterNeutral;
    case Dashboard::drive: return letterDrive;
    default: return gear;
    }
}

/* In the same letters as the speed. */
void Instrument::drawGear() const {
    constexpr float left = 458.0F;
    constexpr int32_t ten = 10;
    const int32_t gear = reading_.gear;
    back_.beginPolygons(isHot() ? reading_.right : reading_.left);
    if (gear >= ten) { /* two small ones */
        constexpr float small = 3.4F;
        constexpr float top = digitsTop + (digitHeight * (digitSize - small));
        drawDigit(gear / ten, left - 10.0F, top, small, slant);
        drawDigit(gear % ten, left + 40.0F, top, small, slant);
    } else {
        drawDigit(digitOf(gear), left, digitsTop, digitSize, slant);
    }
    back_.endPolygons();
}

void Instrument::drawStreet() {
    constexpr int32_t blocks = 20;
    constexpr int32_t hot = 17; /* from here on they have the second colour */
    static_assert(static_cast<float>(hot) == static_cast<float>(blocks) * hotPart);
    constexpr float step = 28.8F;
    constexpr float width = 20.0F;
    constexpr float left = 44.0F;
    constexpr float base = 146.0F;
    constexpr float lowest = 22.0F;
    constexpr float highest = 146.0F;
    constexpr float tankTop = 150.0F;
    constexpr float tankBottom = 162.0F;
    constexpr float panelTop = 166.0F;
    constexpr float panelBottom = 324.0F;

    /* All slanted sides are in line with the first and the last block. */
    const auto sideAt = [](float start, float down) { return start - ((down - base) * slant); };
    constexpr float right = left + (static_cast<float>(blocks - 1) * step) + width;
    const auto drawBar = [&](float top, float bottom, float end, uint32_t color, double alpha) {
        const Point corners[] = {at(sideAt(left, top), top), at(sideAt(end, top), top), at(sideAt(end, bottom), bottom),
                                 at(sideAt(left, bottom), bottom)};
        back_.beginPolygons(color, alpha);
        back_.addPolygon(corners);
        back_.endPolygons();
    };
    drawBar(panelTop, panelBottom, right, dark, 0.84);
    if (reading_.hasNitro) {
        drawBar(tankTop, tankBottom, right, dark, 0.78);
        drawBar(tankTop, tankBottom, left + ((right - left) * reading_.nitro), nitroColour, 1.0);
    }

    const float lit = reading_.part * static_cast<float>(blocks);
    const auto full = static_cast<int32_t>(lit);
    const auto drawBlocks = [&](int32_t from, int32_t to, uint32_t color, double alpha) {
        if (from >= to) {
            return;
        }
        back_.beginPolygons(color, alpha);
        for (int32_t i = from; i < to; i++) {
            const float along = static_cast<float>(i) / static_cast<float>(blocks - 1);
            const float height = lowest + ((highest - lowest) * along * along);
            const float x0 = left + (static_cast<float>(i) * step);
            const float x1 = x0 + width;
            const Point corners[] = {at(x0 + (height * slant), base - height), at(x1 + (height * slant), base - height),
                                     at(x1, base), at(x0, base)};
            back_.addPolygon(corners);
        }
        back_.endPolygons();
    };
    drawBlocks(full, blocks, dark, 0.78);
    drawBlocks(0, full < hot ? full : hot, reading_.left, 1.0);
    drawBlocks(hot, full, reading_.right, 1.0);
    if (full < blocks) { /* the next one comes up slowly */
        drawBlocks(full, full + 1, full < hot ? reading_.left : reading_.right, static_cast<double>(lit - static_cast<float>(full)));
    }

    /* The number goes to the left to make room for the gear. */
    constexpr float digitStep = 92.0F;
    const float digitsLeft = reading_.hasGear ? 42.0F : 76.0F;
    const int32_t number = reading_.number < 999 ? reading_.number : 999;
    const int32_t parts[] = {number / 100, (number / 10) % 10, number % 10};
    const int32_t first = number >= 100 ? 0 : (number >= 10 ? 1 : 2);
    for (int32_t pass = 0; pass < 2; pass++) { /* the places in front of the number stay dark */
        const bool isShown = pass == 1;
        if (!isShown && first == 0) {
            continue;
        }
        back_.beginPolygons(white, isShown ? 1.0 : 0.13);
        for (int32_t i = 0; i < count(parts); i++) {
            if ((i >= first) == isShown) {
                drawDigit(parts[i], digitsLeft + (static_cast<float>(i) * digitStep), digitsTop, digitSize, slant);
            }
        }
        back_.endPolygons();
    }
    if (reading_.hasGear) {
        drawGear();
        write(speedUnitNames[reading_.unit], {.x = 328.0F, .middle = 288.0F, .size = 48.0F, .align = Align::Left, .color = soft});
    } else {
        write(speedUnitNames[reading_.unit], {.x = 404.0F, .middle = 283.0F, .size = 64.0F, .align = Align::Left, .color = reading_.left});
    }
}

/* --- Festival: an open ring that fills with colour ----------------------------------------------- */

/* Around the middle of the style. */
void Instrument::addRay(const gfx::Shape &shape, const Ray &ray) const {
    const float middle = extents[static_cast<int32_t>(reading_.style)].width * 0.5F;
    const float across = sin(ray.angle);
    const float up = cos(ray.angle);
    const auto corner = [&](float along, float aside) {
        return at(middle + (across * along) + (up * aside), middle - (up * along) + (across * aside));
    };
    const Point corners[] = {corner(ray.from, -ray.halfFrom), corner(ray.to, -ray.halfTo), corner(ray.to, ray.halfTo),
                             corner(ray.from, ray.halfFrom)};
    shape.addPolygon(corners);
}

/* As drawRingPart, with half of the lines: they are up to half a pixel from the circle. */
void Instrument::drawArc(const Arc &arc, uint32_t color, double alpha) const {
    constexpr float longestLine = 8.0F * degree;
    constexpr int32_t most = 45;
    const float middle = extents[static_cast<int32_t>(reading_.style)].width * 0.5F;
    const int32_t wanted = static_cast<int32_t>((arc.to - arc.from) / longestLine) + 1;
    const int32_t lines = wanted < most ? wanted : most;
    Point corners[2 * (most + 1)];
    for (int32_t i = 0; i <= lines; i++) {
        const float angle = arc.from + ((arc.to - arc.from) * static_cast<float>(i) / static_cast<float>(lines));
        const float across = sin(angle);
        const float up = cos(angle);
        corners[i] = at(middle + (across * arc.outer), middle - (up * arc.outer));
        corners[(2 * lines) + 1 - i] = at(middle + (across * arc.inner), middle - (up * arc.inner));
    }
    back_.beginPolygons(color, alpha);
    back_.addPolygon({corners, 2 * (lines + 1)});
    back_.endPolygons();
}

/* The marks of a scale: how much is between two of them. It is `least`, or more when there would be too many. */
int32_t markStep(float end, int32_t least) {
    constexpr float most = 9.0F;
    int32_t step = least;
    while (end > most * static_cast<float>(step)) {
        step *= 2;
    }
    return step;
}

constexpr int32_t thousand = 1000;

void Instrument::drawFestival() {
    constexpr float start = -130.0F * degree;
    constexpr float sweep = 260.0F * degree;
    constexpr float middle = 250.0F;
    constexpr float outer = 238.0F;
    constexpr float inner = 212.0F;
    constexpr float redStart = start + (sweep * hotPart);
    constexpr float mark = 1.1F * degree;
    const float now = start + (sweep * reading_.part);
    const Box face = Box{.x = middle, .y = middle}.grown(outer + 10.0F);
    back_.drawEllipse(at(face), dark, 0.80);

    /* What is lit, and then the rest. The end is red only for an engine. */
    const float normalEnd = reading_.hasRevs ? redStart : start + sweep;
    const float lit = now < normalEnd ? now : normalEnd;
    if (lit > start) {
        gradient_.setColors({.left = reading_.left, .right = reading_.right});
        gradient_.place(at(face));
        back_.drawRingPart({.x = x(middle), .y = y(middle), .inner = length(inner), .outer = length(outer), .from = start, .to = lit},
                           gradient_);
    }
    if (lit < normalEnd) {
        drawArc({.inner = inner, .outer = outer, .from = lit, .to = normalEnd}, white, 0.24);
    }
    if (reading_.hasRevs) {
        if (now > redStart) {
            drawArc({.inner = inner, .outer = outer, .from = redStart, .to = now}, danger);
        }
        if (now < start + sweep) {
            drawArc({.inner = inner, .outer = outer, .from = now > redStart ? now : redStart, .to = start + sweep}, danger, 0.45);
        }
        const int32_t step = markStep(reading_.end, thousand);
        back_.beginPolygons(dark);
        for (int32_t revs = step; static_cast<float>(revs) < reading_.end; revs += step) {
            addRay(back_, {.angle = start + (sweep * static_cast<float>(revs) / reading_.end),
                           .from = inner,
                           .to = outer,
                           .halfFrom = 2.5F,
                           .halfTo = 2.5F});
        }
        back_.endPolygons();
    }
    if (reading_.hasNitro) {
        constexpr float tankOuter = 202.0F;
        constexpr float tankInner = 191.0F;
        const float level = start + (sweep * reading_.nitro);
        if (level > start) {
            drawArc({.inner = tankInner, .outer = tankOuter, .from = start, .to = level}, nitroColour);
        }
        if (level < start + sweep) {
            drawArc({.inner = tankInner, .outer = tankOuter, .from = level, .to = start + sweep}, white, 0.20);
        }
    }
    drawArc({.inner = inner - 6.0F, .outer = outer + 6.0F, .from = now - mark, .to = now + mark}, white);

    writeNumber(reading_.number, {.x = middle, .middle = 234.0F, .size = 200.0F});
    write(speedUnitNames[reading_.unit], {.x = middle, .middle = 334.0F, .size = 50.0F, .color = soft});
    if (reading_.hasRevs) { /* in hundreds, as more could not be read */
        constexpr int32_t hundred = 100;
        char text[24];
        TextWriter(text).append(static_cast<int32_t>((reading_.part * reading_.end / hundred) + 0.5F) * hundred, " rpm");
        write(text, {.x = middle, .middle = 122.0F, .size = 44.0F, .color = soft});
    }
    if (reading_.hasGear) { /* between both ends of the ring */
        writeGearLetter({.x = middle, .middle = 424.0F, .size = 124.0F, .color = isHot() ? danger : reading_.right});
    }
}

/* --- Classic: a dial with a needle --------------------------------------------------------------- */

void Instrument::drawClassic() {
    constexpr float middle = 260.0F;
    constexpr float start = -120.0F * degree;
    constexpr float sweep = 240.0F * degree;
    constexpr float outer = 184.0F; /* of the marks */
    constexpr uint32_t ivory = 0xF3EBDD;
    constexpr uint32_t metal = 0xB4B6BE;
    constexpr uint32_t face = 0x15151B;
    constexpr int32_t parts = 4; /* between two labels */
    const Box point = {.x = middle, .y = middle};
    back_.drawEllipse(at(point.grown(258.0F)), 0x000000, 0.40);
    back_.drawEllipse(at(point.grown(250.0F)), metal);
    back_.drawEllipse(at(point.grown(243.0F)), face);

    /* The scale ends with a label. The engine can end before that. */
    constexpr int32_t leastSpeed = 20;
    const int32_t step = markStep(reading_.end, reading_.hasRevs ? thousand : leastSpeed);
    const auto labels = static_cast<int32_t>((reading_.end + static_cast<float>(step) - 1.0F) / static_cast<float>(step));
    const float whole = static_cast<float>(labels * step);
    const auto angleOf = [&](float value) { return start + (sweep * value / whole); };
    if (reading_.hasRevs) {
        drawArc({.inner = outer - 26.0F, .outer = outer, .from = angleOf(reading_.end * hotPart), .to = start + sweep}, reading_.right);
    }
    back_.beginPolygons(ivory);
    for (int32_t i = 0; i <= labels * parts; i++) {
        const bool isLong = i % parts == 0;
        const float half = isLong ? 3.5F : 2.0F;
        addRay(back_, {.angle = start + (sweep * static_cast<float>(i) / static_cast<float>(labels * parts)),
                       .from = outer - (isLong ? 26.0F : 14.0F),
                       .to = outer,
                       .halfFrom = half,
                       .halfTo = half});
    }
    back_.endPolygons();
    for (int32_t i = 0; i <= labels; i++) {
        constexpr float distance = 213.0F;
        const float angle = start + (sweep * static_cast<float>(i) / static_cast<float>(labels));
        writeNumber(i * step / (reading_.hasRevs ? thousand : 1), {.x = middle + (sin(angle) * distance),
                                                                   .middle = middle - (cos(angle) * distance),
                                                                   .size = reading_.hasRevs ? 50.0F : 36.0F,
                                                                   .color = ivory});
    }
    if (reading_.hasRevs) {
        write("rpm x1000", {.x = middle, .middle = 182.0F, .size = 38.0F, .color = metal});
    }
    writeNumber(reading_.number, {.x = middle, .middle = 343.0F, .size = 94.0F});
    write(speedUnitNames[reading_.unit], {.x = middle, .middle = 397.0F, .size = 36.0F, .color = soft});
    if (reading_.hasGear) {
        constexpr Box window = {.x = 217.0F, .y = 419.0F, .width = 86.0F, .height = 62.0F};
        back_.drawRound(at(window), length(8.0F), isHot() ? reading_.right : 0x34343E);
        writeGearLetter({.x = middle, .middle = window.y + (window.height * 0.5F), .size = 76.0F});
    }
    if (reading_.hasNitro) { /* along the lower edge, from left to right */
        constexpr float from = 218.0F * degree;
        constexpr float to = 142.0F * degree;
        const float level = from + ((to - from) * reading_.nitro);
        if (level < from) {
            drawArc({.inner = 227.0F, .outer = 238.0F, .from = level, .to = from}, nitroColour);
        }
        if (level > to) {
            drawArc({.inner = 227.0F, .outer = 238.0F, .from = to, .to = level}, white, 0.20);
        }
    }

    front_.beginPolygons(reading_.left);
    addRay(front_, {.angle = angleOf(reading_.part * reading_.end), .from = -40.0F, .to = outer - 4.0F, .halfFrom = 8.0F, .halfTo = 2.5F});
    front_.endPolygons();
    front_.drawEllipse(at(point.grown(24.0F)), metal);
    front_.drawEllipse(at(point.grown(18.0F)), face);
}

void Instrument::render(const Reading &reading) {
    if (!prepare(reading.style)) {
        return;
    }
    reading_ = reading;
    used_ = 0;
    back_.clear();
    if (hasFront_) {
        front_.clear();
    }
    switch (reading.style) {
    case Style::Slim: drawSlim(); break;
    case Style::Street: drawStreet(); break;
    case Style::Festival: drawFestival(); break;
    case Style::Classic: drawClassic(); break;
    default: break;
    }
    for (int32_t i = used_; i < made_; i++) {
        texts_[i].setVisible(false);
    }
    layer_.setVisible(true);
}

/* Render-thread state. */
Instrument instrument;

/* --- As a line of text --------------------------------------------------------------------------- */

void showLine(const Vehicle &vehicle, int32_t unit) {
    constexpr TextBox box = {.x = 1720.0F, .y = 1960.0F, .width = 400.0F, .height = 90.0F, .align = Align::Center};
    char number[16];
    char name[16];
    TextWriter(number).append(static_cast<int32_t>(vehicle.speed() * toUnit[unit]));
    TextWriter(name).append(" ", speedUnitNames[unit]);
    const TextSpan spans[] = {
        {.text = number, .size = 64, .color = white},
        {.text = name, .size = 30, .color = soft},
    };
    showOverlayText(box, spans);
}

/* The same as for the ESP: a scene has a camera of its own. */
bool canShow() {
    const bool isScene = menu::natives::gameCameraShown.isKnown() && !menu::natives::gameCameraShown.call<bool>();
    return !isScene && !Player::isTeleporting() && !isQuickWheelOpen();
}

constexpr Setting settings[] = {
    {"speedometer_style", speedometer.style, speedometerStyles, static_cast<int32_t>(Speedometer::Style::Street)},
    {"speedometer_place", speedometer.place, speedometerPlaces, 0},
    {"speedometer_size", speedometer.size, speedometerSizes, normalSize},
    {"speedometer_colours", speedometer.colours, speedometerColours, 0},
};

} // namespace

void showSpeed(const Vehicle &vehicle, int32_t unit) {
    const auto style = static_cast<Style>(speedometer.style);
    if (style == Style::Simple) {
        showLine(vehicle, unit);
        return;
    }
    if (!canShow()) {
        return;
    }
    Reading reading = {.style = style, .size = sizes[speedometer.size]};
    drive.update(vehicle, unit);
    drive.write(reading);
    const Box &extent = extents[speedometer.style];
    Box place = placeOf(extent.width * reading.size, extent.height * reading.size);
    if (!keepAwayFromMenu(place)) {
        return;
    }
    const Pair colours = coloursOf(style);
    reading.x = place.x;
    reading.y = place.y;
    reading.left = colours.left;
    reading.right = colours.right;
    reading.frame = frameNumber();
    reading.time = clockMicroseconds();
    publish(reading);
}

const Feature speedometerFeature = {
    .settings = settings,
    .init =
        [] {
            drive = {};
            noted = 0;
            notes = 0;
            publish({});
        },
    .render =
        [] {
            const Reading &reading = readings[__atomic_load_n(&latest, __ATOMIC_ACQUIRE)];
            if (isFresh(reading)) {
                instrument.render(reading);
            } else {
                instrument.hide();
            }
        },
    .hudGone = [] { instrument.forget(); },
    .leaveHud = [] { instrument.leave(); },
};
