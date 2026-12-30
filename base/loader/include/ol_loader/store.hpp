#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/store_box.hpp"
#include "ol/install.hpp"
#include "ol_loader/install.hpp"
#include "ol_loader/keep.hpp"
#include "ol_loader/manager.hpp"
#include "ol_loader/web.hpp"

/*
 * Brings the running version to where the next start of the console gets it from.
 *
 * Installing from the menu only changes what runs. The stored copy follows once the new version has run for a while in
 * the game, and the new version does it, so a broken one never gets there. The old version writes down what the player
 * agreed to, see StoreWish. That stays until it is done: when the console is turned off in between, the next start goes
 * on with it, also when that is the old version again.
 *
 * A stored copy with the version that runs can still be another build. A release that runs finds out with the SHA-256 of
 * the release on GitHub, and counts such a copy as older. A test build never does: it cannot tell which one is newer.
 *
 * Payload Manager updates its own copy, except one that was added by hand, see by_hand.hpp. Those and files elsewhere are
 * replaced with the release from GitHub, which is downloaded again and checked as for the installation. Only files that the player was shown are touched.
 */

namespace ol::loader {

/* What the player agreed to. */
struct StoreWish {
    int32_t version = 0;
    bool isProven = false; /* that version ran in the game */
    bool usesManager = false;
    bool keepsFile = false; /* one in our own folder */
    std::vector<std::string> files;
};

/* Nothing when there is none, or when it is damaged. */
std::optional<StoreWish> readWish(const std::string &path);
bool writeWish(const std::string &path, const StoreWish &wish);

struct StoredOne {
    enum class State : uint8_t {
        Current, /* or newer */
        Older,

        /* Not from here. */
        Local,      /* Payload Manager got it by hand, and it is not known as ours */
        SourceGone, /* the player removed where it came from */
        NotListed,  /* where it came from does not have the menu any more */
        NewerThere, /* Payload Manager would take a version that did not run here yet */

        /* Later. */
        Behind, /* Payload Manager does not know the new version yet */
        Busy,
        Unreached, /* it was not downloaded */

        /* How an update ended. */
        Updated,
        Full,
        ReadOnly,
        Gone,
        Changed,
        InTheWay,
        NotTrusted, /* the download */
        NotReleased,
        Failed,
    };

    std::string slot;    /* in Payload Manager. Empty for a file elsewhere */
    std::string path;    /* of a file, also of one that was added to Payload Manager by hand */
    int32_t version = 0; /* 0 when not known */
    State state = State::Failed;
    bool isTest = false; /* a build with that version which is not the release */
};

/* Whether it can work when it is tried again later. */
bool isForLater(StoredOne::State state);

struct StoreReport {
    ManagerAnswer manager = ManagerAnswer::NotThere;
    bool hasManager = false; /* it is on the console, even when it does not run */
    bool knowsAll = false;   /* what it has is known without its answer */
    std::vector<StoredOne> copies;
    std::vector<std::string> strangers;
    bool lacksFile = false; /* the player wants one in our own folder, and it is not there */

    /* Nothing is there that the next start could use, so the player can have a file in our own folder. */
    [[nodiscard]] bool offersFile() const;
};

/* What the player reads about it. `sources` is where Payload Manager can get the menu from. */
StoreBox::Texts describe(const StoreReport &report, int32_t version, const std::string &ownFile,
                         const std::string &sources);

/* The list for Payload Manager on the website of a repository on GitHub. `releases` is version::releaseUrl. */
std::string sourcesOf(std::string_view releases);

/* Does the work beside that with the game. Its thread may still run when the loader ends, so this must not be
 * destroyed. */
class Storer {
  public:
    struct Setup {
        int32_t own;          /* the version that runs */
        const char *releases; /* version::releaseUrl */
        std::string build;    /* version::build */
        std::string id;       /* version::menuId, also in the lists for Payload Manager */
        std::string ownFile;  /* for who wants one in our own folder */
        std::string wish;     /* the file for a StoreWish */
        std::vector<std::string> folders;
        std::string managerFolder = "/data/pldmgr";
        bool replacesByHand = true; /* see by_hand.hpp */
        PayloadManager manager = PayloadManager();
        bool hasReplaced = false; /* another version was in the game before this one */
        bool (*open)(WebLibrary &web, bool forReleases) = openWeb;
        DownloadLimits limits = {};
        int32_t pollsUntilRetry = 5 * 60 * 20;
        int32_t mostTries = 12;
        KeepStep step = {}; /* for the tests */
    };

    /* What goes on besides. */
    struct Moment {
        InstallStage install = InstallStage::None; /* of the version in the next line */
        int32_t installs = 0;
        bool keepsFile = false; /* with that */
        bool isProven = false;  /* this version has run in the game for a while */
    };

    struct Answer {
        std::optional<StoreBox::Texts> texts;
        StoreBox::Answer answer;
    };

    explicit Storer(const Setup &setup) : setup_(setup) {}

    /* Every 50 ms, on the thread that works with the game. Returns what the menu has to be told. */
    std::optional<Answer> poll(const StoreBox::Wanted &wanted, const Moment &moment);

    [[nodiscard]] bool isWorking() const { return isWorking_ && !isDone_.load(std::memory_order_acquire); }

  private:
    enum class Job : uint8_t { Look, Update };

    static void *run(void *self);
    void work();
    void look(bool isFresh);
    void lookAtManager(bool isFresh);
    StoredOne copyOf(const FoundFile &file, const std::string &slot);
    const Checksum *releaseChecksum();
    void lookByHand();
    void updateManagerCopy(StoredOne &copy, const ManagerCopy &seen);
    void updateFiles();

    void followInstallation(const Moment &moment);
    void begin();
    bool start(Job job, int32_t target);
    void end();

    Setup setup_;
    uint32_t number_ = 0; /* the last question that was seen */
    StoreBox::Answer told_ = {};
    StoreBox::Texts texts_ = {};
    std::vector<std::string> toldFiles_; /* that an update may change */
    bool mayHaveManager_ = true;         /* with a copy that it can update */
    bool isWorking_ = false;
    bool hasBegun_ = false; /* with what was left to do */
    bool isAsked_ = false;  /* the player waits for it in the menu */
    bool hasPromised_ = false;
    bool hasToldLater_ = false;
    bool offersFile_ = false; /* as the player was told */
    int32_t waits_ = 0; /* polls until the next try */
    int32_t tries_ = 0;

    /* The thread reads these. */
    Job job_ = Job::Look;
    int32_t target_ = 0;
    StoreWish wish_;
    WebLibrary web_ = {};
    bool hasWeb_ = false;
    bool keepsFile_ = false;
    std::optional<Checksum> releaseSum_; /* of the version that runs. Only the thread uses it */
    bool hasAskedForSum_ = false;        /* in this job */

    /* The thread writes these, before `isDone_` is set. */
    std::atomic<bool> isDone_ = false;
    StoreReport report_;
    std::vector<ManagerCopy> managerCopies_;
    std::vector<FoundFile> files_;
    std::vector<std::string> notes_; /* for the log, which only the other thread writes */
};

} // namespace ol::loader
