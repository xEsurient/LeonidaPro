#pragma once

#include "ol/ol.hpp"

/* Marks around things in the world, for one frame. */

/* A place on the screen, from 0 to 1. */
struct ScreenPoint {
    float x = 0.0F;
    float y = 0.0F;
};

/* Returns false when it is not on the screen. */
bool findPoint(const ol::Vec3 &place, ScreenPoint &point);

/* `line` is how thick it is on the stage. What is beside the screen is left out. */
void drawLine(const ScreenPoint &from, const ScreenPoint &to, uint32_t color, float line = 4.0F);

/* The bar that such a line is. Returns false when nothing of it is on the screen. */
struct Stroke {
    ScreenPoint middle;
    float length = 0.0F; /* on a screen that is a square of 1 by 1 */
    float thickness = 0.0F;
    float angle = 0.0F;
};
bool findStroke(const ScreenPoint &from, const ScreenPoint &to, float line, Stroke &stroke);

void drawDot(const ScreenPoint &middle, float size, uint32_t color);
/* Around a point. The size is on the stage, and `alpha` up to 255. */
void drawBlockAt(const ScreenPoint &middle, float width, float height, uint32_t color, int32_t alpha);
/* The radius is a part of the height of the screen. */
void drawCircle(const ScreenPoint &middle, float radius, uint32_t color, float line = 4.0F, int32_t corners = 12);

/* A part of the screen, from 0 to 1. */
struct ScreenBox {
    float left = 1.0F;
    float top = 1.0F;
    float right = 0.0F;
    float bottom = 0.0F;

    /* Makes room for a point. */
    void include(const ScreenPoint &point);

    [[nodiscard]] bool overlaps(const ScreenBox &other) const {
        return left < other.right && right > other.left && top < other.bottom && bottom > other.top;
    }
};

/* The whole of it. */
inline constexpr ScreenBox wholeScreen = {.left = 0.0F, .top = 0.0F, .right = 1.0F, .bottom = 1.0F};

/* Shortens a line to the part of it inside of the box. Returns false when there is none. */
bool cutLine(ScreenPoint &from, ScreenPoint &to, const ScreenBox &box);

void drawBlock(const ScreenBox &box, uint32_t color); /* filled */
void drawOutline(const ScreenBox &box, uint32_t color, float line = 4.0F);

/* A filled bar on its left side, from the bottom up. `part` is from 0 to 1. */
void drawMeter(const ScreenBox &box, float part, uint32_t color);
constexpr int32_t meterBars(float part) {
    return part < 1.0F ? 2 : 1;
}

/* Below the box, in the middle. Returns false when the overlay has no line left. */
bool writeBelow(const ScreenBox &box, const char *text, uint32_t color);

inline constexpr auto screenBoxNeeds = ol::listOf<menu::natives::screenPosition, menu::natives::drawBar>;
