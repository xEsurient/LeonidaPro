#include "core/wheel_view.hpp"

#include "core/html.hpp"
#include "core/images.hpp"
#include "core/nav.hpp"
#include "core/panel.hpp"
#include "core/play.hpp"
#include "ol/angle.hpp"
#include "ol/color.hpp"
#include "ol/game.hpp"
#include "ol/gfx.hpp"
#include "ol/log.hpp"
#include "ol/theme.hpp"

namespace ol {

namespace {

constexpr uint32_t white = 0xFFFFFF;
constexpr uint32_t quietColor = 0xAFAFAF;

/* Sizes in stage units, at the normal size of the menu. */
constexpr float outerRadius = 660.0F;
constexpr float innerRadius = 300.0F;
constexpr float discRadius = 276.0F;
constexpr float textRadius = (outerRadius + innerRadius) * 0.5F;
constexpr float middleX = stageWidth * 0.5F;
constexpr float middleY = 1040.0F;

float scaled(float size) {
    return size * static_cast<float>(config.theme.scale) / static_cast<float>(layout::scale.initial);
}

int32_t sized(float size) {
    return static_cast<int32_t>(scaled(size));
}

bool isSwitchedOn(const Item &item) {
    return item.kind() == ItemKind::Toggle && item.isAvailable() && item.toggle();
}

/* One of the equal parts of the ring. */
class Slice {
  public:
    Slice(int32_t index, int32_t size)
        : half_(pi / static_cast<float>(size)), angle_(static_cast<float>(index * 2) * half_), isRing_(size == 1) {}

    [[nodiscard]] Box middle() const {
        return {.x = middleX + (sin(angle_) * scaled(textRadius)), .y = middleY - (cos(angle_) * scaled(textRadius))};
    }

    [[nodiscard]] gfx::RingPart part(float inner, float outer = outerRadius) const {
        constexpr float gap = 9.0F;
        return {
            .x = middleX,
            .y = middleY,
            .inner = scaled(inner),
            .outer = scaled(outer),
            .from = angle_ - half_,
            .to = angle_ + half_,
            .gap = isRing_ ? 0.0F : scaled(gap),
        };
    }

    /* What the gradient of the chosen one runs over. */
    [[nodiscard]] Box extent() const {
        const float all = scaled(outerRadius);
        const float thickness = scaled(outerRadius - innerRadius);
        return isRing_ ? Box{.x = middleX, .y = middleY}.grown(all) : middle().grown(thickness * 0.5F);
    }

    /* How wide its text can be, before scaling. A big slice at the top or the bottom has more room. */
    [[nodiscard]] float room() const {
        constexpr float usual = 300.0F;
        constexpr float most = 780.0F;
        const float side = sin(angle_);
        const float across = isRing_ ? most : (textRadius * 2.0F * sin(half_)) - 60.0F;
        return side * side < 0.01F ? clamp(across, usual, most) : usual;
    }

  private:
    float half_; /* of its angle */
    float angle_;
    bool isRing_;
};

/* Lines below each other, around a point. They become smaller when they do not fit. */
void placeLines(const gfx::Text &text, float x, float y, float room, List<TextSpan> lines) {
    constexpr float boxHeight = 300.0F; /* more than there is, so that nothing is cut off before it is measured */
    const auto place = [&] {
        char html[htmlCapacity * 2];
        TextWriter out(html);
        for (const TextSpan &line : lines) {
            writeHtmlLine(out, Align::Center, {&line, 1});
        }
        text.place(html, {.x = x - room, .y = y, .width = room * 2.0F, .height = scaled(boxHeight)});
    };
    place();
    if (const float width = text.textWidth(); width > room) {
        for (TextSpan &line : lines) {
            line.size = static_cast<int32_t>(static_cast<float>(line.size) * room / width);
        }
        place();
    }
    text.set("y", y - (text.textHeight() * 0.5F));
}

/* A label on one or two lines. */
class SplitLabel {
  public:
    SplitLabel(const char *label, float room) {
        constexpr float letterWidth = 29.0F; /* at most */
        const auto longestLine = static_cast<int32_t>(room / letterWidth);
        TextWriter(text_).append(label);
        const auto length = static_cast<int32_t>(textLength(text_));
        int32_t split = 0;
        for (int32_t i = 1; i < length && length > longestLine; i++) {
            if (text_[i] == ' ' && (split == 0 || distance(i, length) < distance(split, length))) {
                split = i;
            }
        }
        if (split > 0) {
            text_[split] = '\0';
            second_ = &text_[split + 1];
        }
    }

    [[nodiscard]] const char *first() const { return text_; }
    [[nodiscard]] const char *second() const { return second_; } /* or nullptr */

  private:
    /* From the middle, doubled. */
    static int32_t distance(int32_t index, int32_t length) {
        const int32_t offset = (index * 2) - length;
        return offset < 0 ? -offset : offset;
    }

