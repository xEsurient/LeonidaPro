#include "weapons/steady.hpp"

#include "weapons/marks.hpp"

using namespace ol;

namespace {

constexpr int32_t mostViews = 3;

struct Kept {
    steady::Piece piece;
    ScreenPoint point; /* where its place is on the screen, with the bars as they are */
    float depth = 0.0F;
    int32_t bars = 0;
    bool isGone = false;
};

/* The camera may be on another thread, so only one of the two is at the marks. */
class Lock {
  public:
    explicit Lock(int32_t tries) {
        while (!isMine_ && tries-- > 0) {
            isMine_ = !__atomic_exchange_n(&isTaken_, true, __ATOMIC_ACQUIRE);
        }
    }
    ~Lock() {
        if (isMine_) {
            __atomic_store_n(&isTaken_, false, __ATOMIC_RELEASE);
        }
    }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;

    explicit operator bool() const { return isMine_; }

    /* For what begins in one call and ends in another. */
    void keep() { isMine_ = false; }
    static void giveBack() { __atomic_store_n(&isTaken_, false, __ATOMIC_RELEASE); }

  private:
    bool isMine_ = false;
    static inline bool isTaken_;
};
constexpr int32_t patience = 1'000'000; /* the other one needs a few microseconds */

CameraView views[mostViews]; /* the newest first */
int32_t viewCount;
CameraView drawnWith; /* the one that the marks were worked out with */
bool canMove;
bool isWatching;

const Lens *lens;
KeptDrawings *drawings;
List<const ScreenBox> menuParts;
float lineWidth;
Kept pieces[MarkList::most];
int32_t pieceCount;

/* --- For the log ------------------------------------------------------------------------------- */

/* Says twice what was measured while the camera moved. Whether people move before the camera in a frame decides if their own
 * steps are made up for too, or only what the camera does. */
class Report {
  public:
    /* `age` is how many camera updates ago the picture of the game's answers was, or -1 when it is of another camera. */
    void drew(int32_t age) {
        const float moved = viewCount > 1 ? views[0].pose.position.distance(views[1].pose.position) : 0.0F;
        isMoving_ = moved > 0.1F && moved < 10.0F;
        if (!isMoving_ || frames_ >= last || (pieceCount == 0 && age >= 0)) { /* nothing was drawn that could be moved */
            return;
        }
        frames_++;
        ages_[age >= 0 ? age : mostViews]++;
        camera_ += moved;
        if (pieceCount > 0) {
            follow(pieces[0]);
        }
        if (frames_ == first || frames_ == last) {
            tell();
        }
    }

    void changed(float way, bool isLate) {
        if (isMoving_ && frames_ < last && (!isLate || way > 0.0F)) {
            (isLate ? late_ : inTime_)++;
            way_ += way;
        }
    }

    void sawPlace(const Kept &kept, const Vec3 &place) {
        if (&kept == pieces) {
            seenAt_ = place;
            hasSeen_ = true;
        }
    }

  private:
    static constexpr int32_t first = 150;
    static constexpr int32_t last = 1500;

    /* The nearest one of the last frame: where they are now, and where they were when the camera was ready. */
    void follow(const Kept &kept) {
        constexpr float least = 0.03F;
        const Vec3 now = objectPosition(kept.piece.object);
        const float step = now.distance(kept.piece.place);
        if (hasSeen_ && step > least && step < 5.0F) {
            steps_++;
            early_ += now.distance(seenAt_) < step * 0.5F ? 1 : 0;
        }
        hasSeen_ = false;
    }

    void tell() const {
        const auto each = [](float sum, int32_t frames) { return frames > 0 ? static_cast<int32_t>(sum / static_cast<float>(frames)) : 0; };
        char text[240];
        TextWriter(text)
            .append("esp: camera on the move, ", frames_, " frames: ", each(camera_ * 100.0F, frames_))
            .append(" cm each; its answers are 0/1/2 pictures old or of another camera: ", ages_[0], " ", ages_[1])
            .append(" ", ages_[2], " ", ages_[3])
            .append("; bars moved in time ", inTime_, " by ", each(way_ * stageWidth, inTime_ + late_))
            .append(" units; people moved before it in ", early_, " of ", steps_);
        log(text);
    }

