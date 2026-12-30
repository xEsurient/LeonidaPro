#include "common/skeleton.hpp"

#include "ol/box.hpp"

using namespace ol;

namespace {

enum Bone : uint8_t {
    Head,
    Neck,
    Pelvis,
    LeftUpperArm,
    LeftForearm,
    LeftHand,
    RightUpperArm,
    RightForearm,
    RightHand,
    LeftThigh,
    LeftCalf,
    LeftFoot,
    RightThigh,
    RightCalf,
    RightFoot,
    End,
};

constexpr uint32_t names[] = {
    textKeyOf("SKEL_Head"),      textKeyOf("SKEL_Neck_1"),  textKeyOf("SKEL_Pelvis"),     textKeyOf("SKEL_L_UpperArm"),
    textKeyOf("SKEL_L_Forearm"), textKeyOf("SKEL_L_Hand"),  textKeyOf("SKEL_R_UpperArm"), textKeyOf("SKEL_R_Forearm"),
    textKeyOf("SKEL_R_Hand"),    textKeyOf("SKEL_L_Thigh"), textKeyOf("SKEL_L_Calf"),     textKeyOf("SKEL_L_Foot"),
    textKeyOf("SKEL_R_Thigh"),   textKeyOf("SKEL_R_Calf"),  textKeyOf("SKEL_R_Foot"),
};
static_assert(count(names) == Bone::End, "one name for each bone");
static_assert(Skeleton::bones == Bone::End);

/* From one joint to the next. `End` fills up the short ones. */
constexpr int32_t mostJoints = 4;
constexpr Bone limbs[][mostJoints] = {
    {Head, Neck, Pelvis, End},
    {Neck, LeftUpperArm, LeftForearm, LeftHand},
    {Neck, RightUpperArm, RightForearm, RightHand},
    {Pelvis, LeftThigh, LeftCalf, LeftFoot},
    {Pelvis, RightThigh, RightCalf, RightFoot},
};
static_assert((count(limbs) * (mostJoints - 1)) - 1 == SkeletonPicture::mostLines);

/* On the stage. */
float distanceBetween(const ScreenPoint &a, const ScreenPoint &b) {
    return Vec3{.x = (a.x - b.x) * stageWidth, .y = (a.y - b.y) * stageHeight}.length();
}

/* How far a point is from the line between two others, on the stage. */
float distanceFrom(const ScreenPoint &from, const ScreenPoint &to, const ScreenPoint &point) {
    const Vec3 line = {.x = (to.x - from.x) * stageWidth, .y = (to.y - from.y) * stageHeight};
    const Vec3 way = {.x = (point.x - from.x) * stageWidth, .y = (point.y - from.y) * stageHeight};
    const float size = line.lengthSquared();
    const float part = size > 0.0F ? clamp(way.dot(line) / size, 0.0F, 1.0F) : 0.0F;
    return (way - (line * part)).length();
}

constexpr Vec3 toMiddleOfHead = {.z = 0.08F}; /* metres; the bone is where the head turns */
constexpr float headRadius = 0.15F;

/* The game gives it from the middle of the person and along their sides. */
Vec3 placeOf(const Entity &entity, int32_t number, const Pose &pose) {
    return pose.toWorld(menu::natives::entityBonePosition.call<Vec3>(entity, number));
}

} // namespace

bool findBone(const Entity &entity, uint32_t name, Vec3 &place) {
    const auto number = natives::entityBone.call<int32_t>(entity, name);
    if (number < 0) {
        return false;
    }
    place = placeOf(entity, number, Pose::of(entity.object()));
    return true;
}

Vec3 placeOfBone(const Entity &entity, int32_t number) {
    return placeOf(entity, number, Pose::of(entity.object()));
}

void Skeleton::learn(const Entity &person) {
    for (int32_t i = 0; i < bones; i++) {
        numbers_[i] = static_cast<int16_t>(natives::entityBone.call<int32_t>(person, names[i]));
    }
    isKnown_ = true;
}

void SkeletonPicture::find(const Lens &lens, const Entity &person, const Skeleton &skeleton, const Pose &pose,
                           bool all) {
    for (int32_t i = 0; i < Skeleton::bones; i++) {
        isSeen_[i] = false;
        const int32_t number = skeleton.numberOf(i);
        if (!skeleton.isKnown() || number < 0 || (i != Head && !all)) {
            continue;
        }
        Vec3 place = placeOf(person, number, pose);
        if (i == Head) {
            place += toMiddleOfHead;
            headDepth_ = lens.depthOf(place);
        }
        isSeen_[i] = lens.find(place, points_[i]);
    }
}

bool SkeletonPicture::include(ScreenBox &box) const {
    constexpr float edge = 0.08F; /* of the height, as the bones are inside of them */
    int32_t found = 0;
    for (int32_t i = 0; i < Skeleton::bones; i++) {
        if (isSeen_[i]) {
            box.include(points_[i]);
            found++;
        }
    }
    const float down = (box.bottom - box.top) * edge;
    const float across = down * stageHeight / stageWidth;
    box = {.left = box.left - across, .top = box.top - down, .right = box.right + across, .bottom = box.bottom + down};
    return found == Skeleton::bones;
}

/* Each bar is a drawing of its own for the game. So joints that are in line, as far as anybody can see, share one. */
int32_t SkeletonPicture::findLines(float line) {
    constexpr float leastShare = 0.5F; /* of the thickness: about one pixel */
    const float least = line * leastShare;
    lineCount_ = 0;
    for (const auto &limb : limbs) {
        int32_t from = 0;
        while (from + 1 < mostJoints && limb[from + 1] != End) {
            int32_t to = from + 1;
            if (!isSeen_[limb[from]] || !isSeen_[limb[to]]) {
                from = to;
                continue;
            }
            for (int32_t next = to + 1; next < mostJoints && limb[next] != End && isSeen_[limb[next]]; next++) {
                bool isInLine = true;
                for (int32_t i = from + 1; i < next; i++) {
                    isInLine = isInLine && distanceFrom(points_[limb[from]], points_[limb[next]], points_[limb[i]]) <= least;
                }
                if (!isInLine) {
                    break;
                }
                to = next;
            }
            if (distanceBetween(points_[limb[from]], points_[limb[to]]) > least) {
                lines_[lineCount_++] = {.from = limb[from], .to = limb[to]};
            }
            from = to;
        }
    }
    return lineCount_;
}

void SkeletonPicture::draw(uint32_t color, float line) const {
    for (int32_t i = 0; i < lineCount_; i++) {
        drawLine(points_[lines_[i].from], points_[lines_[i].to], color, line);
    }
}

int32_t SkeletonPicture::headLines(const Lens &lens) const {
    constexpr float smallest = 8.0F; /* on the stage: less is a dot */
    constexpr float small = 22.0F;
    constexpr float usual = 45.0F;
    if (!isSeen_[Head] || headDepth_ <= 0.0F) {
        return 0;
    }
    const float radius = lens.heightOf(headRadius, headDepth_) * stageHeight;
    if (radius < smallest) {
        return 1;
    }
    return radius < small ? 6 : (radius < usual ? 8 : mostHeadLines); /* at most three units beside the circle */
}

void SkeletonPicture::drawHead(const Lens &lens, uint32_t color, float line) const {
    const int32_t lines = headLines(lens);
    if (lines == 1) {
        drawDot(points_[Head], 2.0F * line, color);
    } else if (lines > 1) {
        drawCircle(points_[Head], lens.heightOf(headRadius, headDepth_), color, line, lines);
    }
}
