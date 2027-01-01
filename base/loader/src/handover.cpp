/* Not in the test builds. */
#ifndef OL_CHECK_ONLY

#include "ol_loader/handover.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>

#include "core/shared.hpp"
#include "ol_loader/direct_memory.hpp"
#include "ol_loader/errand.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/strays.hpp"
#include "ol_loader/system_memory.hpp"
#include "ol_loader/verify.hpp"
#include "ol_version.hpp"

namespace ol::loader {

namespace {

using Stage = LeaveBox::Stage;

constexpr useconds_t pause = 20'000;
constexpr int32_t looksPerSecond = 50;

/* The settings in the shared block. */
constexpr uint64_t lengthAt = offsetof(SharedBlock, settingsLength) - offsetof(SharedBlock, settingsSequence);
constexpr uint64_t textAt = offsetof(SharedBlock, settings) - offsetof(SharedBlock, settingsSequence);

/* Works with the menu that is in the game. */
class OldMenu {
  public:
    OldMenu(const Game &game, const MenuPlace &place) : game_(game), process_(game.process), place_(place) {}

    [[nodiscard]] bool isInRegion(uint64_t address) const {
        return address >= place_.region && address - place_.region < place_.size;
    }

    /* The file may be old or wrong, so everything in it is compared with the game. */
    [[nodiscard]] const char *findProblem() const {
        constexpr uint64_t mostMemory = 0x1000000;
        if (place_.region == 0 || place_.region % pageSize != 0 || place_.size == 0 || place_.size % pageSize != 0 ||
            place_.size > mostMemory || isInImage(game_.base, place_.region) || !isInRegion(place_.shared) ||
            !isInRegion(place_.leave) || !isInRegion(place_.leave + sizeof(LeaveBox) - 1) || !isInRegion(place_.settings) ||
            place_.settingsCapacity > place_.size || !isInRegion(place_.settings + textAt + place_.settingsCapacity)) {
            return "its place makes no sense";
        }
        const std::array<AddressId, 3> ids = {addresses::imageSlot, addresses::acquireSlot, addresses::padSlot};
        for (size_t i = 0; i < ids.size(); i++) {
            const SlotPlace &slot = place_.slots[i];
            const auto now = process_.read<uint64_t>(slot.address);
            if (slot.address != game_.address(ids[i]) || !isInRegion(slot.trampoline) || isInRegion(slot.routine)) {
                return "its slots are not those of the game";
            }
            if (!now || (*now != slot.trampoline && *now != slot.routine)) {
                return "something else uses its slots";
            }
        }
        if (!isExpectedIn(game_, place_.slots[0].routine, addresses::imageRoutine) ||
            !isExpectedIn(game_, place_.slots[1].routine, addresses::acquireRoutine) ||
            isInImage(game_.base, place_.slots[2].routine) ||
            !isImportLoaded(place_.slots[2].routine, game_.base, game_.address(addresses::padStub))) {
            return "the routines from before it are not those of the game";
        }
        if (process_.read<uint32_t>(place_.shared + offsetof(SharedBlock, magic)) != SharedBlock::expectedMagic ||
            read<uint64_t>(offsetof(LeaveBox, region)) != place_.region ||
            read<uint64_t>(offsetof(LeaveBox, size)) != place_.size) {
            return "it is not where it should be";
        }
        return isMapped() ? nullptr : "its memory is not as it was set up";
    }

    [[nodiscard]] Stage stage() const { return read<Stage>(offsetof(LeaveBox, stage)).value_or(Stage::Here); }
    [[nodiscard]] std::optional<uint32_t> inside() const { return read<uint32_t>(offsetof(LeaveBox, inside)); }
    [[nodiscard]] std::optional<uint32_t> pointersLeft() const { return read<uint32_t>(offsetof(LeaveBox, pointersLeft)); }

    [[nodiscard]] bool ask(bool wanted) const {
        const uint64_t place = place_.leave + offsetof(LeaveBox, isAsked);
        const uint32_t value = wanted ? 1 : 0;
        return process_.write(place, bytesOf(value)) || writeDirectly(process_, place, bytesOf(value));
    }

    [[nodiscard]] bool resetSlots() const {
        return std::ranges::all_of(place_.slots, [this](const SlotPlace &slot) {
            return resetSlot(process_, slot.address, slot.trampoline, slot.routine) &&
                   process_.read<uint64_t>(slot.address) == slot.routine;
        });
    }

    /* Whether no thread of the game is in the menu. Nothing leads to it now, but one may still be on its way out. A thread
     * is not counted in the first and the last instructions, so it has to stay like this for a second. */
    [[nodiscard]] bool isEmpty() const {
        constexpr int32_t mostLooks = 10 * looksPerSecond;
        int32_t quiet = 0;
        for (int32_t i = 0; i < mostLooks && quiet < looksPerSecond; i++) {
            usleep(pause);
            quiet = inside() == 0U ? quiet + 1 : 0;
        }
        return quiet == looksPerSecond;
    }