    int32_t frames_ = 0;
    int32_t ages_[mostViews + 1] = {};
    int32_t inTime_ = 0;
    int32_t late_ = 0;
    int32_t steps_ = 0;
    int32_t early_ = 0;
    float camera_ = 0.0F; /* metres */
    float way_ = 0.0F;    /* of the screen */
    Vec3 seenAt_;
    bool hasSeen_ = false;
    bool isMoving_ = false;
};

Report report;

/* --- Where it is now --------------------------------------------------------------------------- */

/* Which of the last views the lens fits: the middle of its picture has to be in the middle of the screen. */
int32_t ageOfLens() {
    constexpr float mostAside = 0.03F; /* of the screen */
    constexpr float mostAway = 1.0F;   /* metres */
    constexpr float ahead = 50.0F;
    int32_t best = -1;
    float least = 1000.0F;
    for (int32_t i = 0; lens->isExact() && i < viewCount; i++) {
        const CameraPose &pose = views[i].pose;
        ScreenPoint middle;
        const float away = pose.position.distance(lens->camera());
        if (!(away < mostAway) || !lens->workWay(pose.forward * ahead, middle)) {
            continue;
        }
        const float aside = Vec3{.x = middle.x - 0.5F, .y = middle.y - 0.5F}.length();
        const float miss = aside + (away * 0.05F);
        if (aside < mostAside && miss < least) {
            best = i;
            least = miss;
        }
    }
    return best;
}

float slopeOf(const CameraView &view) {
    const float half = view.fieldOfView * 0.5F * degree;
    return sin(half) / cos(half);
}

/* A picture that was worked out from another camera. */
struct Change {
    const CameraView &now;
    Vec3 way;    /* of the camera */
    float wider; /* what is seen now, against before */

    explicit Change(const CameraView &view)
        : now(view), way(view.pose.position - drawnWith.pose.position), wider(slopeOf(view) / slopeOf(drawnWith)) {}

