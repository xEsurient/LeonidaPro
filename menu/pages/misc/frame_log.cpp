#include "misc/misc.hpp"

#include "misc/frame_rate.hpp"
#include "misc/resolution.hpp"
#include "weapons/esp.hpp"
#include "world/density.hpp"

using namespace ol;

namespace {

/* A frame counts in the first one it is shorter than, in microseconds. The last one has all the rest. At 60 Hz, frames
 * that wait for the screen take 16.7 or 33.3 ms; anything in between is how long the console really needs. */
constexpr uint32_t ends[] = {18'000, 21'000, 24'000, 27'000, 30'000, 35'000, 50'000};
constexpr int32_t groups = count(ends) + 1;

/* What makes a difference. After a change, the measuring starts over. */
struct Conditions {
    bool isSixty = false;
    int32_t height = 0;
    int32_t traffic = 0;
    int32_t people = 0;
    int32_t esp = 0; /* what it shows */

    bool operator==(const Conditions &) const = default;
};

struct Measurement {
    Conditions conditions;
    uint64_t last = 0;
    uint64_t skipped = 0; /* right after a change, all in microseconds */
    uint64_t passed = 0;
    int32_t frames = 0;
    int32_t found[groups] = {};
} now;

int32_t lines; /* in the log so far */

void write() {
    constexpr uint64_t second = 1'000'000;
    char text[320];
    TextWriter out(text);
    out.append("frames: ", static_cast<int32_t>(((now.frames * second) + (now.passed / 2)) / now.passed), " FPS; ms <18/21/24/27/30/35/50/more:");
    for (const int32_t frames : now.found) {
        out.append(" ", ((frames * 100) + (now.frames / 2)) / now.frames);
    }
    out.append(" %; 60 ").append(now.conditions.isSixty ? "on" : "off").append(", ", now.conditions.height, "p, traffic ");
    out.append(now.conditions.traffic, ", people ", now.conditions.people);
    if (const EspUse &use = espUse; now.conditions.esp != 0 && use.frames > 0) {
        /* In a frame, to compare its styles. */
        out.append("; ESP ", espStyle(), ": ", use.marks / use.frames, " marks, ", use.glowing / use.frames, " glow, ");
        out.append(use.bars / use.frames, " bars, ", use.texts / use.frames, " texts, ", use.time / use.frames);
        out.append(" us, drawn in ", (use.frames * 100) / now.frames, " %");
    }
    log(text);
}

void measure() {
    constexpr uint64_t pause = 1'000'000; /* a longer gap is no slow frame */
    constexpr uint64_t settling = 5'000'000;
    constexpr uint64_t window = 30'000'000;
    constexpr int32_t mostLines = 200;
    const uint64_t time = clockMicroseconds();
    if (time == 0 || lines >= mostLines) {
        return;
    }
    const Conditions conditions = {
        .isSixty = sixtyFps, .height = drawnHeight(), .traffic = trafficPercent, .people = peoplePercent, .esp = espLook()};
    if (conditions != now.conditions) {
        now = {.conditions = conditions, .last = time};
        espUse = {};
        return;
    }
    const uint64_t took = time - now.last; /* huge when the clock went backwards */
    const bool isFirst = now.last == 0;
    now.last = time;
    if (isFirst || took > pause) {
        return;
    }
    if (now.skipped < settling) {
        now.skipped += took;
        espUse = {};
        return;
    }
    int32_t group = 0;
    while (group < count(ends) && took >= ends[group]) {
        group++;
    }
    now.found[group]++;
    now.frames++;
    now.passed += took;
    if (now.passed >= window) {
        write();
        lines++;
        now = {.conditions = conditions, .last = time, .skipped = settling};
        espUse = {};
    }
}

} // namespace

const Feature frameLogFeature = {
    .init =
        [] {
            now = {};
            lines = 0;
        },
    .frame = measure,
};
