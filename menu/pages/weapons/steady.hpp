#pragma once

#include "camera/camera.hpp"
#include "common/lens.hpp"

/*
 * Keeps marks on the picture that they are shown with. The menu draws at the start of a frame, before the game moves people
 * and the camera, so everything is where it was one picture ago: a metre at 110 km/h. When the camera of the same frame is
 * ready, the bars go to where they belong now. Nothing is guessed, so a sudden stop or a cut is right too.
 */
namespace steady {

/* One mark: a place in the world and all bars that belong to it. */
struct Piece {
    uintptr_t object = 0;
    ol::Vec3 place;
    ScreenBox box;
    int32_t first = 0; /* of its bars, counted from the first of all */
    int32_t line = -1; /* which one goes to the bottom of the screen, or -1 */
};

inline constexpr ScreenPoint lineStart = {.x = 0.5F, .y = 1.0F};

/* Around everything that is drawn in a frame. begin() returns false in the rare case that the last frame is still being
 * changed. `covered` stays there until the next begin(). */
bool begin(const Lens &lens, ol::KeptDrawings &kept, ol::List<const ScreenBox> covered, float line);
void add(const Piece &piece); /* once its bars are drawn */
void end();

/* No marks in this frame. */
void forget();

/* No marks for longer, so the camera needs no look any more. */
void stop();

void reset(); /* at the start of the menu */

} // namespace steady
