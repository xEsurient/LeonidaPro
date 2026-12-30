#include "ol_loader/menu_record.hpp"

#include <cstring>
#include <string_view>
#include <type_traits>

#include <unistd.h>

#include "core/shared.hpp"
#include "ol_loader/files.hpp"
#include "ol_build.hpp"
#include "ol_version.hpp"

namespace ol::loader {

namespace {

/* Another layout needs another number. A later version may only add something behind it. */
struct Stored {
    static constexpr uint64_t expectedMagic = 0x31554e454d5f4c4f; /* "OL_MENU1" */

    uint64_t magic;
    MenuRecord menu;
    uint64_t sum;
};
static_assert(std::is_trivially_copyable_v<Stored> && sizeof(MenuRecord) == 0x50);

/* Behind the first part. The sum of that one is part of this one's, so that they belong together. */
struct StoredPlace {
    static constexpr uint64_t expectedMagic = 0x3143414c505f4c4f; /* "OL_PLAC1" */

    uint64_t magic;
    uint64_t menuSum;
    MenuPlace place;
    uint64_t sum;
};
static_assert(std::is_trivially_copyable_v<StoredPlace> && sizeof(MenuPlace) == 0x78);

std::string pathIn(const std::string &folder) {
    return folder + "/loader.menu";
}

template <typename T> uint64_t sumOf(const T &stored) {
    uint64_t sum = 0xcbf29ce484222325;
    const auto *const bytes = reinterpret_cast<const uint8_t *>(&stored);
    for (size_t i = 0; i < offsetof(T, sum); i++) {
        sum = (sum ^ bytes[i]) * 0x100000001b3;
    }
    return sum;
}

std::array<uint64_t, 3> slotsOf(const Game &game) {
    const auto read = [&game](AddressId slot) { return game.process.readPointer(game.address(slot)); };
    return {read(addresses::padSlot), read(addresses::acquireSlot), read(addresses::imageSlot)};
}

std::array<char, 24> namesOfThis() {
    std::array<char, 24> names = {};
    static_assert(sizeof version::menu < names.size());
    TextWriter(names.data(), names.size()).append(version::menu);
    TextWriter(names.data() + sizeof version::menu, names.size() - sizeof version::menu).append(version::build);
    return names;
}

} // namespace

MenuRecord MenuRecord::of(const Game &game, uint64_t shared) {
    MenuRecord record;
    record.process = game.process.id();
    record.start = game.process.startedAt().value_or(0);
    record.slots = slotsOf(game);
    record.shared = shared;
    record.sharedSize = sizeof(SharedBlock);
    record.version = namesOfThis();
    return record;
}

const char *MenuRecord::build() const {
    const size_t length = std::string_view(version.data()).size();
    return length + 1 < version.size() ? version.data() + length + 1 : "";
}

bool MenuRecord::isSame() const {
    const MenuRecord own = {.version = namesOfThis()};
    return std::string_view(version.data()) == own.version.data() && std::string_view(build()) == own.build();
}

bool MenuRecord::isOf(const Game &game) const {
    return process == game.process.id() && start == game.process.startedAt().value_or(0);
}

bool MenuRecord::isIn(const Game &game) const {
    if (!isOf(game)) {
        return false;
    }
    const std::array<uint64_t, 3> now = slotsOf(game);
    for (size_t i = 0; i < now.size(); i++) {
        if (now[i] != 0 && now[i] == slots[i]) {
            return true;
        }
    }
    return false;
}

bool MenuRecord::isOwn(const Game &game) const {
    return std::string_view(version.data()) == version::menu && sharedSize == sizeof(SharedBlock) && isIn(game) &&
           game.process.read<uint32_t>(shared + offsetof(SharedBlock, magic)) == SharedBlock::expectedMagic;
}

std::optional<MenuRecord> readMenuRecord(const std::string &folder) {
    const std::optional<std::string> text = readFile(pathIn(folder).c_str());
    Stored stored = {};
    if (!text || text->size() < sizeof stored) {
        return std::nullopt;
    }
    std::memcpy(&stored, text->data(), sizeof stored);
    const bool isWhole = stored.magic == Stored::expectedMagic && stored.sum == sumOf(stored) && stored.menu.version.back() == '\0';
    return isWhole ? std::optional(stored.menu) : std::nullopt;
}

std::optional<MenuPlace> readMenuPlace(const std::string &folder) {
    const std::optional<std::string> text = readFile(pathIn(folder).c_str());
    Stored stored = {};
    StoredPlace place = {};
    if (!readMenuRecord(folder) || !text || text->size() < sizeof stored + sizeof place) {
        return std::nullopt;
    }
    std::memcpy(&stored, text->data(), sizeof stored);
    std::memcpy(&place, text->data() + sizeof stored, sizeof place);
    const bool isWhole = place.magic == StoredPlace::expectedMagic && place.menuSum == stored.sum && place.sum == sumOf(place);
    return isWhole ? std::optional(place.place) : std::nullopt;
}

bool writeMenuRecord(const std::string &folder, const MenuRecord &record, const MenuPlace &place) {
    struct {
        Stored menu;
        StoredPlace place;
    } all;
    std::memset(&all, 0, sizeof all); /* also what lies between the fields */
    all.menu.magic = Stored::expectedMagic;
    all.menu.menu = record;
    all.menu.sum = sumOf(all.menu);
    all.place.magic = StoredPlace::expectedMagic;
    all.place.menuSum = all.menu.sum;
    all.place.place = place;
    all.place.sum = sumOf(all.place);
    return replaceFile(pathIn(folder), {reinterpret_cast<const char *>(&all), sizeof all});
}

void removeMenuRecord(const std::string &folder) {
    unlink(pathIn(folder).c_str());
}

} // namespace ol::loader
