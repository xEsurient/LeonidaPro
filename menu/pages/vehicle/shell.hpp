#pragma once

#include "ol/ol.hpp"

/* An object around a vehicle that nobody sees: the vehicle still drives or flies, but looks like the object. From
 * OpenLeonidaMenu (MIT). There, the game attaches the object. On firmware 14.42 that did nothing, and the object stayed
 * where it was made. So this moves it along in each frame, and only attaches it when that does not work. */
class Shell {
  public:
    /* How the object sits on the vehicle, seen from the middle of the vehicle. */
    struct Place {
        ol::Vec3 offset;
    };

    void put(const ol::Entity &object, const ol::Vehicle &vehicle);

    /* Every frame, with where the vehicle is now. */
    void follow(const ol::Vec3 &position, const Place &place) const;

    /* Lets the game do it, when follow() does not move it. */
    void attach(const Place &place);
    [[nodiscard]] bool isAttached() const { return isAttached_; }

    /* The object goes, and the vehicle looks like itself again. */
    void takeOff();

    /* Now and then: what the game made of a new object can come some frames after it, and would be solid. */
    void keep() const;

    /* An empty one when there is none, or it is gone. */
    [[nodiscard]] ol::Entity object() const { return object_ ? object_ : ol::Entity(); }

    /* When the menu starts, without touching anything. */
    void forget();

    static constexpr auto needs =
        ol::listOf<ol::vehicleNeeds, ol::propNeeds, ol::Entity::removeNeeds, ol::Vehicle::seatNeeds,
                   ol::natives::entityVisible, ol::natives::entityPosition, menu::natives::entityAttach,
                   ol::natives::entityDetach, menu::natives::entityHold, ol::Entity::moveNeeds, ol::natives::entityFreeze,
                   ol::natives::entitySetVelocity, menu::natives::entityCollision,
                   menu::addresses::entityShow>;

  private:
    void makePassable() const;

    ol::Entity object_;
    ol::Vehicle vehicle_;
    bool isAttached_ = false;
};
