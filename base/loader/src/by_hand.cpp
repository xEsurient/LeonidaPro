#include "ol_loader/by_hand.hpp"

#include <algorithm>
#include <ctime>
#include <memory>
#include <optional>

#include <dirent.h>
#include <sys/stat.h>

#include "ol_loader/files.hpp"
#include "ol_loader/json.hpp"

namespace ol::loader {

namespace {

constexpr const char *payloads = "/payloads";
constexpr const char *local = "/payloads/local";
constexpr const char *catalog = "/payloads/repo";

struct CloseFolder {
    void operator()(DIR *folder) const { closedir(folder); }
};

bool isFolder(const std::string &path) {
    struct stat found = {};
    return lstat(path.c_str(), &found) == 0 && S_ISDIR(found.st_mode);
}

/* Sorted. Nothing when one of the folders on the way is a link. */
std::vector<std::string> namesIn(const std::string &manager, const std::string &inside) {
    constexpr int32_t mostNames = 1024;
    std::vector<std::string> names;
    if (!isFolder(manager) || !isFolder(manager + payloads) || !isFolder(manager + inside)) {
        return names;
    }
    const std::unique_ptr<DIR, CloseFolder> folder(opendir((manager + inside).c_str()));
    for (int32_t i = 0; folder && i < mostNames; i++) {
        const dirent *const entry = readdir(folder.get());
        if (!entry) {
            break;
        }
        names.emplace_back(entry->d_name);
    }
    std::ranges::sort(names);
    return names;
}

/* The name of the payload, from what Payload Manager wrote about the copy. Without that it would guess. This does not. */
std::optional<std::string> payloadOf(const std::string &folder) {
    constexpr off_t largest = 64 * 1024;
    const std::string path = folder + "/meta.json";
    struct stat found = {};
    if (lstat(path.c_str(), &found) != 0 || !S_ISREG(found.st_mode) || found.st_size > largest) {
        return std::nullopt;
    }
    const std::optional<std::string> text = readFile(path.c_str());
    if (!text) {
        return std::nullopt;
    }
    std::string kind;
    std::string name;
    JsonReader json(*text);
    json.object([&](std::string_view key) {
        if (key == "kind") {
            kind = json.string().value_or("");
        } else if (key == "filename") {
            name = json.string().value_or("");
        } else {
            json.skip();
        }
    });
    const bool isName = !name.empty() && !name.starts_with('.') && name.find('/') == std::string::npos;
    return json.isDone() && kind == "local" && isName ? std::optional(name) : std::nullopt;
}

} // namespace

std::vector<HandCopy> findByHand(const std::string &folder, const std::string &ownFolder, std::string_view id) {
    constexpr size_t mostCopies = 16;
    std::vector<HandCopy> copies;
    for (const std::string &key : namesIn(folder, local)) {
        const std::string place = folder + local + "/" + key;
        if (key.starts_with('.') || !isFolder(place) || copies.size() >= mostCopies) {
            continue;
        }
        const std::optional<std::string> name = payloadOf(place);
        if (std::optional<FoundFile> file = name ? recognise(place + "/" + *name, id) : std::nullopt) {
            file->aside = ownFolder + "/payload-manager-" + key + ".elf";
            copies.push_back({.slot = "local/" + key, .file = *file});
        }
    }
    return copies;
}

bool hasCatalogCopy(const std::string &folder, std::string_view id) {
    const std::string start = std::string(id) + "@";
    return std::ranges::any_of(namesIn(folder, catalog),
                               [&start](const std::string &name) { return name.starts_with(start); });
}

bool isStoring(const std::string &folder) {
    constexpr time_t longest = 10 * 60;
    const time_t now = time(nullptr);
    const auto hasRecent = [&](const char *inside, std::string_view start) {
        return std::ranges::any_of(namesIn(folder, inside), [&](const std::string &name) {
            struct stat found = {};
            return name.starts_with(start) && lstat((folder + inside + "/" + name).c_str(), &found) == 0 &&
                   now - found.st_mtime < longest;
        });
    };
    return hasRecent(local, ".txn-") || hasRecent(payloads, ".upload-");
}

} // namespace ol::loader
