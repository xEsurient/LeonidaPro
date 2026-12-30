#include "camera/camera.hpp"

#include "ol/visit.hpp"

using namespace ol;

namespace {

constexpr int32_t normalFieldOfView = 100;

int32_t fieldOfView; /* percent of the game's own */
int32_t drivingView;
bool firstPersonOnFoot;
bool firstPersonInVehicles;

/* --- Field of view and driving camera -------------------------------------------------------- */

/* The part of the game's camera that says what it shows. */
struct GameView {
    Vec3 right;
    Vec3 forward;
    Vec3 up;
    Vec3 position;     /* in its square, not in the world */
    uint8_t unknown[0x10] = {};
    float fieldOfView = 0.0F; /* degrees */
};

static_assert(offsetof(GameView, fieldOfView) == 0x50, "it must match the game");

/* The game splits a place into a square of the map and what is left. Both numbers of the square are in the fourth number
 * of the position. Without them the camera is as far away again as the player is from the middle of the map. */
struct Square {
    static constexpr float size = 32.0F; /* metres */
    int16_t x;
    int16_t y;
};
static_assert(sizeof(Square) == sizeof(float));

/* How far the camera moves from its normal place, in metres. */
struct Shift {
    float forward;
    float up;
};

constexpr const char *drivingViewNames[] = {"Normal", "Close", "Far", "Very far", "High", nullptr};
constexpr Shift drivingShifts[] = {
    {.forward = 0.0F, .up = 0.0F},  {.forward = 1.5F, .up = -0.2F}, {.forward = -3.0F, .up = 0.5F},
    {.forward = -7.0F, .up = 1.2F}, {.forward = -2.0F, .up = 1.8F},
};
static_assert(count(drivingViewNames) == count(drivingShifts) + 1, "one name for each view");

/* Changes what the camera shows, right after the game has worked it out. The camera is an object of the game, and gets
 * a copy of its table of functions with one of ours in it. */
class CameraHook {
  public:
    using Watcher = void(const CameraView &view);

    /* The view is the index of a driving view. */
    static void update(int32_t percent, int32_t view) {
        __atomic_store_n(&percent_, percent, __ATOMIC_RELEASE);
        __atomic_store_n(&view_, view, __ATOMIC_RELEASE);
        const uintptr_t camera = memory::readPointer(menu::addresses::gameCamera.get());
        const uintptr_t normal = menu::addresses::gameCameraClass.get();
        if (camera == 0 || normal == 0) {
            return;
        }
        const auto now = memory::read<uintptr_t>(camera);
        const bool isWanted = percent != normalFieldOfView || view != 0 || pose_ != 0 ||
                              __atomic_load_n(&watcher_, __ATOMIC_ACQUIRE) != nullptr;
        if (now != normal && !isCopy(now)) {
            return;
        }
        if (isWanted && now != own() && copy(normal)) {
            memory::write<uintptr_t>(camera, own());
        } else if (!isWanted && now != normal) {
            memory::write<uintptr_t>(camera, normal);
        }
    }

    /* The camera may read the last one while this writes the next. */
    static void show(const CameraPose &pose) {
        const int32_t now = __atomic_load_n(&pose_, __ATOMIC_ACQUIRE);
        if (now == 0) {
            __atomic_store_n(&shown_, 0U, __ATOMIC_RELEASE);
        }
        const int32_t next = now == 1 ? 2 : 1;
        poses_[next - 1] = pose;
        __atomic_store_n(&pose_, next, __ATOMIC_RELEASE);
    }

    static void end() { __atomic_store_n(&pose_, 0, __ATOMIC_RELEASE); }

    static void watch(Watcher *seen) { __atomic_store_n(&watcher_, seen, __ATOMIC_RELEASE); }

    static float heading() { return __atomic_load_n(&heading_, __ATOMIC_ACQUIRE); }

    static uint32_t shown() { return __atomic_load_n(&shown_, __ATOMIC_ACQUIRE); }

  private:
    using Finish = void(void *camera);

    static constexpr int32_t finishSlot = 14; /* the last step of each frame */

    struct Table {
        uint64_t mark;
        uint64_t header[2];
        uintptr_t functions[24];
    };

    static constexpr uint64_t mark = 0x6d61632d6c6f; /* anything that the game has not there */

    static uintptr_t own() { return reinterpret_cast<uintptr_t>(table_.functions); }

