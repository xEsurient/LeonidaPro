#pragma once

#include "common/entity_data.hpp"

/* What the game keeps about the engines of a vehicle and its nitro tank. The places are the same on every system. */
struct EngineData {
    uint8_t unknown1[0xa4];
    float nitro;
    float nitroRoom; /* 0 for no tank */
    uint8_t unknown2[0x40];
    uint32_t engines;
    uint32_t firstEngine[2]; /* a pointer, which is not at a multiple of 8 for the compiler */
};

static_assert(offsetof(EngineData, nitro) == 0xa4 && offsetof(EngineData, nitroRoom) == 0xa8 &&
                  offsetof(EngineData, engines) == 0xec && offsetof(EngineData, firstEngine) == 0xf0,
              "it must match the game");

/* One of the engines. Their speeds are in radians per second. */
struct EngineParts {
    uint8_t unknown1[0x34];
    float revs;
    uint8_t unknown2[0x38];
    float most;
    float idle;
};

static_assert(offsetof(EngineParts, revs) == 0x34 && offsetof(EngineParts, most) == 0x70 && offsetof(EngineParts, idle) == 0x74,
              "it must match the game");

/* What the game keeps about the gears of a vehicle. The first gears drive backwards. */
struct GearboxData {
    uint8_t unknown1[0x10];
    uint32_t vehicle[2]; /* a pointer to the object */
    uint32_t handling[2]; /* a pointer to the part with the gears */
    uint8_t unknown2[0x48];
    float clutch; /* 1 when it holds, 0 when it is open */
    uint8_t unknown3[0x28];
    float ratio; /* below 0 for backwards */
    uint8_t unknown4[0x3c];
    int32_t gear;
    uint8_t unknown5[4];
    int32_t wanted; /* the gear that it changes to. The game keeps it between `highest` and `lowest`. */
    uint8_t unknown6[4];
    int32_t gears; /* with those for backwards */
    int32_t highest;
    int32_t lowest;
    uint8_t unknown7[8];
    int32_t firstForwards;
};

static_assert(offsetof(GearboxData, vehicle) == 0x10 && offsetof(GearboxData, handling) == 0x18 &&
                  offsetof(GearboxData, clutch) == 0x68 && offsetof(GearboxData, ratio) == 0x94 &&
                  offsetof(GearboxData, gear) == 0xd4 && offsetof(GearboxData, wanted) == 0xdc && offsetof(GearboxData, gears) == 0xe4 &&
                  offsetof(GearboxData, highest) == 0xe8 && offsetof(GearboxData, lowest) == 0xec &&
                  offsetof(GearboxData, firstForwards) == 0xf8,
              "it must match the game");

/* The part of a vehicle's handling that `GearboxData::handling` leads to. The game reads the electric flag when it makes the
 * gearbox: with it there is no way to change gears. In the game it is set for the electric cars, the electric Caddies, the mobility
 * scooters and the electric bicycle, and for none of the scooters, quads and buggies that have one gear but burn petrol. */
struct GearsHandling {
    uint8_t unknown1[0xb5];
    uint8_t isElectric;
    uint8_t unknown2[2];
    uint32_t ratios[2]; /* a pointer to one for each gear, below 0 for backwards */
};

static_assert(offsetof(GearsHandling, isElectric) == 0xb5 && offsetof(GearsHandling, ratios) == 0xb8, "it must match the game");

/* Where the engines are for a vehicle, or 0. */
uintptr_t enginesOf(const ol::Vehicle &vehicle);

/* A gearbox that looks as it should. */
struct Gearbox {
    uintptr_t place = 0; /* or 0 for a vehicle without one, such as a boat */
    uintptr_t handling = 0;
    bool isElectric = false;
    GearboxData data = {};

    [[nodiscard]] int32_t forwards() const { return data.gears - data.firstForwards; }

    /* How many times faster the engine turns in the one gear than in the other, or 0. */
    [[nodiscard]] float between(int32_t gear, int32_t other) const;
};

Gearbox gearboxOf(const ol::Vehicle &vehicle);

/* The revs as a part of the most, or below 0 when they are not known. */
float revsOf(const ol::Vehicle &vehicle);

/* What the dashboard of a vehicle shows. */
struct Dashboard {
    static constexpr int32_t reverse = -1;
    static constexpr int32_t neutral = 0;
    static constexpr int32_t drive = -2; /* an electric car, which only has this and reverse */

    bool hasRevs = false; /* or else both numbers below are 0 */
    float revs = 0.0F;    /* a minute */
    float most = 0.0F;    /* the engine goes no faster */
    float told = 0.0F;    /* what the game says: the same as `revs`, or more in a slow electric car */
    bool isElectric = false;
    bool hasGear = false; /* not for a petrol engine with a single gear, and not for boats and aircraft */
    int32_t gear = neutral;
    int32_t gears = 0; /* forwards */
};

/* Only what fits together: a vehicle can have no engine, and another version of the game can keep it elsewhere. */
Dashboard dashboardOf(const ol::Vehicle &vehicle, float speed);
