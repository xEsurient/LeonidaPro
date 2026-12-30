#include "vehicle/handling.hpp"

#include "common/common.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

namespace {

constexpr int32_t normalPercent = 100;
constexpr int32_t mostAxles = 4;

/* The numbers on the page. */
enum class HandlingValue : uint8_t { Engine, Brakes, Handbrake, Grip, SlideGrip, Mass, Steering };
constexpr int32_t values = static_cast<int32_t>(HandlingValue::Steering) + 1;

/* Where the game keeps a number: one for the vehicle, or one for each axle. What is not from `least` to `most` is no
 * such number, and is left alone. No vehicle of the game is outside of them. */
struct NumberPlace {
    AddressId section;
    uint32_t place = 0;
    float least = 0.0F;
    float most = 0.0F;
    bool isForAxles = false;
    uint32_t inverse = 0; /* where 1 divided by it is, or 0 */
};

constexpr uint32_t axleList = 0x1f8; /* where they are, then how many */
constexpr uint32_t axleSize = 0x34;

constexpr NumberPlace places[values] = {
    {.section = menu::addresses::handlingEngine, .place = 0x20, .least = 0.1F, .most = 50000.0F},
    {.section = menu::addresses::handlingWheels, .place = 0xb4, .least = 0.001F, .most = 20.0F},
    {.section = menu::addresses::handlingWheels, .place = 0xcc, .least = 0.001F, .most = 20.0F},
    {.section = menu::addresses::handlingWheels, .place = 0x24, .least = 0.05F, .most = 20.0F, .isForAxles = true},
    {.section = menu::addresses::handlingWheels, .place = 0x28, .least = 0.05F, .most = 20.0F, .isForAxles = true},
    {.section = menu::addresses::handlingBody, .place = 0x8, .least = 0.1F, .most = 1000000.0F},
    {.section = menu::addresses::handlingWheels, .place = 0x8, .least = 0.01F, .most = 2.0F, .inverse = 0xc},
};

/* The part of a vehicle's handling of this kind, or 0. */
uintptr_t sectionOf(const Vehicle &vehicle, AddressId kind) {
    constexpr uint32_t mostSections = 64;
    auto *const handlingOf = menu::addresses::vehicleHandling.function<uintptr_t(uint32_t number)>();
    const uintptr_t object = vehicle.object();
    const uintptr_t data = object && handlingOf && kind.isKnown() ? handlingOf(numberOf(object)) : 0;
    const uint32_t count = data ? memory::read<uint32_t>(data + 0x24) : 0;
    const uintptr_t sections = count > 0 && count <= mostSections ? memory::readPointer(data + 0x28) : 0;
    for (uint32_t i = 0; sections && i < count; i++) {
        const uintptr_t section = memory::readPointer(sections + (i * sizeof(uintptr_t)));
        if (section && memory::read<uintptr_t>(section) == kind.get()) {
            return section;
        }
    }
    return 0;
}

/* A number that this menu changes, and what it was. */
class ChangedNumber {
  public:
    explicit constexpr ChangedNumber(const NumberPlace &place) : place_(place) {}

    /* The game may write its own numbers again, as when a part of the vehicle changes: those are the normal ones then. */
    void set(const Vehicle &vehicle, int32_t percent) {
        if (percent == normalPercent) {
            putBack();
            return;
        }
        const uintptr_t section = sectionOf(vehicle, place_.section);
        if (section != section_) {
            putBack();
            section_ = section;
        }
        for (int32_t axle = 0; section_ && axle < mostAxles; axle++) {
            change(numbers_[axle], addressOf(axle), static_cast<float>(percent) / static_cast<float>(normalPercent));
        }
    }

    /* Works without the vehicle, which may be gone while the others of its model are still there. What the game put in
     * its place meanwhile is not touched. */
    void putBack() {
        const bool isThere = section_ && memory::read<uintptr_t>(section_) == place_.section.get();
        for (int32_t axle = 0; axle < mostAxles; axle++) {
            Number &number = numbers_[axle];
            const uintptr_t address = isThere && number.isChanged ? addressOf(axle) : 0;
            if (address && memory::read<float>(address) == number.written) {
                write(address, number.normal);
            }
            number = {};
        }
        section_ = 0;
    }