    char text_[64];
    const char *second_ = nullptr;
};

struct SliceObjects {
    gfx::Image icon;
    gfx::Text text;

    bool create(const gfx::Object &wheel, const gfx::TextShadow &shadow) {
        if (!icon.create(wheel) || !text.create(wheel, shadow)) {
            return false;
        }
        text.set("multiline", true);
        return true;
    }

    void hide() const {
        icon.hide();
        text.setVisible(false);
    }

    void release() {
        icon.release();
        text.release();
    }
};

/* The game destroys them together with the movie. */
class WheelObjects {
  public:
    /* Makes them when the wheel is shown for the first time. */
    bool prepare() {
        constexpr int32_t mostTries = 3;
        if (!isReady_ && tries_ < mostTries) {
            const int32_t tries = tries_ + 1;
            isReady_ = build();
            if (!isReady_) {
                log("[ol] gfx quick wheel failed");
                forget();
            }
            tries_ = tries;
        }
        return isReady_;
    }

    void forget() { __builtin_memset(static_cast<void *>(this), 0, sizeof *this); }

    void leave() {
        if (isReady_) {
            root_.removeChild(wheel_);
            release();
        }
        forget();
    }

    void hide() const {
        if (isReady_) {
            wheel_.setVisible(false);
        }
    }

    void update();
    void showChanged(const Change &change);

  private:
    void showCard(const Change &change, float middle);
    void showPill(const Change &change, float middle);
    void showMedallion(const Change &change, float middle);
    void showColorBlock(const Change &change, float middle);
    void showSmallMenu(const Change &change, float middle);
    void showCountdown(const Change &change, float middle);
    void showBadgeIcon(uint32_t texture, const Box &box, uint32_t color);
    float placeNameAndState(const Change &change, float middle);
    void moveNameAndState(float left);
    void drawLit(const Box &box, float radius, bool isOff, uint32_t offColor);
    void drawPart(const Box &whole, float radius, const Box &part, bool isLit, uint32_t color);
    void drawSwitch(float x, float middle, bool isOff, uint32_t offSwitch, uint32_t offKnob);
    bool build() {
        if (!root_.openRoot() || !wheel_.create("flash.display.Sprite") || !root_.addChild(wheel_) ||
            !sheet_.create(wheel_) || !iconTint_.create(sheet_) || !gradient_.create() || !shadow_.create()) {
            return false;
        }
        for (SliceObjects &slice : slices_) {
            if (!slice.create(wheel_, shadow_)) {
                return false;
            }
        }
        if (!title_.create(wheel_, shadow_) || !note_.create(wheel_, shadow_)) {
            return false;
        }
        note_.set("multiline", true);
        return true;
    }

    void release() {
        for (SliceObjects &slice : slices_) {
            slice.release();
        }
        note_.release();
        title_.release();
        iconTint_.release();
        shadow_.release();
        gradient_.release();
        sheet_.releaseShape();
        wheel_.release();
        root_.release();
    }

    void drawSlice(const Slice &slice, const Item &item, bool isChosen) const;
    void updateSlice(SliceObjects &objects, const Slice &slice, const Item &item);

