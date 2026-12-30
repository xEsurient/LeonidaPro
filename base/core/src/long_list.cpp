#include "ol/long_list.hpp"

namespace ol::longList {

namespace {

const void *ownerNow;

} // namespace

Item rows[mostRows];
alignas(16) char texts[textRoom];

void take(const void *owner) {
    ownerNow = owner;
}

bool isTakenBy(const void *owner) {
    return ownerNow == owner;
}

} // namespace ol::longList
