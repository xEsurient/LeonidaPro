#pragma once

#include "ol/types.hpp"

/* What the next start of the console uses: the copy of the menu in PS5 Payload Manager, or a file that an autoloader
 * starts. Installing a version from the menu only changes what runs now, see ol/install.hpp. The loader does all of the
 * work, and changes nothing that the player did not ask for. */

namespace ol {

enum class StoreStage : uint8_t {
    NotAsked,
    Looking,
    Updating,
    Known,
    NoAnswer, /* of the loader */
};

struct StoredCopy {
    StoreStage stage = StoreStage::NotAsked;

    /* What was found, once it is known: as the value of a row, and in full with what the player can do. */
    const char *row = "";
    const char *text = "";

    /* What an update would change, such as "Payload Manager". Empty when there is nothing to update. */
    const char *places = "";
    bool canUpdate = false; /* the places have an older one, or else none yet */

    /* What installVersion() changes too, once the newer version runs. Empty when there is nothing. */
    const char *followers = "";
};

constexpr bool isBusy(StoreStage stage) {
    return stage == StoreStage::Looking || stage == StoreStage::Updating;
}

StoredCopy storedCopy();

/* Looks where the console keeps payloads. Changes nothing. `keepsFile` as in installVersion(). Returns false while the
 * loader is still busy. */
bool lookForStoredCopy(bool keepsFile = false);

/* Puts the version that runs now in all of `places`. Ask the player first, and name them. */
bool updateStoredCopy(bool keepsFile = false);

} // namespace ol
