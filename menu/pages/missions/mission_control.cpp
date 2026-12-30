#include "missions/mission_control.hpp"

#include "common/common.hpp"
#include "common/game_table.hpp"

using namespace ol;

namespace {

constexpr uint32_t pauseMenu = textKeyOf("pause_menu");

struct CommandInfo {
    uint32_t action = 0; /* what the row of the pause menu tells the scripts */
    uint32_t field = 0;  /* tells the pause menu whether to show that row */
    const char *name = "";
};

/* In the order of MissionCommand. */
constexpr CommandInfo commands[] = {
    {},
    {.action = 0x1ba4ef77, .field = scriptNameOf("_restartStageEnabled"), .name = "restart from checkpoint"},
    {.action = textKeyOf("RestartInstancedMission"), .field = scriptNameOf("_restartMissionEnabled"), .name = "restart"},
    {.action = 0xb0d1f534, .field = scriptNameOf("_skipStageEnabled"), .name = "skip a section"},
    {.action = textKeyOf("QuitInstancedMission"), .field = scriptNameOf("_quitMissionEnabled"), .name = "quit"},
};

struct ChosenRow {
    uint32_t event = textKeyOf("ITEM_SELECTED");
    int32_t index = 0;
    uint32_t action = 0;
    uint32_t unknown = 0;
    uint64_t data = 0;
};

static_assert(sizeof(ChosenRow) == 24, "an event must match the game");

/* Without a listener the game would keep the event for the next one. */
bool isAnyoneListening() {
    constexpr uintptr_t listenersField = 0x40;
    struct Listener {
        uint32_t key;
        uint32_t function;
        uint32_t thread;
    };
    const uintptr_t events = memory::readPointer(menu::addresses::menuEvents.get());
    return events != 0 && GameTable<Listener>(events + listenersField).find(pauseMenu).key == pauseMenu;
}

constexpr const char *noMission = "No mission is running.";

} // namespace

/* Only the word of the game counts. Most missions have nothing that would listen to these commands. */
void MissionControl::read() {
    const ScriptData offer = ScriptData::find(scriptNameOf("QuitInstancedMission"));
    const bool isListening = offer && isAnyoneListening();
    const char *reason = "The game does not offer this right now. Its pause menu does not have it either.";
    if (offer && !isListening) {
        reason = "The game does not take orders from its pause menu right now.";
    } else if (!offer) {
        reason = isMissionOn() || isAnyMissionRunning() ? "The game does not offer this in this mission." : noMission;
    }
    offered_ = 0;
    for (int32_t i = 1; i < commandCount; i++) {
        const bool isOffered = isListening && offer.isOn(commands[i].field);
        offered_ |= isOffered ? 1U << static_cast<uint32_t>(i) : 0U;
        reasons_[i] = isOffered ? nullptr : reason;
    }
}

void MissionControl::use(MissionCommand command, const char *question) {
    read();
    if (step_ != Step::Idle) {
        showHelp("The game is still busy with the last one.");
        return;
    }
    if (const char *const reason = reasonAgainst(command)) {
        press_ = {};
        showHelp(reason);
        return;
    }
    if (command != asked_) {
        press_ = {};
        asked_ = command;
    }
    if (press_.confirms(question)) {
        start(command);
    }
}

void MissionControl::start(MissionCommand command) {
    char text[80];
    log(TextWriter(text).append("mission: about to tell the game to ", commands[static_cast<int32_t>(command)].name).text());
    waited_ = 0;
    step_ = Step::Sending;
    sent_ = command;
    restartFrames_ = 0;
    offeredBefore_ = offered_;
    lastPlace_ = Player::current().position();
    exchangeWanted(command);
}

MissionCommand MissionControl::exchangeWanted(MissionCommand command) {
    MissionCommand before = MissionCommand::None;
    __atomic_exchange(&wanted_, &command, &before, __ATOMIC_ACQ_REL);
    return before;
}

void MissionControl::update() {
    constexpr uint32_t readFrames = 15;
    const bool isOfUse = isMenuOpen() || isMissionOn() || step_ != Step::Idle; /* it takes a lock of the game */
    if (isOfUse && isEvery(readFrames)) {
        read();
    }
    if (!hasPaceAdvanced()) {
        return;
    }
    restartFrames_ -= restartFrames_ > 0 ? 1 : 0;
    if (step_ != Step::Idle) {
        waited_++;
        watch();
    }
}

/* The game does not say whether it did what it was told, so this looks for what changes then. */
void MissionControl::watch() {
    constexpr int32_t mostSending = 30; /* without a HUD nothing is sent, and later it would come as a surprise */
    constexpr int32_t mostReacting = 150;
    constexpr int32_t mostLoading = 300; /* until a loading screen begins */
    constexpr float leastJump = 10.0F;
    const Vec3 place = Player::current().position();
    const bool hasJumped = place.distance(lastPlace_) > leastJump;
    lastPlace_ = place;
    if (step_ == Step::Sending) {
        MissionCommand unsent = MissionCommand::None;
        __atomic_load(&wanted_, &unsent, __ATOMIC_ACQUIRE);
        if (unsent == MissionCommand::None) {
            step_ = Step::Reacting;
            waited_ = 0;
            restartFrames_ = sent_ != MissionCommand::Quit ? mostLoading : 0;
            log("mission: sent");
        } else if (waited_ > mostSending && exchangeWanted(MissionCommand::None) != MissionCommand::None) {
            step_ = Step::Idle;
            log("mission: not sent, as the HUD is not drawn");
            showHelp("The game did not take it. Try again.");
        }
    } else if (hasJumped || offered_ != offeredBefore_) {
        step_ = Step::Idle;
        log("mission: the game reacts");
    } else if (waited_ > mostReacting) {
        step_ = Step::Idle;
        restartFrames_ = 0;
        log("mission: no reaction");
        showHelp("The game did not react to it.");
    }
}

void MissionControl::send() {
    const MissionCommand command = exchangeWanted(MissionCommand::None);
    const uintptr_t events = command != MissionCommand::None ? memory::readPointer(menu::addresses::menuEvents.get()) : 0;
    if (events == 0) {
        return;
    }
    const ChosenRow row = {.action = commands[static_cast<int32_t>(command)].action};
    menu::addresses::menuEventSend.function<void(uintptr_t events, uint32_t menu, const ChosenRow &row)>()(
        events, pauseMenu, row);
}

void MissionControl::reset() {
    exchangeWanted(MissionCommand::None);
    step_ = Step::Idle;
    restartFrames_ = 0;
    press_ = {};
    offered_ = 0;
    for (const char *&reason : reasons_) {
        reason = noMission;
    }
}
