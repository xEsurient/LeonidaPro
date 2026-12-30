#include "missions/missions.hpp"

#include "common/second_press.hpp"
#include "missions/mission_control.hpp"
#include "missions/mission_list.hpp"
#include "missions/mission_replay.hpp"
#include "missions/wanted_cars.hpp"
#include "people/hunting.hpp"
#include "teleport/teleport.hpp"
#include "weapons/ranges.hpp"

using namespace ol;

namespace {

struct StateInfo {
    const char *name = "";
    Icon icon;
    MissionState state = MissionState::Unknown;
};

/* In the order of the page. */
constexpr StateInfo states[] = {
    {.name = "Running", .icon = {.texture = icons::clock, .color = 0x4da6ff}, .state = MissionState::Running},
    {.name = "Available", .icon = {.texture = icons::star, .color = 0xffd24d}, .state = MissionState::Available},
    {.name = "Not offered now", .icon = {.texture = icons::starOutline}, .state = MissionState::Paused},
    {.name = "Done", .icon = {.texture = icons::check, .color = 0x5fd35f}, .state = MissionState::Done},
    {.name = "Locked", .icon = {.texture = icons::lock, .color = 0x9a9a9a}, .state = MissionState::Locked},
    {.name = "Not known", .icon = {.texture = icons::eye, .color = 0x9a9a9a}, .state = MissionState::Unknown},
};

const char *nameOf(MissionState state) {
    for (const StateInfo &info : states) {
        if (info.state == state) {
            return info.name;
        }
    }
    return "";
}

MissionList list; /* of the group that is open */
MissionKind listed;
Mission chosen;
MissionReplay replay;
SecondPress replayPress; /* for the mission that is open */

/* It is not saved, so it is off again each time the menu starts. */
bool storyToo = false;

/* The game writes its autosave after each mission, and no way to stop that is known. It never writes a manual one. */
void startStoryReplay() {
    if (const char *const reason = MissionReplay::reasonAgainstStory(readAgain(chosen.part))) {
        showHelp(reason);
    } else if (replayPress.confirms("~b~This can break your story.~s~ Make a manual save first, and load it after the "
                                    "replay. The autosave will be overwritten. Press again.")) {
        replay.startStory(chosen.part);
    }
}

void startReplay() {
    if (replay.isPending()) {
        showHelp("Put back the mission that is replayed now first.");
    } else if (listed == MissionKind::Story) {
        startStoryReplay();
    } else if (replayPress.confirms(
                   "This changes your save: it is not done until you finish it. Save first, then press again.")) {
        replay.start(chosen.part);
    }
}

/* On foot, because many missions start inside a building. */
class WayToStart {
  public:
    void begin(const Vec3 &start) {
        constexpr int32_t atOnce = 16;
        start_ = start;
        frames_ = 0;
        isGoing_ = true;
        const Player player = Player::current();
        if (player.vehicle()) {
            menu::natives::pedLeaveVehicle.call(player, 0, atOnce);
        }
    }

    void update() {
        constexpr int32_t mostFrames = 60; /* to get out */
        if (isGoing_ && (!Player::current().vehicle() || ++frames_ > mostFrames)) {
            isGoing_ = false;
            if (goToSpot(start_)) {
                markSpot(start_); /* the floor there may be a few metres away */
            }
        }
    }

    void reset() { isGoing_ = false; }

