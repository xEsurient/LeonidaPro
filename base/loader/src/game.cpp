#include "ol_loader/game.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <string_view>
#include <vector>

#include "ol_loader/log.hpp"
#include "ol_loader/verify.hpp"

namespace ol::loader {

namespace {

/* A native's handler has its uid as a constant where it complains about wrong arguments, which can be several KB in
 * (at most about 0x2990 seen). This reads in parts and stops at the first match, or at the first part that will not
 * read. Uids are unique, so running into the next handler cannot match by mistake. */
bool hasUid(const Process &process, uint64_t handler, uint64_t uid) {
    constexpr size_t longest = 0x3000;
    constexpr size_t part = 0x400;
    std::vector<uint8_t> code;
    while (code.size() < longest) {
        const size_t have = code.size();
        code.resize(have + part);
        if (!process.readBytes(handler + have, std::span(code).subspan(have))) {
            return false;
        }
        if (containsUid(code, uid)) {
            return true;
        }
    }
    return false;
}

bool isKnownNative(const Build &build, uint32_t index) {
    return offsetEntries[index].kind == OffsetKind::Native && build.value[index] != unknownOffset;
}

/* Also when nobody knows its uid, as then only the files say where it is. */
bool isInPlace(const Game &game, const Build &build, uint32_t index) {
    return offsetEntries[index].uid == 0 || hasUid(game.process, build.entry(index, game.base), offsetEntries[index].uid);
}

/* The base cannot work without its natives. The menu can: it has items that turn grey. */
bool isOfMenu(uint32_t index) {
    return std::string_view(offsetEntries[static_cast<int32_t>(index)].name).starts_with("menu::");
}

/* The part of the game's code with the natives, and where it starts. Pages that cannot be read are zeros. */
struct NativeCode {
    uint64_t start = 0;
    std::vector<uint8_t> bytes;
};

NativeCode readNativeCode(const Game &game) {
    constexpr uint64_t margin = 0x100000; /* around the known ones */
    constexpr size_t part = 0x4000;
    uint64_t first = UINT64_MAX;
    uint64_t last = 0;
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (isKnownNative(*game.build, i) && !isOfMenu(i)) {
            const uint64_t address = game.build->entry(i, game.base);
            first = std::min(first, address);
            last = std::max(last, address);
        }
    }
    if (last == 0) {
        return {};
    }
    NativeCode code = {.start = std::max((first - margin) / part * part, game.base), .bytes = {}};
    const uint64_t end = std::min(last + margin, game.address(addresses::codeEnd));
    code.bytes.resize(end - code.start);
    for (size_t at = 0; at < code.bytes.size(); at += part) {
        const auto page = std::span(code.bytes).subspan(at, std::min(part, code.bytes.size() - at));
        if (!game.process.readBytes(code.start + at, page)) {
            std::ranges::fill(page, uint8_t{0});
        }
    }
    return code;
}

/* Where natives are, by uid. Empty unless the search also finds the natives of the base, all where the files say. */
std::map<uint64_t, uint64_t> searchNatives(const Game &game) {
    const NativeCode code = readNativeCode(game);
    std::map<uint64_t, uint64_t> places;
    for (const FoundNative &native : findNatives(code.bytes)) {
        const auto [place, isNew] = places.try_emplace(native.uid, code.start + native.start);
        if (!isNew && place->second != code.start + native.start) {
            place->second = 0; /* two of them: neither can be trusted */
        }
    }
    int32_t known = 0;
    int32_t same = 0;
    int32_t different = 0;
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (!isKnownNative(*game.build, i) || isOfMenu(i)) {
            continue;
        }
        known++;
        const auto place = places.find(offsetEntries[static_cast<int32_t>(i)].uid);
        if (place != places.end()) {
            (place->second == game.build->entry(i, game.base) ? same : different)++;
        }
    }
    log("natives: found ", places.size(), " in the code; of the ", known, " known ones ", same, " match and ", different,
        " differ");
    if (different != 0 || same * 10 < known * 9) {
        log("natives: the search is not reliable here, so its results are not used");
        return {};
    }
    return places;
}

enum class Fit : uint8_t { Same, Other, Unknown };

struct Compared {
    int32_t same = 0;
    Fit fit = Fit::Unknown;
};

/* Each version has its functions in other places. Other tools may have replaced a few of the pointers. A game that still
 * loads has nothing there yet. */
