#include "world/wind.hpp"

#include "common/common.hpp"

using namespace ol;

int32_t windChoice;
int32_t puddleChoice;

namespace {

constexpr float windSpeeds[] = {-1.0F, 6.0F, 14.0F, 24.0F, 40.0F, 60.0F}; /* metres a second, less than 0 for the natural one */
constexpr float puddleLevels[] = {0.0F, 0.0F, 0.3F, 0.65F, 1.0F};         /* the first is not used */
static_assert(count(windSpeeds) == count(windNames) - 1);
static_assert(count(puddleLevels) == count(puddleNames) - 1);

void sendWind(int32_t choice) {
    menu::natives::windSet.call(windSpeeds[choice]);
}

/* The natural ones come back slowly. */
void sendPuddles(int32_t choice) {
    if (choice == 0) {
        menu::natives::puddlesClear.call();
    } else {
        menu::natives::puddlesSet.call(puddleLevels[choice]);
    }
}

/* What the game was told. Without a choice it is not touched at all, as a mission may have its own. */
struct Sent {
    static constexpr int32_t unsure = -1; /* after a load */

    int32_t choice = 0;

    void update(int32_t wanted, void (*send)(int32_t choice)) {
        constexpr uint32_t framesBetween = 60;
        if (wanted != choice || (wanted != 0 && isEvery(framesBetween))) {
            choice = wanted;
            send(wanted);
        }
    }

    void forget() { choice = choice != 0 ? unsure : 0; }
};

Sent wind;
Sent puddles;

void frame() {
    if (areKnown(needs<windNeeds>)) {
        wind.update(windChoice, sendWind);
    }
    if (areKnown(needs<puddleNeeds>)) {
        puddles.update(puddleChoice, sendPuddles);
    }
}

constexpr Setting settings[] = {
    {"world_wind", windChoice, windNames, 0},
    {"world_puddles", puddleChoice, puddleNames, 0},
};

constexpr Events events = {.playEnded = [] {
    wind.forget();
    puddles.forget();
}};

} // namespace

const Feature windFeature = {.settings = settings, .init = [] { wind = puddles = {}; }, .frame = frame, .events = &events,
                             .clear = [] { windChoice = puddleChoice = 0; }};