    /* The lens knows the old camera. So it is asked for the place that looked there as this one does now. */
    bool find(const Vec3 &place, ScreenPoint &point, float &depth) const {
        const Vec3 from = place - lens->camera() - way;
        const CameraPose &old = drawnWith.pose;
        depth = from.dot(now.pose.forward);
        return lens->workWay((old.right * (from.dot(now.pose.right) / wider)) + (old.up * (from.dot(now.pose.up) / wider)) +
                                 (old.forward * depth),
                             point);
    }
};

bool isCovered(const ScreenBox &box) {
    for (const ScreenBox &part : menuParts) {
        if (part.overlaps(box)) {
            return true;
        }
    }
    return false;
}

bool crossesMenu(const ScreenPoint &to) {
    for (const ScreenBox &part : menuParts) {
        ScreenPoint start = steady::lineStart;
        ScreenPoint end = to;
        if (cutLine(start, end, part)) {
            return true;
        }
    }
    return false;
}

constexpr DrawnBar nowhere = {.left = -2.0F, .top = -2.0F, .right = -2.0F, .bottom = -2.0F, .angle = 0.0F};

DrawnBar lineTo(const ScreenPoint &to) {
    Stroke stroke;
    if (crossesMenu(to) || !findStroke(steady::lineStart, to, lineWidth * 0.5F, stroke)) {
        return nowhere;
    }
    const float across = stroke.length * 0.5F;
    const float down = stroke.thickness * 0.5F;
    return {
        .left = stroke.middle.x - across,
        .top = stroke.middle.y - down,
        .right = stroke.middle.x + across,
        .bottom = stroke.middle.y + down,
        .angle = stroke.angle,
    };
}

/* Everything goes with the place of the mark, and gets larger or smaller around it. Returns how far. */
float moveBars(Kept &kept, List<Drawing> all, const ScreenPoint &to, float depth, float wider) {
    constexpr float nearest = 0.3F; /* metres */
    constexpr float leastWay = 0.00002F; /* of the screen: nobody can see less, and who stands still keeps the very same bars */
    constexpr float leastGrowth = 0.0002F;
    constexpr float mostGrowth = 4.0F;
    const float growth = depth > nearest ? kept.depth / (depth * wider) : 0.0F;
    const Vec3 way = {.x = to.x - kept.point.x, .y = to.y - kept.point.y};
    const bool isThere = growth > 1.0F / mostGrowth && growth < mostGrowth;
    if (isThere && way.length() < leastWay && __builtin_fabsf(growth - 1.0F) < leastGrowth) {
        return 0.0F;
    }
    const auto x = [&](float value) { return to.x + ((value - kept.point.x) * growth); };
    const auto y = [&](float value) { return to.y + ((value - kept.point.y) * growth); };
    ScreenBox &box = kept.piece.box;
    box = {.left = x(box.left), .top = y(box.top), .right = x(box.right), .bottom = y(box.bottom)};
    kept.isGone = !isThere || !box.overlaps(wholeScreen) || isCovered(box);
    for (int32_t i = kept.piece.first; i < kept.piece.first + kept.bars && i < all.size(); i++) {
        DrawnBar bar = DrawnBar::of(all[i]);
        if (kept.isGone) {
            bar = nowhere;
        } else if (i == kept.piece.line) {
            bar = lineTo({.x = (box.left + box.right) * 0.5F, .y = box.bottom});
        } else {
            bar = {.left = x(bar.left), .top = y(bar.top), .right = x(bar.right), .bottom = y(bar.bottom), .angle = bar.angle};
        }
        bar.putInto(all[i]);
    }
    kept.point = to;
    kept.depth = depth * wider;
    return way.length();
}

/* Where somebody went since they were drawn. A longer way is a teleport, or somebody else in their memory. */
Vec3 stepOf(const Vec3 &from, const Vec3 &to) {
    constexpr float farthest = 5.0F; /* metres */
    const Vec3 step = to - from;
    return step.lengthSquared() < farthest * farthest ? step : Vec3{};
}

void moveAll(const CameraView &view, bool isLate) {
    const List<Drawing> all = drawings->open();
    if (all.size() == 0) {
        return;
    }
    const Change change(view);
    float longest = 0.0F;
    for (Kept &kept : List<Kept>(pieces, pieceCount)) {
        if (kept.isGone) {
            continue;
        }
        const Vec3 now = isLate ? kept.piece.place : objectPosition(kept.piece.object);
        ScreenPoint point;
        float depth = 0.0F;
        const bool isAhead = change.find(kept.piece.place + stepOf(kept.piece.place, now), point, depth);
        const float way = moveBars(kept, all, point, isAhead ? depth : 0.0F, change.wider);
        longest = !kept.isGone && way > longest ? way : longest;
        if (!isLate) {
            report.sawPlace(kept, now);
        }
    }
    drawings->close();
    report.changed(longest, isLate);
}

/* In the game's camera update. */
void sawCamera(const CameraView &view) {
    const Lock lock(patience);
    if (!lock) {
        return;
    }
    for (int32_t i = mostViews - 1; i > 0; i--) {
        views[i] = views[i - 1];
    }
    views[0] = view;
    viewCount += viewCount < mostViews ? 1 : 0;
    if (canMove) {
        moveAll(view, false);
    }
}

} // namespace

namespace steady {

bool begin(const Lens &shown, KeptDrawings &kept, List<const ScreenBox> covered, float line) {
    Lock lock(patience);
    if (!lock) {
        return false;
    }
    lock.keep();
    isWatching = true;
    watchCamera(sawCamera);
    lens = &shown;
    drawings = &kept;
    menuParts = covered;
    lineWidth = line;
    const int32_t age = ageOfLens();
    report.drew(age);
    canMove = age >= 0;
    drawnWith = views[canMove ? age : 0];
    pieceCount = 0;
    return true;
}

void add(const Piece &piece) {
    const int32_t bars = drawings->drawn() - piece.first;
    if (!canMove || bars <= 0 || pieceCount == count(pieces)) {
        return;
    }
    Kept &kept = pieces[pieceCount];
    kept = {.piece = piece, .depth = lens->depthOf(piece.place), .bars = bars};
    if (Change(drawnWith).find(piece.place, kept.point, kept.depth)) {
        pieceCount++;
    }
}

void end() {
    if (canMove) {
        moveAll(views[0], true); /* the newest that is known. That of this frame comes later */
    }
    Lock::giveBack();
}

void forget() {
    const Lock lock(patience);
    canMove = false;
    pieceCount = 0;
}

void stop() {
    if (!isWatching) {
        return;
    }
    isWatching = false;
    watchCamera(nullptr);
    const Lock lock(patience);
    canMove = false;
    pieceCount = 0;
    viewCount = 0;
}

void reset() {
    isWatching = true;
    stop();
    report = {};
}

} // namespace steady
