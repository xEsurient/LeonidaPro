#pragma once

#include "common/screen_box.hpp"

/* The direction that is square to both. */
ol::Vec3 crossOf(const ol::Vec3 &a, const ol::Vec3 &b);

/*
 * Where places in the world are on the screen, worked out from a few that the game is asked for in each frame. So it
 * fits every camera, field of view and picture format, costs no native for each place, and also knows places beside the
 * picture, which the game does not.
 */
class Lens {
  public:
    /* Once in a frame, before the others. Returns false when there is no picture of the world. */
    bool update();

    /* Returns false for a place behind the camera. It may be beside the picture: then `point` is not from 0 to 1. */
    bool find(const ol::Vec3 &place, ScreenPoint &point) const;

    /* The same, near enough to say whether something is in the picture. It never asks the game. */
    bool work(const ol::Vec3 &place, ScreenPoint &point) const;

    /* The same for a way from the camera. */
    bool workWay(const ol::Vec3 &way, ScreenPoint &point) const;

    /* Metres in front of the camera, or less than 0. */
    [[nodiscard]] float depthOf(const ol::Vec3 &place) const { return (place - camera_).dot(forward_); }

    /* How high something of this many metres is on the screen, from 0 to 1. */
    [[nodiscard]] float heightOf(float metres, float depth) const { return metres * scale_ / depth; }

    [[nodiscard]] const ol::Vec3 &camera() const { return camera_; }

    /* False when the game's answers do not fit together. Then find() asks the game. */
    [[nodiscard]] bool isExact() const { return isExact_; }

  private:
    [[nodiscard]] bool solve(float slope);
    [[nodiscard]] bool isRight(float slope) const;
    [[nodiscard]] float nearSquare() const;
    [[nodiscard]] ol::Vec3 nearPlace(float right, float up) const;
    bool moveToPicture();

    static constexpr float widest = 0.25F; /* a slope: metres to the side for each metre ahead */

    ol::Vec3 camera_;
    ol::Vec3 right_;
    ol::Vec3 up_;
    ol::Vec3 forward_;
    ol::Vec3 across_; /* each times right, up and forward gives x and y, and what to divide them by */
    ol::Vec3 down_;
    ol::Vec3 divisor_;
    ol::Vec3 middle_;                /* of the square that was asked for: x and y, and what to divide them by */
    float slope_ = widest;
    float scale_ = 1.0F;
    bool isExact_ = false;
};

inline constexpr auto lensNeeds =
    ol::listOf<screenBoxNeeds, ol::natives::cameraPosition, ol::addresses::cameraForward>;
