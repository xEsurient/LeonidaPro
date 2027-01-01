#include "check.hpp"

#include "ol_loader/stub.hpp"

#include <vector>

/* The trampolines, byte for byte as they are known to work in the game. The two addresses are easy to find in them. */

using namespace ol::loader;

namespace {

constexpr uint64_t first = 0x1122334455667788;
constexpr uint64_t second = 0x99aabbccddeeff00;
constexpr uint64_t inside = 0x0123456789abcdef;
#define ENTER "48b8efcdab8967452301f0ff00"
#define LEAVE "48b9efcdab8967452301f0ff09"

std::string hex(const MachineCode &code) {
    std::string text;
    for (const uint8_t byte : code) {
        text += "0123456789abcdef"[byte >> 4];
        text += "0123456789abcdef"[byte & 0xf];
    }
    return text;
}

} // namespace

TEST(thePadTrampoline) {
    CHECK_EQUAL(hex(padTrampoline(first, second, inside)),
                ENTER "53415441554889f348b8"
                "8877665544332211"
                "ffd04189c585c0754b8b3b0fb6730483ee800fb6530583ea800fb64b0683e980440fb643074183e88048b8"
                "00ffeeddccbbaa99"
                "ffd0310389c22313f6c6027404c64309fff6c6017404c64308ff48c1e8208943044489e8415d415c5b" LEAVE "c3");
}

TEST(theRenderTrampoline) {
    CHECK_EQUAL(hex(renderTrampoline(first, second, inside)), ENTER "5341544883ec084889fb48b8"
                                                      "8877665544332211"
                                                      "ffd04989c44889df48b8"
                                                      "00ffeeddccbbaa99"
                                                      "ffd04c89e04883c408415c5b" LEAVE "c3");
}

TEST(theImageTrampoline) {
    CHECK_EQUAL(hex(imageTrampoline(first, second, inside)),
                ENTER "4883ec3848893c244889742408488954241048894c24184c894424204c894c242848b8"
                "00ffeeddccbbaa99"
                "ffd04885c07529488b3c24488b742408488b542410488b4c24184c8b4424204c8b4c242848b8"
                "8877665544332211"
                "ffd04883c438" LEAVE "c3");
}

TEST(theSoundTrampoline) {
    CHECK_EQUAL(hex(soundTrampoline(first, second)), "5341544883ec084889fb48b8"
                                                     "8877665544332211"
                                                     "ffd04989c44889df0fb6f048b8"
                                                     "00ffeeddccbbaa99"
                                                     "ffd04c89e04883c408415c5bc3");
}

/* Runs as real code in the load test. This is only for what is easy to get wrong when it changes. */
TEST(theMemoryRoutineIsShortAndItsJumpsLandInside) {
    const MachineCode code = memoryStub(first, second, first, 0x1cc000, 0x108000, oddRegion);
    CHECK(code.size() <= 0x100 - 0x20);
    int32_t jumps = 0;
    for (size_t i = 0; i + 6 <= code.size(); i++) {
        if (code[i] == 0x0f && code[i + 1] == 0x85) {
            const size_t target = i + 6 + code[i + 2] + (static_cast<size_t>(code[i + 3]) << 8);
            CHECK(target < code.size() && code[i + 4] == 0 && code[i + 5] == 0);
            jumps++;
        }
    }
    CHECK_EQUAL(jumps, 2);
}

TEST(theRoutineThatGivesMemoryBackIsShort) {
    CHECK(releaseStub(first, second, first, 0x900000000, 0x350000).size() <= 0x100 - 0x20);
}

/* These run as real code in the load test as well. */
TEST(theRoutinesForSharedMemoryAreShort) {
    constexpr size_t room = 0x100 - 0x20;
    const MemoryFunctions functions = {.flexible = first, .directSize = second, .direct = first};
    CHECK(shareStub(first, second, first, second, {"/lp_mem"}, 0x350000, oddRegion).size() <= room);
    CHECK(protectStub(first, second, first, oddRegion, 0x18c000).size() <= room);
    CHECK(tryStub(first, second, oddRegion, 0x18c000, 0x350000).size() <= room);
    CHECK(measureStub(first, second, functions).size() <= room);
}

TEST(theRoutineThatOpensSharedMemoryAsksForTheErrorOnlyWhereThereIsOne) {
    const std::string with = hex(shareStub(first, second, 0x1234, inside, {"/lp_mem"}, 0x350000, oddRegion));
    const std::string without = hex(shareStub(first, second, 0x1234, 0, {"/lp_mem"}, 0x350000, oddRegion));
    CHECK(with.find("efcdab8967452301") != std::string::npos);
    CHECK(without.find("efcdab8967452301") == std::string::npos);
    CHECK_EQUAL(with.size() - without.size(), size_t{28});
}

TEST(newMemoryGoesWhereNothingIsYet) {
    struct Part {
        uint64_t start;
        uint64_t end;
    };
    constexpr uint64_t size = 0x318000;
    constexpr uint64_t step = 0x1000000;
    CHECK_EQUAL(freeOddRegion(std::vector<Part>{}, size), oddRegion);
    CHECK_EQUAL(freeOddRegion(std::vector<Part>{{oddRegion - 0x4000, oddRegion}, {oddRegion + size, oddRegion + step}}, size), oddRegion);
    CHECK_EQUAL(freeOddRegion(std::vector<Part>{{oddRegion + size - 1, oddRegion + size}}, size), oddRegion + step);
    /* in any order, and also when only the data of the first one is listed */
    CHECK_EQUAL(freeOddRegion(std::vector<Part>{{oddRegion + step, oddRegion + step + 0x4000}, {oddRegion + 0x1a8000, oddRegion + size}}, size),
                oddRegion + (2 * step));
}
