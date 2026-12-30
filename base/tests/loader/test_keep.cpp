#include "check.hpp"
#include "payloads.hpp"

#include "ol_loader/keep.hpp"

#include <cerrno>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <sys/resource.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace ol::loader;
namespace fs = std::filesystem;

namespace {

constexpr const char *id = "leonidapro";
const std::string old = markedPayload("1.51.0", id, 'o', 300'000);
const std::string older = markedPayload("1.50.0", id, 'p', 200'000);
const std::string fresh = markedPayload("1.52.0", id, 'n', 400'000);

/* A folder with files of others that must stay as they are. */
class Folder {
  public:
    explicit Folder(const std::string &in = fs::temp_directory_path())
        : path_(in + "/keep-" + std::to_string(getpid())) {
        fs::remove_all(path_);
        fs::create_directories(path_);
        put("settings.ini", "menu_style=2\n");
        put("ftpsrv.elf", markedPayload("1.0.0", "other"));
        put("autoload.txt", "Menu-v1.51.0.elf\n");
    }
    ~Folder() { fs::remove_all(path_); }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    void put(const std::string &name, const std::string &text) const {
        std::ofstream(path_ + "/" + name, std::ios::binary) << text;
    }

    [[nodiscard]] std::map<std::string, std::string> all() const {
        std::map<std::string, std::string> found;
        for (const auto &entry : fs::directory_iterator(path_)) {
            std::ostringstream text;
            text << std::ifstream(entry.path(), std::ios::binary).rdbuf();
            found[entry.path().filename()] = text.str();
        }
        return found;
    }
    [[nodiscard]] FoundFiles find() const { return findFiles({path_}, id); }
    [[nodiscard]] FoundFile only() const {
        const FoundFiles found = find();
        CHECK_EQUAL(found.ours.size(), 1U);
        return found.ours.empty() ? FoundFile{} : found.ours[0];
    }
    [[nodiscard]] const std::string &path() const { return path_; }

  private:
    std::string path_;
};

const std::string name = "Menu-v1.51.0.elf";

Kept replace(const FoundFile &file, const KeepStep &step = {}) {
    return replaceFound(file, bytesOfPayload(fresh), id, step);
}

} // namespace

TEST(findsOnlyOurFiles) {
    const Folder folder;
    folder.put(name, old);
    folder.put("RENAMED.ELF", older);
    folder.put("LeonidaPro-v1.50.0.elf", "only the name");
    folder.put("leonidapro.elf.bak", older);
    folder.put("notes.txt", old);
    fs::create_directories(folder.path() + "/inside");
    folder.put("inside/menu.elf", old);
    fs::create_directories(folder.path() + "/folder.elf");
    fs::create_symlink(name, folder.path() + "/link.elf");
    const FoundFiles found = folder.find();
    CHECK_EQUAL(found.ours.size(), 2U);
    CHECK_EQUAL(found.ours[0].path, folder.path() + "/" + name);
    CHECK_EQUAL(found.ours[0].version, 1'051'000);
    CHECK_EQUAL(found.ours[1].path, folder.path() + "/RENAMED.ELF");
    CHECK_EQUAL(found.ours[1].version, 1'050'000);
    CHECK_EQUAL(found.strangers.size(), 1U);
}

TEST(doesNotFollowALinkToAFolder) {
    const Folder folder;
    folder.put(name, old);
    const std::string link = folder.path() + "/link";
    fs::create_directory_symlink(folder.path(), link);
    CHECK(findFiles({link}, id).ours.empty());
    CHECK_EQUAL(findFiles({folder.path(), folder.path() + "/."}, id).ours.size(), 1U); /* the same one once */
    CHECK(findFiles({"/nowhere/at/all"}, id).ours.empty());
}

TEST(theFoldersOfOthersAreNotAmongThose) {
    const std::vector<std::string> folders = payloadFolders("/data/menu");
    CHECK_EQUAL(folders[0], "/data/menu");
    for (const std::string &folder : folders) {
        CHECK(folder.find("pldmgr") == std::string::npos && folder.find("autoloader") == std::string::npos);
    }
}

TEST(replacesAFileUnderItsName) {
    const Folder folder;
    folder.put(name, old);
    fs::permissions(folder.path() + "/" + name, fs::perms(0751));
    auto wanted = folder.all();
    CHECK(replace(folder.only()).result == KeepResult::Done);
    wanted[name] = fresh;
    wanted[name + ".bak"] = old;
    CHECK(folder.all() == wanted);
    CHECK(fs::status(folder.path() + "/" + name).permissions() == fs::perms(0751));
    CHECK_EQUAL(folder.only().version, 1'052'000);

    const std::string next = markedPayload("1.53.0"); /* and the backup is always the one before */
    CHECK(replaceFound(folder.only(), bytesOfPayload(next), id).result == KeepResult::Done);
    wanted[name] = next;
    wanted[name + ".bak"] = fresh;
    CHECK(folder.all() == wanted);
}

TEST(makesANewFile) {
    const Folder folder;
    const std::string path = folder.path() + "/New.elf";
    auto wanted = folder.all();
    CHECK(createFile(path, bytesOfPayload(fresh)).result == KeepResult::Done);
    wanted["New.elf"] = fresh;
    CHECK(folder.all() == wanted);
    CHECK(createFile(path, bytesOfPayload(old)).result == KeepResult::InTheWay);
    CHECK(folder.all() == wanted);
    CHECK(createFile("/nowhere/at/all/New.elf", bytesOfPayload(old)).result == KeepResult::Gone);
}

/* The process ends before each step, as when the console is turned off. */
TEST(anInterruptionLeavesAWholeFile) {
    int32_t ends = 0;
    bool wasNew = false;
    for (int32_t last = 1; last < 20; last++) {
        const Folder folder;
        folder.put(name, old);
        folder.put(name + ".bak", older);
        const FoundFile file = folder.only();
        const pid_t worker = fork();
        if (worker == 0) {
            int32_t steps = 0;
            replace(file, [&] {
                if (++steps == last) {
                    _exit(7);
                }
            });
            _exit(0);
        }
        int status = 0;
        waitpid(worker, &status, 0);
        const auto after = folder.all();
        const bool isNew = after.at(name) == fresh;
        CHECK(isNew || after.at(name) == old);
        CHECK(after.at(name + ".bak") == older || after.at(name + ".bak") == old);
        CHECK(!isNew || after.at(name + ".bak") == old);
        CHECK(!wasNew || isNew);
        wasNew = isNew;
        if (WEXITSTATUS(status) == 0) {
            break;
        }
        ends++;
        CHECK_EQUAL(folder.find().ours.size(), 1U); /* what is left over is no payload for anybody */
        if (!isNew) {
            CHECK(replace(folder.only()).result == KeepResult::Done); /* and the next try cleans up */
            CHECK_EQUAL(folder.all().size(), 5U);
            CHECK(folder.all()[name] == fresh);
        }
    }
    CHECK(ends >= 6);
    CHECK(wasNew);
}

/* The drive is pulled out before each step. */
TEST(aDriveThatGoesIsTold) {
    for (int32_t last = 1; last < 7; last++) {
        const Folder folder;
        folder.put(name, old);
        const std::string away = folder.path() + "-away";
        int32_t steps = 0;
        const Kept kept = replace(folder.only(), [&] {
            if (++steps == last) {
                fs::rename(folder.path(), away);
            }
        });
        CHECK(kept.result == KeepResult::Gone || kept.result == KeepResult::Changed);
        CHECK(kept.problem != nullptr);
        std::ostringstream text;
        text << std::ifstream(away + "/" + name, std::ios::binary).rdbuf();
        CHECK(text.str() == old || (last == 6 && text.str() == fresh));
        fs::remove_all(away);
    }
}

TEST(aFileThatChangedMeanwhileIsLeftAlone) {
    const Folder folder;
    folder.put(name, old);
    const FoundFile file = folder.only();
    folder.put(name, markedPayload("1.51.1", id, 'o', 300'001));
    auto before = folder.all();
    CHECK(replace(file).result == KeepResult::Changed);
    CHECK(folder.all() == before);

    const FoundFile second = folder.only();
    int32_t steps = 0;
    CHECK(replace(second, [&] {
              if (++steps == 6) {
                  folder.put(name, "somebody else wrote this");
              }
          }).result == KeepResult::Changed);
    CHECK_EQUAL(folder.all()[name], "somebody else wrote this");
    CHECK_EQUAL(folder.all().count(name + ".new"), 0U);

    fs::remove(folder.path() + "/" + name);
    CHECK(replace(second).result == KeepResult::Gone);
}

TEST(aWriteErrorLeavesAllAsItWas) {
    const Folder folder;
    folder.put(name, old);
    folder.put(name + ".bak", older);
    const auto before = folder.all();
    rlimit usual = {};
    getrlimit(RLIMIT_FSIZE, &usual);
    std::signal(SIGXFSZ, SIG_IGN);
    for (const rlim_t most : {rlim_t{0}, rlim_t{100'000}, rlim_t{399'999}}) {
        const rlimit little = {.rlim_cur = most, .rlim_max = usual.rlim_max};
        const FoundFile file = folder.only();
        setrlimit(RLIMIT_FSIZE, &little);
        const Kept kept = replace(file);
        setrlimit(RLIMIT_FSIZE, &usual);
        CHECK(kept.result == KeepResult::Full);
        CHECK(kept.problem != nullptr);
        CHECK(folder.all() == before);
    }
}

TEST(aFullDiskIsTold) {
    constexpr uint64_t mostToFill = uint64_t{256} * 1024 * 1024;
    const std::string disk = "/dev/shm";
    struct statvfs room = {};
    if (statvfs(disk.c_str(), &room) != 0 || uint64_t{room.f_bavail} * room.f_frsize > mostToFill) {
        return; /* no small disk here */
    }
    for (const size_t left :
         {size_t{100'000}, size_t{500'000}}) { /* also with room for the new one, but not for the backup */
        const Folder folder(disk);
        folder.put(name, old);
        const auto before = folder.all();
        const FoundFile file = folder.only();
        {
            std::ofstream filler(folder.path() + "/filler");
            const std::string part(50'000, 'x');
            while (statvfs(disk.c_str(), &room) == 0 && uint64_t{room.f_bavail} * room.f_frsize > left &&
                   filler << part << std::flush) {
            }
        }
        CHECK(replace(file).result == KeepResult::Full);
        fs::remove(folder.path() + "/filler");
        CHECK(folder.all() == before);
    }
}

/* Root may write everywhere, so this is done as somebody else then. The folder may be of who runs this, so nobody may write to it. */
TEST(aFolderThatCannotBeWrittenIsTold) {
    const Folder folder;
    folder.put(name, old);
    fs::permissions(folder.path(), fs::perms(0555));
    const auto before = folder.all();
    const pid_t worker = fork();
    if (worker == 0) {
        constexpr uid_t nobody = 65534;
        if (geteuid() == 0 && (setgid(nobody) != 0 || setuid(nobody) != 0)) {
            _exit(1);
        }
        const FoundFiles found = folder.find();
        _exit(found.ours.size() == 1 && replace(found.ours[0]).result == KeepResult::ReadOnly ? 0 : 1);
    }
    int status = 0;
    waitpid(worker, &status, 0);
    fs::permissions(folder.path(), fs::perms(0755)); /* or it could not be removed */
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(folder.all() == before);
}

TEST(whatIsNotOursIsLeftAlone) {
    for (const char *end : {".bak", ".new", ".bak.new"}) {
        const Folder folder;
        folder.put(name, old);
        fs::create_symlink("settings.ini", folder.path() + "/" + name + end);
        const auto before = folder.all();
        CHECK(replace(folder.only()).result == KeepResult::InTheWay);
        CHECK(fs::is_symlink(folder.path() + "/" + name + end));
        CHECK(folder.all() == before);
    }
    const Folder folder;
    folder.put(name, old);
    folder.put(name + ".bak", "a backup of the player");
    const auto before = folder.all();
    CHECK(replace(folder.only()).result == KeepResult::InTheWay);
    CHECK(folder.all() == before);
}
