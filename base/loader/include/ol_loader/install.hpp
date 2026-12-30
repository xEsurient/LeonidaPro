#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/install_box.hpp"
#include "ol/install.hpp"
#include "ol_loader/sha256.hpp"
#include "ol_loader/web.hpp"

/*
 * Gets a newer version of the menu from the releases of the repository, and hands it to the ELF loader of the console,
 * as the player does from a computer. The new version then takes the place of this one by itself, see handover.hpp. What
 * the next start of the console uses is not touched here, see store.hpp.
 *
 * The checksum comes the same way as the file, so it finds a broken download, but not somebody between the console and
 * GitHub who changes both. So both only count from a server that proved to be GitHub, and there is no way around that.
 */

namespace ol::loader {

/* The files of a version. */
struct Release {
    std::string name;    /* of the payload */
    std::string address; /* of the payload. The one of its checksum has .sha256 after it */
    std::string version; /* as text */

    /* `releases` is version::releaseUrl. */
    static Release of(const char *releases, int32_t version);
};

/* Whether a server may send us there for a file: to the same repository, or to where GitHub keeps its files. */
bool mayGoTo(std::string_view address, std::string_view releases);

/* What is wrong with a file that should be a program for this console, or nullptr. */
const char *findElfProblem(std::span<const uint8_t> file);

/* What is wrong with a file that should be this version of the menu, or nullptr. */
const char *findPayloadProblem(std::span<const uint8_t> file, std::string_view version);

struct Download {
    InstallStage stage = InstallStage::None; /* Starting when the file is there and right */
    FileRoom room;
    const char *problem = nullptr;
    int32_t error = 0;
    uint32_t refusal = 0; /* as in WebFile */
};

/* The SHA-256 of a release, without the file itself. */
struct ReleaseChecksum {
    InstallStage stage = InstallStage::None; /* Starting when it is known */
    std::optional<Checksum> value;
    const char *problem = nullptr;
    int32_t error = 0;
    uint32_t refusal = 0;
};

struct DownloadLimits {
    size_t most = size_t{16} * 1024 * 1024; /* a release has less than 4 MB */
    std::chrono::seconds patience{180};
};

Download downloadRelease(const WebLibrary &web, const char *releases, const Release &release,
                         const DownloadLimits &limits = {}, std::atomic<int32_t> *percent = nullptr);

/* Only its checksum, from a server that proved to be GitHub. Takes some seconds. */
ReleaseChecksum getChecksum(const WebLibrary &web, const char *releases, const Release &release,
                            const DownloadLimits &limits = {});

/* Where the ELF loader of the console takes payloads. */
inline constexpr uint16_t elfLoaderPort = 9021;

/* The connection is closed by the destructor. Until then, the ELF loader can still be at reading. */
class Handing {
  public:
    explicit Handing(uint16_t port);
    ~Handing();
    Handing(const Handing &) = delete;
    Handing &operator=(const Handing &) = delete;

    /* All of it, or why not: NoElfLoader or NotTaken. Starting when it went well. */
    InstallStage send(std::span<const uint8_t> payload);

    /* Lets the ELF loader end the connection, for a moment. */
    void finish() const;

    /* Of the system, for the log. */
    [[nodiscard]] int32_t error() const { return error_; }

  private:
    [[nodiscard]] bool connect() const;
    void setEnd(bool isWhole) const;

    uint16_t port_;
    int connection_ = -1;
    int32_t error_ = 0;
};

/* Does what the player asks for in the menu, beside the work with the game. Its thread may still run when the loader
 * ends, so this must not be destroyed. */
class Installer {
  public:
    struct Setup {
        int32_t own;          /* the version that runs */
        const char *releases; /* version::releaseUrl */
        bool isRelease = true; /* or a test build, for which the release with the same version is something new */
        bool (*open)(WebLibrary &web, bool forReleases) = openWeb;
        uint16_t port = elfLoaderPort;
        DownloadLimits limits;
        int32_t pollsToWait = 2 * 60 * 20; /* for the new version, which also waits until the player can play */
    };

    explicit Installer(const Setup &setup) : setup_(setup) {}

    /* Every 50 ms, on the thread that works with the game. `newest` is what the check for a new version found, if this
     * loader made one. Returns what the menu has to be told. */
    std::optional<InstallBox::Answer> poll(const InstallBox &box, std::optional<int32_t> newest);

  private:
    static void *run(void *self);
    void work();

    /* Why it cannot start, or Downloading. */
    InstallStage start(int32_t version, std::optional<int32_t> newest);

    Setup setup_;
    bool isFollowing_ = false;
    uint32_t number_ = 0; /* the last wish of the player that was seen */
    InstallBox::Answer told_ = {};
    int32_t waits_ = 0; /* polls until the new version is late */
    bool isWorking_ = false;

    /* The thread writes these. The others only before `isDone_` is set. */
    std::atomic<InstallStage> stage_ = InstallStage::None;
    std::atomic<int32_t> percent_ = 0;
    std::atomic<bool> isDone_ = false;
    const char *problem_ = nullptr;
    int32_t error_ = 0;
    uint32_t refusal_ = 0;
    size_t size_ = 0;

    /* The thread reads these. */
    WebLibrary web_ = {};
    Release release_;
};

} // namespace ol::loader
