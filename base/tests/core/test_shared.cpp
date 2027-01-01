#include "check.hpp"

#include "core/shared.hpp"

#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace ol;

namespace {

std::unique_ptr<SharedBlock> makeBlock() {
    auto block = std::make_unique<SharedBlock>();
    block->magic = SharedBlock::expectedMagic;
    return block;
}

} // namespace

TEST(keepsTheLastLogLines) {
    const auto block = makeBlock();
    block->log("first");
    block->log("second");
    CHECK_EQUAL(uint32_t{block->logTail}, 2);
    CHECK_EQUAL(block->logLines[0], "first");
    CHECK_EQUAL(block->logLines[1], "second");

    for (int32_t i = 0; i < SharedBlock::logLineCount; i++) {
        block->log("next");
    }
    CHECK_EQUAL(uint32_t{block->logTail}, 2 + SharedBlock::logLineCount);
    CHECK_EQUAL(block->logLines[0], "next");
}

TEST(keepsEveryLineOfSeveralThreads) {
    constexpr int32_t threadCount = 4;
    constexpr int32_t linesOfEach = SharedBlock::logLineCount / threadCount;
    for (int32_t round = 0; round < 50; round++) {
        const auto block = makeBlock();
        std::vector<std::thread> writers;
        for (int32_t i = 0; i < threadCount; i++) {
            writers.emplace_back([&block] {
                for (int32_t line = 0; line < linesOfEach; line++) {
                    block->log("line");
                }
            });
        }
        for (std::thread &writer : writers) {
            writer.join();
        }
        CHECK_EQUAL(uint32_t{block->logTail}, static_cast<uint32_t>(threadCount * linesOfEach));
        for (int32_t i = 0; i < threadCount * linesOfEach; i++) {
            CHECK_EQUAL(block->logLines[i], "line");
        }
    }
}

TEST(handsOverSettings) {
    const auto block = makeBlock();
    block->saveSettings([](TextWriter &out) { return out.append("fps=1\n").length(); });
    CHECK_EQUAL(uint32_t{block->settingsSequence}, 2);
    CHECK_EQUAL(std::string_view(block->settings, block->settingsLength), "fps=1\n");
}

TEST(ignoresABlockThatIsNotSetUp) {
    const auto block = std::make_unique<SharedBlock>();
    block->log("ignored");
    block->saveSettings([](TextWriter &out) { return out.append("a=1").length(); });
    CHECK_EQUAL(uint32_t{block->logTail}, 0);
    CHECK_EQUAL(uint32_t{block->settingsSequence}, 0);
}