  private:
    Vec3 start_;
    int32_t frames_ = 0;
    bool isGoing_ = false;
};

WayToStart wayToStart;

void goToStart() {
    Vec3 start;
    if (findStart(chosen.part, start)) {
        wayToStart.begin(start);
    } else {
        showHelp("The game has no place for the start of this mission.");
    }
}

void markStart() {
    Vec3 start;
    if (findStart(chosen.part, start)) {
        markSpot(start);
        showHelp("Its start is on your map.");
    } else {
        showHelp("The game has no place for the start of this mission.");
    }
}

void putBack() {
    static SecondPress press;
    if (!replay.isUndone() ||
        press.confirms(replay.isFromBefore()
                           ? "Is this the save you replay it in? This marks it as done. If it is another save, use "
                             "\"Forget it\". Press again to mark it."
                           : "This marks it as done. Press again if this is the save you replay it in.")) {
        replay.putBack();
    }
}

void forgetIt() {
    static SecondPress press;
    if (!replay.isPending() ||
        press.confirms("Only for when you loaded another save. In this one the mission stays as it is. Press again.")) {
        replay.drop();
    }
}

void writeNeeds(TextWriter &out) {
    if (const MissionNeeds needs = needsOf(chosen.part); needs.isAnything()) {
        out.append(needs.character ? "with " : "");
        needs.write(out);
    } else {
        out.append("nothing known");
    }
}

/* What the story does when one of its missions runs a second time is not known. */
constexpr Pause onlyContacts = {
    .isOn = [] { return listed != MissionKind::Contacts && !(listed == MissionKind::Story && storyToo); },
    .reason = "Only for contacts and strangers. A story mission done twice may break your story: "
              "its switch is on the page Missions."};

constexpr Item missionItems[] = {
    Info("Status", [](TextWriter &out) { out.append(nameOf(readAgain(chosen.part).state())); })
        .needs(needs<missionNeeds>),
    Info("Number in the story",
         [](TextWriter &out) {
             if (chosen.number > 0) {
                 out.append(chosen.number);
             } else {
                 out.append("none");
             }
         })
        .about("Its place in the order of the story"),
    Info("Starts only", writeNeeds)
        .needs(needs<missionNeeds, menu::addresses::missionWhoClass, menu::addresses::missionHoursClass>)
        .about("Who can start it, and when. The game can ask for more, such as a rest after another job."),
    Section("Its start"),
    Action("Go to its start", goToStart)
        .icon(icons::pin)
        .needs(needs<missionNeeds, Player::teleportNeeds, menu::natives::pedLeaveVehicle>)
        .about("You get out of your vehicle first. The mission is not opened by this."),
    Action("Mark its start on the map", markStart)
        .needs(needs<missionNeeds, menu::natives::mapMarkAdd, menu::natives::mapMarkMove>),
    Action("Remove the mark", unmarkSpot).needs(needs<menu::natives::markRemove>),
    Section("Replay (test)"),
    Action("Offer it again", startReplay)
        .icon(icons::clock)
        .pausedWhile(onlyContacts)
        .needs(needs<replayNeeds>)
        .about("Changes your save: not done until you finish it. Save first. Asks for a second press."),
};

/* --- The mission that runs now --------------------------------------------------------------------- */

MissionControl control;

/* One for each command, as the reason for a grey row is what the game says right now. */
template <MissionCommand command> Pause refusal = {.isOn =
                                                       [] {
                                                           const char *const reason = control.reasonAgainst(command);
                                                           refusal<command>.reason = reason ? reason : "";
                                                           return reason != nullptr;
                                                       },
                                                   .reason = ""};

template <MissionCommand command> void tellGame() {
    switch (command) {
    case MissionCommand::RestartCheckpoint:
        control.use(command, "What you did since the last checkpoint is lost. Press again to go back to it.");
        break;
    case MissionCommand::Restart:
        control.use(command, "What you did in this mission is lost. Press again to start it from its beginning.");
        break;
    case MissionCommand::Skip:
        control.use(command, "The mission goes on with its next part. Press again to skip this one.");
        break;
    case MissionCommand::Quit:
        control.use(command, "What you did in this mission is lost. Press again to leave it.");
        break;
    case MissionCommand::None:
        break;
    }
}

template <MissionCommand command> constexpr Item commandRow(const char *label) {
    return Action(label, tellGame<command>).pausedWhile(refusal<command>).needs(needs<missionControlNeeds>);
}

Page missionPages[MissionList::most];
Item rows[MissionList::most + count(states)];
char headings[count(states)][32];

void openMission(const Page &page) {
    const Mission &mission = list.missions()[static_cast<int32_t>(&page - missionPages)];
    if (mission.part.record != chosen.part.record) {
        replayPress = {};
    }
    chosen = mission;
}

/* One heading for each state, with its missions below it. */
List<const Item> writeRows() {
    const List<const Mission> missions = list.missions();
    int32_t used = 0;
    for (int32_t i = 0; i < count(states); i++) {
        const int32_t heading = used++;
        for (int32_t mission = 0; mission < missions.size(); mission++) {
            if (missions[mission].part.state() == states[i].state) {
                Page &page = missionPages[mission];
                page = {.title = missions[mission].title, .items = missionItems, .opened = openMission};
                rows[used++] = Submenu(page.title, page).icon(states[i].icon.texture, states[i].icon.color);
            }
        }
        const int32_t size = used - heading - 1;
        if (size == 0) {
            used--;
            continue;
        }
        TextWriter(headings[i]).append(states[i].name, " (", size, ")");
        rows[heading] = Section(headings[i]);
    }
    return {rows, used};
}

constexpr Item nothing[] = {Info("Nothing", [](TextWriter &out) { out.append("known by the game"); })};

void openGroup(const Page &page);

struct Group {
    Page page;
    MissionKind kind;
};

constexpr Page groupPage(const char *title) {
    return {.title = title, .items = nothing, .opened = openGroup};
}

Group groups[] = {
    {.page = groupPage("Story"), .kind = MissionKind::Story},
    {.page = groupPage("Contacts and strangers"), .kind = MissionKind::Contacts},
    {.page = groupPage("Races and challenges"), .kind = MissionKind::Races},
    {.page = groupPage("Activities"), .kind = MissionKind::Activities},
};

void openGroup(const Page &page) {
    for (Group &group : groups) {
        if (&group.page == &page) {
            listed = group.kind;
            list.read(listed);
            const List<const Item> items = writeRows();
            group.page.items = items.size() > 0 ? items : List<const Item>(nothing);
        }
    }
}

constexpr Item items[] = {
    Submenu("Story", groups[0].page).icon(icons::star).needs(needs<missionNeeds>),
    Submenu("Contacts and strangers", groups[1].page).id("contacts_strangers").icon(icons::people).needs(needs<missionNeeds>),
    Submenu("Races and challenges", groups[2].page).id("races_challenges").icon(icons::raceFlag).needs(needs<missionNeeds>),
    Submenu("Activities", groups[3].page).icon(icons::golf).needs(needs<missionNeeds>),
    Section("Current mission"),
    commandRow<MissionCommand::RestartCheckpoint>("Restart from checkpoint")
        .icon(icons::clock)
        .about("As in the game's pause menu. Asks for a second press."),
    commandRow<MissionCommand::Restart>("Restart mission")
        .icon(icons::clock)
        .about("From its beginning, as in the game's pause menu. Asks for a second press."),
    commandRow<MissionCommand::Skip>("Skip this section")
        .icon(icons::raceFlag)
        .about("Only when the game offers it, such as after failing it several times. Asks for a second press."),
    commandRow<MissionCommand::Quit>("Quit mission")
        .icon(icons::cross)
        .about("Leaves it, as in the game's pause menu. Asks for a second press."),
    Section("Help with"),
    Submenu("Hunting for Bret", huntingPage)
        .icon(icons::star)
        .about("The animals Bret asks for, standing still in front of you."),
    Submenu("Cars for Moses, Randy and Wyman", wantedCarsPage)
        .icon(icons::carKey)
        .about("Get the cars they ask for, and go to where they are."),
    Submenu("Gold medals at the shooting ranges", rangesPage)
        .id("gold_medals")
        .icon(icons::crosshair)
        .about("Win them one by one or all at once, at Griffin and at Rodgers Ranch."),
    Section("Replay (test)"),
    Info("Replayed mission", [](TextWriter &out) { replay.writeStatus(out); }).icon(icons::star).needs(needs<replayNeeds>),
    Action("Put it back as it was", putBack)
        .icon(icons::clock)
        .needs(needs<replayNeeds>)
        .about("Ends the replay, and the mission counts as done again. Changes your save."),
    Action("Forget it", forgetIt)
        .icon(icons::cross)
        .needs(needs<replayNeeds>)
        .about("For when you loaded another save. Changes nothing in this one."),
    Toggle("Story missions too (experimental)", storyToo)
        .icon(icons::star)
        .needs(needs<replayNeeds>)
        .about("May break your story. Make a manual save first, load it after the replay, and never save over it."),
    Info("Changed by a story replay", [](TextWriter &out) { replay.writeChanges(out); })
        .icon(icons::eye)
        .needs(needs<replayNeeds>)
        .about("What had changed right after your last story replay. The menu cannot put that back, so load your manual save."),
};

constexpr Setting settings[] = {
    {"mission_replay", replay.saved()},
    {"mission_replay_story", replay.savedStory()},
};

void frame() {
    wayToStart.update();
    if (areKnown(needs<replayNeeds>)) {
        replay.update();
    }
    if (areKnown(needs<missionControlNeeds>)) {
        control.update();
    }
}

void render() {
    if (areKnown(needs<missionControlNeeds>)) {
        control.send();
    }
}

} // namespace

void stopWayToMission() {
    wayToStart.reset();
    control.reset();
    storyToo = false;
}

namespace {

void begin() {
    stopWayToMission();
    replay.begin();
}

} // namespace

/* The way and the running mission belong to the save that was played. */
constexpr Events events = {
    .playEnded =
        [] {
            wayToStart.reset();
            replay.playEnded(control.isRestarting());
            control.reset();
        },
    .menuOpened =
        [] {
            if (areKnown(needs<missionControlNeeds>)) {
                control.read();
            }
        },
};

const Feature missionsFeature = {.settings = settings, .init = begin, .frame = frame, .events = &events,
                                 .render = render, .stop = stopWayToMission};

const Page missionsPage = {.title = "Missions", .items = items};
