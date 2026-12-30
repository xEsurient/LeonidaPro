#pragma once

#include "ol/ol.hpp"

/* Camera: the field of view, first person, other views on the player and shaking. */
extern const ol::Page cameraMenuPage;
extern const ol::Feature shakeFeature;

/* Its two rows are on the first page of the camera. */
namespace shaking {

inline constexpr const char *names[] = {"Off", "Hand", "Drunk", nullptr};
extern int32_t kind;
extern int32_t amount;
inline constexpr ol::IntRange amountRange = {.min = 1, .max = 30, .step = 1, .initial = 10};
void stop(); /* the game starts it again as it is wanted now */

inline constexpr auto needs = ol::listOf<menu::natives::cameraShake, menu::natives::cameraShaking, menu::natives::cameraStopShake>;

} // namespace shaking

/* Other views on the player: free, from above, around them and from the front. */
extern const ol::Page cameraPage;
extern const ol::Feature cameraFeature;

/* The switch for the view from the front, for pages that change how the player looks. */
extern const ol::Item lookAtYourself;

/* Where a view looks from, and which way. The sides are one metre long. */
struct CameraPose {
    ol::Vec3 right;
    ol::Vec3 forward;
    ol::Vec3 up;
    ol::Vec3 position;
};

/* The game's own camera shows this instead of the player, until endPose(). Set it in every frame. */
void showPose(const CameraPose &pose);
void endPose();

/* How many pictures have shown a pose since the first showPose(). */
uint32_t posesShown();

/* Which way the game's own camera looks under the pose, in radians. The game steers the player by this one. Only once
 * a pose was shown. */
float headingUnderPose();

/* What the game's own camera has just worked out for the picture of this frame, with all changes of the menu. The place is
 * in the world. */
struct CameraView {
    CameraPose pose;
    float fieldOfView = 0.0F; /* degrees */
};

/* Calls it in the game's camera update, after the features had their turn and possibly on another thread. nullptr ends
 * that. */
void watchCamera(void (*seen)(const CameraView &view));

/* What changing the game's own camera takes. */
inline constexpr auto cameraHookNeeds =
    ol::listOf<menu::addresses::gameCamera, menu::addresses::gameCameraClass, menu::values::gameCameraView>;

/* Field of view, first person and the camera behind vehicles */
extern const ol::Feature playerCameraFeature;

/* Without the slow-motion view of a crash. */
extern bool noCrashCamera;
extern const ol::Feature crashCameraFeature;

inline constexpr const ol::OffsetId *crashCameraNeeds = ol::needs<menu::addresses::cameraData>;

/* The game's own camera again, without anything of these pages that is not a switch in the settings. */
void resetCamera();
void stopViews();

/* While the free camera has the controller, nothing else should follow it. */
bool isFlyingCamera();
void resetPlayerCamera();
