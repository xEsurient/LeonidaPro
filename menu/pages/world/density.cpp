#include "world/density.hpp"

using namespace ol;

int32_t trafficPercent = densityRange.initial;
int32_t peoplePercent = densityRange.initial;

namespace {

float partOf(int32_t percent) {
    return static_cast<float>(percent) / 100.0F;
}

/* The native only holds for one frame, and the game starts that over before it looks. These two limits stay: the first is
 * for one kind of vehicle on the streets and the second for the other, moving and parked. */
void thinOutTraffic() {
    constexpr uintptr_t second = 0x8;
    const uintptr_t place = menu::addresses::trafficLimits.get();
    const float part = partOf(trafficPercent);
    const uintptr_t limits[] = {place, place + second};
    for (const uintptr_t limit : limits) {
        const auto now = memory::read<float>(limit);
        if (now >= 0.0F && now <= 1.0F && now != part) {
            memory::write<float>(limit, part);
        }
    }
    if (trafficPercent < densityRange.max) {
        menu::natives::trafficDensity.call(part);
    }
}

/* The limits only count for what the game adds from then on, so the menu also takes away what is there. Always the same
 * vehicles for a percentage, or the street would go on emptying. */
class Thinner {
  public:
    void update() {
        constexpr uint32_t lookEvery = 15; /* frames */
        constexpr uint32_t takeEvery = 2;
        if (trafficPercent >= densityRange.max || !areKnown(needs<nearbyNeeds, Entity::removeNeeds>)) {
            count_ = 0;
            return;
        }
        if (frameNumber() % lookEvery == 0) {
            look();
        } else if (count_ > 0 && frameNumber() % takeEvery == 0) {
            take(found_[--count_]);
        }
    }

    [[nodiscard]] int32_t taken() const { return taken_; }

  private:
    struct Found {
        uintptr_t object;
        uint32_t number;
    };

    static constexpr int32_t most = 7; /* until the next look */
    static constexpr float nearest = 25.0F; /* metres: not right before the player's eyes */
    static constexpr float farthest = 250.0F;

    static bool isExtra(uintptr_t object) {
        const Entity vehicle = Player::current().lastVehicle();
        const uint32_t origin = originOf(object);
        const bool isStreetLife = origin >= 1 && origin <= 5;
        const uint32_t mixed = (numberOf(object) * 0x9e3779b1U) >> 16U;
        return isStreetLife && object != vehicle.object() && static_cast<int32_t>(mixed % 100U) >= trafficPercent &&
               objectPosition(object).distance(Player::current().position()) > nearest;
    }

    void look() {
        static Thinner *self;
        self = this;
        count_ = 0;
        eachObjectNear(EntityKind::Vehicle, farthest, [](uintptr_t object) {
            if (self->count_ < most && isExtra(object)) {
                self->found_[self->count_++] = {.object = object, .number = numberOf(object)};
            }
        });
    }

    /* It may have gone since then, or be another one. */
    void take(const Found &found) {
        for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
            if (object == found.object && numberOf(object) == found.number && isExtra(object)) {
                taken_ += removeObject(object) ? 1 : 0;
                return;
            }
        }
    }

    Found found_[most] = {};
    int32_t count_ = 0;
    int32_t taken_ = 0;
};

Thinner thinner;

/* The most people who just live there. Those of missions and the police do not count. */
void limitPeople() {
    constexpr uint64_t table = 0x20;
    constexpr uint64_t mostPeople = 0x5c;
    constexpr int32_t usual = 300;
    constexpr int32_t fewest = 5;
    const uintptr_t place = memory::follow(menu::addresses::gameLimits.get(), table, mostPeople);
    if (place == 0) {
        return;
    }
    const auto now = memory::read<int32_t>(place);
    const int32_t wanted = clamp(usual * peoplePercent / 100, fewest, usual);
    if (now >= fewest && now <= usual && now != wanted) {
        memory::write<int32_t>(place, wanted);
    }
}

void thinOutPeople() {
    limitPeople();
    if (peoplePercent < densityRange.max) {
        const float part = partOf(peoplePercent);
        menu::natives::peopleDensity.call(part);
        menu::natives::streetPeopleDensity.call(part);
        menu::natives::scenarioDensity.call(part);
    }
}

int32_t countNear(EntityKind kind) {
    constexpr float reach = 150.0F; /* metres */
    static int32_t found;
    found = 0;
    eachObjectNear(kind, reach, [](uintptr_t /*object*/) { found++; });
    return found;
}

/* For the log: who made the vehicles nearby, and whether the limits are still what the menu wrote. */
void logKinds() {
    constexpr float reach = 150.0F;
    static int32_t kinds[16];
    __builtin_memset(kinds, 0, sizeof kinds);
    eachObjectNear(EntityKind::Vehicle, reach, [](uintptr_t object) { kinds[originOf(object)]++; });
    char text[160];
    TextWriter line(text);
    line.append("streets: vehicles by maker:");
    for (int32_t i = 0; i < 16; i++) {
        if (kinds[i] > 0) {
            line.append(" ", i, "=", kinds[i]);
        }
    }
    if (const uintptr_t place = menu::addresses::trafficLimits.get(); place != 0) {
        const auto percentAt = [](uintptr_t at) { return static_cast<int32_t>(memory::read<float>(at) * 100.0F); };
        line.append("; limits ", percentAt(place), " and ", percentAt(place + 8), " percent");
    }
    log(text);
}

/* For the log: whether it gets emptier. Right after a change, and some time later. */
void report() {
    constexpr int32_t whens[] = {1, 900, 2700}; /* frames */
    static int32_t shown = (densityRange.max * 1000) + densityRange.max;
    static int32_t frames;
    const int32_t both = (trafficPercent * 1000) + peoplePercent;
    if (both != shown) {
        shown = both;
        frames = 0;
    }
    frames += frames <= whens[2] ? 1 : 0;
    for (const int32_t when : whens) {
        if (frames == when && areKnown(needs<nearbyNeeds>)) {
            char text[128];
            TextWriter(text)
                .append("streets: traffic ", trafficPercent, ", people ", peoplePercent, " percent; after ", when)
                .append(" frames ", countNear(EntityKind::Person), " people and ", countNear(EntityKind::Vehicle))
                .append(" vehicles nearby, ", thinner.taken(), " taken away");
            log(text);
            logKinds();
        }
    }
}

void frame() {
    if (areKnown(needs<trafficDensityNeeds>)) {
        thinOutTraffic();
    }
    thinner.update();
    if (areKnown(needs<peopleDensityNeeds>)) {
        thinOutPeople();
    }
    report();
}

constexpr Setting settings[] = {
    {"traffic_density", trafficPercent, densityRange},
    {"people_density", peoplePercent, densityRange},
};

} // namespace

const Feature densityFeature = {.settings = settings, .frame = frame, .stop = [] {
    trafficPercent = peoplePercent = densityRange.max;
}};

void fillStreets() {
    menu::natives::peopleFill.call();
    menu::natives::trafficFill.call();
    const bool isThin = trafficPercent < densityRange.max || peoplePercent < densityRange.max;
    showHelp(isThin ? "The streets fill up, but Traffic or People is below 100% and keeps them emptier."
                    : "The streets fill up.");
}
