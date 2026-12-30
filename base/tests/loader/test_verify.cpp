#include "check.hpp"

#include "core/shared.hpp"
#include "ol_loader/verify.hpp"

#include <cstring>

using namespace ol;
using namespace ol::loader;

TEST(knowsAnImportStub) {
    /* The distance counts from the end of the instruction. */
    constexpr uint64_t address = 0x92c7380;
    constexpr uint64_t slot = 0xa746878;
    constexpr auto distance = static_cast<int32_t>(slot - (address + 6));
    ImportStub code = {0xff, 0x25};
    std::memcpy(&code[2], &distance, sizeof distance);
    CHECK(isImportStub(code, address, slot));
    CHECK(!isImportStub(code, address, slot + 1));
    code[0] = 0x90; /* not a jmp */
    CHECK(!isImportStub(code, address, slot));
}

TEST(knowsAnImportThatIsLoaded) {
    constexpr uint64_t base = 0x400000;
    constexpr uint64_t stub = 0x92c7380;
    CHECK(!isImportLoaded(0, base, stub));
    CHECK(!isImportLoaded(stub + 6, base, stub));
    CHECK(!isImportLoaded(stub + 6 - base, base, stub));
    CHECK(isImportLoaded(0x800123450, base, stub));
    CHECK(isImportLoaded(0x92ca640, base, stub)); /* a hook in the room after the game's code */
}

TEST(knowsWhatIsRightBehindTheGame) {
    constexpr uint64_t base = 0x400000;
    CHECK(!isInImage(base, base - 1));
    CHECK(isInImage(base, base));
    CHECK(isInImage(base, base + 0xe87ffff));
    CHECK(!isInImage(base, base + 0xe880000));
}

TEST(knowsAMenuByItsSlots) {
    constexpr uint64_t base = 0x400000;
    constexpr uint64_t menu = 0x880001000;
    using Values = std::array<uint64_t, 3>;
    CHECK(!areFromOneMenu(base, Values{0x810001230, base + 0x100, base + 0x200})); /* the game as it is */
    CHECK(!areFromOneMenu(base, Values{0x810001230, menu, base + 0x200}));         /* one of another tool */
    CHECK(!areFromOneMenu(base, Values{0, 0, 0}));
    CHECK(!areFromOneMenu(base, Values{0x810001230, menu, menu + 0x1000}));
    CHECK(areFromOneMenu(base, Values{menu, menu + 0x40, menu + 0x80}));
    CHECK(areFromOneMenu(base, Values{0x810001230, menu + 0x40, menu}));
    CHECK(areFromOneMenu(base, Values{base + 0xe880040, base + 0xe880000, base + 0x200}));
}

TEST(findsAUid) {
    constexpr uint64_t uid = 0x6471f11ff69d8a77;
    std::array<uint8_t, 32> code = {};
    std::memcpy(&code[10], &uid, sizeof uid);
    CHECK(containsUid(code, uid));
    CHECK(!containsUid(code, 0x1122334455667788));
    CHECK(!containsUid(std::span(code).first(4), uid));
}

TEST(keepsOnlyWholeSaves) {
    const SettingsCopy good = {
        .sequence = 2, .text = "speed=4\n", .sequenceAfter = 2, .magic = SharedBlock::expectedMagic};
    const auto isWholeWith = [&](auto change) {
        SettingsCopy copy = good;
        change(copy);
        return copy.isWhole();
    };
    const std::string zeros(8, '\0');
    CHECK(good.isWhole());
    CHECK(!SettingsCopy{.text = zeros}.isWhole()); /* a game that is closing */
    CHECK(!isWholeWith([&](SettingsCopy &copy) { copy.text = zeros; }));
    CHECK(!isWholeWith([](SettingsCopy &copy) { copy.magic = 0; }));
    CHECK(!isWholeWith([](SettingsCopy &copy) { copy.text = ""; }));
    CHECK(!isWholeWith([](SettingsCopy &copy) { copy.sequenceAfter = 4; }));
    CHECK(!isWholeWith([](SettingsCopy &copy) { copy.sequence = copy.sequenceAfter = 3; })); /* still being written */
}
