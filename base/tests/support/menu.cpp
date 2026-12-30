#include "menu.hpp"

namespace ol {

const char *const accentNames[] = {"Red", "Green", "Blue", nullptr};
const Accent accents[] = {
    {.left = 0xFF0000, .right = 0x800000},
    {.left = 0x00FF00, .right = 0x008000},
    {.left = 0x0000FF, .right = 0x000080, .light = 0x80FF40},
};

namespace test {

bool flag;
bool twins[2];
int32_t speed;
int32_t color;
float size;
uint32_t numbers[4];
char name[8];
int32_t inits;
int32_t frameCalls;
int32_t backgroundCalls;
Events events;
void (*onFrame)();
void (*onRender)();
void (*onHudGone)();
void (*onLeaveHud)();
bool isFeatureBusy;
void (*onTurnOff)();
bool plainSwitch;
uint64_t car;

constexpr Setting plainSettings[] = {{"plain", plainSwitch, false}};
Feature plainFeature = {.settings = plainSettings};

namespace {

constexpr IntRange speedRange = {.min = 0, .max = 10, .step = 1, .initial = 3};
constexpr FloatRange sizeRange = {.min = 0.5F, .max = 2.0F, .step = 0.25F, .initial = 1.0F, .decimals = 2};

constexpr Setting settings[] = {
    {"flag", flag, true},      {"speed", speed, speedRange},
    {"size", size, sizeRange}, {"color", color, accentNames, 1},
    {"numbers", numbers},      {"name", name},
};

const Feature feature = {
    .settings = settings,
    .init = [] { inits++; },
    .background = [] { backgroundCalls++; },
    .frame =
        [] {
            frameCalls++;
            if (onFrame) {
                onFrame();
            }
        },
    .events = &events,
    .render =
        [] {
            if (onRender) {
                onRender();
            }
        },
    .hudGone =
        [] {
            if (onHudGone) {
                onHudGone();
            }
        },
    .leaveHud =
        [] {
            if (onLeaveHud) {
                onLeaveHud();
            }
        },
    .isBusy = [] { return isFeatureBusy; },
};

const Feature emptyFeature = {};

constexpr Item innerItems[] = {
    Toggle("Flag", flag),
    Number("Speed", speed, speedRange, "x"),
    Toggle("Twin", twins[0]),
};
constexpr Page innerPage = {.title = "Inner Page", .items = innerItems};

/* The second one is square. */
constexpr Texture pictures[] = {{.name = 0xA1}, {.name = 0xB1, .square = true}, {}, {.name = 0xC1}};

constexpr Item pictureItems[] = {
    Section("Cars"),
    Info("Car A", nullptr).with(&pictures[0]),
    Info("Car B", nullptr).with(&pictures[1]),
    Info("No car", nullptr).with(&pictures[2]),
    Info("Car C", nullptr).with(&pictures[3]),
    Toggle("Twin", twins[1]).with(&pictures[2]), /* two rows with one name */
    Info("Flag", nullptr).with(&pictures[2]), /* nobody can add it, so it is not mistaken for the switch */
};
constexpr Page picturePage = {
    .title = "Cars",
    .items = pictureItems,
    .picture = [](const Item &item) { return item.context<Texture>(); },
};

constexpr CatalogEntry fastCars[] = {{.name = "Rocket", .id = 11}, {.name = "Comet", .id = 12}};
constexpr CatalogEntry slowCars[] = {{.name = "Tractor", .id = 21}, {.name = "Truck", .id = 22}};
constexpr CatalogGroup carGroups[] = {{.name = "Fast", .entries = fastCars}, {.name = "Slow", .entries = slowCars}};
constexpr Catalog garage = {.groups = carGroups, .choose = [](const CatalogEntry &entry) { car = entry.id; }};
Page garagePage = {
    .title = "Garage",
    .opened = [](const Page & /*page*/) { garage.open(garagePage); },
    .keepsRows = true,
};

constexpr CatalogEntry smallBoats[] = {{.name = "Canoe", .id = 31}};
constexpr CatalogGroup boatGroups[] = {{.name = "Small", .entries = smallBoats}};
constexpr Catalog harbor = {.groups = boatGroups, .choose = [](const CatalogEntry &entry) { car = 1000 + entry.id; }};
Page harborPage = {
    .title = "Harbor",
    .opened = [](const Page & /*page*/) { harbor.open(harborPage); },
    .keepsRows = true,
};

constexpr Page nearbyPage = {.title = "Nearby", .items = innerItems, .opened = [](const Page & /*page*/) {}};

constexpr Item mainItems[] = {
    Submenu("Inner", innerPage),
    Number("Scale", config.theme.scale, layout::scale, "%"),
    Submenu("Pictures", picturePage),
    Submenu("Wheel", quickWheelPage),
    Submenu("Quick access", quickAccessPage),
    Submenu("Hotkeys", hotkeysPage),
    Submenu("Garage", garagePage),
    Submenu("Harbor", harborPage),
    Submenu("Nearby", nearbyPage),
};
constexpr Page mainPage = {.title = "Main Page", .items = mainItems};

const Feature *features[] = {
    &emptyFeature, &feature, &emptyFeature, &emptyFeature, &emptyFeature, &emptyFeature,
};

} // namespace

void usePlainSwitch(bool on) {
    features[0] = on ? &plainFeature : &emptyFeature;
}

void useQuickWheel(bool on) {
    features[2] = on ? &quickWheelFeature : &emptyFeature;
}

void useShortcuts(bool on) {
    useQuickWheel(on);
    features[3] = on ? &quickAccessFeature : &emptyFeature;
    features[4] = on ? &hotkeysFeature : &emptyFeature;
    features[5] = on ? &pinsFeature : &emptyFeature;
}

} // namespace test

const MenuDefinition menuDefinition = {.firstPage = test::mainPage, .features = test::features, .turnOff = [] {
    if (test::onTurnOff) {
        test::onTurnOff();
    }
}};

} // namespace ol