    /* Also true for one from when the menu was loaded before. */
    static bool isCopy(uintptr_t functions) {
        return memory::read<uint64_t>(functions - offsetof(Table, functions)) == mark;
    }

    static bool copy(uintptr_t normal) {
        constexpr size_t headerSize = sizeof table_.header;
        if (!memory::readBytes(normal - headerSize, table_.header, headerSize + sizeof table_.functions)) {
            return false;
        }
        table_.mark = mark;
        normalFinish_ = reinterpret_cast<Finish *>(table_.functions[finishSlot]);
        table_.functions[finishSlot] = reinterpret_cast<uintptr_t>(finish);
        return true;
    }

    /* Runs in the game's camera update, possibly on another thread. */
    static void finish(void *camera) {
        const Visit visit;
        normalFinish_(camera);
        auto &view = *reinterpret_cast<GameView *>(static_cast<uint8_t *>(camera) + menu::values::gameCameraView.get());
        widen(view);
        if (const int32_t pose = __atomic_load_n(&pose_, __ATOMIC_ACQUIRE); pose != 0) {
            apply(view, poses_[pose - 1]);
        } else {
            move(view);
        }
        if (Watcher *const watcher = __atomic_load_n(&watcher_, __ATOMIC_ACQUIRE); watcher != nullptr) {
            watcher(seen(view));
        }
    }

    static CameraView seen(const GameView &view) {
        const auto square = __builtin_bit_cast(Square, view.position.w);
        const Vec3 corner = {.x = static_cast<float>(square.x) * Square::size, .y = static_cast<float>(square.y) * Square::size};
        CameraView shown = {
            .pose = {.right = view.right, .forward = view.forward, .up = view.up, .position = view.position + corner},
            .fieldOfView = view.fieldOfView,
        };
        shown.pose.position.w = 0.0F;
        return shown;
    }

    /* Leaves the fourth number of each as it is. */
    static void put(Vec3 &to, const Vec3 &from) {
        to.x = from.x;
        to.y = from.y;
        to.z = from.z;
    }

    static void place(Vec3 &to, const Vec3 &world) {
        const Square square = {.x = squareOf(world.x), .y = squareOf(world.y)};
        to.x = world.x - (static_cast<float>(square.x) * Square::size);
        to.y = world.y - (static_cast<float>(square.y) * Square::size);
        to.z = world.z;
        to.w = __builtin_bit_cast(float, square);
    }

    static int16_t squareOf(float metres) { return static_cast<int16_t>(metres / Square::size); }

    /* Looking straight up or down has none, so the last one stays. */
    static void keepHeading(const Vec3 &forward) {
        constexpr float least = 0.01F;
        if (forward.x * forward.x + forward.y * forward.y > least) {
            const float heading = headingOf(forward.x, forward.y);
            __atomic_store_n(&heading_, heading, __ATOMIC_RELEASE);
        }
    }

    static void apply(GameView &view, const CameraPose &pose) {
        keepHeading(view.forward);
        put(view.right, pose.right);
        put(view.forward, pose.forward);
        put(view.up, pose.up);
        place(view.position, pose.position);
        shift_ = {};
        __atomic_fetch_add(&shown_, 1U, __ATOMIC_RELAXED);
    }

    static void widen(GameView &view) {
        constexpr float narrowest = 1.0F;
        constexpr float widest = 130.0F;
        const auto percent = static_cast<float>(__atomic_load_n(&percent_, __ATOMIC_ACQUIRE));
        view.fieldOfView = clamp(view.fieldOfView * percent / 100.0F, narrowest, widest);
    }

    static void move(GameView &view) {
        constexpr float smoothness = 0.1F; /* of the way in each frame */
        const int32_t index = __atomic_load_n(&view_, __ATOMIC_ACQUIRE);
        if (index == 0) {
            shift_ = {};
            return;
        }
        const Shift &wanted = drivingShifts[index];
        shift_.forward += (wanted.forward - shift_.forward) * smoothness;
        shift_.up += (wanted.up - shift_.up) * smoothness;
        view.position += (view.forward * shift_.forward) + Vec3{.z = shift_.up};
    }