  private:
    struct Number {
        float normal = 0.0F;
        float written = 0.0F;
        bool isChanged = false;
    };

    [[nodiscard]] uintptr_t addressOf(int32_t axle) const {
        if (!place_.isForAxles) {
            return axle == 0 ? section_ + place_.place : 0;
        }
        const uintptr_t list = memory::readPointer(section_ + axleList);
        const int32_t axles = memory::read<uint16_t>(section_ + axleList + 8);
        const bool isOne = list && axles <= mostAxles && axle < axles;
        return isOne ? list + (static_cast<uintptr_t>(axle) * axleSize) + place_.place : 0;
    }

    [[nodiscard]] bool isPlausible(float number) const {
        constexpr float tolerance = 0.01F;
        if (!(number >= place_.least && number <= place_.most)) { /* also for what is not a number */
            return false;
        }
        if (place_.inverse == 0) {
            return true;
        }
        const float product = number * memory::read<float>(section_ + place_.inverse);
        return product > 1.0F - tolerance && product < 1.0F + tolerance;
    }

    void change(Number &number, uintptr_t address, float factor) {
        if (!address) {
            number = {};
            return;
        }
        const auto now = memory::read<float>(address);
        if (!number.isChanged || now != number.written) {
            number = {.normal = now, .written = now, .isChanged = isPlausible(now)};
        }
        if (number.isChanged && now != number.normal * factor) {
            write(address, number.normal * factor);
            number.written = memory::read<float>(address);
        }
    }

    void write(uintptr_t address, float number) const {
        memory::write<float>(address, number);
        if (place_.inverse != 0) {
            memory::write<float>(section_ + place_.inverse, 1.0F / number);
        }
    }

    const NumberPlace &place_;
    uintptr_t section_ = 0;
    Number numbers_[mostAxles];
};

/* The top speed that the game allows a vehicle, which it may write again: 80, 150 or 250 metres per second. This one is not shared, once the
 * vehicle has numbers of its own. */
class SpeedCap {
  public:
    void lift(const Vehicle &vehicle) {
        constexpr float least = 50.0F; /* anything else is not a top speed */
        constexpr float most = 400.0F;
        if (vehicle != vehicle_) {
            putBack();
        }
        const uintptr_t cap = addressOf(vehicle);
        const float speed = cap ? memory::read<float>(cap) : 0.0F;
        if (speed >= least && speed <= most) {
            normal_ = speed;
            vehicle_ = vehicle;
            memory::write<float>(cap, lifted);
        }
    }

    void putBack() {
        const uintptr_t cap = vehicle_.handle() ? addressOf(vehicle_) : 0;
        if (cap && memory::read<float>(cap) == lifted) {
            memory::write<float>(cap, normal_);
        }
        vehicle_ = {};
    }

  private:
    static constexpr float lifted = 1000.0F;

    /* 0 for a vehicle that shares it with others. */
    static uintptr_t addressOf(const Vehicle &vehicle) {
        const uintptr_t object = vehicle.object();
        const uintptr_t physics = object ? memory::readPointer(object + menu::values::vehiclePhysics.get()) : 0;
        if (!physics) {
            return 0;
        }
        const uintptr_t own = physics + menu::values::physicsOwnHandling.get();
        return memory::read<uintptr_t>(physics + 8) == own ? own + menu::values::handlingTopSpeed.get() : 0;
    }

