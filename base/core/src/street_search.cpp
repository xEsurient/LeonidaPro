#include "core/street_search.hpp"

#include "ol/angle.hpp"
#include "ol/motion.hpp"
#include "ol/ray.hpp"

namespace ol {

namespace {

constexpr float stepLength = 4.0F; /* metres */
constexpr float wall = 3.0F;       /* a change in one step that is more than a slope */
constexpr float sameLevel = 2.5F;  /* stairs, kerbs and low walls */
constexpr float flat = 1.5F;       /* in one step, to stand on */
constexpr float dry = 0.6F;        /* the sea is at 0 */
constexpr float eyes = 0.7F; /* above the middle of a person */
constexpr float viewClearance = 8.0F; /* a high building needs more than that */
constexpr float mostClearance = 32.0F;
constexpr int32_t looksPerFrame = 40;
constexpr int32_t streetShare = 5; /* one in five places is on the street or lower; fewer are pits */

} // namespace

void StreetSearch::start(const Vec3 &middle, float height, float from, float clearance, bool needsView, bool isOnFloor,
                         bool isSmall) {
    isSmall_ = isSmall;
    isFar_ = false;
    isArt_ = false;
    isOnFloor_ = isOnFloor;
    from_ = from;
    clearance_ = clearance;
    needsView_ = needsView;
    round_ = 0;
    middle_ = {.x = middle.x, .y = middle.y, .z = height};
    spot_ = middle_;
    line_ = 0;
    step_ = 0;
    known_ = 0;
    street_ = 0.0F;
    reach_ = steps;
    isDryOnly_ = false;
}

void StreetSearch::startArt(float height) {
    constexpr float least = 0.6F; /* over the floor, or the ground itself is in the way */
    isArt_ = true;
    artRound_ = 0;
    artHeight_ = height > middle_.z + least ? height : middle_.z + least;
}

Vec3 StreetSearch::placeOf(const Vec3 &middle, int32_t line, int32_t step) {
    const float angle = fullTurn * static_cast<float>(line) / static_cast<float>(lines);
    const float distance = stepLength * static_cast<float>(step + 1);
    return middle + Vec3{.x = sin(angle) * distance, .y = cos(angle) * distance};
}

StreetSearch::State StreetSearch::update() {
    for (int32_t i = 0; i < looksPerFrame && line_ < lines; i++) {
        look();
    }
    return line_ < lines ? State::Looking : finish();
}

void StreetSearch::look() {
    Sample &sample = samples_[line_][step_];
    Vec3 place = placeOf(middle_, line_, step_);
    place.z = from_;
    sample = {};
    sample.isKnown = surfaceBelow(place, sample.height);
    if (sample.isKnown) {
        const float before = step_ > 0 ? samples_[line_][step_ - 1].height : middle_.z;
        const float change = sample.height - before;
        sample.walls = step_ > 0 ? samples_[line_][step_ - 1].walls : 0.0F;
        sample.walls += __builtin_fabsf(change) > wall ? change : 0.0F;
        known_++;
        step_++;
    } else { /* the rest of the line is not loaded either */
        for (; step_ < steps; step_++) {
            samples_[line_][step_] = {};
        }
    }
    if (step_ >= steps) {
        step_ = 0;
        line_++;
    }
}

bool StreetSearch::counts(const Sample &sample) const {
    return sample.isKnown && (!isDryOnly_ || sample.height > dry);
}

/* The lowest level that enough places are on. */
void StreetSearch::findStreet() {
    street_ = 0.0F;
    int32_t known = 0;
    for (const auto &line : samples_) {
        for (int32_t i = 0; i < reach_; i++) {
            known += counts(line[i]) ? 1 : 0;
        }
    }
    for (const auto &line : samples_) {
        for (int32_t step = 0; step < reach_; step++) {
            const Sample &sample = line[step];
            if (!counts(sample) || sample.walls >= street_) {
                continue;
            }
            int32_t below = 0;
            for (const auto &otherLine : samples_) {
                for (int32_t i = 0; i < reach_; i++) {
                    below += counts(otherLine[i]) && otherLine[i].walls <= sample.walls ? 1 : 0;
                }
            }
            if (below * streetShare >= known) {
                street_ = sample.walls;
            }
        }
    }
}

bool StreetSearch::isStreet(const Sample &sample) const {
    return sample.isKnown && sample.walls <= street_ + sameLevel && sample.height > dry;
}

/* The nearest step that is this far from the wall behind it and has more street after it, or `steps`. */
int32_t StreetSearch::firstOn(int32_t line, float clearance) const {
    const Sample *const samples = samples_[line];
    float clear = 0.0F;
    for (int32_t i = 0; i + 1 < reach_; i++) {
        clear = isStreet(samples[i]) ? clear + stepLength : 0.0F;
        const bool isFlat = __builtin_fabsf(samples[i + 1].height - samples[i].height) < flat;
        if (clear > clearance && isFlat && isStreet(samples[i + 1])) {
            return i;
        }
    }
    return steps;
}

bool StreetSearch::choose(float clearance) {
    int32_t nearest = steps;
    for (int32_t line = 0; line < lines; line++) {
        const int32_t step = firstOn(line, clearance);
        if (step < nearest) {
            nearest = step;
            spot_ = placeOf(middle_, line, step);
            spot_.z = samples_[line][step].height;
        }
    }
    return nearest < steps;
}

/* A view of something high needs its distance. */
float StreetSearch::mostAway() const {
    constexpr float farthest = 50.0F; /* metres; seen in 1.53.0 test 4: 156 m from a crate is no good */
    return farthest + (needsView_ ? clearance_ : 0.0F);
}

bool StreetSearch::isTooFar() const {
    return (spot_ - middle_).horizontalLength() > mostAway();
}

StreetSearch::State StreetSearch::chooseNearer() {
    if (middle_.z <= dry) {
        return chooseShore() ? State::Beside : State::Nothing;
    }
    const int32_t near = static_cast<int32_t>(mostAway() / stepLength) + 1; /* the last one only shows that it goes on */
    reach_ = near < steps ? near : steps;
    isDryOnly_ = true; /* next to a pier or a ship the water is the lowest level, and its nearest dry place is far */
    findStreet();
    if (street_ + sameLevel < 0.0F && (choose(clearance_) || choose(0.0F))) {
        return State::Beside;
    }
    spot_ = middle_;
    return State::AtMiddle;
}

/* The nearest flat ground that is not under water, however high. */
bool StreetSearch::chooseShore() {
    int32_t nearest = steps;
    for (int32_t line = 0; line < lines; line++) {
        const Sample *const samples = samples_[line];
        for (int32_t i = 0; i + 1 < nearest; i++) {
            const bool isFlat = samples[i + 1].isKnown && __builtin_fabsf(samples[i + 1].height - samples[i].height) < flat;
            if (samples[i].isKnown && samples[i].height > dry && isFlat) {
                nearest = i;
                spot_ = placeOf(middle_, line, i);
                spot_.z = samples[i].height;
            }
        }
    }
    return nearest < steps;
}

/* Nothing in the way, up to the thing itself. */
bool StreetSearch::sees(const Vec3 &place) const {
    constexpr float thing = 3.5F; /* how big it may be, and how wrong the mark */
    const Vec3 to = middle_ + Vec3{.z = 1.0F + eyes};
    RayEnd end;
    if (!castRay(place + Vec3{.z = 1.0F + eyes}, to, RayKind::World, Player::current(), end)) {
        return true; /* not known, so do not insist */
    }
    return !end.hit || end.position.distance(to) < thing;
}

/* One distance per frame: 8 m is good for a phone, then nearer and further away. */
StreetSearch::State StreetSearch::findView() {
    constexpr int32_t distances[] = {1, 0, 2, 3, 4};
    constexpr int32_t rounds = sizeof distances / sizeof distances[0];
    constexpr float sameHeight = 4.0F;
    if (round_ >= rounds) {
        return middle_.z > dry || isOnFloor_ ? State::AtMiddle : findShallowView(round_++ - rounds);
    }
    const int32_t step = distances[round_++];
    for (int32_t line = 0; line < lines; line++) {
        const Sample &sample = samples_[line][step];
        const Sample &next = samples_[line][step + 1];
        Vec3 place = placeOf(middle_, line, step);
        place.z = sample.height;
        const bool isGood = isStreet(sample) && next.isKnown && __builtin_fabsf(next.height - sample.height) < flat &&
                            __builtin_fabsf(sample.height - middle_.z) < sameHeight;
        if (isGood && sees(place)) {
            spot_ = place;
            return State::Beside;
        }
    }
    return State::Looking;
}

/* From there, nothing is in the way up to this far from the thing. */
bool StreetSearch::showsArt(int32_t line, int32_t step, float tolerance) const {
    constexpr float sameHeight = 2.5F;
    const Sample &sample = samples_[line][step];
    const Sample &next = samples_[line][step + 1];
    if (!sample.isKnown || !next.isKnown || sample.height <= dry || __builtin_fabsf(next.height - sample.height) > flat ||
        __builtin_fabsf(sample.height - middle_.z) > sameHeight) {
        return false;
    }
    Vec3 eye = placeOf(middle_, line, step);
    eye.z = sample.height + 1.0F + eyes;
    const Vec3 art = {.x = middle_.x, .y = middle_.y, .z = artHeight_};
    RayEnd end;
    if (!castRay(eye, art, RayKind::World, Player::current(), end)) {
        return true; /* not known, so do not insist */
    }
    return !end.hit || end.position.distance(art) < tolerance;
}

/* One distance per frame. The thing is seen from all the lines in front of its wall, so the middle one of them faces
 * it. A thin wall can look like the thing from behind, so first only what is seen clearly counts. */
StreetSearch::State StreetSearch::findArtView() {
    constexpr int32_t distances[] = {1, 0, 2};
    constexpr int32_t each = sizeof distances / sizeof distances[0];
    constexpr float tolerances[] = {0.35F, 1.0F};
    constexpr int32_t rounds = each * static_cast<int32_t>(sizeof tolerances / sizeof tolerances[0]);
    if (artRound_ >= rounds) {
        isArt_ = false; /* something big, or behind a fence: any view of it will do */
        return State::Looking;
    }
    const int32_t step = distances[artRound_ % each];
    const float tolerance = tolerances[artRound_ / each];
    artRound_++;
    bool isSeen[lines];
    for (int32_t line = 0; line < lines; line++) {
        isSeen[line] = showsArt(line, step, tolerance);
    }
    int32_t longest = 0;
    int32_t best = 0;
    for (int32_t first = 0; first < lines; first++) {
        int32_t length = 0;
        while (length < lines && isSeen[(first + length) % lines]) {
            length++;
        }
        if (length > longest) {
            longest = length;
            best = length == lines ? 0 : (first + ((length - 1) / 2)) % lines;
        }
    }
    if (longest == 0) {
        return State::Looking;
    }
    spot_ = placeOf(middle_, best, step);
    spot_.z = samples_[best][step].height;
    return State::Beside;
}

/* On a tiny island hardly anything is dry, so the highest ground around the thing has to do. */
StreetSearch::State StreetSearch::findShallowView(int32_t round) {
    constexpr int32_t distances[] = {1, 2, 0};
    constexpr int32_t rounds = sizeof distances / sizeof distances[0];
    constexpr float higher = 0.05F;
    if (round == 0) {
        isFound_ = false;
    }
    for (int32_t line = 0; round < rounds && line < lines; line++) {
        const Sample &sample = samples_[line][distances[round]];
        const bool isBetter = sample.isKnown && sample.walls <= sameLevel && (!isFound_ || sample.height > spot_.z + higher);
        Vec3 place = placeOf(middle_, line, distances[round]);
        place.z = sample.height;
        if (isBetter && sees(place)) {
            spot_ = place;
            isFound_ = true;
        }
    }
    return round + 1 < rounds ? State::Looking : isFound_ ? State::Beside : State::AtMiddle;
}

/* On a mountain: anywhere to stand from where it is seen, whatever is further down. */
StreetSearch::State StreetSearch::findNear() {
    constexpr int32_t distances[] = {1, 2, 0, 3, 4};
    constexpr int32_t rounds = sizeof distances / sizeof distances[0];
    constexpr float steepest = 2.5F; /* in one step */
    if (round_ == rounds) {
        spot_ = farSpot_;
        return State::Beside;
    }
    const int32_t step = distances[round_++];
    for (int32_t line = 0; line < lines; line++) {
        const Sample &sample = samples_[line][step];
        const Sample &next = samples_[line][step + 1];
        Vec3 place = placeOf(middle_, line, step);
        place.z = sample.height;
        const bool isGood = sample.isKnown && next.isKnown && sample.height > dry &&
                            __builtin_fabsf(next.height - sample.height) < steepest;
        if (isGood && sees(place)) {
            spot_ = place;
            return State::Beside;
        }
    }
    return State::Looking;
}

StreetSearch::State StreetSearch::finish() {
    if (isArt_) {
        return findArtView();
    }
    if (isFar_) {
        return findNear();
    }
    if (round_ > 0) {
        return findView();
    }
    if (isOnFloor_) {
        return findView();
    }
    findStreet();
    if (known_ == 0) {
        return State::Nothing;
    }
    if (street_ + sameLevel >= 0.0F && (middle_.z > dry || needsView_)) {
        return needsView_ ? findView() : State::AtMiddle;
    }
    /* Further from a high building, to see it, or else anywhere next to it. */
    if (needsView_) {
        const float half = drop() / 2.0F;
        clearance_ = half < viewClearance ? viewClearance : half > mostClearance ? mostClearance : half;
    }
    if (!choose(clearance_) && !choose(0.0F)) { /* the shore may be a high one */
        return middle_.z <= dry && chooseShore() ? State::Beside : State::Nothing;
    }
    constexpr float far = 30.0F;
    if (isSmall_ && (spot_ - middle_).horizontalLength() > far) {
        farSpot_ = spot_;
        isFar_ = true;
        return State::Looking;
    }
    return State::Beside;
}

void FloorList::find(const Vec3 &place, float surface, float lowest) {
    constexpr float slab = 1.0F;     /* from below the surface that was found last */
    constexpr float headroom = 1.9F; /* to stand under it */
    count_ = 0;
    float above = surface;
    float from = surface - slab;
    for (int32_t i = 0; i < most && from > lowest; i++) {
        float height = 0.0F;
        if (!surfaceBelow({.x = place.x, .y = place.y, .z = from}, height)) {
            break;
        }
        if (above - height > headroom) {
            heights_[count_++] = height;
        }
        above = height;
        from = (height < from ? height : from) - slab;
    }
}

bool FloorList::choose(Floor floor, float street, float &height) const {
    constexpr float same = 2.0F;  /* the street and the floor inside */
    constexpr float reach = 4.0F; /* a floor that is further from the street is not the lowest one */
    int32_t ground = 0;           /* the first one that is about as high as the street or lower */
    while (ground < count_ && heights_[ground] > street + same) {
        ground++;
    }
    int32_t wanted = ground;
    switch (floor) {
    case Floor::Street:
        break;
    case Floor::Second:
        wanted = ground - 1;
        break;
    case Floor::Third:
        wanted = ground - 2;
        break;
    case Floor::Top:
        wanted = ground > 0 ? 0 : -1;
        break;
    case Floor::Below:
        wanted = ground < count_ && heights_[ground] > street - same ? ground + 1 : ground;
        break;
    }
    if (wanted < 0 || wanted >= count_ || (floor == Floor::Street && heights_[wanted] < street - reach)) {
        return false;
    }
    height = heights_[wanted];
    return true;
}

} // namespace ol
