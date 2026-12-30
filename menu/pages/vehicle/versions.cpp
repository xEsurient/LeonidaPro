#include "vehicle/vehicle.hpp"

#include "common/common.hpp"
#include "vehicle/looks.hpp"

using namespace ol;

/* Every ready-made version of each vehicle: a page with the kinds, one with the vehicles, and one with the versions. */

namespace {

constexpr int32_t mostShown = 80;     /* vehicles of one kind */
constexpr int32_t mostVersions = 160; /* of one vehicle */

int32_t shownKind;
VehicleModel shownModel;

Item kindItems[vehicleKinds];
char kindLabels[vehicleKinds][40];
Page kindPages[vehicleKinds];
Item vehicleItems[mostShown];
char vehicleLabels[mostShown][64];
Page vehiclePages[mostShown];
static_assert(mostVersions <= longList::mostRows);

/* The ones there is room for. */
List<const VehicleLook> versionsOf(const VehicleInfo &info) {
    const List<const VehicleLook> all = looksOf(static_cast<uint64_t>(info.model));
    return {all.begin(), clamp(all.size(), 0, mostVersions)};
}

List<const VehicleInfo> shownVehicles(int32_t kind) {
    const List<const VehicleInfo> all = vehiclesOf(static_cast<VehicleKind>(kind));
    return {all.begin(), clamp(all.size(), 0, mostShown)};
}

void spawn(const Item &item) {
    const VehicleVariant look = item.context<VehicleLook>().variant();
    spawnVehicle(shownModel, {}, look);
}

void openVehicle(const Page &page) {
    const VehicleInfo &info = shownVehicles(shownKind)[static_cast<int32_t>(&page - vehiclePages)];
    const List<const VehicleLook> versions = versionsOf(info);
    shownModel = info.model;
    longList::take(vehiclePages);
    for (int32_t i = 0; i < versions.size(); i++) {
        longList::rows[i] = Action(versions[i].name(), spawn).with(&versions[i]).needs(needs<vehicleNeeds>);
    }
}

void openKind(const Page &page) {
    shownKind = static_cast<int32_t>(&page - kindPages);
    const List<const VehicleInfo> vehicles = shownVehicles(shownKind);
    for (int32_t i = 0; i < vehicles.size(); i++) {
        const VehicleInfo &info = vehicles[i];
        const int32_t versions = versionsOf(info).size();
        TextWriter(vehicleLabels[i]).append(info.englishName, " (", versions, ")");
        vehiclePages[i] = {
            .title = info.englishName, .items = {longList::rows, versions}, .opened = openVehicle, .keepsRows = true};
        vehicleItems[i] = Submenu(vehicleLabels[i], vehiclePages[i]).with(&info);
    }
}

void openKinds(const Page & /*page*/) {
    for (int32_t i = 0; i < vehicleKinds; i++) {
        const auto kind = static_cast<VehicleKind>(i);
        const int32_t vehicles = shownVehicles(i).size();
        TextWriter(kindLabels[i]).append(nameOf(kind), " (", vehicles, ")");
        kindPages[i] = {
            .title = nameOf(kind),
            .items = {vehicleItems, vehicles},
            .opened = openKind,
            .picture = [](const Item &item) { return item.context<VehicleInfo>().picture; },
            .keepsRows = true,
        };
        kindItems[i] = Submenu(kindLabels[i], kindPages[i]).icon(iconOf(kind));
    }
}

} // namespace

const Page versionsPage = {.title = "Every version", .items = kindItems, .opened = openKinds};
