#pragma once

#include "core/vehicle_spot.hpp"

/* The trailer of a vehicle that teleports. The game moves the vehicle alone and leaves the trailer behind. So it is let
 * go first, held near the vehicle so that the game does not take it away, and hooked on again at the end. What hangs on
 * the hook of a tow truck stays where it is. After rig.cpp of OpenLeonidaMenu (MIT). */

namespace ol {

class Towed {
  public:
    /* Before the vehicle moves or is held. Forgets the one before. */
    void start(const Vehicle &puller);

    /* The game takes some frames for it. */
    [[nodiscard]] bool isLettingGo() const;

    /* It did not let go: then the trailer is left to the game. */
    void giveUp() { trailer_ = {}; }

    explicit operator bool() const { return static_cast<bool>(trailer_); }
    [[nodiscard]] const Vehicle &trailer() const { return trailer_; }
    [[nodiscard]] const VehiclePlace &place() const { return seen_; } /* as seen from the vehicle */

    void hold(const Vec3 &pullerPosition) const; /* above the vehicle, out of its way */
    void stopFall() const;

    /* Behind the vehicle, which is at its place. */
    void land(const VehiclePlace &puller);
    /* There is no room for it: back to where it was, without the vehicle. */
    void sendBack();

    /* For a moment after it landed. Call it every frame. */
    void update();

    /* Lets go of it where it is. */
    void release();
    void forget() { *this = {}; }

  private:
    void putAt(const VehiclePlace &place) const;
    void hookOn() const;

    Vehicle puller_;
    Vehicle trailer_;
    VehiclePlace seen_;
    VehiclePlace before_;  /* in the world */
    uint32_t landedAt_ = 0; /* a paced frame */
    bool isSettling_ = false;
};

} // namespace ol
