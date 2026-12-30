#include "teleport/nearest_left.hpp"

#include "common/common.hpp"
#include "teleport/check_marks.hpp"
#include "teleport/finds.hpp"
#include "teleport/place_search.hpp"
#include "teleport/tour.hpp"

using namespace ol;

namespace places {

NearestLeft nearest;

namespace {

float distanceTo(const CatalogEntry &entry) {
    return (spotOf(entry) - Player::current().position()).horizontalLength();
}

bool isIn(const CatalogEntry &entry, const CatalogGroup *group) {
    return group != nullptr && &entry >= group->entries.begin() && &entry < group->entries.end();
}

/* Of all places, only those whose record is known: nobody could say of the others whether they are left. */
bool isWanted(const CatalogEntry &entry, bool isAll) {
    return !isDone(entry) && !isSkipped(entry) && (!isAll || hasFind(entry));
}

} // namespace

/* Another one has to be clearly nearer, or the mark would jump between two. */
void NearestLeft::look() {
    constexpr float clearly = 15.0F; /* metres */
    const Vec3 player = Player::current().position();
    const bool isAll = which != 0;
    const bool isKept = target_ != nullptr && isWanted(*target_, isAll) && (isAll || isIn(*target_, tourGroup()));
    const CatalogEntry *nearest = isKept ? target_ : nullptr;
    float distance = isKept ? distanceTo(*target_) - clearly : 0.0F;
    const auto visit = [&](const CatalogEntry &entry) {
        const float away = (spotOf(entry) - player).horizontalLength();
        if ((nearest == nullptr || away < distance) && isWanted(entry, isAll)) {
            nearest = &entry;
            distance = away;
        }
    };
    if (isAll) {
        eachPlace(visit, sectionsWithFinds);
    } else if (tourGroup() != nullptr) {
        for (const CatalogEntry &entry : tourGroup()->entries) {
            visit(entry);
        }
    }
    target_ = nearest;
}

void NearestLeft::update() {
    constexpr uint32_t often = 30; /* paced frames */
    constexpr int32_t mostTries = 3;
    if (!isEvery(often)) {
        return;
    }
    if (!isOn) {
        stop();
        return;
    }
    const CatalogEntry *const before = target_;
    if (before == nullptr) { /* at the start, and for each save */
        if (countFinds().all == 0) {
            return; /* the save is not there yet */
        }
        markFinds();
    }
    look();
    if (target_ == nullptr) {
        showHelp(which == 0 && tourGroup() == nullptr ? "Go to any place in Places and collectibles first, or choose all."
                                                      : "Nothing is left to find there.");
        stop();
        return;
    }
    if (target_ == before && mark_.isThere()) {
        return;
    }
    Vec3 spot = spotOf(*target_);
    if (spot.z <= noHeight) {
        spot.z = guessHeight(spot);
    }
    mark_.put(spot);
    tries_ = mark_.isThere() ? 0 : tries_ + 1;
    if (tries_ >= mostTries) {
        showHelp("The game takes no mark on the map now.");
        stop();
    }
}

void NearestLeft::stop() {
    isOn = false;
    target_ = nullptr;
    tries_ = 0;
    mark_.takeAway();
}

void NearestLeft::forget() {
    target_ = nullptr;
    tries_ = 0;
    mark_.forget();
}

void NearestLeft::write(TextWriter &out) const {
    if (target_ == nullptr) {
        out.append("-");
        return;
    }
    out.append(static_cast<int32_t>(distanceTo(*target_))).append(" m: ", target_->name);
}

} // namespace places