    /* Looks through the data of the game for anything that leads to the menu. The objects that the game makes while it runs
     * are not in there; the core itself keeps in mind which of those it changed. */
    [[nodiscard]] bool isUnused() const {
        constexpr int32_t mostTold = 40;
        const std::optional<std::vector<Stray>> strays = findStrays(game_, place_.region, place_.size);
        if (!strays) {
            return false;
        }
        const std::vector<uint64_t> before = readStraysBefore(files::folder, game_, place_.region);
        int32_t known = 0;
        int32_t odd = 0;
        int32_t left = 0;
        for (const Stray &stray : *strays) {
            if (std::ranges::binary_search(before, stray.place)) {
                known++;
            } else if (!canLead(stray.value)) {
                odd++;
                if (odd <= mostTold) {
                    log("handover: ", Hex{stray.place}, " has a number and no address: ", Hex{stray.value});
                }
            } else if (++left <= mostTold) {
                log("handover: ", Hex{stray.place}, " still leads to the menu: ", Hex{stray.value});
            }
        }
        log("handover: ", known, " of ", static_cast<int32_t>(before.size()), " places were like that before the menu came, ", odd,
            " have no address, ", left, " may lead to the menu");
        return left == 0;
    }

    /* The game's own thread gives the memory back, as it asked for it. When it does not, that harms nothing as long as the game
     * is as before. */
    [[nodiscard]] Handover release(Room &room, uint64_t systemCall) const {
        const SlotPlace &pad = place_.slots[2];
        const Errand errand = runInGame(
            game_, room, pad.address, pad.routine,
            releaseStub(pad.routine, room.requestAddress(), systemCall, place_.region, place_.size));
        if (!errand.isRoomClean) {
            return Handover::Kept;
        }
        return errand.request.stage == MemoryRequest::Done && errand.request.protectResult == 0 ? Handover::Done : Handover::Parked;
    }

  private:
    /* In the data of the menu, anything can be handed out. */
    [[nodiscard]] bool canLead(uint64_t address) const {
        constexpr uint64_t near = 8;
        const std::vector<Mapping> mappings = mappingsOf(process_.id());
        const auto code = std::ranges::find_if(mappings, [this](const Mapping &mapping) { return mapping.start == place_.region; });
        std::array<uint8_t, near * 2> bytes = {};
        if (code == mappings.end() || address < place_.region + near || address + near > code->end ||
            !process_.readBytes(address - near, bytes)) {
            return true;
        }
        const std::span<const uint8_t> all = bytes;
        return canBeHandedOut(address, all.first(near), all.last(near));
    }

    template <typename T> [[nodiscard]] std::optional<T> read(size_t field) const {
        return process_.read<T>(place_.leave + field);
    }

    /* Whether the system lists all of it, first the code and then the data. */
    [[nodiscard]] bool isMapped() const {
        uint64_t at = place_.region;
        const uint64_t end = place_.region + place_.size;
        bool isData = false;
        for (int32_t i = 0; i < 4 && at < end; i++) {
            const std::vector<Mapping> mappings = mappingsOf(process_.id());
            const auto next =
                std::ranges::find_if(mappings, [at](const Mapping &mapping) { return at >= mapping.start && at < mapping.end; });
            const bool isCode = next != mappings.end() && next->protection == (PROT_READ | PROT_EXEC);
            if (next == mappings.end() || (!isCode && next->protection != (PROT_READ | PROT_WRITE)) || isCode == (at != place_.region) ||
                (isCode && next->start != at)) {
                return false;
            }
            isData = !isCode;
            at = next->end;
        }
        return at >= end && isData;
    }

