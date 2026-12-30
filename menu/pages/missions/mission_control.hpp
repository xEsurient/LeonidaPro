#pragma once

#include "common/script_data.hpp"
#include "common/second_press.hpp"
#include "missions/mission_list.hpp"

enum class MissionCommand : uint8_t { None, RestartCheckpoint, Restart, Skip, Quit };

/* Does what the game's pause menu can do in the middle of a mission, in the same way, and only what it offers now. From
 * OpenLeonidaMenu ("Current mission"). */
class MissionControl {
  public:
    /* The first press asks `question`. */
    void use(MissionCommand command, const char *question);

    /* For a row: whether it is grey, and why. The reason changes with what the game says. */
    [[nodiscard]] bool isRefused(MissionCommand command) const { return reasonAgainst(command) != nullptr; }
    [[nodiscard]] const char *reasonAgainst(MissionCommand command) const {
        return reasons_[static_cast<int32_t>(command)];
    }

    /* What the game offers now. */
    void read();

    /* Each frame. */
    void update();

    /* On the thread that draws the HUD, where the pause menu does it too. */
    void send();

    /* Whether the mission was told to go back or on a short while ago, so that a loading screen now belongs to that. */
    [[nodiscard]] bool isRestarting() const { return restartFrames_ > 0; }

    /* Nothing is sent any more, and what was sent is not watched any more. */
    void reset();

  private:
    static constexpr int32_t commandCount = static_cast<int32_t>(MissionCommand::Quit) + 1;

    enum class Step : uint8_t { Idle, Sending, Reacting };

    void watch();
    void start(MissionCommand command);

    /* Returns the one from before. */
    MissionCommand exchangeWanted(MissionCommand command);

    const char *reasons_[commandCount] = {};
    SecondPress press_;
    MissionCommand asked_ = MissionCommand::None;
    MissionCommand wanted_ = MissionCommand::None; /* both threads use it */
    MissionCommand sent_ = MissionCommand::None;
    Step step_ = Step::Idle;
    int32_t waited_ = 0;
    int32_t restartFrames_ = 0;
    uint32_t offered_ = 0; /* a bit for each command */
    uint32_t offeredBefore_ = 0;
    ol::Vec3 lastPlace_;
};

inline constexpr auto missionControlNeeds =
    ol::listOf<missionNeeds, scriptDataNeeds, menu::addresses::menuEvents, menu::addresses::menuEventSend>;
