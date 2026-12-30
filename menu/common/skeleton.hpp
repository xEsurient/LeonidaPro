#pragma once

#include "common/entity_box.hpp"

/* What is inside of people. Animals have other bones, so nothing is drawn for most of them. */

/* Where it is in the world. Returns false when they do not have the bone. */
bool findBone(const ol::Entity &entity, uint32_t name, ol::Vec3 &place);

/* The same for a bone whose number is known, which takes one native instead of two. */
ol::Vec3 placeOfBone(const ol::Entity &entity, int32_t number);

/* Which numbers the bones of one person have. */
class Skeleton {
  public:
    static constexpr int32_t bones = 15;

    /* Other clothes may change them, so do it again now and then. */
    void learn(const ol::Entity &person);

    [[nodiscard]] bool isKnown() const { return isKnown_; }
    [[nodiscard]] int32_t numberOf(int32_t bone) const { return numbers_[bone]; }

  private:
    int16_t numbers_[bones] = {}; /* less than 0 for one that they do not have */
    bool isKnown_ = false;
};

/* Where they are on the screen in this frame. */
class SkeletonPicture {
  public:
    static constexpr int32_t mostLines = 14;

    /* All of them, or only the head. */
    void find(const Lens &lens, const ol::Entity &person, const Skeleton &skeleton, const Pose &pose, bool all);

    /* Makes room for all that find() found. Returns false when some are missing. */
    bool include(ScreenBox &box) const;

    /* Which lines it takes, and how many. Call it before draw(), with the same thickness. */
    int32_t findLines(float line);
    void draw(uint32_t color, float line) const;

    /* A circle around the head, and how many lines it takes. */
    [[nodiscard]] int32_t headLines(const Lens &lens) const;
    void drawHead(const Lens &lens, uint32_t color, float line) const;

    static constexpr int32_t mostHeadLines = 10;

  private:
    struct Line {
        uint8_t from;
        uint8_t to;
    };

    ScreenPoint points_[Skeleton::bones];
    bool isSeen_[Skeleton::bones] = {};
    Line lines_[mostLines] = {};
    int32_t lineCount_ = 0;
    float headDepth_ = 0.0F; /* metres in front of the camera */
};

inline constexpr auto skeletonNeeds =
    ol::listOf<lensNeeds, ol::natives::entityBone, menu::natives::entityBonePosition>;