    gfx::Object root_;
    gfx::Object wheel_;
    gfx::Shape sheet_; /* behind the texts and icons */
    gfx::Gradient gradient_;
    gfx::TextShadow shadow_;
    gfx::Tint iconTint_; /* of one after the other */
    SliceObjects slices_[mostSlices];
    gfx::Text title_;
    gfx::Text note_;
    bool isReady_ = false;
    int32_t tries_ = 0;
};

void WheelObjects::drawSlice(const Slice &slice, const Item &item, bool isChosen) const {
    constexpr double usual = 0.80;
    constexpr double chosen = 0.88;
    constexpr float edge = 14.0F;
    const Theme &theme = config.theme;
    constexpr float lift = 46.0F; /* of the one that the player holds */
    const bool isUp = isChosen && wheelView.isPickedUp.load();
    const gfx::RingPart part = slice.part(innerRadius, isUp ? outerRadius + lift : outerRadius);
    sheet_.drawRingPart(part, colorOf(theme, ColoredPart::Background), usual);
    if (isChosen) {
        gradient_.setColors(
            {
                .left = colorOf(theme, ColoredPart::SelectionLeft),
                .right = colorOf(theme, ColoredPart::SelectionRight),
            },
            chosen);
        gradient_.place(slice.extent());
        sheet_.drawRingPart(part, gradient_);
    }
    if (isSwitchedOn(item)) {
        sheet_.drawRingPart(slice.part(outerRadius - edge), colorOf(theme, ColoredPart::ControlsLeft), 1.0);
    }
}

void WheelObjects::updateSlice(SliceObjects &objects, const Slice &slice, const Item &item) {
    const Theme &theme = config.theme;
    const Icon icon = item.currentIcon();
    const Box middle = slice.middle();
    const bool hasIcon = theme.showsIcons && icon.texture != 0;
    const SplitLabel label(item.label(), slice.room());
    const uint32_t color = item.isAvailable() ? colorOf(theme, ColoredPart::RowText) : quietColor;
    const auto font = static_cast<TextFont>(theme.rowFont);
    TextSpan lines[3];
    int32_t size = 0;
    const char *const texts[] = {label.first(), label.second()};
    for (const char *text : texts) {
        if (text) {
            lines[size++] = {.text = text, .size = sized(44.0F), .color = color, .font = font};
        }
    }
    if (item.kind() == ItemKind::Toggle && item.isAvailable()) {
        const bool isOn = item.toggle();
        lines[size++] = {
            .text = isOn ? "On" : "Off",
            .size = sized(32.0F),
            .color = isOn ? colorOf(theme, ColoredPart::ValueText) : quietColor,
            .font = font,
        };
    }
    const float half = scaled(hasIcon ? 37.0F : 0.0F); /* of what the icon takes */
    placeLines(objects.text, middle.x, middle.y + half, scaled(slice.room()), {lines, size});
    if (!hasIcon) {
        objects.icon.hide();
        return;
    }
    const uint32_t ofTheme = icon.color != 0 ? icon.color : theme.colors[static_cast<int32_t>(ColoredPart::Icons)];
    const float side = scaled(66.0F);
    const float bottom = middle.y + half - (objects.text.textHeight() * 0.5F);
    objects.icon.show(iconUrl(icon.texture).text(), icon.texture);
    objects.icon.poll();
    objects.icon.place({.x = middle.x - (side * 0.5F), .y = bottom - side, .width = side, .height = side});
    iconTint_.moveTo(objects.icon.object());
    iconTint_.set(ofTheme != noColor ? ofTheme : white);
}

/* All of it on every render, or the engine does not show it. */
void WheelObjects::update() {
    constexpr double screenAlpha = 0.27;
    constexpr double discAlpha = 0.86;
    const Theme &theme = config.theme;
    const int32_t size = wheelView.size.load();
    const int32_t chosen = wheelView.chosen.load();
    sheet_.clear();
    sheet_.drawRound({.width = stageWidth, .height = stageHeight}, 0.0F, 0, screenAlpha);
    for (int32_t i = 0; i < mostSlices; i++) {
        const Item *const item = i < size ? wheelView.slices[i].load() : nullptr;
        if (item) {
            const Slice slice(i, size);
            drawSlice(slice, *item, i == chosen);
            updateSlice(slices_[i], slice, *item);
        } else {
            slices_[i].hide();
        }
    }
    const Box middle = {.x = middleX, .y = middleY};
    sheet_.drawEllipse(middle.grown(scaled(discRadius)), colorOf(theme, ColoredPart::Background), discAlpha);

    char notes[2][96];
    TextWriter first(notes[0]);
    TextWriter second(notes[1]);
    const Item *const item = chosen >= 0 && chosen < size ? wheelView.slices[chosen].load() : nullptr;
    writeWheelNotes(first, second, wheelView.mode.load(), item);
    TextSpan title = {
        .text = item ? item->label() : "Quick wheel",
        .size = sized(56.0F),
        .color = colorOf(theme, ColoredPart::TitleText),
        .font = static_cast<TextFont>(theme.titleFont),
    };
    TextSpan below[2];
    for (int32_t i = 0; i < count(below); i++) {
        below[i] = {
            .text = notes[i],
            .size = sized(34.0F),
            .color = colorOf(theme, ColoredPart::ValueText),
            .font = static_cast<TextFont>(theme.rowFont),
        };
    }
    const bool hasSecond = second.length() > 0;
    placeLines(title_, middleX, middleY - scaled(26.0F), scaled(490.0F), {&title, 1});
    placeLines(note_, middleX, middleY + scaled(hasSecond ? 62.0F : 40.0F), scaled(480.0F), {below, hasSecond ? 2 : 1});
    wheel_.set("alpha", 1.0);
    wheel_.setVisible(true);
}

/* How much of it is there, from 0 to 1: it comes fast and goes slowly. */
float presenceOf(const Change &change) {
    constexpr float toCome = 130'000.0F; /* microseconds */
    constexpr float toGo = 280'000.0F;
    const uint64_t age = clockMicroseconds() - change.at;
    if (age >= changeDuration) {
        return 0.0F;
    }
    const float come = static_cast<float>(age) / toCome;
    const float go = static_cast<float>(changeDuration - age) / toGo;
    return clamp(come < go ? come : go, 0.0F, 1.0F);
}

void WheelObjects::showBadgeIcon(uint32_t texture, const Box &box, uint32_t color) {
    const gfx::Image &icon = slices_[0].icon;
    slices_[0].icon.show(iconUrl(texture).text(), texture);
    slices_[0].icon.poll();
    icon.place(box);
    iconTint_.moveTo(icon.object());
    iconTint_.set(color);
}

/* --- What the styles share --- */

constexpr float switchWidth = 92.0F;
constexpr float mostText = 900.0F; /* in a line */

/* The quiet colors are made from the background and the text color of the theme. */
struct NoticeColors {
    explicit NoticeColors(const Change &change)
        : isSwitch(change.state != Change::State::Other), isOff(change.state == Change::State::Off),
          hasIcon(config.theme.showsIcons && change.icon != 0), background(colorOf(config.theme, ColoredPart::Background)) {
        const uint32_t rowText = colorOf(config.theme, ColoredPart::RowText);
        const uint32_t chosen = config.theme.colors[static_cast<int32_t>(ColoredPart::Icons)];
        quiet = mixed(background, rowText, 0.66F);
        plate = mixed(background, rowText, 0.24F);
        track = mixed(background, rowText, 0.14F);
        name = isOff ? mixed(background, rowText, 0.82F) : rowText;
        value = isOff ? quiet : colorOf(config.theme, ColoredPart::ValueText);
        icon = isOff ? quiet : (chosen != noColor ? chosen : rowText);
    }