    Vehicle vehicle_;
    float normal_ = 0.0F;
};

bool isOn;
bool driftMode;
bool noSpeedCap;
int32_t percents[values];
int32_t topSpeed; /* percent of the normal one */

ChangedNumber numbers[values] = {
    ChangedNumber(places[0]), ChangedNumber(places[1]), ChangedNumber(places[2]), ChangedNumber(places[3]),
    ChangedNumber(places[4]), ChangedNumber(places[5]), ChangedNumber(places[6]),
};
SpeedCap speedCap;

struct CarTune {
    Vehicle car;
    HandlingPreset preset;
};

/* Of the last vehicles from the garage. More of them are never near at the same time. */
FixedList<CarTune, 32> tunes;
const HandlingPreset *activeTune;
int32_t effectiveSpeed;

const HandlingPreset *tuneFor(const Vehicle &vehicle) {
    for (const CarTune &entry : tunes) {
        if (entry.car == vehicle) {
            return &entry.preset;
        }
    }
    return nullptr;
}

void forgetTune(const Vehicle &vehicle) {
    activeTune = nullptr;
    for (int32_t i = 0; i < tunes.size(); i++) {
        if (tunes[i].car == vehicle) {
            tunes.remove(i);
            return;
        }
    }
}

void forgetTunes() {
    activeTune = nullptr;
    tunes.clear();
}

bool isTopSpeedChanged;
int32_t appliedSpeed;
EntitySwitch topSpeedSwitch(isTopSpeedChanged, [](const Entity &vehicle, bool on) {
    menu::natives::vehicleTopSpeed.call(vehicle, on ? static_cast<float>(effectiveSpeed - normalPercent) : 0.0F);
});

int32_t wantedPercent(HandlingValue value) {
    constexpr int32_t driftGrip = 60;
    constexpr int32_t driftSlideGrip = 40;
    const bool drift = activeTune ? (activeTune->data[0] & 2U) != 0 : driftMode;
    if (drift && value == HandlingValue::Grip) {
        return driftGrip;
    }
    if (drift && value == HandlingValue::SlideGrip) {
        return driftSlideGrip;
    }
    if (activeTune) {
        return (activeTune->data[0] & 1U) ? static_cast<int32_t>(activeTune->data[1 + static_cast<int32_t>(value)])
                                          : normalPercent;
    }
    return isOn ? percents[static_cast<int32_t>(value)] : normalPercent;
}

/* For no vehicle this puts back what was changed. */
void updateTopSpeed(const Vehicle &vehicle) {
    effectiveSpeed = activeTune ? static_cast<int32_t>(activeTune->data[values + 1]) : topSpeed;
    isTopSpeedChanged = (activeTune ? (activeTune->data[0] & 1U) != 0 : isOn) && effectiveSpeed != normalPercent;
    if (isTopSpeedChanged && appliedSpeed != effectiveSpeed) {
        topSpeedSwitch.update({}); /* so that the new one does not have to wait */
    }
    appliedSpeed = effectiveSpeed;
    topSpeedSwitch.update(vehicle);
}

void putAllBack() {
    for (ChangedNumber &number : numbers) {
        number.putBack();
    }
    speedCap.putBack();
    updateTopSpeed({});
}

void frame() {
    constexpr uint32_t framesBetween = 10;
    static Vehicle last;
    const Vehicle vehicle = currentVehicle();
    if (vehicle != last) {
        putAllBack();
        last = vehicle;
    }
    activeTune = vehicle ? tuneFor(vehicle) : nullptr;
    if (!vehicle) {
        return;
    }
    updateTopSpeed(vehicle);
    if (!isEvery(framesBetween)) {
        return;
    }
    for (int32_t i = 0; i < values; i++) {
        numbers[i].set(vehicle, wantedPercent(static_cast<HandlingValue>(i)));
    }
    if (activeTune ? (activeTune->data[0] & 4U) != 0 : noSpeedCap) {
        speedCap.lift(vehicle);
    } else {
        speedCap.putBack();
    }
}

/* The vehicles are gone when it was another save. After a death they may still be there, with what they were saved with,
 * so that is not forgotten here. */
constexpr Events events = {.playEnded = putAllBack};

/* A few vehicles do not have what a row changes. */
void tellIfNothing(const bool &on) {
    const Vehicle vehicle = currentVehicle();
    if (on && vehicle && !sectionOf(vehicle, menu::addresses::handlingWheels) &&
        !sectionOf(vehicle, menu::addresses::handlingEngine)) {
        showHelp("The game has no such numbers for this vehicle.");
    }
}

void reset() {
    for (int32_t &percent : percents) {
        percent = normalPercent;
    }
    topSpeed = normalPercent;
    driftMode = false;
}

constexpr IntRange strongRange = {.min = 10, .max = 500, .step = 10, .initial = normalPercent};
constexpr IntRange gripRange = {.min = 30, .max = 300, .step = 10, .initial = normalPercent};
constexpr IntRange massRange = {.min = 25, .max = 500, .step = 25, .initial = normalPercent};
constexpr IntRange steeringRange = {.min = 20, .max = 150, .step = 5, .initial = normalPercent};
constexpr IntRange speedRange = {.min = 10, .max = 200, .step = 10, .initial = normalPercent};

constexpr int32_t &engine = percents[static_cast<int32_t>(HandlingValue::Engine)];
constexpr int32_t &brakes = percents[static_cast<int32_t>(HandlingValue::Brakes)];
constexpr int32_t &handbrake = percents[static_cast<int32_t>(HandlingValue::Handbrake)];
constexpr int32_t &grip = percents[static_cast<int32_t>(HandlingValue::Grip)];
constexpr int32_t &slideGrip = percents[static_cast<int32_t>(HandlingValue::SlideGrip)];
constexpr int32_t &mass = percents[static_cast<int32_t>(HandlingValue::Mass)];
constexpr int32_t &steering = percents[static_cast<int32_t>(HandlingValue::Steering)];

constexpr Setting settings[] = {
    {"handling_on", isOn, false},
    {"drift_mode", driftMode, false},
    {"no_speed_cap", noSpeedCap, false},
    {"handling_engine", engine, strongRange},
    {"handling_top_speed", topSpeed, speedRange},
    {"handling_brakes", brakes, strongRange},
    {"handling_handbrake", handbrake, strongRange},
    {"handling_grip", grip, gripRange},
    {"handling_slide_grip", slideGrip, gripRange},
    {"handling_steering", steering, steeringRange},
    {"handling_mass", mass, massRange},
};

constexpr auto wheelNeeds =
    listOf<menu::addresses::vehicleHandling, menu::addresses::handlingWheels, addresses::entityObject>;
constexpr auto allNeeds = listOf<wheelNeeds, menu::addresses::handlingEngine, menu::addresses::handlingBody>;
constexpr const OffsetId *numberNeeds = needs<allNeeds>;

constexpr Item items[] = {
    Toggle("Drift mode", driftMode)
        .onChange([] { tellIfNothing(driftMode); })
        .needs(needs<wheelNeeds>)
        .about("Little grip, so it slides in bends. All vehicles of its model have it until you get out."),
    Toggle("No speed cap", noSpeedCap)
        .needs(needs<menu::values::vehiclePhysics, menu::values::physicsOwnHandling, menu::values::handlingTopSpeed,
                     addresses::entityObject>)
        .about("Most cars cannot go over 540 km/h (335 mph). It still needs the power. The world may not load fast "
               "enough."),
    Section("Your own handling"),
    Toggle("Use the numbers below", isOn)
        .onChange([] { tellIfNothing(isOn); })
        .needs(numberNeeds)
        .about("For the vehicle you are in. All others of its model have them too, until you get out."),
    Number("Engine strength", engine, strongRange, "%").needs(numberNeeds),
    Number("Top speed", topSpeed, speedRange, "%").needs(needs<menu::natives::vehicleTopSpeed>),
    Number("Brakes", brakes, strongRange, "%").needs(numberNeeds),
    Number("Handbrake", handbrake, strongRange, "%").needs(numberNeeds),
    Number("Grip", grip, gripRange, "%")
        .needs(numberNeeds)
        .about("How well the tyres hold the road. Does nothing in drift mode."),
    Number("Grip while it slides", slideGrip, gripRange, "%").needs(numberNeeds).about("Low is good for drifting."),
    Number("Steering", steering, steeringRange, "%").needs(numberNeeds).about("How far the front wheels turn."),
    Number("Weight", mass, massRange, "%").needs(numberNeeds).about("A heavy one pushes others away more easily."),
    Action("Everything back to 100%", reset).about("Also turns drift mode off."),
    Section("Vehicles from the garage"),
    Info("Handling in use", [](TextWriter &out) { out.append(activeTune ? "Saved with the vehicle" : "The rows above"); }),
    Action("Use my handling settings", [] { forgetTune(currentVehicle()); })
        .about("For a vehicle that you saved with its own handling: it now follows the rows above. The garage keeps what you saved."),
};

} // namespace