    const Game &game_;
    Process process_;
    MenuPlace place_;
};

/* Waits until the core is done with leaving. Asks for it only when that has not started yet. */
Handover waitUntilGone(const Game &game, const OldMenu &menu) {
    constexpr int32_t mostWaits = 20 * looksPerSecond;
    constexpr int32_t tellAfter = 2 * looksPerSecond;
    constexpr int32_t mostLeaving = 90 * looksPerSecond;
    if (menu.stage() == Stage::Here) {
        log("handover: asking the menu to leave");
        if (!menu.ask(true)) {
            log("handover: the menu could not be asked");
            return Handover::NoAnswer;
        }
        for (int32_t i = 0; i < mostWaits && menu.stage() == Stage::Here && !game.process.isGone(); i++) {
            if (i == tellAfter) {
                notify("A menu is in the game already. Go back to playing, so that it can make room.");
            }
            usleep(pause);
        }
        if (menu.stage() == Stage::Here) {
            const bool isTakenBack = menu.ask(false);
            usleep(pause * looksPerSecond / 2); /* the core may have agreed in this moment */
            if (menu.stage() == Stage::Here) {
                log("handover: no answer, taken back ", isTakenBack ? "yes" : "NO");
                return game.process.isGone() ? Handover::GameGone : Handover::NoAnswer;
            }
        }
    }
    for (int32_t i = 0; i < mostLeaving && menu.stage() != Stage::Gone; i++) {
        if (game.process.isGone()) {
            return Handover::GameGone;
        }
        usleep(pause);
    }
    return menu.stage() == Stage::Gone ? Handover::Done : Handover::Slow;
}

} // namespace

bool isLeftOver(const Game &game, const MenuRecord &menu, const MenuPlace &place) {
    return menu.isOf(game) && !menu.isIn(game) &&
           game.process.read<uint32_t>(place.shared + offsetof(SharedBlock, magic)) == SharedBlock::expectedMagic &&
           game.process.read<uint64_t>(place.leave + offsetof(LeaveBox, region)) == place.region && hasLeft(game.process, place);
}

bool hasLeft(const Process &process, const MenuPlace &menu) {
    return process.read<Stage>(menu.leave + offsetof(LeaveBox, stage)) == Stage::Gone;
}

std::optional<std::string> readSettings(const Process &process, const MenuPlace &menu) {
    const auto number = [&](uint64_t place) { return process.read<uint32_t>(menu.settings + place).value_or(0); };
    const uint32_t sequence = number(0);
    const uint32_t length = number(lengthAt);
    std::string text(std::min<size_t>(length, menu.settingsCapacity), '\0');
    if (sequence == 0 || length > menu.settingsCapacity ||
        !process.readBytes(menu.settings + textAt, {reinterpret_cast<uint8_t *>(text.data()), text.size()})) {
        return std::nullopt;
    }
    const SettingsCopy copy = {.sequence = sequence,
                               .text = text,
                               .sequenceAfter = number(0),
                               .magic = process.read<uint32_t>(menu.shared + offsetof(SharedBlock, magic)).value_or(0)};
    return copy.isWhole() ? std::optional(text) : std::nullopt;
}

Handover takeOut(const Game &game, const MenuPlace &last, LoaderLock &lock) {
    constexpr std::chrono::seconds loaderPatience{10};
    const OldMenu menu(game, last);
    if (const char *const problem = menu.findProblem()) {
        log("handover: not possible, ", problem);
        return Handover::NotOurs;
    }
    /* Everything that can be found out before is, so that the old menu only leaves for one that can come. */
    const uint64_t systemCall = findSystemCall(game);
    Room room(game);
    const bool arePlacesRight = std::ranges::all_of(
        last.slots, [&game](const SlotPlace &slot) { return isPlaceRight(game.process, slot.address); });
    if (systemCall == 0 || !doesReturnAfter(game, systemCall) || !arePlacesRight || !room.find()) {
        log("handover: something the loader needs is missing; the menu stays");
        return Handover::NotReady;
    }
    if (const Handover result = waitUntilGone(game, menu); result != Handover::Done) {
        return result;
    }
    log("handover: the menu has left");
    if (!lock.waitUntilAlone(loaderPatience)) {
        log("handover: its loader does not end");
        return Handover::LoaderStays;
    }
    if (const auto settings = readSettings(game.process, last);
        settings && *settings != readFile(files::settings).value_or("")) {
        log("handover: settings ", replaceFile(files::settings, *settings) ? "saved" : "could NOT be saved");
    }
    log("handover: about to put the slots back");
    if (!menu.resetSlots()) {
        log("handover: a slot could not be put back");
        return game.process.isGone() ? Handover::GameGone : Handover::Kept;
    }
    const std::optional<uint32_t> left = menu.pointersLeft();
    const bool isEmpty = menu.isEmpty();
    if (left != 0U || !isEmpty || !menu.isUnused()) {
        /* With the memory gone, a single use of it would end the game. With the memory there, it does nothing. */
        log("handover: the memory stays, as something may still lead there: pointers left ", left.value_or(0), ", empty ", isEmpty ? "yes" : "NO");
        return game.process.isGone() ? Handover::GameGone : Handover::Parked;
    }
    log("handover: about to give back ", Hex{last.size}, " bytes at ", Hex{last.region});
    if (const Handover result = menu.release(room, systemCall); result != Handover::Done) {
        log("handover: the memory was not given back");
        return game.process.isGone() ? Handover::GameGone : result;
    }
    removeMenuRecord(files::folder);
    log("handover: the game is as it was before the menu");
    return Handover::Done;
}

} // namespace ol::loader

#endif
