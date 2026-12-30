#pragma once

#include "ol/vehicle.hpp"

/* Free room for a vehicle that comes down somewhere. After landing.cpp of OpenLeonidaMenu (MIT). */

namespace ol {

/* Of its model, in metres. */
struct VehicleSize {
    float halfLength = 0.0F;
    float halfWidth = 0.0F;
    float height = 0.0F;
    float bottom = 0.0F; /* how far its lower side is below its position */

    static VehicleSize of(const Entity &vehicle);

    /* False for a model without a size. */
    explicit operator bool() const { return height > 0.0F; }
};

/* How a vehicle stands. The way is level and of length 1. */
struct VehiclePlace {
    Vec3 ground; /* below its middle */
    Vec3 way;    /* forward */
};

/* The ground of the world near a place, up to `above` over it and `below` under it. */
bool groundNear(const Vec3 &place, float above, float below, const Entity &ignored, Vec3 &ground);

/* Whether it needs ground below it: not a boat or a train. */
bool standsOnGround(const Vehicle &vehicle);

/* Looks for the nearest place where a vehicle can stand, one place in every frame: the wished one first, then round
 * it up to some 25 m away. No wall may be in between. From inside a building, or when there is none, it takes one that
 * is under the open sky, also behind a wall. */
class VehicleSpot {
  public:
    enum class State : uint8_t { Looking, Found, Nothing };

    /* `ground` is on the ground. The trailer needs room as well, in the same way as it is behind the vehicle now;
     * it may be empty. Neither of the two is in the way, so they must be held somewhere apart. */
    void start(const Vehicle &vehicle, const VehiclePlace &wish, const Vehicle &trailer, const VehiclePlace &itsPlace);

    /* The same place and vehicle again, without the trailer. */
    void leaveTrailer();

    State update();

    [[nodiscard]] const VehiclePlace &place() const { return found_; }

  private:
    void begin(bool underSky);
    bool tryNext();
    [[nodiscard]] bool fits(const VehiclePlace &place) const;

    Vehicle vehicle_;
    Vehicle trailer_;
    VehicleSize size_;
    VehicleSize trailerSize_;
    VehiclePlace wish_;
    VehiclePlace trailerFrom_; /* seen from the vehicle: to the right, forward and up */
    VehiclePlace found_;
    int32_t next_ = 0;
    bool isUnderSky_ = false; /* what it takes in this round */
};

/* Something in the axes of a vehicle, and back. */
VehiclePlace seenFrom(const VehiclePlace &from, const VehiclePlace &place);
VehiclePlace placedFrom(const VehiclePlace &from, const VehiclePlace &seen);

/* Puts it on its wheels there. */
void putVehicle(const Vehicle &vehicle, const VehiclePlace &place);

} // namespace ol