Compared compare(const Game &game, const Build &build) {
    constexpr int32_t mostReplaced = 8;
    Compared result;
    int32_t others = 0;
    for (const KnownPointer &pointer : build.pointers) {
        const uint64_t place = game.base + (pointer.place - build.imageBase);
        const uint64_t found = game.process.read<uint64_t>(place).value_or(0);
        if (found == game.base + (pointer.target - build.imageBase)) {
            result.same++;
        } else if (isInImage(game.base, found)) {
            others++;
        }
        if (others > mostReplaced) {
            result.fit = Fit::Other;
            return result;
        }
    }
    if (build.pointers.size() > 0 && result.same + mostReplaced >= build.pointers.size()) {
        result.fit = Fit::Same;
    }
    return result;
}

struct Recognized {
    const Build *build = nullptr;
    int32_t same = 0;    /* of its pointers */
    bool isOther = true; /* none of those that are supported */
};

/* The version that the console says is looked at first, as it is nearly always the one. */
Recognized recognize(const Game &game, const Build *said) {
    Recognized result;
    const auto isIt = [&](const Build &build) {
        const Compared compared = compare(game, build);
        if (compared.fit == Fit::Same) {
            result = {.build = &build, .same = compared.same, .isOther = false};
            return true;
        }
        result.isOther = result.isOther && compared.fit == Fit::Other;
        return false;
    };
    if (said && isIt(*said)) {
        return result;
    }
    for (const Build &build : builds) {
        if (&build != said && build.hasTitle(game.title) && isIt(build)) {
            return result;
        }
    }
    return result;
}

template <typename... Parts> std::string join(const Parts &...parts) {
    char text[256];
    TextWriter(text).append(detail::asText(parts)..., "");
    return text;
}

std::string versionOf(const GameCheck &check) {
    const std::string version = check.game.build->version;
    return check.version == version ? version : version + " (the console says " + check.version + ")";
}

/* Newer systems let nobody read the game's code: a read says yes and copies nothing. */
bool canReadCode(const Game &game) {
    constexpr uint8_t untouched = 0xcc;
    std::array<uint8_t, 16> code;
    code.fill(untouched);
    return game.process.readBytes(game.build->entry(natives::playerHandle.index, game.base), code) &&
           std::ranges::any_of(code, [](uint8_t byte) { return byte != untouched && byte != 0; });
}

struct KnownRoutine {
    const char *name;
    AddressId slot;
    AddressId routine;
};

constexpr KnownRoutine knownRoutines[] = {
    {.name = "render", .slot = addresses::acquireSlot, .routine = addresses::acquireRoutine},
    {.name = "image", .slot = addresses::imageSlot, .routine = addresses::imageRoutine},
    {.name = "sound", .slot = addresses::soundSlot, .routine = addresses::soundRoutine},
};

uint64_t valueOf(const Game &game, AddressId slot) {
    return game.process.read<uint64_t>(game.address(slot)).value_or(0);
}

/* A backport can have changed a few natives. The version is known for sure by now, so they are where the files say. */
bool isEnough(int32_t matched, int32_t total) {
    constexpr int32_t mostChanged = 10; /* percent */
    return (total - matched) * 100 <= total * mostChanged;
}

/* Without the code: whether pointers in the game's data lead to where the files say, and the controller's slot is
 * filled. */
void checkData(GameCheck &check) {
    const Game &game = check.game;
    int32_t matched = 0;
    for (const KnownRoutine &known : knownRoutines) {
        matched += isExpectedIn(game, valueOf(game, known.slot), known.routine) ? 1 : 0;
    }
    const uint64_t slot = valueOf(game, addresses::padSlot);
    const bool isSlotGood = isImportLoaded(slot, game.base, game.address(addresses::padStub)) && !isInImage(game.base, slot);
    const auto total = static_cast<int32_t>(std::size(knownRoutines));
    const bool isFree = !hasMenu(game);
    check.state = matched != total || !isSlotGood ? GameState::NotReady : isFree ? GameState::Ready : GameState::HasMenu;
    check.detail = join(game.title, " ", versionOf(check), ", pid ", game.process.id(), ", base ", Hex{game.base},
                        ": code cannot be read, routines ", matched, "/", total, ", controller slot ", isSlotGood ? "ok" : "not ready",
                        isFree ? "" : ", a menu is in the game already");
}

