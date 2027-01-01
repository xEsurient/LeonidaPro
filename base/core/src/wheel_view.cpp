#include "core/wheel_view.hpp"

#include "core/html.hpp"
#include "core/images.hpp"
#include "core/nav.hpp"
#include "core/play.hpp"
#include "ol/angle.hpp"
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

/* Under the middle, where it does not hide what the player looks at: a badge with the icon, the name, what it is now, and a
 * switch. On has the colors of the theme, and off is grey with everything quieter. */
void WheelObjects::showChanged(const Change &change) {
    constexpr float y = 1560.0F;
    constexpr float height = 136.0F;
    constexpr float radius = 40.0F;
    constexpr float side = 34.0F; /* free at both ends */
    constexpr float badge = 88.0F;
    constexpr float between = 28.0F;
    constexpr float switchWidth = 92.0F;
    constexpr float switchHeight = 50.0F;
    constexpr float mostText = 900.0F;
    constexpr float rise = 26.0F; /* it comes from a little below */
    constexpr double panelAlpha = 0.90;
    constexpr uint32_t offBadge = 0x3A3A3E;
    constexpr uint32_t offSwitch = 0x4A4A50;
    constexpr uint32_t offKnob = 0x9A9AA0;
    const Theme &theme = config.theme;
    const bool isSwitch = change.state != Change::State::Other;
    const bool isOff = change.state == Change::State::Off;
    const bool hasIcon = theme.showsIcons && change.icon != 0;
    const float presence = presenceOf(change);
    const float middle = y + (scaled(rise) * (1.0F - presence));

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
    gradient_.setColors(
        {
            .left = colorOf(theme, ColoredPart::SelectionLeft),
            .right = colorOf(theme, ColoredPart::SelectionRight),
        },
        1.0);
    sheet_.clear();
    const Box panel = {.x = left, .y = middle - scaled(height * 0.5F), .width = width, .height = scaled(height)};
    sheet_.drawRound(panel, scaled(radius), colorOf(theme, ColoredPart::Background), panelAlpha);
    const auto drawLit = [&](const Box &box, float corner, uint32_t offColor) {
        if (isOff) {
            sheet_.drawRound(box, corner, offColor);
        } else {
            gradient_.place(box);
            sheet_.drawRound(box, corner, gradient_);
        }
    };
    if (hasIcon) {
        constexpr float iconSide = 58.0F;
        const float x = left + scaled(side);
        const gfx::Image &icon = slices_[0].icon;
        drawLit(round(x, badge, badge), scaled(badge * 0.5F), offBadge);
        slices_[0].icon.show(iconUrl(change.icon).text(), change.icon);
        slices_[0].icon.poll();
        icon.place(round(x + scaled((badge - iconSide) * 0.5F), iconSide, iconSide));
        iconTint_.moveTo(icon.object());
        iconTint_.set(isOff ? quietColor : white);
    } else {
        slices_[0].icon.hide();
    }
    if (isSwitch) {
        constexpr float gap = 7.0F;
        constexpr float knob = switchHeight - (2.0F * gap);
        const float x = left + width - scaled(side + switchWidth);
        drawLit(round(x, switchWidth, switchHeight), scaled(switchHeight * 0.5F), offSwitch);
        const float from = x + scaled(isOff ? gap : switchWidth - gap - knob);
        sheet_.drawEllipse(round(from, knob, knob), isOff ? offKnob : white);
    }
    note_.setVisible(true);
    slices_[0].text.setVisible(false);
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