/* The place and the curve are from OpenLeonidaMenu (MIT): the game makes the gears for a little less than the number says. */
float topSpeedIn(uintptr_t gears) {
    constexpr uint32_t place = 0x9c;
    constexpr float mph = 0.44704F; /* metres per second */
    constexpr float least = 2.0F;   /* anything else is no top speed */
    constexpr float most = 400.0F;
    struct Point {
        float from;
        float to;
    };
    constexpr Point points[] = {
        {.from = 0.0F, .to = 0.0F},
        {.from = 200.0F * mph, .to = 180.0F * mph},
        {.from = 260.0F * mph, .to = 210.0F * mph},
        {.from = 300.0F * mph, .to = 300.0F * mph},
    };
    const float speed = gears ? memory::read<float>(gears + place) : 0.0F;
    if (!(speed >= least && speed <= most)) { /* also for what is not a number */
        return 0.0F;
    }
    for (int32_t i = 1; i < count(points); i++) {
        const Point &start = points[i - 1];
        const Point &end = points[i];
        if (speed < end.from) {
            return start.to + ((end.to - start.to) * (speed - start.from) / (end.from - start.from));
        }
    }
    return speed;
}

float topSpeedOf(const Vehicle &vehicle) {
    return topSpeedIn(sectionOf(vehicle, menu::addresses::handlingGears));
}

