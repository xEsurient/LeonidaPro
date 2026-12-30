#include "check.hpp"
#include "hidden_game.hpp"

#include "core/shared.hpp"
#include "ol_loader/menu_record.hpp"

#include <filesystem>
#include <fstream>
#include <memory>
#include <string_view>

#include <unistd.h>

namespace {

/* A game with a menu in it, and a folder with what its loader wrote down. */
struct GameWithMenu {
    static constexpr uint64_t menu = 0x880001000;

    HiddenGame hidden{newest()};
    std::unique_ptr<SharedBlock> shared = std::make_unique<SharedBlock>();
    std::string folder = "/tmp/record-" + std::to_string(getpid());
    MenuRecord written;
    MenuPlace place = {.region = 0x880000000, .size = 0x8000, .shared = 5, .slots = {{{}, {}, {.address = 6, .routine = 7, .trampoline = 8}}}};

    GameWithMenu() {
        fakeProcess.start = 1000;
        std::filesystem::create_directory(folder);
        hidden.put(addresses::padSlot, menu);
        hidden.put(addresses::acquireSlot, menu + 0x40);
        hidden.put(addresses::imageSlot, menu + 0x80);
        shared->magic = SharedBlock::expectedMagic;
        written = MenuRecord::of(hidden.game(), reinterpret_cast<uint64_t>(shared.get()));
        CHECK(writeMenuRecord(folder, written, place));
    }
    ~GameWithMenu() { std::filesystem::remove_all(folder); }
    GameWithMenu(const GameWithMenu &) = delete;
    GameWithMenu &operator=(const GameWithMenu &) = delete;

    [[nodiscard]] std::string path() const { return folder + "/loader.menu"; }
    [[nodiscard]] MenuRecord read() const { return readMenuRecord(folder).value_or(MenuRecord{}); }
};

} // namespace

TEST(knowsItsOwnMenu) {
    const GameWithMenu f;
    CHECK(f.read().isIn(f.hidden.game()));
    CHECK(f.read().isOwn(f.hidden.game()));
    CHECK_EQUAL(f.read().shared, reinterpret_cast<uint64_t>(f.shared.get()));
    f.hidden.put(addresses::imageSlot, 0x900000100); /* another tool came later */
    CHECK(f.read().isIn(f.hidden.game()));
}

TEST(aGameThatStartedAgainHasNoMenu) {
    const GameWithMenu f;
    fakeProcess.start = 2000; /* with the same number, and a menu of somebody else in the same place */
    CHECK(!f.read().isIn(f.hidden.game()));
    CHECK(!f.read().isOwn(f.hidden.game()));
}

TEST(aMenuInAnotherPlaceIsNotItsOwn) {
    const GameWithMenu f;
    f.hidden.put(addresses::padSlot, 0x900000000);
    f.hidden.put(addresses::acquireSlot, 0x900000040);
    f.hidden.put(addresses::imageSlot, 0x900000080);
    CHECK(!f.read().isIn(f.hidden.game()));
}

TEST(onlyTheSameVersionGoesOnForAnother) {
    const GameWithMenu f;
    MenuRecord other = f.written;
    other.version = {'1', '.', '0'};
    CHECK(writeMenuRecord(f.folder, other, f.place));
    CHECK(f.read().isIn(f.hidden.game()));
    CHECK(!f.read().isOwn(f.hidden.game()));
    other = f.written;
    other.sharedSize++;
    CHECK(!other.isOwn(f.hidden.game()));
    f.shared->magic = 0;
    CHECK(!f.written.isOwn(f.hidden.game()));
}

TEST(aTestBuildAndItsReleaseAreNotTheSame) {
    const GameWithMenu f;
    CHECK(f.read().isSame());
    CHECK(f.read().build()[0] != '\0');
    MenuRecord other = f.written;
    const size_t at = std::string_view(other.version.data()).size() + 1;
    other.version[at] = other.version[at] == 'x' ? 'y' : 'x';
    CHECK(!other.isSame());
    for (size_t i = at; i < other.version.size(); i++) { /* as before 1.52.0 */
        other.version[i] = '\0';
    }
    CHECK_EQUAL(other.build(), "");
    CHECK(!other.isSame());
    CHECK(other.isOwn(f.hidden.game())); /* its loader can still be replaced by this one */
}

TEST(tellsWhereTheMenuIs) {
    const GameWithMenu f;
    const MenuPlace place = readMenuPlace(f.folder).value_or(MenuPlace{});
    CHECK_EQUAL(place.region, f.place.region);
    CHECK_EQUAL(place.slots[2].trampoline, 8);
    removeMenuRecord(f.folder);
    CHECK(!readMenuPlace(f.folder));
    CHECK(!readMenuRecord(f.folder));
}

/* As 1.48.2 writes it, which cannot leave. */
TEST(aMenuThatCannotLeaveIsStillKnown) {
    const GameWithMenu f;
    std::filesystem::resize_file(f.path(), 0x60);
    CHECK(f.read().isOwn(f.hidden.game()));
    CHECK(!readMenuPlace(f.folder));
}

TEST(aDamagedRecordIsNotBelieved) {
    const GameWithMenu f;
    std::string text;
    std::ifstream file(f.path(), std::ios::binary);
    text.assign(std::istreambuf_iterator<char>(file), {});
    int32_t believed = 0;
    for (size_t i = 0; i < text.size(); i++) {
        std::string changed = text;
        changed[i] = static_cast<char>(changed[i] ^ 0x10);
        std::ofstream(f.path(), std::ios::binary) << changed;
        believed += readMenuPlace(f.folder) ? 1 : 0;
    }
    CHECK_EQUAL(believed, 0);
    for (size_t length = 0; length < text.size(); length++) {
        std::ofstream(f.path(), std::ios::binary) << text.substr(0, length);
        CHECK(!readMenuPlace(f.folder));
        CHECK(length >= 0x60 || !readMenuRecord(f.folder));
    }
    std::ofstream(f.path(), std::ios::binary) << text << "what a later version adds";
    CHECK(readMenuRecord(f.folder).has_value());
    std::filesystem::remove(f.path());
    CHECK(!readMenuRecord(f.folder));
}
