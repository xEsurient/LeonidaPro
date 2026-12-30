#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "ol_loader/game.hpp"
#include "ol_loader/inject.hpp"

namespace ol::loader {

/* What a loader writes down about the menu that it put into the game, so that a later one knows it. */
struct MenuRecord {
    int32_t process = 0; /* of the game */
    uint64_t start = 0;  /* of that process */
    std::array<uint64_t, 3> slots = {}; /* what the slots of the game hold: controller, render, image */
    uint64_t shared = 0; /* the SharedBlock */
    uint64_t sharedSize = 0;
    std::array<char, 24> version = {}; /* and behind its end the build ID, as far as there is room. Before 1.52.0 nothing */

    /* Of the menu that is in the game now, from this version. */
    static MenuRecord of(const Game &game, uint64_t shared);

    [[nodiscard]] const char *build() const;

    /* Whether it is the same menu as this one. The version alone does not tell for a test build. */
    [[nodiscard]] bool isSame() const;

    /* Whether that menu was put into this game, which runs since then. */
    [[nodiscard]] bool isOf(const Game &game) const;

    /* Whether that menu is in the game: in the same process, and a slot still leads to it. */
    [[nodiscard]] bool isIn(const Game &game) const;

    /* Whether this version can go on with its log and its settings. */
    [[nodiscard]] bool isOwn(const Game &game) const;
};

/* Nothing when there is none, or when it is damaged. */
std::optional<MenuRecord> readMenuRecord(const std::string &folder);

/* What it takes to get that menu out of the game. Versions that cannot leave have none. */
std::optional<MenuPlace> readMenuPlace(const std::string &folder);

bool writeMenuRecord(const std::string &folder, const MenuRecord &record, const MenuPlace &place);
void removeMenuRecord(const std::string &folder);

} // namespace ol::loader
