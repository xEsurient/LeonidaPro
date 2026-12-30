#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/*
 * Talks to PS5 Payload Manager on this console, which keeps payloads and starts them. Nobody else may write to its
 * files (by_hand.hpp has an exception), but since 0.6.5 it updates a payload when it is asked:
 * https://github.com/itsPLK/ps5-payload-manager/blob/main/PAYLOAD_API.md
 *
 * Each call can take long, up to its patience, so none belongs on the thread that works with the game.
 */

namespace ol::loader {

enum class ManagerAnswer : uint8_t {
    Fine,
    NotThere, /* nothing listens on its port */
    TooOld,   /* from before 0.6.5, or something else */
    Off,      /* the player turned off that others may ask */
    NoAnswer, /* in time */
    Unclear,  /* what it said makes no sense */
    Refused,  /* see the error */
};

/* One that it keeps under our id. */
struct ManagerCopy {
    std::string slot;
    bool isLocal = false; /* put there by hand, so it does not know where a newer one is */
    bool isUpdatable = false;
    bool isStale = false;  /* it could not look for newer versions */
    int32_t installed = 0; /* as in ol/update.hpp, 0 when not known */
    int32_t latest = 0;
    std::string reason; /* why it is not updatable */
};

struct ManagerStatus {
    ManagerAnswer answer = ManagerAnswer::Unclear;
    std::vector<ManagerCopy> copies;
    std::string error; /* one of the codes in its documentation */
};

struct ManagerUpdate {
    ManagerAnswer answer = ManagerAnswer::Unclear;
    bool isUpdated = false;
    int32_t version = 0;
    std::string error;
};

inline constexpr uint16_t payloadManagerPort = 8084;

struct ManagerPatience {
    std::chrono::milliseconds connect{2'000};
    std::chrono::milliseconds info{10'000};
    std::chrono::milliseconds status{90'000};
    std::chrono::milliseconds update{180'000};
};

class PayloadManager {
  public:
    explicit PayloadManager(uint16_t port = payloadManagerPort, const ManagerPatience &patience = {})
        : port_(port), patience_(patience) {}

    /* Whether it is there and can be asked. */
    [[nodiscard]] ManagerAnswer check() const;

    /* `isFresh` makes it look for newer versions now, at most every two minutes. */
    [[nodiscard]] ManagerStatus status(std::string_view id, bool isFresh) const;

    [[nodiscard]] ManagerUpdate update(std::string_view slot) const;

  private:
    uint16_t port_;
    ManagerPatience patience_;
};

/* "v1.40.2" or "1.40.2" as in ol/update.hpp. */
int32_t managerVersion(std::string_view text);

/* The body of an answer to a request, if it is whole. For the tests. */
struct HttpAnswer {
    int32_t status = 0;
    std::string_view body;
};
std::optional<HttpAnswer> readHttp(std::string_view all, bool isEnded);

} // namespace ol::loader