    [[nodiscard]] const char *state(const Change &change) const { return isSwitch ? (isOff ? "Off" : "On") : change.value; }

    bool isSwitch;
    bool isOff;
    bool hasIcon;
    uint32_t background;
    uint32_t quiet;
    uint32_t plate; /* behind an icon, or the switch */
    uint32_t track;
    uint32_t name;
    uint32_t value;
    uint32_t icon;
};

constexpr double noticeAlpha = 0.90; /* of what is behind the texts */

/* A form without dents. */
struct Outline {
    gfx::Point points[40];
    int32_t size = 0;

    void add(const gfx::Point &point) {
        if (size < count(points)) {
            points[size++] = point;
        }
    }

    /* What is left of it on one side of a line: `sign` is 1 for what is right of it or below it, and -1 for the rest. */
    [[nodiscard]] Outline cut(bool isAcross, float limit, float sign) const {
        Outline left;
        for (int32_t i = 0; i < size; i++) {
            const gfx::Point &from = points[i];
            const gfx::Point &to = points[(i + 1) % size];
            const float before = ((isAcross ? from.x : from.y) - limit) * sign;
            const float after = ((isAcross ? to.x : to.y) - limit) * sign;
            if (before >= 0.0F) {
                left.add(from);
            }
            if ((before > 0.0F && after < 0.0F) || (before < 0.0F && after > 0.0F)) {
                const float share = before / (before - after);
                left.add({.x = from.x + ((to.x - from.x) * share), .y = from.y + ((to.y - from.y) * share)});
            }
        }
        return left;
    }
};

Outline roundOutline(const Box &box, float radius) {
    constexpr int32_t lines = 7; /* of a corner, too short to be seen */
    Outline outline;
    for (int32_t corner = 0; corner < 4; corner++) { /* clockwise from the top right one */
        for (int32_t i = 0; i <= lines; i++) {
            const float angle = (static_cast<float>(corner) + (static_cast<float>(i) / lines)) * pi * 0.5F;
            const float x = corner < 2 ? box.right() - radius : box.x + radius;
            const float y = corner == 1 || corner == 2 ? box.bottom() - radius : box.y + radius;
            outline.add({.x = x + (sin(angle) * radius), .y = y - (cos(angle) * radius)});
        }
    }
    return outline;
}

/* With the colors of the theme, or in one color when it is off. */
void WheelObjects::drawLit(const Box &box, float radius, bool isOff, uint32_t offColor) {
    if (isOff) {
        sheet_.drawRound(box, radius, offColor);
    } else {
        gradient_.place(box);
        sheet_.drawRound(box, radius, gradient_);
    }
}

/* Only what lies in `part` of a box with round corners. The gradient runs over the part when it is lit. */
void WheelObjects::drawPart(const Box &whole, float radius, const Box &part, bool isLit, uint32_t color) {
    const Outline outline = roundOutline(whole, radius)
                                .cut(true, part.x, 1.0F)
                                .cut(true, part.right(), -1.0F)
                                .cut(false, part.y, 1.0F)
                                .cut(false, part.bottom(), -1.0F);
    if (outline.size < 3) {
        return;
    }
    if (isLit) {
        gradient_.place(part);
        sheet_.beginPolygons(gradient_);
    } else {
        sheet_.beginPolygons(color);
    }
    sheet_.addPolygon({outline.points, outline.size});
    sheet_.endPolygons();
}

void WheelObjects::drawSwitch(float x, float middle, bool isOff, uint32_t offSwitch, uint32_t offKnob) {
    constexpr float height = 50.0F;
    constexpr float gap = 7.0F;
    constexpr float knob = height - (2.0F * gap);
    const auto round = [&](float from, float across, float down) {
        return Box{.x = from, .y = middle - scaled(down * 0.5F), .width = scaled(across), .height = scaled(down)};
    };
    drawLit(round(x, switchWidth, height), scaled(height * 0.5F), isOff, offSwitch);
    sheet_.drawEllipse(round(x + scaled(isOff ? gap : switchWidth - gap - knob), knob, knob), isOff ? offKnob : white);
}

/* The name and below it what it is now. Measured in the middle of the screen; the answer is how wide they are. */
float WheelObjects::placeNameAndState(const Change &change, float middle) {
    const NoticeColors colors(change);
    const auto font = static_cast<TextFont>(config.theme.rowFont);
    TextSpan name = {.text = change.name, .size = sized(46.0F), .color = colors.name, .font = font};
    TextSpan now = {.text = colors.state(change), .size = sized(34.0F), .color = colors.value, .font = font};
    placeLines(title_, middleX, middle - scaled(23.0F), scaled(mostText * 0.5F), {&name, 1});
    placeLines(note_, middleX, middle + scaled(29.0F), scaled(mostText * 0.5F), {&now, 1});
    const float nameWidth = title_.textWidth();
    const float nowWidth = note_.textWidth();
    return nameWidth > nowWidth ? nameWidth : nowWidth;
}

/* Both begin at the same place. */
void WheelObjects::moveNameAndState(float left) {
    title_.set("x", left + (title_.textWidth() * 0.5F) - scaled(mostText * 0.5F));
    note_.set("x", left + (note_.textWidth() * 0.5F) - scaled(mostText * 0.5F));
}

/* --- The styles --- */

/* A large round icon in a ring, in front of the texts. Without an icon, the ring says what it is now. */
void WheelObjects::showMedallion(const Change &change, float middle) {
    constexpr float barHeight = 114.0F;
    constexpr float edge = 11.0F;
    constexpr float iconSide = 96.0F;
    constexpr float between = 25.0F;
    constexpr float side = 46.0F;
    const NoticeColors colors(change);
    const float ring = colors.hasIcon ? 154.0F : 132.0F;
    const float textWidth = placeNameAndState(change, middle);
    const float before = scaled(ring + between);
    const float width = before + textWidth + scaled(side);
    const float left = middleX - (width * 0.5F);
    const float center = left + scaled(ring * 0.5F);
    moveNameAndState(left + before);

    const Box round = Box{.x = center, .y = middle}.grown(scaled(ring * 0.5F));
    const float barLeft = center - scaled(30.0F); /* behind the ring */
    sheet_.drawRound({.x = barLeft, .y = middle - scaled(barHeight * 0.5F), .width = left + width - barLeft, .height = scaled(barHeight)},
                     scaled(barHeight * 0.5F), colors.background, noticeAlpha);
    drawLit(round, scaled(ring * 0.5F), colors.isOff, colors.plate);
    sheet_.drawEllipse(round.grown(-scaled(edge)), colors.background);
    if (colors.hasIcon) {
        showBadgeIcon(change.icon, Box{.x = center, .y = middle}.grown(scaled(iconSide * 0.5F)), colors.icon);
    } else if (colors.isOff) {
        sheet_.drawRound({.x = center - scaled(17.0F), .y = middle - scaled(3.5F), .width = scaled(34.0F), .height = scaled(7.0F)}, 0.0F,
                         colors.quiet);
    } else if (colors.isSwitch) {
        sheet_.drawCheck(center, middle, scaled(50.0F), scaled(8.0F), colors.value);
    } else {
        sheet_.drawArrow(center + scaled(13.0F), middle, scaled(25.0F), scaled(40.0F), scaled(9.0F), colors.value, 1.0);
    }
}

/* The icon on a block in the colors of the theme, or only a strip of them. */
void WheelObjects::showColorBlock(const Change &change, float middle) {
    constexpr float height = 132.0F;
    constexpr float radius = 26.0F;
    constexpr float iconSide = 84.0F;
    constexpr float between = 30.0F;
    constexpr float side = 40.0F;
    const NoticeColors colors(change);
    const float block = scaled(colors.hasIcon ? 126.0F : 24.0F);
    const float textWidth = placeNameAndState(change, middle);
    const float width = block + scaled(between) + textWidth + scaled(side);
    const Box panel = {.x = middleX - (width * 0.5F), .y = middle - scaled(height * 0.5F), .width = width, .height = scaled(height)};
    moveNameAndState(panel.x + block + scaled(between));
    sheet_.drawRound(panel, scaled(radius), colors.background, noticeAlpha);
    drawPart(panel, scaled(radius), {.x = panel.x, .y = panel.y, .width = block, .height = panel.height}, !colors.isOff, colors.plate);
    if (colors.hasIcon) {
        showBadgeIcon(change.icon, Box{.x = panel.x + (block * 0.5F), .y = middle}.grown(scaled(iconSide * 0.5F)), colors.icon);
    }
}

/* Like a menu with one row: the title bar says what it is now. */
void WheelObjects::showSmallMenu(const Change &change, float middle) {
    constexpr float bar = 52.0F;
    constexpr float row = 88.0F;
    constexpr float radius = 26.0F;
    constexpr float side = 32.0F;
    constexpr float iconSide = 62.0F;
    constexpr float between = 16.0F;
    constexpr float beforeValue = 40.0F;
    constexpr float least = 460.0F;
    constexpr float mostValue = 520.0F;
    const NoticeColors colors(change);
    const auto font = static_cast<TextFont>(config.theme.rowFont);
    const gfx::Text &title = slices_[0].text;
    const float top = middle - scaled((bar + row) * 0.5F);
    const float rowMiddle = top + scaled(bar + (row * 0.5F));
    TextSpan state = {
        .text = colors.isSwitch ? (colors.isOff ? "OFF" : "ON") : "CHANGED",
        .size = sized(31.0F),
        .color = colors.isOff ? colors.quiet : colorOf(config.theme, ColoredPart::TitleText),
        .font = font,
    };
    TextSpan name = {.text = change.name, .size = sized(46.0F), .color = colors.name, .font = font};
    TextSpan value = {.text = change.value, .size = sized(36.0F), .color = colors.value, .font = font};
    placeLines(title, middleX, top + scaled(bar * 0.5F), scaled(mostText * 0.5F), {&state, 1});
    placeLines(title_, middleX, rowMiddle, scaled(mostText * 0.5F), {&name, 1});
    placeLines(note_, middleX, rowMiddle, scaled(mostValue * 0.5F), {&value, 1});
    const float nameWidth = title_.textWidth();
    const float valueWidth = note_.textWidth();
    const float before = scaled(side + (colors.hasIcon ? iconSide + between : 0.0F));
    const float needed = before + nameWidth + (colors.isSwitch ? 0.0F : scaled(beforeValue) + valueWidth) + scaled(side);
    const float width = needed > scaled(least) ? needed : scaled(least);
    const Box panel = {.x = middleX - (width * 0.5F), .y = top, .width = width, .height = scaled(bar + row)};
    title.set("x", panel.x + scaled(side) + (title.textWidth() * 0.5F) - scaled(mostText * 0.5F));
    title_.set("x", panel.x + before + (nameWidth * 0.5F) - scaled(mostText * 0.5F));
    note_.set("x", panel.right() - scaled(side) - (valueWidth * 0.5F) - scaled(mostValue * 0.5F));
    title.setVisible(true);
    note_.setVisible(!colors.isSwitch);
    sheet_.drawRound(panel, scaled(radius), colors.background, noticeAlpha);
    drawPart(panel, scaled(radius), {.x = panel.x, .y = panel.y, .width = width, .height = scaled(bar)}, !colors.isOff, colors.plate);
    if (colors.hasIcon) {
        showBadgeIcon(change.icon, Box{.x = panel.x + scaled(side + (iconSide * 0.5F)), .y = rowMiddle}.grown(scaled(iconSide * 0.5F)),
                      colors.icon);
    }
}

/* A card whose lowest line runs out until it goes. */
void WheelObjects::showCountdown(const Change &change, float middle) {
    constexpr float height = 146.0F;
    constexpr float line = 10.0F;
    constexpr float radius = 31.0F;
    constexpr float side = 32.0F;
    constexpr float iconSide = 84.0F;
    constexpr float between = 22.0F;
    const NoticeColors colors(change);
    const float textMiddle = middle - scaled(line * 0.5F);
    const float textWidth = placeNameAndState(change, textMiddle);
    const float before = scaled(side + (colors.hasIcon ? iconSide + between : 0.0F));
    const float width = before + textWidth + scaled(side + (colors.isSwitch ? switchWidth + between : 0.0F));
    const Box panel = {.x = middleX - (width * 0.5F), .y = middle - scaled(height * 0.5F), .width = width, .height = scaled(height)};
    moveNameAndState(panel.x + before);
    sheet_.drawRound(panel, scaled(radius), colors.background, noticeAlpha);
    const uint64_t age = clockMicroseconds() - change.at;
    const float left = age < changeDuration ? static_cast<float>(changeDuration - age) / static_cast<float>(changeDuration) : 0.0F;
    Box lowest = {.x = panel.x, .y = panel.bottom() - scaled(line), .width = width, .height = scaled(line)};
    drawPart(panel, scaled(radius), lowest, false, colors.track);
    lowest.width = width * left;
    drawPart(panel, scaled(radius), lowest, !colors.isOff, colors.quiet);
    if (colors.hasIcon) {
        showBadgeIcon(change.icon, Box{.x = panel.x + scaled(side + (iconSide * 0.5F)), .y = textMiddle}.grown(scaled(iconSide * 0.5F)),
                      colors.icon);
    }
    if (colors.isSwitch) {
        drawSwitch(panel.right() - scaled(side + switchWidth), textMiddle, colors.isOff, colors.plate, colors.quiet);
    }
}

/* One line in a pill. Its edge runs between the two colors of the bars, and a little of them shines
 * through. Off has a quiet edge and quiet texts, made from the background and the text color of the theme. */
void WheelObjects::showPill(const Change &change, float middle) {
    constexpr float height = 100.0F;
    constexpr float edge = 5.0F;
    constexpr float side = 42.0F; /* free at both ends */
    constexpr float iconSide = 56.0F;
    constexpr float between = 22.0F;
    constexpr float aroundLine = 28.0F;
    constexpr float lineHeight = 44.0F;
    constexpr float dot = 22.0F;
    constexpr float afterDot = 14.0F;
    constexpr float mostName = 820.0F;
    constexpr float mostValue = 520.0F;
    constexpr double litInside = 0.74;
    constexpr double quietInside = 0.90;
    const Theme &theme = config.theme;
    const uint32_t background = colorOf(theme, ColoredPart::Background);
    const uint32_t rowText = colorOf(theme, ColoredPart::RowText);
    const bool isSwitch = change.state != Change::State::Other;
    const bool isOff = change.state == Change::State::Off;
    const bool hasIcon = theme.showsIcons && change.icon != 0;
    const uint32_t quiet = mixed(background, rowText, 0.66F);

    TextSpan name = {
        .text = change.name,
        .size = sized(44.0F),
        .color = isOff ? mixed(background, rowText, 0.82F) : rowText,
        .font = static_cast<TextFont>(theme.rowFont),
    };
    TextSpan now = {
        .text = isSwitch ? (isOff ? "Off" : "On") : change.value,
        .size = sized(40.0F),
        .color = isOff ? quiet : colorOf(theme, ColoredPart::ValueText),
        .font = static_cast<TextFont>(theme.rowFont),
    };
    placeLines(title_, middleX, middle, scaled(mostName * 0.5F), {&name, 1});
    placeLines(note_, middleX, middle, scaled(mostValue * 0.5F), {&now, 1});
    const float nameWidth = title_.textWidth();
    const float nowWidth = note_.textWidth();
    const float before = scaled(side + (hasIcon ? iconSide + between : 0.0F));
    const float ofDot = scaled(isSwitch ? dot + afterDot : 0.0F);
    const float width = before + nameWidth + scaled(aroundLine * 2.0F) + ofDot + nowWidth + scaled(side);
    const float left = middleX - (width * 0.5F);
    const float line = left + before + nameWidth + scaled(aroundLine);
    const float dotX = line + scaled(aroundLine);
    title_.set("x", left + before + (nameWidth * 0.5F) - scaled(mostName * 0.5F));
    note_.set("x", dotX + ofDot + (nowWidth * 0.5F) - scaled(mostValue * 0.5F));

    const auto centered = [&](float x, float across, float down) {
        return Box{.x = x, .y = middle - scaled(down * 0.5F), .width = across, .height = scaled(down)};
    };
    const Box all = centered(left, width, height);
    const Box inside = centered(left + scaled(edge), width - scaled(edge * 2.0F), height - (edge * 2.0F));
    const Box light = centered(dotX, scaled(dot), dot);
    drawLit(all, scaled(height * 0.5F), isOff, mixed(background, rowText, 0.30F));
    sheet_.drawRound(inside, scaled((height * 0.5F) - edge), background, isOff ? quietInside : litInside);
    sheet_.drawRound(centered(line - scaled(1.5F), scaled(3.0F), lineHeight), 0.0F, rowText, 0.28);
    if (isSwitch && isOff) {
        sheet_.drawFrame(light, scaled(dot * 0.5F), scaled(4.0F), quiet);
    } else if (isSwitch) {
        sheet_.drawEllipse(light, colorOf(theme, ColoredPart::ValueText));
    }
    if (hasIcon) {
        const uint32_t chosen = theme.colors[static_cast<int32_t>(ColoredPart::Icons)];
        showBadgeIcon(change.icon, centered(left + scaled(side), scaled(iconSide), iconSide),
                      isOff ? quiet : (chosen != noColor ? chosen : rowText));
    }
}

/* A card with the icon in a badge, the name, what it is now below, and a switch. On has the colors of
 * the theme, and off is grey with everything quieter. */
void WheelObjects::showCard(const Change &change, float middle) {
    constexpr float height = 136.0F;
    constexpr float radius = 40.0F;
    constexpr float side = 34.0F; /* free at both ends */
    constexpr float badge = 88.0F;
    constexpr float between = 28.0F;
    constexpr uint32_t offBadge = 0x3A3A3E;
    constexpr uint32_t offSwitch = 0x4A4A50;
    constexpr uint32_t offKnob = 0x9A9AA0;
    const Theme &theme = config.theme;
    const bool isSwitch = change.state != Change::State::Other;
    const bool isOff = change.state == Change::State::Off;
    const bool hasIcon = theme.showsIcons && change.icon != 0;

    TextSpan name = {
        .text = change.name,
        .size = sized(46.0F),
        .color = isOff ? 0xD8D8DAU : colorOf(theme, ColoredPart::TitleText),
        .font = static_cast<TextFont>(theme.titleFont),
    };
    TextSpan now = {
        .text = isSwitch ? (isOff ? "Off" : "On") : change.value,
        .size = sized(34.0F),
        .color = isOff ? quietColor : colorOf(theme, ColoredPart::ValueText),
        .font = static_cast<TextFont>(theme.rowFont),
    };
    /* Both are measured in the middle of the screen first, and then go to their place. */
    placeLines(title_, middleX, middle - scaled(23.0F), scaled(mostText * 0.5F), {&name, 1});
    placeLines(note_, middleX, middle + scaled(29.0F), scaled(mostText * 0.5F), {&now, 1});
    const float titleWidth = title_.textWidth();
    const float noteWidth = note_.textWidth();
    const float textWidth = titleWidth > noteWidth ? titleWidth : noteWidth;
    const float before = scaled(side + (hasIcon ? badge + between : 6.0F));
    const float after = scaled(side + (isSwitch ? switchWidth + between : 6.0F));
    const float width = before + textWidth + after;
    const float left = middleX - (width * 0.5F);
    const auto placeText = [&](const gfx::Text &text, float itsWidth) {
        text.set("x", left + before + (itsWidth * 0.5F) - scaled(mostText * 0.5F));
    };
    placeText(title_, titleWidth);
    placeText(note_, noteWidth);

    const auto round = [&](float x, float across, float down) {
        return Box{.x = x, .y = middle - scaled(down * 0.5F), .width = scaled(across), .height = scaled(down)};
    };
    const Box panel = {.x = left, .y = middle - scaled(height * 0.5F), .width = width, .height = scaled(height)};
    sheet_.drawRound(panel, scaled(radius), colorOf(theme, ColoredPart::Background), noticeAlpha);
    if (hasIcon) {
        constexpr float iconSide = 58.0F;
        const float x = left + scaled(side);
        drawLit(round(x, badge, badge), scaled(badge * 0.5F), isOff, offBadge);
        showBadgeIcon(change.icon, round(x + scaled((badge - iconSide) * 0.5F), iconSide, iconSide), isOff ? quietColor : white);
    }
    if (isSwitch) {
        drawSwitch(left + width - scaled(side + switchWidth), middle, isOff, offSwitch, offKnob);
    }
}

/* Under the middle of the screen, where it does not hide what the player looks at. */
void WheelObjects::showChanged(const Change &change) {
    constexpr float y = 1560.0F;
    constexpr float rise = 26.0F; /* it comes from a little below */
    const float presence = presenceOf(change);
    const float middle = y + (scaled(rise) * (1.0F - presence));
    gradient_.setColors(
        {
            .left = colorOf(config.theme, ColoredPart::SelectionLeft),
            .right = colorOf(config.theme, ColoredPart::SelectionRight),
        },
        1.0);
    sheet_.clear();
    note_.setVisible(true);
    slices_[0].text.setVisible(false);
    if (!NoticeColors(change).hasIcon) {
        slices_[0].icon.hide();
    }
    switch (static_cast<NoticeStyle>(config.theme.notice)) {
    case NoticeStyle::Pill: showPill(change, middle); break;
    case NoticeStyle::Card: showCard(change, middle); break;
    case NoticeStyle::Medallion: showMedallion(change, middle); break;
    case NoticeStyle::ColorBlock: showColorBlock(change, middle); break;
    case NoticeStyle::SmallMenu: showSmallMenu(change, middle); break;
    case NoticeStyle::Countdown: showCountdown(change, middle); break;
    case NoticeStyle::Default: isPrecise(config.theme) ? showMedallion(change, middle) : showPill(change, middle); break;
    }
    for (int32_t i = 1; i < mostSlices; i++) {
        slices_[i].hide();
    }
    wheel_.set("alpha", static_cast<double>(presence));
    wheel_.setVisible(presence > 0.0F);
}

/* Render-thread state. */
WheelObjects objects;

} // namespace

constinit WheelView wheelView = {};

void renderWheel() {
    const Change *const changed = wheelView.changed.load();
    if (isGamePaused() || (wheelView.mode.load() == WheelMode::Closed && !changed) || !objects.prepare()) {
        objects.hide();
    } else if (wheelView.mode.load() != WheelMode::Closed) {
        objects.update();
    } else {
        objects.showChanged(*changed);
    }
}

void forgetWheelObjects() {
    objects.forget();
}

void takeWheelOutOfHud() {
    objects.leave();
}

} // namespace ol