/* Whether the game's code and the controller's slot are as expected. */
void checkCode(GameCheck &check) {
    Game &game = check.game;
    if (!canReadCode(game)) {
        checkData(check);
        return;
    }
    int32_t total = 0;
    int32_t matched = 0;
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (isKnownNative(*game.build, i) && !isOfMenu(i)) {
            total++;
            matched += isInPlace(game, *game.build, i) ? 1 : 0;
        }
    }

    const uint64_t stubAddress = game.address(addresses::padStub);
    const uint64_t slotAddress = game.address(addresses::padSlot);
    const auto stub = game.process.read<ImportStub>(stubAddress);
    const auto slot = game.process.read<uint64_t>(slotAddress);
    const bool isStubGood = stub && isImportStub(*stub, stubAddress, slotAddress);
    const bool isSlotGood = slot && isImportLoaded(*slot, game.base, stubAddress) && !isInImage(game.base, *slot);

    /* When something else is where the stub was, the slot tells enough: the loader notices when the game never uses it. */
    const bool isFree = !hasMenu(game);
    check.state = !isEnough(matched, total) || !isSlotGood ? GameState::NotReady : isFree ? GameState::Ready : GameState::HasMenu;
    check.detail = join(game.title, " ", versionOf(check), ", pid ", game.process.id(), ", base ", Hex{game.base},
                        ": natives ", matched, "/", total, ", controller stub ", isStubGood ? "ok" : "changed",
                        ", slot ", isSlotGood ? "ok" : "not ready",
                        isFree ? "" : ", a menu is in the game already");
}

} // namespace

GameCheck checkGame() {
    GameCheck check;
    if (!gainDebuggerRights()) {
        check.detail = "could not gain debugger rights";
        return check;
    }
    const std::optional<RunningTitle> running = findRunningTitle(titleIds);
    if (!running) {
        check.detail = "the game is not running";
        return check;
    }

    Game &game = check.game;
    game.process = running->process;
    game.title = running->title;
    const std::optional<std::string> version = installedVersion(game.title);
    check.version = version.value_or("unknown version");
    const Build *const said = version ? findBuild(game.title, *version) : nullptr;

    check.state = GameState::NotReady;
    game.base = game.process.base();
    if (game.base == 0) {
        check.detail = join("pid ", game.process.id(), " has no known map base");
        return check;
    }
    const Recognized recognized = recognize(game, said);
    game.build = recognized.build;
    if (!game.build && recognized.isOther && version && !said) {
        check.state = GameState::Unsupported;
        check.detail = join(game.title, " ", check.version, " is not supported: its functions are in other places");
        return check;
    }
    if (!game.build) { /* also while the game still puts its data in place */
        check.detail = join(game.title, " ", check.version, ", pid ", game.process.id(), ", base ", Hex{game.base},
                            recognized.isOther ? ": its functions are in other places" : ": its data does not tell the version");
        return check;
    }
    checkCode(check);
    check.detail += join(", version data ", recognized.same, "/", game.build->pointers.size());
    return check;
}

void settleNatives(Game &game) {
    game.natives.assign(offsetCount, 0);
    std::vector<uint32_t> missing;
    if (!canReadCode(game)) {
        int32_t unknown = 0;
        for (uint32_t i = 0; i < offsetCount; i++) {
            if (isKnownNative(*game.build, i)) {
                game.natives[i] = game.build->entry(i, game.base);
            } else if (offsetEntries[static_cast<int32_t>(i)].kind == OffsetKind::Native) {
                unknown++;
            }
        }
        log("natives: by the files alone; ", unknown, " are not known for this version, their items are grey");
        return;
    }
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (offsetEntries[static_cast<int32_t>(i)].kind != OffsetKind::Native) {
            continue;
        }
        if (isKnownNative(*game.build, i) && (!isOfMenu(i) || isInPlace(game, *game.build, i))) {
            game.natives[i] = game.build->entry(i, game.base);
        } else {
            missing.push_back(i);
        }
    }
    if (missing.empty()) {
        return;
    }
    const std::map<uint64_t, uint64_t> places = searchNatives(game);
    for (const uint32_t index : missing) {
        const OffsetEntry &entry = offsetEntries[static_cast<int32_t>(index)];
        const auto place = places.find(entry.uid);
        if (place != places.end() && place->second != 0) {
            game.natives[index] = place->second;
            log("natives: ", entry.name, " is at ", Hex{place->second});
        } else {
            log("natives: ", entry.name, " was not found, its items are grey");
        }
    }
}

void logMismatches(const Game &game) {
    if (!game.build || game.base == 0) {
        return;
    }
    for (const KnownRoutine &known : knownRoutines) {
        const uint64_t found = valueOf(game, known.slot);
        if (found != game.address(known.routine)) {
            log("probe: the ", known.name, " slot holds ", Hex{found},
                isExpectedIn(game, found, known.routine) ? ", of a backport or another tool" : ", which is something else in the game");
        }
    }
    if (hasMenu(game)) {
        log("probe: a menu is in the game already");
    }
    if (!canReadCode(game)) {
        return;
    }
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (isKnownNative(*game.build, i) && !isInPlace(game, *game.build, i)) {
            log("probe: ", offsetEntries[i].name, " is not at ", Hex{game.build->value[i]});
        }
    }
}

} // namespace ol::loader
