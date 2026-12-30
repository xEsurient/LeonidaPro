#include "ol_loader/keep.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <optional>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include "ol/text.hpp"
#include "ol_loader/mark.hpp"
#include "ol_loader/web.hpp"

namespace ol::loader {

namespace {

Kept failed(const char *problem) {
    const int error = errno;
    const KeepResult result = [error] {
        switch (error) {
        case ENOSPC:
        case EDQUOT:
        case EFBIG:
            return KeepResult::Full;
        case EROFS:
        case EACCES:
        case EPERM:
            return KeepResult::ReadOnly;
        case ENOENT:
        case ENOTDIR:
        case ENXIO:
        case ENODEV:
        case EIO:
            return KeepResult::Gone;
        default:
            return KeepResult::Failed;
        }
    }();
    return {.result = result, .problem = problem, .error = error};
}

bool writeAll(int file, std::span<const uint8_t> bytes) {
    constexpr size_t most = size_t{256} * 1024; /* at once */
    while (!bytes.empty()) {
        const ssize_t size = write(file, bytes.data(), std::min(bytes.size(), most));
        if (size == 0) {
            errno = ENOSPC;
        }
        if (size == 0 || (size < 0 && errno != EINTR)) {
            return false;
        }
        bytes = bytes.subspan(size > 0 ? static_cast<size_t>(size) : 0);
    }
    return true;
}

/* A drive for other systems may not know permissions. Then all files there have the same. */
bool takesMode(int file, const struct stat &like) {
    constexpr mode_t all = 07777;
    static_cast<void>(fchown(file, like.st_uid, like.st_gid)); /* before the mode, which it can change */
    static_cast<void>(fchmod(file, like.st_mode & all));
    struct stat now = {};
    return fstat(file, &now) == 0 && ((now.st_mode ^ like.st_mode) & all) == 0;
}

/* Written and on the disk, not only on its way there. */
bool writeNew(const std::string &path, std::span<const uint8_t> bytes, const struct stat *like) {
    constexpr mode_t forAll = 0666;
    const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, forAll);
    if (file < 0) {
        return false;
    }
    bool isFine = writeAll(file, bytes) && (fsync(file) == 0 || errno == EINVAL || errno == ENOSYS);
    if (isFine && like && !takesMode(file, *like)) {
        errno = EPERM;
        isFine = false;
    }
    const int error = errno;
    const bool isClosed = close(file) == 0;
    if (isClosed) {
        errno = error;
    }
    return isFine && isClosed;
}

/* A whole file of the size of a payload, or nothing. */
FileRoom readPayload(const std::string &path) {
    FileRoom room;
    const int file = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    struct stat found = {};
    if (file < 0) {
        return room;
    }
    if (fstat(file, &found) == 0 && S_ISREG(found.st_mode) && found.st_size >= static_cast<off_t>(smallestPayload) &&
        found.st_size <= static_cast<off_t>(largestPayload) && room.take(static_cast<size_t>(found.st_size))) {
        const std::span<uint8_t> all = room.all().first(static_cast<size_t>(found.st_size));
        size_t at = 0;
        while (at < all.size()) {
            const ssize_t size = read(file, all.data() + at, all.size() - at);
            if (size <= 0 && !(size < 0 && errno == EINTR)) {
                break;
            }
            at += size > 0 ? static_cast<size_t>(size) : 0;
        }
        room.setUsed(at == all.size() ? at : 0);
    }
    close(file);
    return room;
}

bool holds(const std::string &path, std::span<const uint8_t> bytes) {
    const FileRoom room = readPayload(path);
    return std::ranges::equal(room.file(), bytes);
}

enum class There : uint8_t { Nothing, File, Other };

There lookAt(const std::string &path) {
    struct stat found = {};
    if (lstat(path.c_str(), &found) != 0) {
        return errno == ENOENT ? There::Nothing : There::Other;
    }
    return S_ISREG(found.st_mode) ? There::File : There::Other;
}

/* Not by its number, which a drive for other systems may make up. */
bool isSame(const struct stat &a, const struct stat &b) {
    return a.st_size == b.st_size && a.st_mtime == b.st_mtime && a.st_mode == b.st_mode;
}

bool isUnchanged(const FoundFile &file) {
    struct stat now = {};
    return lstat(file.path.c_str(), &now) == 0 && isSame(now, file.seen);
}

/* So that a new name is on the disk too. Not every drive can do it. */
void settleFolder(const std::string &path) {
    const std::string folder = path.substr(0, path.rfind('/'));
    if (const int file = open(folder.empty() ? "/" : folder.c_str(), O_RDONLY | O_DIRECTORY); file >= 0) {
        fsync(file);
        close(file);
    }
}

/* Only what this wrote for itself gets such a name. */
std::string beside(const std::string &path) {
    return path + ".new";
}

/* The bytes under a name for the time being, read back. Nothing stays when it fails. */
Kept prepare(const std::string &path, std::span<const uint8_t> bytes, const struct stat *like, const KeepStep &step) {
    step();
    if (lookAt(path) == There::Other) {
        return {.result = KeepResult::InTheWay, .problem = "something that is no file has a name that is needed"};
    }
    unlink(path.c_str()); /* half of an earlier one */
    step();
    if (!writeNew(path, bytes, like)) {
        const Kept result = failed("it could not be written");
        unlink(path.c_str());
        return result;
    }
    if (!holds(path, bytes)) {
        unlink(path.c_str());
        return {.result = KeepResult::Failed, .problem = "what was written is something else"};
    }
    return {};
}

bool endsLike(std::string_view name, std::string_view end) {
    return name.size() > end.size() &&
           std::ranges::equal(name.substr(name.size() - end.size()), end,
                              [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + ('a' - 'A') : a) == b; });
}

