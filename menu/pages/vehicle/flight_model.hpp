#pragma once

#include "ol/ol.hpp"

/* How a car flies: only the calculation, see car_flight.hpp for the rest. It is much simpler than a real plane: the car goes
 * where its nose points, and falls when it is too slow. The idea is from OpenLeonidaMenu (MIT). */
class FlightModel {
  public:
    /* What the game says about the car in this frame. */
    struct Body {
        ol::Vec3 velocity;
        ol::Vec3 forward = {.y = 1.0F};
        ol::Vec3 right = {.x = 1.0F};
        float height = 0.0F; /* of its middle above the ground or water */
    };

    /* The sticks from -1 to 1. */
    struct Controls {
        float pitch = 0.0F; /* nose up */
        float roll = 0.0F;  /* to the right */
        float yaw = 0.0F;   /* to the left */
        bool faster = false;
        bool slower = false;
    };

    /* What it should do, the turning in radians per second as Entity::setSpin wants it. */
    struct Motion {
        ol::Vec3 velocity;
        float pitch = 0.0F;
        float roll = 0.0F;
        float yaw = 0.0F;
    };

    /* Every frame, with the top speed in metres per second. Returns false while it drives as always. */
    bool update(const Body &body, const Controls &controls, float topSpeed, float seconds, Motion &motion);

    /* It drives again. */
    void end();

    [[nodiscard]] bool isFlying() const { return isFlying_; }

    /* How fast it must be to take off. Sooner for a low top speed. */
    static float takeOffSpeed(float topSpeed);

  private:
    [[nodiscard]] bool canStart(const Body &body, const Controls &controls, float takeOff) const;
    [[nodiscard]] bool hasLanded(const Body &body, const Controls &controls, float takeOff) const;
    void turn(const Body &body, const Controls &controls, float speed, float takeOff, float seconds);

    bool isFlying_ = false;
    bool hasLeftGround_ = false;
    bool mustLetGo_ = false;   /* of the stick, before it takes off again */
    float restSeconds_ = 0.0F; /* after a crash */
    float fall_ = 0.0F;        /* metres per second, besides where the nose points */
    ol::Vec3 given_;           /* the last velocity it got */
    Motion spin_;              /* only how it turns */
};
