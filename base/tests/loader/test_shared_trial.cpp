#include "check.hpp"

#include <filesystem>
#include <fstream>
#include <string>

#include "ol_loader/shared_trial.hpp"

using namespace ol::loader;

namespace {

/* A folder of its own for each test. */
class Folder {
  public:
    explicit Folder(const char *name) : path_(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~Folder() { std::filesystem::remove_all(path_); }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    [[nodiscard]] std::string path() const { return path_.string(); }

  private:
    std::filesystem::path path_;
};

constexpr int32_t second = SharedTrialEnd::pollsPerSecond;

} // namespace

TEST(aSecondTrialThatFailsIsTheLast) {
    const Folder folder("trial-remembered");
    CHECK(!SharedTrial(folder.path()).failed());
    CHECK(SharedTrial(folder.path()).begin("one")); /* the game was closed too early, or crashed */
    const SharedTrial second(folder.path());
    CHECK(!second.failed());
    CHECK(second.begin("two"));
    CHECK(second.begin("three")); /* still the second try */
    CHECK(SharedTrial(folder.path()).failed() == "three");
    CHECK(SharedTrial(folder.path()).failed() == "three");
    second.end();
    CHECK(!SharedTrial(folder.path()).failed());
}

TEST(anotherVersionMayTryAgain) {
    const Folder folder("trial-version");
    for (const char *const left : {"2 0.0.1 starting the menu", "starting the menu", "", "9999999999999 x y"}) {
        std::ofstream(SharedTrial(folder.path()).path()) << left;
        CHECK(!SharedTrial(folder.path()).failed());
    }
}

TEST(aTrialThatCannotBeWrittenDownDoesNotBegin) {
    CHECK(!SharedTrial("/nowhere/at/all").begin("one"));
}

TEST(aTrialEndsWhenTheMenuHasWorkedForAWhile) {
    const Folder folder("trial-works");
    const SharedTrial trial(folder.path());
    CHECK(trial.begin("menu"));
    SharedTrialEnd end(folder.path(), true);
    uint32_t ticks = 0;
    for (int32_t i = 0; i < (SharedTrialEnd::enoughSeconds * second) - 1; i++) {
        end.poll(++ticks);
    }
    CHECK(std::filesystem::exists(trial.path()));
    end.poll(++ticks);
    CHECK(!std::filesystem::exists(trial.path()));
}

/* A loading screen, or a menu that never came to life. */
TEST(aTrialDoesNotEndWhileTheMenuStandsStill) {
    const Folder folder("trial-still");
    const SharedTrial trial(folder.path());
    CHECK(trial.begin("menu"));
    SharedTrialEnd end(folder.path(), true);
    for (int32_t i = 0; i < 100 * second; i++) {
        end.poll(7);
    }
    CHECK(std::filesystem::exists(trial.path()));
}

TEST(aTrialEndsWhenTheMenuLeavesOnPurpose) {
    const Folder folder("trial-leaves");
    const SharedTrial trial(folder.path());
    CHECK(trial.begin("menu"));
    SharedTrialEnd(folder.path(), true).leave();
    CHECK(!std::filesystem::exists(trial.path()));
}

/* The old way was used because of the file, so its menu proves nothing. */
TEST(aMenuInMemoryOfTheGameDoesNotEndATrial) {
    const Folder folder("trial-other");
    const SharedTrial trial(folder.path());
    CHECK(trial.begin("menu"));
    SharedTrialEnd end(folder.path(), false);
    for (int32_t i = 0; i < 100 * second; i++) {
        end.poll(static_cast<uint32_t>(i));
    }
    end.leave();
    CHECK(std::filesystem::exists(trial.path()));
}
