#include "check.hpp"
#include "game.hpp"

#include "core/host.hpp"
#include "ol/ol.hpp"

using namespace ol;

namespace {

InstallBox &box() {
    return test::game.host.shared->install;
}

constexpr uint64_t second = 1'000'000;

} // namespace

TEST(asksTheLoaderForAVersionOnce) {
    test::start();
    CHECK(installState().stage == InstallStage::None);
    CHECK(installVersion(1'051'000));
    CHECK_EQUAL(box().wanted.version, 1'051'000);
    CHECK_EQUAL(box().wanted.number, 1U);
    CHECK(installState().stage == InstallStage::Asked);
    CHECK_EQUAL(box().wanted.isKept, 0U);
    CHECK(!installVersion(1'052'000));
    CHECK_EQUAL(box().wanted.version, 1'051'000);

    box().answer = {.number = 1, .stage = InstallStage::Downloading, .percent = 30};
    CHECK(installState().stage == InstallStage::Downloading);
    CHECK_EQUAL(installState().percent, 30);
    CHECK(!installVersion(1'051'000));

    box().answer.stage = InstallStage::CutOff;
    CHECK(installVersion(1'051'000, true));
    CHECK_EQUAL(box().wanted.isKept, 1U);
    CHECK_EQUAL(box().wanted.number, 2U);
    CHECK(installState().stage == InstallStage::Asked); /* the answer is about the first time */
}

TEST(noticesALoaderThatIsGone) {
    test::start();
    CHECK(installVersion(1'051'000));
    test::game.clock += 9 * second;
    CHECK(installState().stage == InstallStage::Asked);
    test::game.clock += 2 * second;
    CHECK(installState().stage == InstallStage::NoAnswer);
    CHECK(installVersion(1'051'000)); /* it can be there again */

    box().answer = {.number = 2, .stage = InstallStage::Downloading};
    test::game.clock += 300 * second;
    CHECK(installState().stage == InstallStage::Downloading);
    test::game.clock += 200 * second;
    CHECK(installState().stage == InstallStage::NoAnswer);

    box().answer.stage = InstallStage::NotFound; /* how it ended stays */
    CHECK(installState().stage == InstallStage::NotFound);
}
