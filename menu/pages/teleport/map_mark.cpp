#include "teleport/map_mark.hpp"

#include "common/common.hpp"

using namespace ol;

namespace places {

void MapMark::put(const Vec3 &place) {
    constexpr uint32_t dotStyle = 0xac3a2a2b;
    if (!areKnown(needs<menu::natives::mapMarkAdd, menu::natives::mapMarkMove>)) {
        return;
    }
    const ScriptScope script; /* a mark is a script's, and without one this crashes the game */
    if (!script) {
        log("map mark: none, as no script runs");
        return;
    }
    place_ = place;
    log(number_ == 0 ? "map mark: about to add one" : "map mark: about to move it");
    if (number_ == 0 || !menu::natives::mapMarkMove.call<bool>(number_, place)) {
        number_ = menu::natives::mapMarkAdd.call<uint32_t>(dotStyle, place);
    }
    log(number_ != 0 ? "map mark: it is there" : "map mark: the game made none");
}

void MapMark::takeAway() {
    if (number_ == 0 || !areKnown(needs<menu::natives::markRemove>)) {
        return;
    }
    const ScriptScope script;
    if (!script) {
        return;
    }
    log("map mark: about to take it away");
    uint32_t number = number_; /* the game clears it */
    menu::natives::markRemove.call(&number);
    if (!menu::natives::mapMarkMove.call<bool>(number_, place_)) { /* the game may refuse; then it is used again */
        number_ = 0;
    }
    log(number_ == 0 ? "map mark: gone" : "map mark: the game kept it");
}

} // namespace places
