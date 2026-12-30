#include "fitness/fitness.hpp"

#include "common/common.hpp"
#include "common/second_press.hpp"
#include "fitness/records.hpp"

using namespace ol;
using fitness::AppRecord;
using fitness::Need;
using fitness::Profile;
using fitness::Skill;
using fitness::Who;

namespace {

int32_t person;
int32_t bondLevel;
int32_t profile;
int32_t levels[fitness::skills]; /* from 0 */
int32_t bodies[fitness::skills];
bool keepsTraining;
bool hasNoBreaks;
bool isNeverHungry;
bool isNeverTired;
bool keepsBody;
bool keepsProfile;
bool keepsBond;
int32_t keptBond; /* plus 1; 0 for the one that is there when it is switched on */
int32_t bondTries;
constexpr int32_t checksAfter = 20;
int32_t loadChecks; /* until the lock takes the profiles of the save that was loaded */
int32_t storyChecks; /* until the freeze goes on after a mission or a loading screen */
uint32_t keptProfiles[fitness::people]; /* plus 1; 0 for the one that is there when it is switched on */
uint32_t wantedBodies[fitness::people * fitness::skills]; /* what was set, plus 1; 0 is left to the game */

constexpr const char *personNames[] = {"Lucia", "Jason", nullptr};
constexpr const char *levelNames[] = {"Level 1", "Level 2", "Level 3", "Level 4", nullptr};
constexpr const char *fifthLevel = "Level 5";
const char *strengthNames[] = {"Level 1", "Level 2", "Level 3", "Level 4", nullptr, nullptr}; /* the fifth for Lucia */
static_assert(count(strengthNames) == fitness::mostLevel + 2);
constexpr const char *profileNames[] = {"Professional", "Hardened", "Violent", "Psycho", nullptr};
constexpr IntRange percent = {.min = 0, .max = 100, .step = 5, .initial = 100};
constexpr Skill allSkills[] = {Skill::Strength, Skill::Stamina, Skill::Focus};
constexpr Who everyone[] = {Who::Lucia, Who::Jason};

uint32_t &wantedBody(Who who, Skill skill) {
    return wantedBodies[(static_cast<int32_t>(who) * fitness::skills) + static_cast<int32_t>(skill)];
}

/* Also when the game does not have the person now: it is set as soon as it does. */
bool putBody(Who who, Skill skill, int32_t value) {
    wantedBody(who, skill) = static_cast<uint32_t>(value) + 1;
    fitness::keepBody(who, skill, value);
    return fitness::setBody(who, skill, value);
}

/* The game goes back to its own numbers after a while. */
void holdBodies() {
    for (const Who who : everyone) {
        for (const Skill skill : allSkills) {
            const uint32_t wanted = wantedBody(who, skill);
            if (wanted == 0 || wanted > fitness::mostBody + 1U) {
                continue;
            }
            const auto value = static_cast<int32_t>(wanted) - 1;
            const int32_t now = fitness::bodyOf(who, skill);
            if (now >= 0 && now != value) {
                fitness::setBody(who, skill, value);
            }
        }
    }
}

void leaveBodies() {
    forgetBodies();
    showHelp("Strength, stamina and focus are the game's again.");
}

Who chosen() {
    return static_cast<Who>(person);
}

/* What the game has now. */
void look() {
    const AppRecord record = AppRecord::of(chosen());
    const bool hasFifth = fitness::mostLevelOf(chosen(), Skill::Strength) > fitness::mostLevel;
    strengthNames[fitness::mostLevel] = hasFifth ? fifthLevel : nullptr;
    for (const Skill skill : allSkills) {
        const auto i = static_cast<int32_t>(skill);
        levels[i] = record ? record.level(skill) - 1 : 0;
        const int32_t body = fitness::bodyOf(chosen(), skill);
        bodies[i] = body >= 0 ? body : 0;
    }
    const int32_t bond = fitness::relationship();
    bondLevel = bond >= 0 ? bond : 0;
    const Profile now = fitness::profileOf(chosen());
    profile = now < Profile::Irredeemable ? static_cast<int32_t>(now) : 0;
}

void open(const Page & /*page*/) {
    look();
}

/* Says so when it did not work, and shows again what the game has. */
void finish(bool worked, const char *done) {
    showHelp(worked ? done : "The game does not have it now. Try again while you walk around.");
    look();
}

Task settling; /* the relationship */

bool changeBond(int32_t value) {
    settling.cancel();
    if (!fitness::changeRelationship(value)) {
        return fitness::setRelationship(value);
    }
    const bool wasOn = isMissionOn();
    settling = Scheduler::later({.frames = 10}, [value, wasOn] {
        if (wasOn || !isMissionOn()) { /* one that began since then is left alone */
            fitness::settleRelationship(value);
        }
    });
    return true;
}

/* For what is part of the save. Asks again when `value` is another one than at the first press. */
struct SecondPressFor {
    SecondPress press;
    int32_t asked = -1;

