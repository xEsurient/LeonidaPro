#include "common/screen_box.hpp"

#include "ol/box.hpp"

using namespace ol;

namespace {

/* The angle is counterclockwise. */
void drawBar(const ScreenPoint &middle, float width, float height, float angle, uint32_t color, int32_t alpha = 220) {
    constexpr int32_t everyTv = -1;
    menu::natives::drawBar.call(everyTv, middle.x, middle.y, width, height, angle, (color >> 16U) & 0xffU,
                                (color >> 8U) & 0xffU, color & 0xffU, alpha);
}

void drawBar(float left, float top, float right, float bottom, uint32_t color) {
    drawBar({.x = (left + right) * 0.5F, .y = (top + bottom) * 0.5F}, right - left, bottom - top, 0.0F, color);
}

} // namespace

// NOLINTNEXTLINE(misc-const-correctness): the native writes the place
bool findPoint(const Vec3 &place, ScreenPoint &point) {
    return menu::natives::screenPosition.call<bool>(place, &point.x, &point.y);
}

void ScreenBox::include(const ScreenPoint &point) {
    const auto [x, y] = point;
    left = x < left ? x : left;
    top = y < top ? y : top;
    right = x > right ? x : right;
    bottom = y > bottom ? y : bottom;
}

/* Liang and Barsky, 1984. */
bool cutLine(ScreenPoint &from, ScreenPoint &to, const ScreenBox &box) {
    const float across = to.x - from.x;
    const float down = to.y - from.y;
    const float ways[] = {-across, across, -down, down};
    const float rooms[] = {from.x - box.left, box.right - from.x, from.y - box.top, box.bottom - from.y};
    float start = 0.0F;
    float end = 1.0F;
    for (int32_t i = 0; i < count(ways); i++) {
        if (ways[i] == 0.0F) {
            if (rooms[i] < 0.0F) {
                return false;
            }
            continue;
        }
        const float part = rooms[i] / ways[i];
        if (ways[i] < 0.0F) {
            start = part > start ? part : start;
        } else {
            end = part < end ? part : end;
        }
    }
    if (start > end) {
        return false;
    }
    to = {.x = from.x + (across * end), .y = from.y + (down * end)};
    from = {.x = from.x + (across * start), .y = from.y + (down * start)};
    return true;
}

/* The game turns a bar while the screen is still a square of 1 by 1, and only then makes it as wide as it is. */
bool findStroke(const ScreenPoint &start, const ScreenPoint &end, float line, Stroke &stroke) {
    ScreenPoint from = start;
    ScreenPoint to = end;
    if (!cutLine(from, to, wholeScreen)) {
        return false;
    }
    const Vec3 onSquare = {.x = to.x - from.x, .y = to.y - from.y};
    const Vec3 onStage = {.x = onSquare.x * stageWidth, .y = onSquare.y * stageHeight};
    const float length = onSquare.length();
    if (length <= 0.0F) {
        return false;
    }
    stroke = {
        .middle = {.x = (from.x + to.x) * 0.5F, .y = (from.y + to.y) * 0.5F},
        .length = length,
        .thickness = line * onStage.length() / (length * stageWidth * stageHeight),
        .angle = headingOf(onSquare.y, onSquare.x),
    };
    return true;
}

void drawLine(const ScreenPoint &from, const ScreenPoint &to, uint32_t color, float line) {
    if (Stroke stroke; findStroke(from, to, line, stroke)) {
        drawBar(stroke.middle, stroke.length, stroke.thickness, stroke.angle, color);
    }
}

void drawDot(const ScreenPoint &middle, float size, uint32_t color) {
    drawBar(middle, size / stageWidth, size / stageHeight, 0.0F, color);
}

void drawBlockAt(const ScreenPoint &middle, float width, float height, uint32_t color, int32_t alpha) {
    drawBar(middle, width / stageWidth, height / stageHeight, 0.0F, color, alpha);
}

void drawCircle(const ScreenPoint &middle, float radius, uint32_t color, float line, int32_t corners) {
    const float across = radius * stageHeight / stageWidth;
    ScreenPoint last = {.x = middle.x + across, .y = middle.y};
    for (int32_t i = 1; i <= corners; i++) {
        const float angle = fullTurn * static_cast<float>(i) / static_cast<float>(corners);
        const ScreenPoint next = {.x = middle.x + (cos(angle) * across), .y = middle.y + (sin(angle) * radius)};
        drawLine(last, next, color, line);
        last = next;
    }
}

void drawBlock(const ScreenBox &box, uint32_t color) {
    drawBar(box.left, box.top, box.right, box.bottom, color);
}

void drawOutline(const ScreenBox &box, uint32_t color, float line) {
    const float across = line / stageWidth;
    const float down = line / stageHeight;
    const ScreenBox sides[] = {
        {.left = box.left, .top = box.top, .right = box.right, .bottom = box.top + down},
        {.left = box.left, .top = box.bottom - down, .right = box.right, .bottom = box.bottom},
        {.left = box.left, .top = box.top, .right = box.left + across, .bottom = box.bottom},
        {.left = box.right - across, .top = box.top, .right = box.right, .bottom = box.bottom},
    };
    for (const ScreenBox &side : sides) {
        if (side.overlaps(wholeScreen)) {
            drawBar(clamp(side.left, 0.0F, 1.0F), clamp(side.top, 0.0F, 1.0F), clamp(side.right, 0.0F, 1.0F),
                    clamp(side.bottom, 0.0F, 1.0F), color);
        }
    }
}

void drawMeter(const ScreenBox &box, float part, uint32_t color) {
    constexpr uint32_t empty = 0x202020;
    constexpr float gap = 6.0F / stageWidth;
    /* Thinner beside somebody far away. */
    const float width = clamp((box.bottom - box.top) * stageHeight * 0.05F, 4.0F, 10.0F) / stageWidth;
    const float right = box.left - gap;
    const float height = box.bottom - box.top;
    if (meterBars(part) > 1) {
        drawBar(right - width, box.top, right, box.bottom - (height * part), empty);
    }
    drawBar(right - width, box.bottom - (height * part), right, box.bottom, color);
}

bool writeBelow(const ScreenBox &box, const char *text, uint32_t color) {
    constexpr float width = 700.0F;
    constexpr float height = 52.0F;
    constexpr float gap = 4.0F;
    constexpr float lowest = 0.94F; /* so that it is on the screen */
    constexpr int32_t size = 30;
    const TextBox place = {
        .x = ((box.left + box.right) * 0.5F * stageWidth) - (width * 0.5F),
        .y = (clamp(box.bottom, 0.0F, lowest) * stageHeight) + gap,
        .width = width,
        .height = height,
        .align = Align::Center,
    };
    const TextSpan spans[] = {{.text = text, .size = size, .color = color}};
    return showOverlayText(place, spans);
}
