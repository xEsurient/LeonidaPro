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

struct Link {
    Bone from;
    Bone to;
};

constexpr Link links[] = {
    {.from = Head, .to = Neck},
    {.from = Neck, .to = Pelvis},
    {.from = Neck, .to = LeftUpperArm},
    {.from = LeftUpperArm, .to = LeftForearm},
    {.from = LeftForearm, .to = LeftHand},
    {.from = Neck, .to = RightUpperArm},
    {.from = RightUpperArm, .to = RightForearm},
    {.from = RightForearm, .to = RightHand},
    {.from = Pelvis, .to = LeftThigh},
    {.from = LeftThigh, .to = LeftCalf},
    {.from = LeftCalf, .to = LeftFoot},
    {.from = Pelvis, .to = RightThigh},
    {.from = RightThigh, .to = RightCalf},
    {.from = RightCalf, .to = RightFoot},
};
static_assert(count(links) == SkeletonPicture::lines);

constexpr Vec3 toMiddleOfHead = {.z = 0.08F}; /* metres; the bone is where the head turns */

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

void SkeletonPicture::draw(uint32_t color, float line) const {
    for (const Link &link : links) {
        if (isSeen_[link.from] && isSeen_[link.to]) {
            drawLine(points_[link.from], points_[link.to], color, line);
        }
    }
}

void SkeletonPicture::drawHead(const Lens &lens, uint32_t color, float line) const {
    constexpr float radius = 0.15F; /* metres */
    constexpr float smallest = 8.0F / stageHeight;
    if (!isSeen_[Head] || headDepth_ <= 0.0F) {
        return;
    }
    const float size = lens.heightOf(radius, headDepth_);
    if (size < smallest) {
        drawDot(points_[Head], 2.0F * line, color);
    } else {
        drawCircle(points_[Head], size, color, line, mostHeadLines);
    }
}
