#pragma once

#include "ol/native.hpp"
#include "ol/types.hpp"

/* What scripts draw straight on the screen, such as bars and pictures. It is above the HUD and the menu. */

namespace ol {

/* An entry in the game's list of it. */
struct Drawing {
    uint64_t data[10];
};

/* Where a filled rectangle is on the screen, from 0 to 1. The game turns it around its middle, by degrees. */
struct DrawnBar {
    static constexpr size_t place = 0xc; /* in its drawing: Xbox 0x3c34710, and the same in the memory of a PS5 */

    float left;
    float top;
    float right;
    float bottom;
    float angle;

    static DrawnBar of(const Drawing &drawing);
    void putInto(Drawing &drawing) const;
};

/* What all scripts together drew in one frame. The game leaves out what has no room (Xbox 0x29e31f0). */
struct DrawList {
    static constexpr uint32_t capacity = 400;

    Drawing drawings[capacity];
    uint32_t count;
    uint32_t reserved;
};

static_assert(sizeof(DrawList) == 0x7d08, "the draw list must match the game");

/* The game keeps the lists of two frames. This is that of addresses::frameIndex, which scripts draw in, or of
 * addresses::frameDrawn. */
DrawList &drawListOf(AddressId frame);

/* How much still fits in this frame. */
int32_t freeDrawings();

/*
 * Keeps what a feature draws, for the frames in which the game does not call the menu. It would flicker without this:
 *
 *     Drawing room[100];
 *     constinit KeptDrawings kept(room);
 *
 *     kept.begin(); // in `frame`, around everything that is drawn
 *     drawIt();
 *     kept.end();
 *
 *     kept.restore(); // in `render`
 */
class KeptDrawings {
  public:
    explicit constexpr KeptDrawings(List<Drawing> room) : room_(room) {}

    void begin();
    void end();

    /* How many there are since begin(). */
    [[nodiscard]] int32_t drawn() const;

    /* What was kept, to change it later in the same frame. It is empty when the game has begun another list since end(). Call
     * close() after the change, and only if it was not empty. */
    [[nodiscard]] List<Drawing> open();
    void close();

    /* For a frame without a drawing, and when it is switched off. */
    void clear();

    /* On the render thread. Only for a few frames, as in the pause menu there are no new ones for long. */
    void restore();

  private:
    static constexpr uint32_t mostRestored = 3; /* renders after each end() */

    [[nodiscard]] bool isIn(const DrawList &list, uint32_t index) const;

    List<Drawing> room_;
    uint32_t used_ = 0;
    uint32_t index_ = 0;    /* of the list that end() saw */
    uint32_t first_ = 0;    /* the first one of this frame in the game's list */
    uint32_t sequence_ = 0; /* odd while the tick writes */
    uint32_t rendersLeft_ = 0;
    Drawing marks_[2] = {}; /* the first one that was drawn in each list, to know it by */
    bool hasMark_[2] = {};
    Drawing restored_ = {{UINT64_MAX}}; /* the first one of the last restore() */
};

inline constexpr auto drawingNeeds =
    listOf<addresses::drawLists, addresses::frameIndex, addresses::frameDrawn>;

} // namespace ol