    static inline Table table_;
    static inline Watcher *watcher_;
    static inline Finish *normalFinish_;
    static inline int32_t percent_ = normalFieldOfView;
    static inline int32_t view_;
    static inline Shift shift_;
    static inline CameraPose poses_[2];
    static inline int32_t pose_; /* 1 or 2 is one of them, 0 is none */
    static inline uint32_t shown_;
    static inline float heading_; /* of the game's own camera */
};

/* --- First person ---------------------------------------------------------------------------- */

bool isFirstPerson() {
    return menu::natives::firstPersonOn.call<bool>();
}

/* Goes to first person and back like the button does. The game leaves it at times, such as in another vehicle. */
void keepFirstPerson(bool wanted) {
    constexpr uint32_t applyFrames = 10;
    static bool isOurs;
    if (frameNumber() % applyFrames != 0 || !menu::natives::gameCameraShown.call<bool>()) {
        return;
    }
    const bool isOn = isFirstPerson();
    if (wanted != isOn && (wanted || isOurs)) {
        menu::natives::firstPersonSet.call(wanted);
    }
    isOurs = wanted || (isOurs && isOn);
}

void frame() {
    const Player player = Player::current();
    const bool isDriving = player && player.vehicle();
    CameraHook::update(fieldOfView, isDriving && !isFirstPerson() ? drivingView : 0);
    if (player) {
        keepFirstPerson(isDriving ? firstPersonInVehicles : firstPersonOnFoot);
    }
}

/* --- The page -------------------------------------------------------------------------------- */

constexpr IntRange fieldRange = {.min = 60, .max = 200, .step = 5, .initial = normalFieldOfView};

constexpr Setting settings[] = {
    {"field_of_view", fieldOfView, fieldRange},
    {"driving_view", drivingView, drivingViewNames, 0},
    {"first_person_on_foot", firstPersonOnFoot, false},
    {"first_person_in_vehicles", firstPersonInVehicles, false},
};

constexpr const OffsetId *firstPersonNeeds =
    needs<menu::natives::firstPersonOn, menu::natives::firstPersonSet, menu::natives::gameCameraShown>;

constexpr Item items[] = {
    Number("Field of view", fieldOfView, fieldRange, "%")
        .icon(icons::eye)
        .needs(needs<cameraHookNeeds>)
        .about("More shows you more of what is around you. 100% is normal."),
    Action("Reset field of view", [] { fieldOfView = normalFieldOfView; }).icon(icons::cross),
    Submenu("Free, top-down and orbit camera", cameraPage)
        .icon(icons::cctv)
        .about("Fly around with the camera, look from above, circle around you, or see yourself from the front."),
    Section("First person and driving"),
    Toggle("First person on foot", firstPersonOnFoot)
        .icon(icons::person)
        .needs(firstPersonNeeds)
        .about("The game may leave it, but this brings it back."),
    Toggle("First person in vehicles", firstPersonInVehicles)
        .icon(icons::car)
        .needs(firstPersonNeeds)
        .about("The game may leave it, but this brings it back."),
    Choice("Driving camera", drivingView, drivingViewNames)
        .icon(icons::carSide)
        .needs(needs<cameraHookNeeds, menu::natives::firstPersonOn, natives::pedVehicle>)
        .about("Where the camera is while you drive."),
    Toggle("No slow-motion camera in crashes", noCrashCamera)
        .icon(icons::clock)
        .needs(crashCameraNeeds)
        .about("The camera stays behind your car in a hard crash."),
    Section("Shaking"),
    Choice("Camera shake", shaking::kind, shaking::names).icon(icons::bolt).onChange(shaking::stop).needs(needs<shaking::needs>),
    Number("Shake amount", shaking::amount, shaking::amountRange).icon(icons::bolt).onChange(shaking::stop).needs(needs<shaking::needs>),
    Section("Back to normal"),
    Action("Reset the camera", resetCamera).icon(icons::cross).about("Ends the other cameras and the shaking, and the field of view is normal again."),
};

} // namespace

void showPose(const CameraPose &pose) {
    CameraHook::show(pose);
}

void endPose() {
    CameraHook::end();
}

float headingUnderPose() {
    return CameraHook::heading();
}

void watchCamera(void (*seen)(const CameraView &view)) {
    CameraHook::watch(seen);
}

uint32_t posesShown() {
    return CameraHook::shown();
}

void resetPlayerCamera() {
    fieldOfView = normalFieldOfView;
    drivingView = 0;
}

const Feature playerCameraFeature = {.settings = settings, .frame = frame, .switches = Switches::EndLooks};

const Page cameraMenuPage = {.title = "Camera", .items = items};
