#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "ol_loader/keep.hpp"

/*
 * Copies of this menu that the player put into Payload Manager by hand, from a computer or a USB drive.
 *
 * Payload Manager does not update those itself, as it only guesses from the name what they are, while the mark in the
 * file proves it. So this finds them in its folder, and the payload is replaced there like any other file. That goes
 * against its PAYLOAD_API.md, which asks others to keep out of /data/pldmgr because of checksums, metadata and writes
 * that survive a crash. For these copies it has no checksum and no version (seen in 0.6.7: slot.c, payload_mgr.c), and
 * the file is only changed by one rename. All other files there are only read, and copies from a catalog are left to
 * Payload Manager.
 *
 * To take this out again: Storer::Setup::replacesByHand = false, or this file and what uses it in store.cpp.
 */

namespace ol::loader {

struct HandCopy {
    std::string slot; /* as Payload Manager calls it, such as "local/leonidapro" */
    FoundFile file;
};

/* Those with our mark. `folder` is that of Payload Manager. What is written for a while and the version before go into
 * `ownFolder`, so that nothing is ever added to the folder of a copy. */
std::vector<HandCopy> findByHand(const std::string &folder, const std::string &ownFolder, std::string_view id);

/* Whether it has a copy from a catalog, which only it can tell more about. */
bool hasCatalogCopy(const std::string &folder, std::string_view id);

/* Whether it stores something right now, as far as its files tell. What a crash left there does not count for long. */
bool isStoring(const std::string &folder);

} // namespace ol::loader
