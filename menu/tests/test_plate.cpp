#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_keyboard.hpp"
#include "recorded.hpp"

#include "vehicle/plate.hpp"

#include <cstring>
#include <string>

/* The text on the license plate. */

using namespace ol;

namespace {

using Cars = test::FakeEntities<1>;
using LastVehicle = test::Recorded<natives::lastVehicle>;
using RandomPlate = test::Recorded<menu::natives::vehicleRandomPlate>;

constexpr size_t idField = 0x9c;
constexpr size_t shown = 0x1e8;

template <size_t size> struct Block {
    alignas(8) uint8_t bytes[size] = {};

    template <typename T> void set(size_t place, const T &value) { std::memcpy(bytes + place, &value, sizeof value); }

    /* Its address as a number, since the blocks are of many kinds. */
    [[nodiscard]] uintptr_t address(size_t place = 0) const { return reinterpret_cast<uintptr_t>(bytes + place); }
};

Block<0x10> data;
Block<0x30> owner;
Block<0x850> drawing;
Block<0x10> groups;
Block<0xa0> group;
Block<0x200> pieces[2];
Block<0x20> kind;
Block<0x20> font;
Block<0x60> fontData;
Block<0x520> look;

/* As in the game: "A55  GRL", with digits from 0, letters from 10 up to 36 and 63 for a space. */
constexpr uint32_t normal[2] = {0x0a05053f, 0x3f101b15};

/* A car with two pieces that show its plate. */
void openPlate(const char *settings = nullptr) {
    test::start(settings);
    LastVehicle::use();
    RandomPlate::use();
    Cars::use(EntityKind::Vehicle);
    test::put(values::entityId, idField);
    test::put(menu::addresses::vehicleDrawing, +[](uint32_t /*number*/) { return data.address(); });
    test::put(addresses::vehicleLook, +[](uint32_t /*number*/) { return look.address(); });
    test::put(menu::values::lookPlateText, 0x508);
    data.set(8, owner.address() | 2U);
    owner.set(0x28, drawing.address());
    drawing.set(0x844, 1U);
    drawing.set(0x848, groups.address());
    groups.set(0, group.address());
    group.set(0x9b, uint8_t{2});
    group.set(0x14, 2U);
    for (size_t i = 0; i < 2; i++) {
        group.set(0x18 + (i * 8), pieces[i].address());
        pieces[i].set(0, kind.address(0x18));
        pieces[i].set(0x1d0, font.address());
        pieces[i].set(shown, normal);
    }
    kind.set(4, 9);
    font.set(0x10, fontData.address());
    fontData.set(0x18, uint16_t{1});
    constexpr uint8_t firstGlyphs[] = {0, 10, 63, 36};
    fontData.set(0x54, firstGlyphs);
    std::memcpy(look.bytes + 0x508, "A55  GRL", 8);
    Cars::set(0, idField, 3U);
    LastVehicle::result = Cars::handle(0).lo;
    fake::Keyboard::use();
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    CHECK(test::choose("License plate"));
}

std::string shownOn(int32_t piece) {
    std::string text;
    for (size_t half = 0; half < 2; half++) {
        uint32_t glyphs = 0;
        std::memcpy(&glyphs, pieces[piece].bytes + shown + (half * 4), sizeof glyphs);
        for (int32_t i = 3; i >= 0; i--) {
            const auto glyph = static_cast<char>((glyphs >> (static_cast<uint32_t>(i) * 8U)) & 0xffU);
            text += glyph == 63 ? '_' : static_cast<char>(glyph < 10 ? '0' + glyph : 'A' + glyph - 10);
        }
    }
    return text;
}

std::string kept() {
    return {reinterpret_cast<const char *>(look.bytes) + 0x508, 8};
}

} // namespace