    bool confirms(int32_t value, const char *question) {
        if (value != asked) {
            press = {};
            asked = value;
        }
        return press.confirms(question);
    }
};

void applyBond() {
    static SecondPressFor second;
    char question[96];
    TextWriter(question).append("This changes the story and your save. Press again for ", bondLevel, "%.");
    if (!second.confirms(bondLevel, question)) {
        return;
    }
    const bool worked = changeBond(bondLevel);
    if (worked && keepsBond) {
        keptBond = bondLevel + 1;
        bondTries = 0;
    }
    showHelp(worked ? "Relationship changed. If the game does not show it, save and load that save."
                    : "The game does not let it change now. Try again later.");
    look();
}

void changeKeptBond() {
    keptBond = 0;
    bondTries = 0;
}

/* Without the flag, it would work against the missions. */
constexpr auto freezeNeeds = listOf<fitness::relationshipNeeds, menu::addresses::missionFlag>;

/* Until the freeze is back. */
bool isFreezePaused() {
    return isMissionOn() || (keepsBond && storyChecks > 0);
}

constexpr Pause freezePause = {.isOn = isFreezePaused,
                               .reason = "Paused for a mission or a loaded save. It comes back by itself about 20 seconds after it."};

/* For loader.log. */
void watchMissions() {
    static bool wasOn;
    static bool wasHeld;
    static int32_t lastBond = -1;
    const bool isOn = isMissionOn();
    const bool isHeld = fitness::isRelationshipHeld();
    const int32_t now = fitness::relationship();
    if (isOn == wasOn && isHeld == wasHeld && now == lastBond) {
        return;
    }
    char text[160];
    TextWriter(text).append("relationship: ", lastBond, " to ", now, isOn ? ", mission running" : ", no mission",
                            isHeld ? ", held by the story" : "", keepsBond ? ", freeze on" : ", freeze off");
    log(text);
    wasOn = isOn;
    wasHeld = isHeld;
    lastBond = now;
}

/* What a mission makes of it stays, also what comes with its end. */
bool isStorysTurn() {
    if (isMissionOn()) {
        storyChecks = checksAfter;
    } else if (storyChecks > 0 && --storyChecks == 0) {
        keptBond = 0;
    }
    return storyChecks > 0;
}

void holdBond(bool isPaused) {
    constexpr int32_t mostTries = 5; /* in a row: the game may not let it change */
    if (isPaused) {
        bondTries = 0;
        return;
    }
    const int32_t now = fitness::relationship();
    if (now >= 0 && keptBond == 0) {
        keptBond = now + 1;
        char text[96];
        TextWriter(text).append("The relationship is frozen at ", now, "%.");
        log(text);
    }
    const int32_t wanted = now >= 0 ? fitness::relationshipToKeep(keptBond - 1) : -1;
    if (wanted < 0) {
        bondTries = 0;
    } else if (bondTries < mostTries) {
        bondTries++;
        changeBond(wanted);
        log(bondTries < mostTries ? "relationship: the freeze puts it back"
                                  : "relationship: the game refuses, the freeze stops");
    }
}

void writeProfile(TextWriter &out) {
    const Profile now = fitness::profileOf(chosen());
    out.append(now == Profile::Unknown        ? "-"
               : now == Profile::Irredeemable ? "Irredeemable"
                                              : profileNames[static_cast<int32_t>(now)]);
}

Task profileChecks[fitness::people]; /* runs while the game may still be changing one */

Task profileMessages[fitness::people];

/* After some seconds, as this would take the place of what the game says itself. */
void sayProfile(Who who, Profile profile) {
    Task &saying = profileMessages[static_cast<int32_t>(who)];
    saying = Scheduler::later({.seconds = 4.0F}, [who, profile] {
        if (fitness::profileOf(who) != profile) {
            return;
        }
        char text[96];
        TextWriter(text).append(personNames[static_cast<int32_t>(who)], " now has the criminal profile ",
                                profileNames[static_cast<int32_t>(profile)], ".");
        showHelp(text);
    });
}

/* In the way of the game first, so that it shows it. What it did not do is written instead. */
bool putProfile(Who who, Profile wanted) {
    constexpr int32_t patience = 15; /* frames */
    const auto index = static_cast<int32_t>(who);
    Task &profileCheck = profileChecks[index];
    profileCheck.cancel();
    profileMessages[index].cancel();
    if (!fitness::changeProfile(who, wanted)) {
        return fitness::setProfile(who, wanted);
    }
    profileCheck = Scheduler::later({.frames = patience}, [who, wanted] {
        if (fitness::profileOf(who) != wanted &&
            (!fitness::setProfile(who, wanted) || fitness::profileOf(who) != wanted)) {
            log("criminal profile: the change failed");
            finish(false, "");
            return;
        }
        if (keepsProfile) {
            keptProfiles[static_cast<int32_t>(who)] = static_cast<uint32_t>(wanted) + 1;
        }
        look();
        sayProfile(who, wanted);
    });
    return static_cast<bool>(profileCheck) || fitness::setProfile(who, wanted);
}

void applyProfile() {
    static SecondPressFor second;
    const int32_t wanted = profile;
    char question[96];
    TextWriter(question).append("This changes your save. Press again to make ", personNames[person], " ",
                                profileNames[wanted], ".");
    if (!second.confirms((person * count(profileNames)) + wanted, question)) {
        return;
    }
    const bool worked = putProfile(chosen(), static_cast<Profile>(wanted));
    if (worked && !profileChecks[person] && keepsProfile) {
        keptProfiles[person] = static_cast<uint32_t>(wanted) + 1;
    }
    if (worked && profileChecks[person]) {
        look(); /* the game may say it itself, and else the menu does later */
    } else {
        finish(worked, "Criminal profile changed.");
    }
}

void changeKeptProfiles() {
    for (uint32_t &kept : keptProfiles) {
        kept = 0;
    }
}

/* Only ever makes it better: what the player earns stays. */
void holdProfiles() {
    for (const Who who : everyone) {
        if (profileChecks[static_cast<int32_t>(who)]) {
            continue;
        }
        uint32_t &kept = keptProfiles[static_cast<int32_t>(who)];
        const Profile now = fitness::profileOf(who);
        if (now == Profile::Unknown) {
            continue;
        }
        if (kept == 0) {
            kept = static_cast<uint32_t>(now) + 1;
        } else if (static_cast<uint32_t>(now) + 1 > kept) {
            fitness::setProfile(who, static_cast<Profile>(kept - 1));
        }
    }
}

template <Skill skill> void applyLevel() {
    finish(AppRecord::of(chosen()).setLevel(skill, levels[static_cast<int32_t>(skill)] + 1), "Level changed.");
}

template <Skill skill> void applyBody() {
    finish(putBody(chosen(), skill, bodies[static_cast<int32_t>(skill)]),
           keepsBody ? "Changed, and kept there." : "Changed, until the game changes it back.");
}

bool fillTimes(const AppRecord &record) {
    const bool strength = record.fillTime(Skill::Strength); /* the time depends on the level, so after a new one */
    const bool stamina = record.fillTime(Skill::Stamina);
    return strength && stamina;
}

void finishWeeks() {
    const AppRecord record = AppRecord::of(chosen());
    const bool strength = record.finishWeek(Skill::Strength);
    const bool stamina = record.finishWeek(Skill::Stamina);
    const bool isFilled = fillTimes(record);
    finish(strength && stamina, isFilled ? "This week's training is done, and the training time is full again."
                                         : "This week's training is done. The training time stayed as it was.");
}

void fillWindow() {
    finish(fillTimes(AppRecord::of(chosen())), "The training time is full again.");
}

template <Skill skill> void writeTime(TextWriter &out) {
    constexpr int32_t hour = 3600;
    const AppRecord record = AppRecord::of(chosen());
    if (record) {
        out.append((record.timeLeft(skill) + (hour / 2)) / hour, " of ", record.fullTime(skill) / hour, " h");
    } else {
        out.append("-");
    }
}

void prepareLevels() {
    constexpr const char *names[] = {"strength", "stamina", "focus"};
    const AppRecord record = AppRecord::of(chosen());
    char text[128];
    TextWriter out(text);
    out.append("Ready for the next level: ");
    int32_t ready = 0;
    bool isAtTop = static_cast<bool>(record);
    for (const Skill skill : allSkills) {
        isAtTop = isAtTop && record.level(skill) >= fitness::mostLevel;
        if (record.prepareLevel(skill)) {
            out.append(ready++ > 0 ? ", " : "", names[static_cast<int32_t>(skill)]);
        }
    }
    record.keepTrainingOpen();
    record.endBreaks();
    out.append(". Now train once.");
    finish(ready > 0 || isAtTop, isAtTop ? "All levels are at the top already." : text);
}

template <Skill skill> void writePoints(TextWriter &out) {
    const AppRecord record = AppRecord::of(chosen());
    if (record) {
        out.append(record.points(skill));
    } else {
        out.append("-");
    }
}

void maxOut() {
    static SecondPress second;
    if (!second.confirms("This changes your save and cannot be undone. Press again to max out both.")) {
        return;
    }
    bool worked = true;
    for (const Who who : everyone) {
        const AppRecord record = AppRecord::of(who);
        for (const Skill skill : allSkills) {
            const bool isThere = record.level(skill) >= fitness::mostLevel; /* a fifth one stays */
            worked = (isThere || record.setLevel(skill, fitness::mostLevel)) && worked;
            worked = putBody(who, skill, fitness::mostBody) && worked;
        }
    }
    finish(worked, "Lucia and Jason are at their best.");
}

template <Skill skill> void writeWeeks(TextWriter &out) {
    const AppRecord record = AppRecord::of(chosen());
    if (record) {
        out.append(record.weeks(skill), " of ", fitness::weeksPerLevel);
    } else {
        out.append("-");
    }
}

/* Of both, as the one who is not played keeps what they had. */
template <Need need> void writeLeft(TextWriter &out) {
    for (const Who who : everyone) {
        const int32_t left = AppRecord::of(who).left(need);
        out.append(who == Who::Lucia ? "" : ", ", personNames[static_cast<int32_t>(who)], " ");
        if (left >= 0) {
            out.append(left, "%");
        } else {
            out.append("-");
        }
    }
}

void fillNeeds() {
    for (const Who who : everyone) {
        const AppRecord record = AppRecord::of(who);
        if (isNeverHungry) {
            record.fill(Need::Food);
        }
        if (isNeverTired) {
            record.fill(Need::Sleep);
        }
    }
}

void frame() {
    constexpr uint32_t often = 30; /* frames */
    if (!isEvery(often)) {
        return;
    }
    if (keepsBody) {
        holdBodies();
    }
    if (loadChecks > 0) {
        if (--loadChecks == 0) {
            changeKeptProfiles(); /* also one that was chosen meanwhile */
        }
    } else if (keepsProfile) {
        holdProfiles();
    }
    if (areKnown(needs<freezeNeeds>)) {
        const bool isPaused = isStorysTurn(); /* also counts while the freeze is off */
        if (keepsBond) {
            watchMissions();
            holdBond(isPaused);
        }
    }
    if (isNeverHungry || isNeverTired) {
        fillNeeds();
    }
    if (!keepsTraining && !hasNoBreaks) {
        return;
    }
    for (const Who who : everyone) {
        const AppRecord record = AppRecord::of(who);
        if (keepsTraining) {
            record.keepTrainingOpen();
        }
        if (hasNoBreaks) {
            record.endBreaks();
        }
    }
}

constexpr Setting settings[] = {
    {"fitness_person", person, personNames, 0},
    {"fitness_keeps_training", keepsTraining, false},
    {"fitness_no_breaks", hasNoBreaks, false},
    {"fitness_keeps_body", keepsBody, true},
    {"fitness_keeps_profile", keepsProfile, false},
    {"fitness_keeps_relationship", keepsBond, false},
    {"fitness_never_hungry", isNeverHungry, false},
    {"fitness_never_tired", isNeverTired, false},
};

constexpr auto allNeeds = listOf<fitness::appNeeds, fitness::bodyNeeds>;

/* On each of the pages, as all of them are about one person. */
constexpr Item personRow = Choice("Person", person, personNames).icon(icons::person).about("Whom the rows below are for.").onChange(look);

constexpr Item appItems[] = {
    personRow,
    Section("Levels"),
    Choice("Strength level", levels[0], strengthNames)
        .withoutPosition()
        .about("Press Cross to use it. Lucia has a fifth level, which the story gives in chapter 4.")
        .onConfirm(applyLevel<Skill::Strength>)
        .needs(needs<fitness::appNeeds>),
    Choice("Stamina level", levels[1], levelNames)
        .withoutPosition()
        .about("The app calls it cardio. Press Cross to use it.")
        .onConfirm(applyLevel<Skill::Stamina>)
        .needs(needs<fitness::appNeeds>),
    Choice("Focus level", levels[2], levelNames)
        .withoutPosition()
        .about("Press Cross to use it.")
        .onConfirm(applyLevel<Skill::Focus>)
        .needs(needs<fitness::appNeeds>),
    Section("Training"),
    Info("Strength weeks done", writeWeeks<Skill::Strength>).needs(needs<fitness::appNeeds>),
    Info("Stamina weeks done", writeWeeks<Skill::Stamina>).needs(needs<fitness::appNeeds>),
    Info("Strength time left", writeTime<Skill::Strength>).needs(needs<fitness::appNeeds>),
    Info("Stamina time left", writeTime<Skill::Stamina>).needs(needs<fitness::appNeeds>),
    Info("Focus points", writePoints<Skill::Focus>).needs(needs<fitness::appNeeds>),
    Action("Next training levels up", prepareLevels)
        .about("Gives the points for the next level. Then do a workout, or something for focus, and the game raises it.")
        .needs(needs<fitness::appNeeds>),
    Action("Finish this week's training", finishWeeks)
        .about("Counts a full week of strength and stamina, and fills the training time. The third one raises the level.")
        .needs(needs<fitness::appNeeds>),
    Action("Fill the training time", fillWindow)
        .about("All the time again in which the next strength and stamina training counts.")
        .needs(needs<fitness::appNeeds>),
    Toggle("Keep the training time open", keepsTraining)
        .about("The time to train again does not run out, for both.")
        .needs(needs<fitness::appNeeds>),
    Toggle("No break between trainings", hasNoBreaks).about("For both.").needs(needs<fitness::appNeeds>),
};
constexpr Page appPage = {.title = "Fitness app", .items = appItems, .opened = open, .hasFixedRows = true};

constexpr Item bodyItems[] = {
    personRow,
    Section("What the body can do now"),
    Toggle("Keep what I set", keepsBody)
        .about("Holds the rows below where you put them, until the next loading screen. The game changes them back otherwise.")
        .needs(needs<fitness::bodyNeeds>),
    Number("Strength", bodies[0], percent, "%")
        .about("Press Cross to use it.")
        .onConfirm(applyBody<Skill::Strength>)
        .needs(needs<fitness::bodyNeeds>),
    Number("Stamina", bodies[1], percent, "%")
        .about("Press Cross to use it.")
        .onConfirm(applyBody<Skill::Stamina>)
        .needs(needs<fitness::bodyNeeds>),
    Number("Focus", bodies[2], percent, "%")
        .about("Press Cross to use it.")
        .onConfirm(applyBody<Skill::Focus>)
        .needs(needs<fitness::bodyNeeds>),
    Action("Leave them to the game again", leaveBodies).about("For both. Forgets what you set.").needs(needs<fitness::bodyNeeds>),
};
constexpr Page bodyPage = {.title = "Strength, stamina and focus", .items = bodyItems, .opened = open, .hasFixedRows = true};

constexpr Item items[] = {
    Action("Max out Lucia and Jason", maxOut)
        .icon(icons::star)
        .about("Fitness levels to 4, and strength, stamina and focus to 100. Press Cross twice to use it.")
        .needs(needs<allNeeds>),
    Section("Together"),
    Number("Relationship", bondLevel, percent, "%")
        .icon(icons::heart)
        .about("Press Cross twice to use it. It is part of the story, and of your save.")
        .onConfirm(applyBond)
        .needs(needs<fitness::relationshipNeeds>),
    Toggle("Freeze the relationship", keepsBond)
        .icon(icons::lock)
        .about("It goes neither up nor down. Missions pause it and can change it, and then it stays at that.")
        .onChange(changeKeptBond)
        .pausedWhile(freezePause)
        .needs(needs<freezeNeeds>),
    Section("Criminal profile"),
    personRow,
    Info("Now", writeProfile).needs(needs<fitness::relationshipNeeds>),
    Choice("Criminal profile", profile, profileNames)
        .withoutPosition()
        .about("Press Cross twice to use it. It is part of your save. Crimes still change it. Undoes Irredeemable too.")
        .onConfirm(applyProfile)
        .needs(needs<fitness::relationshipNeeds>),
    Toggle("Lock the criminal profile", keepsProfile)
        .icon(icons::lock)
        .about("Crimes do not make it worse, for both. About 20 seconds after loading, it holds what that save has.")
        .onChange(changeKeptProfiles)
        .needs(needs<fitness::relationshipNeeds>),
    Section("Food and sleep"), /* from OpenLeonidaMenu */
    Info("How full they are", writeLeft<Need::Food>)
        .about("What is left of the last meal. At 0% the game makes them hungry, and health comes back slower.")
        .needs(needs<fitness::appNeeds>),
    Info("How rested they are", writeLeft<Need::Sleep>)
        .about("What is left of the last sleep. At 0% the game makes them tired, and stamina comes back slower.")
        .needs(needs<fitness::appNeeds>),
    Toggle("Never hungry", isNeverHungry)
        .about("As if Lucia and Jason had just eaten, all the time.")
        .needs(needs<fitness::appNeeds>),
    Toggle("Never tired", isNeverTired)
        .about("As if Lucia and Jason had just slept, all the time.")
        .needs(needs<fitness::appNeeds>),
    Section("Fitness"),
    Submenu("Fitness app", appPage).icon(icons::dumbbell).about("The levels of strength, stamina and focus, and the training of the week."),
    Submenu("Strength, stamina and focus", bodyPage).icon(icons::bolt).about("What the body can do now, whatever the levels are."),
};

/* The next save has its own. */
void forgetSave() {
    changeKeptBond();
    changeKeptProfiles();
    forgetBodies();
}

/* What still waits was meant for the save that was played. */
constexpr Events events = {
    .playStarted = [] { storyChecks = loadChecks = checksAfter; }, /* the save may still be settling */
    .playEnded =
        [] {
            settling.cancel();
            for (int32_t i = 0; i < fitness::people; i++) {
                profileChecks[i].cancel();
                profileMessages[i].cancel();
            }
            forgetSave();
        },
};

} // namespace

void forgetBodies() {
    for (uint32_t &wanted : wantedBodies) {
        wanted = 0;
    }
}

const Feature fitnessFeature = {.settings = settings, .init = forgetSave, .frame = frame, .events = &events,
                                .clear = forgetBodies}; /* numbers that would be written over those of the save */

const Page fitnessPage = {.title = "Fitness and relationship", .items = items, .opened = open, .hasFixedRows = true};
