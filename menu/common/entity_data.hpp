#pragma once

#include "ol/ol.hpp"

/* What the game keeps about one of its objects, for an address that is a function from an entity's id to one kind of
 * data. 0 when it has none. From OpenLeonidaMenu (MIT). */
inline uintptr_t dataOf(uintptr_t object, ol::AddressId source) {
    auto *const data = source.function<uintptr_t(uint32_t number)>();
    return data && object ? data(ol::memory::read<uint32_t>(object + ol::values::entityId.get())) : 0;
}

inline uintptr_t dataOf(const ol::Entity &entity, ol::AddressId source) {
    return dataOf(entity.object(), source);
}
