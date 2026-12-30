#include "misc/frame_rate.hpp"

using namespace ol;

bool sixtyFps;

namespace {

constexpr uint32_t usualTime = 33'333; /* microseconds */
constexpr uint32_t ourTime = 16'666;
constexpr uint32_t shortestTime = 4'000; /* anything outside of these is not a frame time */
constexpr uint32_t longestTime = 100'000;

/* The game never lets less time than this pass in a frame. With its own value everything would run at double speed. */
constexpr float usualStep = 1.0F / 30.0F;
constexpr float ourStep = 0.000333F; /* seconds; the game has the same number right before it */
constexpr float longestStep = 0.1F;

/* How many times the screen refreshes for each frame. This is what the game really waits for: 2 at 60 Hz, 4 at 120 Hz. */
constexpr uint8_t usualRefreshes = 2;
constexpr uint8_t usualRefreshesAt120 = 4;
uint8_t refreshesBefore; /* 0 while it is the game's own */

/* For the log: how often the game put its own values back. */
struct Watch {
    int32_t frames = 0;
    int32_t times = 0;
    int32_t steps = 0;
    int32_t refreshes = 0;
} watch;

/* What the game had before, to give it back. */
uint32_t timeBefore = usualTime;
float stepBefore = usualStep;

uint32_t readTime() {
    return memory::read<uint32_t>(menu::addresses::frameTime.get());
}

float readStep() {
    return memory::read<float>(menu::addresses::shortestStep.get());
}

bool isTime(uint32_t time) {
    return time >= shortestTime && time <= longestTime;
}

/* Only ours is this short, so it also shows what an earlier menu left. */
bool isOurs(float step) {
    return step == ourStep;
}

bool isStep(float step) {
    return isOurs(step) || (step > ourStep && step <= longestStep);
}

uint8_t readRefreshes() {
    return menu::addresses::frameRefreshes.isKnown() ? memory::read<uint8_t>(menu::addresses::frameRefreshes.get()) : 0;
}

void writeRefreshes(uint8_t refreshes) {
    memory::write<uint8_t>(menu::addresses::frameRefreshes.get(), refreshes);
}

/* Half as many. Anything but the two usual values is left alone. */
void halveRefreshes() {
    const uint8_t refreshes = readRefreshes();
    if (refreshes == refreshesBefore / 2 && refreshesBefore != 0) {
        return;
    }
    if (refreshes == usualRefreshes || refreshes == usualRefreshesAt120) {
        refreshesBefore = refreshes;
        writeRefreshes(refreshes / 2);
        watch.refreshes++;
    }
}

void giveBackRefreshes(bool isLeftOver) {
    const uint8_t refreshes = readRefreshes();
    if (refreshesBefore != 0 && refreshes == refreshesBefore / 2) {
        writeRefreshes(refreshesBefore);
    } else if (isLeftOver && refreshesBefore == 0 && refreshes == usualRefreshes / 2) {
        writeRefreshes(usualRefreshes);
    }
    refreshesBefore = 0;
}

/* Once after switching on: whether the values stay. */
void report() {
    constexpr int32_t after = 300;
    if (++watch.frames != after) {
        return;
    }
    char text[160];
    TextWriter(text)
        .append("frame rate: refreshes for a frame were ", static_cast<int32_t>(refreshesBefore), ", now ")
        .append(static_cast<int32_t>(readRefreshes()), "; set in 300 frames: refreshes ", watch.refreshes)
        .append(", time ", watch.times, ", step ", watch.steps);
    log(text);
}

/* The step goes first and comes back last, so that no frame is too long for it. */
void raise(uint32_t time, float step) {
    if (!isOurs(step)) {
        stepBefore = step;
        watch.steps++;
        if (!memory::write<float>(menu::addresses::shortestStep.get(), ourStep)) {
            return;
        }
    }
    if (time != ourTime) {
        timeBefore = time;
        memory::write<uint32_t>(menu::addresses::frameTime.get(), ourTime);
        watch.times++;
    }
    halveRefreshes();
    report();
}

void giveBack(uint32_t time, float step) {
    watch = {};
    giveBackRefreshes(isOurs(step));
    if (!isOurs(step)) {
        return;
    }
    if (time == ourTime && !memory::write<uint32_t>(menu::addresses::frameTime.get(), timeBefore)) {
        return;
    }
    memory::write<float>(menu::addresses::shortestStep.get(), stepBefore);
}

/* Also in loading screens, because the game sets its own values there. */
void update() {
    if (!areKnown(needs<frameRateNeeds>)) {
        return;
    }
    const uint32_t time = readTime();
    const float step = readStep();
    if (!isTime(time) || !isStep(step)) {
        return;
    }
    if (sixtyFps) {
        raise(time, step);
    } else {
        giveBack(time, step);
    }
}

constexpr Setting settings[] = {{"sixty_fps", sixtyFps, false}};

} // namespace

int32_t frameRateLimit() {
    constexpr uint32_t second = 1'000'000;
    const uint32_t time = menu::addresses::frameTime.isKnown() ? readTime() : usualTime;
    return static_cast<int32_t>((second + (time / 2)) / (isTime(time) ? time : usualTime));
}

const Feature frameRateFeature = {
    .settings = settings,
    .init =
        [] {
            timeBefore = usualTime;
            stepBefore = usualStep;
            refreshesBefore = 0;
            watch = {};
        },
    .background = update,
    .switches = Switches::EndLooks,
};