bool startsLike(std::string_view name, std::string_view start) {
    return name.size() >= start.size() && std::ranges::equal(name.substr(0, start.size()), start, [](char a, char b) {
               return (a >= 'A' && a <= 'Z' ? a + ('a' - 'A') : a) == b;
           });
}

struct CloseFolder {
    void operator()(DIR *folder) const { closedir(folder); }
};

/* The names in a folder that can be payloads, sorted. Nothing when it is a link. */
std::vector<std::string> payloadsIn(const std::string &path) {
    constexpr size_t mostFiles = 64;
    constexpr int32_t mostNames = 4096;
    std::vector<std::string> names;
    const int file = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (file < 0) {
        return names;
    }
    const std::unique_ptr<DIR, CloseFolder> folder(fdopendir(file));
    if (!folder) {
        close(file);
        return names;
    }
    for (int32_t i = 0; i < mostNames && names.size() < mostFiles; i++) {
        const dirent *const entry = readdir(folder.get());
        if (!entry) {
            break;
        }
        const std::string_view name = entry->d_name;
        if (endsLike(name, ".elf") || endsLike(name, ".bin")) {
            names.emplace_back(name);
        }
    }
    std::ranges::sort(names);
    return names;
}

} // namespace

std::vector<std::string> payloadFolders(const std::string &own) {
    constexpr int32_t drives = 8;
    std::vector<std::string> folders = {
        own, "/data", "/data/payloads", "/data/nexHEN/payloads", "/data/etaHEN/payloads", "/data/GoldHEN/payloads"};
    for (const char *const kind : {"/mnt/usb", "/mnt/ext"}) {
        for (int32_t i = 0; i < drives; i++) {
            const std::string drive = kind + std::to_string(i);
            folders.push_back(drive);
            folders.push_back(drive + "/payloads");
        }
    }
    return folders;
}

std::optional<FoundFile> recognise(const std::string &path, std::string_view id) {
    FoundFile file = {.path = path};
    if (lstat(path.c_str(), &file.seen) != 0 || !S_ISREG(file.seen.st_mode)) {
        return std::nullopt;
    }
    const FileRoom room = readPayload(path);
    const std::optional<int32_t> version = versionOf(room.file(), id);
    file.version = version.value_or(0);
    if (version) {
        file.build = buildOf(room.file(), id);
        file.checksum = checksumOf(room.file());
    }
    return version ? std::optional(file) : std::nullopt;
}

