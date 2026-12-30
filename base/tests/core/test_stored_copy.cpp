#include "check.hpp"
#include "game.hpp"

#include "core/host.hpp"
#include "ol/ol.hpp"

using namespace ol;

namespace {

StoreBox &box() {
    return test::game.host.shared->store;
}

constexpr uint64_t second = 1'000'000;

} // namespace

TEST(asksAboutTheStoredCopyOnce) {
    test::start();
    CHECK(storedCopy().stage == StoreStage::NotAsked);
    CHECK(lookForStoredCopy(true));
    CHECK_EQUAL(box().wanted.number, 1U);
    CHECK_EQUAL(box().wanted.keepsFile, 1U);
    CHECK(box().wanted.what == StoreBox::What::Look);
    CHECK(storedCopy().stage == StoreStage::Looking);
    CHECK(!lookForStoredCopy());
    CHECK(!updateStoredCopy());

    TextWriter(box().texts.row).append("one");
    TextWriter(box().texts.places).append("two");
    box().answer = {.number = 1, .stage = StoreBox::Stage::Known};
    CHECK_EQUAL(storedCopy().row, "one");
    CHECK_EQUAL(storedCopy().places, "two");
    CHECK(updateStoredCopy());
    CHECK(box().wanted.what == StoreBox::What::Update);
    CHECK_EQUAL(storedCopy().row, ""); /* that was about the first question */
}

TEST(showsWhatTheLoaderDoesByItself) {
    test::start();
    test::game.clock += 2'000 * second;
    box().answer.stage = StoreBox::Stage::Updating;
    CHECK(storedCopy().stage == StoreStage::Updating);
    CHECK(!lookForStoredCopy());
    box().answer.stage = StoreBox::Stage::Known;
    CHECK(storedCopy().stage == StoreStage::Known);
}

TEST(noticesThatNobodyLooksForTheStoredCopy) {
    test::start();
    CHECK(lookForStoredCopy());
    test::game.clock += 11 * second;
    CHECK(storedCopy().stage == StoreStage::NoAnswer);
    CHECK(lookForStoredCopy());
    box().answer = {.number = 2, .stage = StoreBox::Stage::Updating};
    test::game.clock += 800 * second;
    CHECK(storedCopy().stage == StoreStage::Updating);
    test::game.clock += 200 * second;
    CHECK(storedCopy().stage == StoreStage::NoAnswer);
}