HandlingPreset captureHandling(const Vehicle &vehicle) {
    if (const auto *preset = tuneFor(vehicle)) {
        return *preset;
    }
    HandlingPreset preset;
    preset.data[0] = 8U | (isOn ? 1U : 0U) | (driftMode ? 2U : 0U) | (noSpeedCap ? 4U : 0U);
    for (int32_t i = 0; i < count(percents); i++) {
        preset.data[i + 1] = static_cast<uint32_t>(percents[i]);
    }
    preset.data[count(percents) + 1] = static_cast<uint32_t>(topSpeed);
    return preset;
}

void useHandling(const Vehicle &vehicle, const HandlingPreset &preset) {
    constexpr IntRange ranges[] = {strongRange, strongRange, strongRange,   gripRange,
                                   gripRange,   massRange,   steeringRange, speedRange};
    static_assert(count(ranges) == count(percents) + 1);
    forgetTune(vehicle);
    if (preset.data[0] <= 8 || preset.data[0] > 15) { /* with nothing changed, the settings of the page count */
        return;
    }
    for (int32_t i = 0; i < count(ranges); i++) {
        const auto number = static_cast<int32_t>(preset.data[i + 1]);
        if (number < ranges[i].min || number > ranges[i].max) {
            return;
        }
    }
    for (int32_t i = tunes.size() - 1; i >= 0; i--) {
        if (!tunes[i].car) {
            tunes.remove(i);
        }
    }
    if (tunes.isFull()) {
        tunes.remove(0);
    }
    tunes.add({vehicle, preset});
}

void stopHandling() {
    forgetTunes();
    isOn = false;
    driftMode = false;
    noSpeedCap = false;
    putAllBack();
}

const Feature handlingFeature = {.settings = settings, .init = forgetTunes, .frame = frame, .events = &events, .stop = stopHandling};

const Page handlingPage = {.title = "Handling and drift", .items = items};