FoundFiles findFiles(const std::vector<std::string> &folders, std::string_view id) {
    FoundFiles found;
    std::vector<struct stat> seen;
    for (const std::string &folder : folders) {
        struct stat place = {};
        const auto isPlace = [&place](const struct stat &other) {
            return other.st_dev == place.st_dev && other.st_ino == place.st_ino;
        };
        if (lstat(folder.c_str(), &place) != 0 || !S_ISDIR(place.st_mode) || std::ranges::any_of(seen, isPlace)) {
            continue; /* the same folder can have two names */
        }
        seen.push_back(place);
        for (const std::string &name : payloadsIn(folder)) {
            const std::string path = folder + "/" + name;
            if (const std::optional<FoundFile> file = recognise(path, id)) {
                found.ours.push_back(*file);
            } else if (startsLike(name, id) && lookAt(path) == There::File) {
                found.strangers.push_back(path);
            }
        }
    }
    return found;
}

std::string backupOf(const std::string &path) {
    return path + ".bak";
}

Kept replaceFound(const FoundFile &file, std::span<const uint8_t> payload, std::string_view id, const KeepStep &given) {
    const KeepStep step = given ? given : [] {};
    const std::string &place = file.aside.empty() ? file.path : file.aside;
    const std::string backup = backupOf(place);
    const std::string next = beside(place);
    const std::string nextBackup = beside(backup);
    if (lookAt(file.path) == There::Nothing) {
        errno = ENOENT;
        return failed("it is not there any more");
    }
    const FileRoom old = readPayload(file.path);
    if (!isUnchanged(file) || versionOf(old.file(), id) != file.version) {
        return {.result = KeepResult::Changed, .problem = "it is another file by now"};
    }
    const There there = lookAt(backup);
    if (there == There::Other || (there == There::File && !versionOf(readPayload(backup).file(), id))) {
        return {.result = KeepResult::InTheWay, .problem = "something else has the name of the backup"};
    }
    if (const Kept result = prepare(next, payload, &file.seen, step); result.result != KeepResult::Done) {
        return result;
    }
    if (const Kept result = prepare(nextBackup, old.file(), &file.seen, step); result.result != KeepResult::Done) {
        unlink(next.c_str());
        return result;
    }
    const auto giveUp = [&](const Kept &result) {
        unlink(next.c_str());
        unlink(nextBackup.c_str());
        return result;
    };
    step();
    if (std::rename(nextBackup.c_str(), backup.c_str()) != 0) {
        return giveUp(failed("the backup could not be renamed"));
    }
    settleFolder(backup);
    step();
    if (!isUnchanged(file)) {
        return giveUp({.result = KeepResult::Changed, .problem = "it became another file meanwhile"});
    }
    struct stat written = {};
    static_cast<void>(lstat(next.c_str(), &written));
    if (std::rename(next.c_str(), file.path.c_str()) != 0) { /* in one step: there is always a file of that name */
        return giveUp(failed("it could not be renamed"));
    }
    settleFolder(file.path);
    step();
    if (!holds(file.path, payload)) {
        struct stat now = {};
        if (lstat(file.path.c_str(), &now) == 0 && !isSame(now, written)) { /* the old one must not go over that */
            return {.result = KeepResult::Changed, .problem = "somebody else replaced it right after"};
        }
        const Kept result = failed("it cannot be read back");
        const bool isBack = std::rename(backup.c_str(), file.path.c_str()) == 0;
        return {.result = result.result == KeepResult::Gone ? KeepResult::Gone : KeepResult::Failed,
                .problem = isBack ? "it could not be read back, so the old one was put back" : result.problem,
                .error = result.error};
    }
    return {};
}

Kept createFile(const std::string &path, std::span<const uint8_t> payload, const KeepStep &given) {
    const KeepStep step = given ? given : [] {};
    const std::string next = beside(path);
    if (lookAt(path) != There::Nothing) {
        return {.result = KeepResult::InTheWay, .problem = "something has that name already"};
    }
    if (const Kept result = prepare(next, payload, nullptr, step); result.result != KeepResult::Done) {
        return result;
    }
    step();
    if (std::rename(next.c_str(), path.c_str()) != 0) {
        const Kept result = failed("it could not be renamed");
        unlink(next.c_str());
        return result;
    }
    settleFolder(path);
    return {};
}

} // namespace ol::loader
