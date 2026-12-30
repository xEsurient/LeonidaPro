#pragma once

#include "ol/ol.hpp"

/* A ready-made version of a vehicle: its paint, wheels and other parts. */
class VehicleLook {
  public:
    constexpr VehicleLook() = default;
    constexpr VehicleLook(uint32_t variant, uint16_t name, uint16_t detail)
        : variant_(variant), name_(name), detail_(detail) {}

    [[nodiscard]] const char *name() const;
    [[nodiscard]] ol::VehicleVariant variant() const;

  private:
    uint32_t variant_ = 0;
    uint16_t name_ = 0;   /* its place in the text with all names */
    uint16_t detail_ = 0; /* its number in the list of details */
};

static_assert(sizeof(VehicleLook) == 8, "there are more than 6000 of them");

/* All versions of one model. */
ol::List<const VehicleLook> looksOf(uint64_t model);

enum class VersionGroup : uint8_t { Special, Police, Military };

/* A version that is in the list of vehicles by its own name. */
struct NamedVersion {
    const char *name = "";
    uint64_t model = 0;
    ol::VehicleVariant variant;
    VersionGroup group = VersionGroup::Special;
};

ol::List<const NamedVersion> namedVersions();
