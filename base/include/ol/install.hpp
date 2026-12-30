#pragma once

#include "ol/types.hpp"

/* Puts a newer version of the menu in the place of this one. The loader does all of the work, and only when the player
 * asked for it. */

namespace ol {

enum class InstallStage : int32_t {
    None,
    Asked, /* the loader has not seen it yet */
    Downloading,
    Starting, /* the new version is on its way, and asks this one to leave */

    /* It ended without a new version, and this one goes on. */
    NoAnswer, /* of the loader */
    NotReached,
    NotTrusted,  /* the server did not prove that it is GitHub */
    WrongDate,   /* its certificate is not for the day that the console has */
    CannotCheck, /* the console does not check what a server proves */
    NotFound,
    TooSlow,
    CutOff,
    Damaged,   /* the checksum is another one */
    WrongFile, /* the checksum is right, but it is no menu of that version for this console */
    NotNewer,
    NoMemory,
    NoElfLoader, /* nothing listens where the console takes payloads */
    NotTaken,    /* something does, but it did not take all of it */
    NotStarted,  /* it was handed over, and this version is still here */
};

struct InstallState {
    InstallStage stage = InstallStage::None;
    int32_t percent = 0; /* of the download */
};

/* From when the player asked until it ended. */
constexpr bool isBusy(InstallStage stage) {
    return stage > InstallStage::None && stage < InstallStage::NoAnswer;
}

InstallState installState();

/* Asks the loader for it. Ask the player first. Once the new version runs, it also updates the copies that storedCopy() told
 * about, so that the next start has it: tell the player that too. With `keepsFile`, there is one as /data/<id>/<name>.elf as
 * well. Returns false while an earlier one is still on its way. */
bool installVersion(int32_t version, bool keepsFile = false);

} // namespace ol
