#include "camera/camera.hpp"

using namespace ol;

int32_t shaking::kind;
int32_t shaking::amount;

namespace {

using shaking::amount;
using shaking::kind;

constexpr uint32_t shakes[] = {0, 0xec6aa82d, 0x38208c89};
static_assert(count(shaking::names) == count(shakes) + 1, "one name for each shake");

/* The game ends it by itself after a while. */
void frame() {
    constexpr uint32_t shakeFrames = 10;
    if (kind != 0 && frameNumber() % shakeFrames == 0 && !menu::natives::cameraShaking.call<bool>()) {
        menu::natives::cameraShake.call(shakes[kind], static_cast<float>(amount) / 10.0F);
    }
}

constexpr Setting settings[] = {{"shake_amount", amount, shaking::amountRange}};

} // namespace

void shaking::stop() {
    menu::natives::cameraStopShake.call(1);
}

void resetCamera() {
    stopViews();
    resetPlayerCamera();
    if (kind != 0) {
        kind = 0;
        shaking::stop();
    }
}

const Feature shakeFeature = {.settings = settings, .frame = frame, .stop = resetCamera}; /* of all the camera pages */