TEST(plateShowsWhatThePlayerTypes) {
    openPlate();
    CHECK_EQUAL(shownOn(0), "A55__GRL");
    CHECK(test::choose("Write my own"));
    fake::Keyboard::confirm("zi\u00e9-06 and more");
    CHECK_EQUAL(shownOn(0), "ZI__06_A");
    CHECK_EQUAL(shownOn(1), "ZI__06_A");
    CHECK_EQUAL(kept(), "ZI  06 A"); /* for when the game draws the car anew */
    CHECK(test::choose("Write my own"));
    CHECK(fake::Keyboard::start == u"ZI  06 A");
    fake::Keyboard::confirm("vice");
    CHECK_EQUAL(shownOn(1), "__VICE__");
    CHECK_EQUAL(kept(), "  VICE  ");
    test::press(test::openCombo);
    CHECK(test::game.saved.find("own_plate=VICE\n") != std::string::npos);
}

TEST(plateStaysWhenThePlayerCancels) {
    openPlate("own_plate=VICE\n");
    CHECK(test::choose("Write my own"));
    fake::Keyboard::cancel();
    CHECK_EQUAL(shownOn(0), "A55__GRL");
    CHECK(test::choose("My last text again"));
    CHECK_EQUAL(shownOn(0), "__VICE__");
}

TEST(plateTakesAReadyTextOrOneOfTheGame) {
    openPlate();
    CHECK(test::choose("My last text again"));
    CHECK_EQUAL(test::game.help, "You have not written one yet.");
    CHECK(test::choose("A ready one"));
    CHECK_EQUAL(shownOn(0), "_HELLO__");
    CHECK_EQUAL(RandomPlate::count, 0);
    CHECK(test::choose("One like the game makes"));
    CHECK_EQUAL(RandomPlate::count, 1);
    CHECK_EQUAL(RandomPlate::args[0].u, Cars::handle(0).lo);
}

TEST(whatIsNoPlateIsLeftAlone) {
    const auto stays = [](const char *what) {
        Block<0x200> before[2] = {pieces[0], pieces[1]};
        CHECK(!writePlate(Player::current().lastVehicle(), "VICE"));
        for (int32_t i = 0; i < 2; i++) {
            CHECK_EQUAL(std::memcmp(before[i].bytes, pieces[i].bytes, sizeof before[i].bytes), 0);
        }
        CHECK_EQUAL(kept(), "A55  GRL");
        CHECK(what != nullptr);
    };
    openPlate();
    group.set(0x9b, uint8_t{0});
    stays("a group without plates");
    openPlate();
    kind.set(4, 8);
    stays("a piece of another kind");
    openPlate();
    fontData.set(0x18, uint16_t{0});
    stays("a plain plate");
    openPlate();
    fontData.set(0x54, uint32_t{0});
    stays("no font");
    openPlate();
    pieces[0].set(shown, 0x12345678ABCDEF99U);
    pieces[1].set(shown, 0x12345678ABCDEF99U);
    stays("no text of this font");
    openPlate();
    drawing.set(0x844, 100000U);
    stays("no list of groups");
    openPlate();
    LastVehicle::result = 0;
    CHECK(test::choose("A ready one"));
    CHECK_EQUAL(test::game.help, "You have not used a vehicle yet, or it is gone.");
}

TEST(plateIsOnlyShownWhereItsTextCannotBeKept) {
    openPlate();
    std::memcpy(look.bytes + 0x508, "\x01\x02 no", 6);
    CHECK(writePlate(Player::current().lastVehicle(), "VICE"));
    CHECK_EQUAL(shownOn(0), "__VICE__");
    CHECK_EQUAL(look.bytes[0x508], 1);
    openPlate();
    test::remove(menu::values::lookPlateText);
    CHECK(writePlate(Player::current().lastVehicle(), "VICE"));
    CHECK_EQUAL(kept(), "A55  GRL");
}

TEST(aPendingPlateEditDoesNotChangeAnotherSave) {
    openPlate();
    CHECK(test::choose("Write my own"));
    test::game.loading = 1;
    test::frame();
    test::game.loading = 0;
    test::frames(45);
    fake::Keyboard::confirm("VICE");
    CHECK_EQUAL(shownOn(0), "A55__GRL");
    CHECK_EQUAL(shownOn(1), "A55__GRL");
}
