#pragma once

#include "common/fixed_list.hpp"

#include "ol/ol.hpp"

/* The cars that Jason and Lucia own in the game itself, such as those that the phone lists. The menu's own garage
 * (garage.hpp) has nothing to do with them. Everything here only reads. From OpenLeonidaMenu (MIT). */

namespace owned {

struct Car {
    static constexpr int32_t most = 40;

    uint32_t id = 0;      /* 0 for none; the game's, for as long as the save lives */
    uint32_t nameKey = 0; /* the same as VehicleInfo::textKey */
    uint32_t user = 0;    /* jason, lucia, or 0 while neither has it out */
    bool isInGarage = false;
};

inline constexpr uint32_t jason = 0x072b3ff4;
inline constexpr uint32_t lucia = 0xd058819f;

using Cars = FixedList<Car, Car::most>;

/* Returns false when the game does not have the list as this menu knows it. */
bool readCars(Cars &cars);

/* Or nullptr for one that the menu does not know. */
const ol::VehicleInfo *infoOf(const Car &car);

/* In the player's language when the game has it. nullptr when there is no name. */
const char *nameOf(const Car &car);

/* A mark of the game's map for a car of theirs. */
struct Mark {
    uint32_t number = 0; /* the game's; a later mark gets another one */
    ol::Vec3 position;

    explicit operator bool() const { return number != 0; }
};

inline constexpr int32_t mostMarks = 16;
using Marks = FixedList<Mark, mostMarks>;

/* Returns false when the game's list of marks is not as this menu knows it. */
bool readMarks(Marks &marks);

/* The model of a car that was seen at a mark, as its name key, which stays known once the car is far away again. */
void rememberSeen(uint32_t mark, uint32_t nameKey);
/* Or 0. */
uint32_t seenAt(uint32_t mark);
void forgetSeen();

/* The scripts of the game know where a car in use is, and one of them delivers cars. Their memory is large and nothing
 * tells the places in it, so this goes through a part of it in each frame. */
class ScriptSearch {
  public:
    /* Begins again, with the cars that there are now. */
    void start();
    /* What it found is about a world that may be gone. */
    void forget() {
        isRunning_ = false;
        delivery_ = 0;
        places_.clear();
    }

    /* Call it in every frame. */
    void update();

    [[nodiscard]] bool isRunning() const { return isRunning_; }

    /* How many places of cars it found, for the log. */
    [[nodiscard]] int32_t places() const { return places_.size(); }

    /* The car that the scripts have at this place, or 0. */
    [[nodiscard]] uint32_t carAt(const ol::Vec3 &position) const;

    /* How far the closest place of this car is from there, squared, or a very large number when none is known. */
    [[nodiscard]] float distanceSquared(uint32_t id, const ol::Vec3 &position) const;

    /* What delivers cars, or 0. Checked again with each call, as a load moves it. */
    [[nodiscard]] uintptr_t delivery() const;

  private:
    struct Place {
        uint32_t id;
        ol::Vec3 position;
    };

    void look(uintptr_t start, const uint64_t *words, int32_t count);
    void lookForMarked(uintptr_t address, uint64_t before, uint64_t word);
    [[nodiscard]] bool isAtMark(const ol::Vec3 &position) const;

    bool isRunning_ = false;
    uint64_t searched_ = 0;
    uint64_t before_ = 0; /* the last word of the part before */
    uintptr_t delivery_ = 0;
    Cars cars_;
    Marks marks_;
    FixedList<Place, 16> places_;
};

/* What the script that delivers says about itself. */
struct DeliveryState {
    bool isBusy = false;
    uint32_t freeOnes = 0; /* that were used today */
};
DeliveryState deliveryState(uintptr_t delivery);

/* Tells the game's scripts what the phone tells them when the player has a car brought. */
void sendOrder(const Car &car, ol::VehicleModel model);

inline constexpr auto listNeeds = ol::listOf<menu::addresses::ownedVehicles, menu::addresses::mapMarks,
                                             menu::addresses::scriptMemory, menu::addresses::scriptMemorySize>;
inline constexpr auto orderNeeds = ol::listOf<listNeeds, menu::addresses::scriptEvent>;

} // namespace owned
