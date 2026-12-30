#include "ol/drawing.hpp"

namespace ol {

DrawList &drawListOf(AddressId frame) {
    return reinterpret_cast<DrawList *>(addresses::drawLists.get())[frame.variable<uint32_t>() & 1U];
}

int32_t freeDrawings() {
    const uint32_t used = drawListOf(addresses::frameIndex).count;
    return used < DrawList::capacity ? static_cast<int32_t>(DrawList::capacity - used) : 0;
}

void KeptDrawings::begin() {
    first_ = drawListOf(addresses::frameIndex).count;
}

void KeptDrawings::end() {
    const DrawList &list = drawListOf(addresses::frameIndex);
    const uint32_t index = addresses::frameIndex.variable<uint32_t>() & 1U;
    const uint32_t last = list.count < DrawList::capacity ? list.count : DrawList::capacity;
    const uint32_t drawn = last > first_ ? last - first_ : 0;
    const auto most = static_cast<uint32_t>(room_.size());
    __atomic_fetch_add(&sequence_, 1U, __ATOMIC_ACQ_REL);
    used_ = drawn < most ? drawn : most;
    if (used_ > 0) {
        __builtin_memcpy(room_.begin(), &list.drawings[first_], used_ * sizeof(Drawing));
        marks_[index] = list.drawings[first_];
    }
    hasMark_[index] = used_ > 0;
    __atomic_store_n(&rendersLeft_, used_ > 0 ? mostRestored : 0U, __ATOMIC_RELAXED);
    __atomic_fetch_add(&sequence_, 1U, __ATOMIC_RELEASE);
}

void KeptDrawings::clear() {
    if (used_ == 0) {
        return;
    }
    __atomic_fetch_add(&sequence_, 1U, __ATOMIC_ACQ_REL);
    used_ = 0;
    hasMark_[0] = hasMark_[1] = false;
    __atomic_store_n(&rendersLeft_, 0U, __ATOMIC_RELAXED);
    __atomic_fetch_add(&sequence_, 1U, __ATOMIC_RELEASE);
}

/* What the tick drew for that frame, which may be older than what is kept, or what an earlier restore() put there. */
bool KeptDrawings::isIn(const DrawList &list, uint32_t index) const {
    const uint32_t count = list.count < DrawList::capacity ? list.count : DrawList::capacity;
    for (uint32_t i = 0; i < count; i++) {
        const Drawing &drawing = list.drawings[i];
        if ((hasMark_[index] && __builtin_memcmp(&drawing, &marks_[index], sizeof drawing) == 0) ||
            __builtin_memcmp(&drawing, &restored_, sizeof drawing) == 0 ||
            __builtin_memcmp(&drawing, room_.begin(), sizeof drawing) == 0) {
            return true;
        }
    }
    return false;
}

void KeptDrawings::restore() {
    const uint32_t before = __atomic_load_n(&sequence_, __ATOMIC_ACQUIRE);
    if ((before & 1U) != 0 || __atomic_load_n(&rendersLeft_, __ATOMIC_RELAXED) == 0) {
        return;
    }
    __atomic_fetch_sub(&rendersLeft_, 1U, __ATOMIC_RELAXED);
    DrawList &list = drawListOf(addresses::frameDrawn);
    const uint32_t index = addresses::frameDrawn.variable<uint32_t>() & 1U;
    const uint32_t count = list.count;
    const uint32_t used = used_;
    if (used == 0 || count >= DrawList::capacity || isIn(list, index)) {
        return;
    }
    const uint32_t room = DrawList::capacity - count;
    const uint32_t added = used < room ? used : room;
    __builtin_memcpy(&list.drawings[count], room_.begin(), added * sizeof(Drawing));
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (__atomic_load_n(&sequence_, __ATOMIC_RELAXED) == before) { /* else it is half of two frames */
        restored_ = list.drawings[count];
        list.count = count + added;
    }
}

} // namespace ol
