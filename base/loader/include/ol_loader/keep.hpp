#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <sys/stat.h>

#include "ol_loader/sha256.hpp"

/* Finds the files of this menu where payloads are kept on the console, and puts a newer version in their place. */

namespace ol::loader {

/* Where files are looked for: only right in these folders, not in those inside them. The folders of Payload Manager and
 * of the autoloaders are not among them, as nobody else may touch those. See by_hand.hpp for the one exception. */
std::vector<std::string> payloadFolders(const std::string &own);

struct FoundFile {
    std::string path;
    int32_t version = 0;   /* as in ol/update.hpp */
    struct stat seen = {}; /* to notice that it is another one by now */
    std::string aside;     /* Another place for the version before and what is written first, or empty: beside it. Has
                            * to be on the same drive. */
    std::string build;     /* its build ID, or empty when it does not say it */
    Checksum checksum = {};
};

/* A payload of this menu under that name, or nothing. */
std::optional<FoundFile> recognise(const std::string &path, std::string_view id);

struct FoundFiles {
    std::vector<FoundFile> ours;
    std::vector<std::string> strangers; /* that only have our name */
};

/* Reads every payload there, so this takes a while. Follows no links. */
FoundFiles findFiles(const std::vector<std::string> &folders, std::string_view id);

enum class KeepResult : uint8_t {
    Done,
    Full,
    ReadOnly,
    Gone,     /* the file, its folder or the drive */
    Changed,  /* the file is not the one that was found */
    InTheWay, /* something that is not ours has one of the names that are needed */
    Failed,
};

struct Kept {
    KeepResult result = KeepResult::Done;
    const char *problem = nullptr; /* what went wrong, for the log */
    int32_t error = 0;             /* of the system */
};

/* What the version before is called. No autoloader starts files that end like this. */
std::string backupOf(const std::string &path);

/* Called before each step that changes something on the disk. For the tests. */
using KeepStep = std::function<void()>;

/* Puts these bytes in the place of the file, under the same name and with the same permissions. All of it is written
 * beside it, or aside, and read back first, and so is a copy of the old one. Whenever this stops, also in the middle, the
 * file is whole: either the old one or the new one. */
Kept replaceFound(const FoundFile &file, std::span<const uint8_t> payload, std::string_view id,
                  const KeepStep &step = {});

/* The same for a file that is not there yet. */
Kept createFile(const std::string &path, std::span<const uint8_t> payload, const KeepStep &step = {});

} // namespace ol::loader
