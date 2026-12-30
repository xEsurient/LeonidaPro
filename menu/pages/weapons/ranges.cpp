#include "weapons/ranges.hpp"

#include "common/second_press.hpp"

using namespace ol;

namespace ranges {

namespace {

constexpr uint32_t griffin = 0x7267abb1;
constexpr uint32_t rodgers = 0xa510dffc;

struct Course {
    uint32_t place;
    uint32_t id;
    Level first; /* the three courses that start with the second level have no round for beginners */
    Level last;
};

constexpr Course courses[] = {
    {griffin, 0x2da06564, Level::Beginner, Level::Advanced},     {griffin, 0x9d80e001, Level::Intermediate, Level::Master},
    {griffin, 0x00167f88, Level::Beginner, Level::Advanced},     {griffin, 0xe93f1518, Level::Beginner, Level::Advanced},
    {griffin, 0xd7e7a910, Level::Intermediate, Level::Master},   {griffin, 0x29e41e4c, Level::Intermediate, Level::Master},
    {rodgers, 0x646a68fc, Level::Beginner, Level::Master},       {rodgers, 0x4f07285c, Level::Beginner, Level::Master},
    {rodgers, 0x39c71eea, Level::Beginner, Level::Master},       {rodgers, 0xc74f6967, Level::Beginner, Level::Master},
    {rodgers, 0xab5f3da1, Level::Beginner, Level::Master},       {rodgers, 0x8e14fb43, Level::Beginner, Level::Master},
};
constexpr auto courseCount = static_cast<int32_t>(sizeof courses / sizeof *courses);

constexpr int32_t levels = 4;
constexpr uint32_t levelIds[levels] = {0x51af2b7e, 0xf2be5437, 0x0b71a8a7, 0xf21da8b2};
constexpr const char *levelNames[levels] = {"Beginner", "Intermediate", "Advanced", "Master"};

constexpr uint32_t goldStat = 0x3568f5fe;
constexpr uint32_t medalStat = 0x88b7a27f;
constexpr uint32_t playedStat = 0x6fb7dc51;
constexpr uint32_t bestTimeStat = 0x28c2ae44; /* milliseconds, or points at Rodgers Ranch. 0 for none */

int32_t statistic(uint32_t stat, uint32_t level, uint32_t course) {
    constexpr uint32_t endOfName = 0xffffffff;
    const uint32_t name[] = {stat, level, course, endOfName};
    int32_t value = 0;
    const bool isThere = areKnown(needs<rangeNeeds>) && (menu::natives::statGet.call<uint32_t>(&name, &value) & 1U) != 0;
    return isThere ? value : -1;
}

constexpr bool isRound(const Round &round) {
    const Course &course = courses[round.course];
    return round.level >= course.first && round.level <= course.last;
}

/* Every course at one level, then the next level: the game has a goal for masters in a row. */
constexpr int32_t places = courseCount * levels;
constexpr Round roundAt(int32_t at) {
    return {.course = at % courseCount, .level = static_cast<Level>(at / courseCount)};
}

constexpr int32_t countRounds() {
    int32_t count = 0;
    for (int32_t i = 0; i < places; i++) {
        count += isRound(roundAt(i)) ? 1 : 0;
    }
    return count;
}
static_assert(countRounds() == allRounds, "the game counts to 42");

uint32_t levelIdOf(const Round &round) {
    return levelIds[static_cast<int32_t>(round.level)];
}

/* --- What the map shows ------------------------------------------------------------------------- */

/* The map and the start of a round do not read the statistics. The game has a group of flags for each course, and
 * gold shows when a round has all four. */
constexpr uint32_t flagGroups[courseCount] = {0x221f58b9, 0x757835cd, 0xe4621753, 0xd18158f7, 0x7dd2739b, 0xb4f50292,
                                              0x29599ac6, 0xeafc3832, 0x04568609, 0x497a0275, 0xb3583c6e, 0x63acff42};
constexpr uint32_t goldFlags[] = {0x5bf7f75e, 0x9d6d8fb4, 0xc9640383, 0x8e75a817}; /* finished, bronze, silver, gold */

constexpr Handle roundIds[courseCount][levels] = {
    {{0x46655bf065a0a0f1, 0xf1d9ed59122f828b}, {0x4de95c6ee4ebc3e6, 0x4bc10900f2d2e88c}, {0x4d764b5f02b8065c, 0xd5a0beb90da6739e}, {}},
    {{}, {0x49d04692d22acc51, 0x666af2276938908f}, {0x495c635f569d8814, 0x18e20207a8fffd85}, {0x49a786a6d6f72ffa, 0xe8caeb5f2079d7b2}},
    {{0x4e92b2e8237b9f6b, 0xe3f4e023e27939a9}, {0x43b612151fd42239, 0x8453f4ded707ce9a}, {0x410cedb7b3343c76, 0x22da13f06a4fa386}, {}},
    {{0x4bfe49d40efa7339, 0x17b9609df3b5bc98}, {0x426a8f647953d140, 0xb0ca855d05326385}, {0x42ba7568e38b4835, 0x7fb91b7085a54fb4}, {}},
    {{}, {0x4ccadc076e6a2f22, 0xdd7c3af090f66aba}, {0x4bf057916c9e7cda, 0x8e2bcb245466e382}, {0x499503e4e3cfe978, 0x5ea44c8d5ad6f4a8}},
    {{}, {0x4983f4788430d034, 0xfc4a8bb5515d7699}, {0x42f4d0f6cb315bfa, 0x00b18b0e5e857584}, {0x4fc9ca497adacd04, 0x3dfe8fedd6d063a3}},
    {{0x11d95810776cd143, 0x5b240cb17073bb85}, {0x11d99d1ba546ea27, 0xcaecc201a14b31ad}, {0x11d9aa9ae2fdf4c9, 0x5b240cb170734a9c}, {0x11d9992d36a9cafe, 0x5b240cb170737b86}},
    {{0x11d96e1d22c2de19, 0xcaecc201a14bc89a}, {0x11d9f227dec5d0d1, 0xc42ff62f550f29a3}, {0x11da7ee38b1d00e1, 0xcaecc201a14bf0aa}, {0x11da7f6faaff6d3f, 0xc42ff62f550f449d}},
    {{0x12468ba663c09802, 0xcaecc201a14bcebe}, {0x11d9992a0a5dc1ee, 0xcaecc201a14b8f9a}, {0x11d9992b77bd95ca, 0xcaecc201a14b8f9a}, {0x11d9992f7ac60cf8, 0xcaecc201a14b8f9a}},
    {{0x11d962fc271a4c1d, 0xcaecc201a14bc988}, {0x11d9992d98c9cdb0, 0x5b240cb170737b86}, {0x11da7a28ad422933, 0xcaecc201a14b4db6}, {0x11da7abed38713ce, 0xcaecc201a14b208c}},
    {{0x1208d3471b146002, 0xcaecc201a14b1383}, {0x11d9988e18241037, 0xcaecc201a14b4196}, {0x11da70a55fa8c704, 0xc42ff62f550ffe90}, {0x11da70a5e1f61abb, 0xc42ff62f550ffe90}},
    {{0x11d96c7ecf813d4f, 0xc3eac201a14b56a2}, {0x11d997927aef58f5, 0xc3eac201a14b6891}, {0x11da7ad71fb7a983, 0xcaecc201a14be899}, {0x11da7ae7af32c41d, 0xcaecc201a14be899}},
};

/* Whether the map shows gold. Also makes it do so when `sets`. */
bool isShown(const Round &round, bool sets) {
    const uint32_t group = flagGroups[round.course];
    const Handle &id = roundIds[round.course][static_cast<int32_t>(round.level)];
    bool hasAll = true;
    for (const uint32_t flag : goldFlags) {
        if (sets && !menu::natives::contentHasFlag.call<bool>(group, id, flag)) {
            menu::natives::contentAddFlag.call(group, id, flag);
        }
        hasAll = menu::natives::contentHasFlag.call<bool>(group, id, flag) && hasAll;
    }
    return hasAll;
}

bool isGold(const Round &round) {
    constexpr int32_t gold = 4;
    const int32_t medal = statistic(medalStat, levelIdOf(round), courses[round.course].id);
    return medal >= 0 && (medal & 0xff) == gold; /* the rest of the number is something else */
}

/* A round that was really won always has a time. */
bool hasNoTime(const Round &round) {
    const uint32_t course = courses[round.course].id;
    const int32_t best = statistic(bestTimeStat, levelIdOf(round), course);
    return best == 0 || (best < 0 && statistic(playedStat, levelIdOf(round), course) <= 0);
}

} // namespace

const char *const courseNames[] = {"Griffin: 3-Point",       "Griffin: Compound",
                                   "Griffin: Hook",          "Griffin: Loop",
                                   "Griffin: Maze",          "Griffin: Villa",
                                   "Rodgers Ranch: Alien",   "Rodgers Ranch: Cops & Robbers",
                                   "Rodgers Ranch: Hunting", "Rodgers Ranch: Market",
                                   "Rodgers Ranch: Saloon",  "Rodgers Ranch: Zombie",
                                   nullptr};
static_assert(sizeof courseNames / sizeof *courseNames == courseCount + 1, "one name for each course");

int32_t roundsOf(int32_t course) {
    return course < 0 ? allRounds : static_cast<int32_t>(courses[course].last) - static_cast<int32_t>(courses[course].first) + 1;
}

int32_t goldsOf(int32_t course) {
    if (course >= 0) {
        return statistic(goldStat, 0, courses[course].id);
    }
    const int32_t one = statistic(goldStat, 0, griffin);
    const int32_t other = statistic(goldStat, 0, rodgers);
    return one < 0 || other < 0 ? -1 : one + other;
}

constinit Winner Winner::winner;

void Winner::start(int32_t course, int32_t most) {
    repairs_ = false;
    begin(course, most);
}

void Winner::repair() {
    repairs_ = true;
    begin(-1, allRounds);
}

void Winner::begin(int32_t course, int32_t most) {
    course_ = course;
    most_ = most;
    won_ = at_ = 0;
    step_ = Step::Choose;
    task_ = Scheduler::every({.frames = 6}, [] { winner.step(); });
}

void Winner::stop(const char *why) {
    static char text[192];
    task_.cancel();
    showHelp(TextWriter(text)
                 .append(why, repairs_ ? " Medals repaired: " : " New gold medals: ", won_, ".")
                 .append(won_ > 0 ? " Now save your game and load that save: locked rounds open then." : "")
                 .text());
}

void Winner::step() {
    if (step_ == Step::Choose) {
        choose();
    } else if (step_ == Step::Finish) {
        constexpr int32_t gold = 4;
        constexpr int32_t slowTime = 90'000; /* so that players can still beat it */
        constexpr int32_t noTime = 0;        /* keeps the record */
        constexpr int32_t fewPoints = 1;
        if (courses[round_.course].place == rodgers) { /* the best result there is one of points, and more is better */
            menu::natives::rangeFinishPoints.call(gold, fewPoints);
        } else {
            menu::natives::rangeFinish.call(gold, hasNoTime(round_) ? slowTime : noTime);
        }
        step_ = Step::Check;
    } else {
        check();
    }
}

bool Winner::isNext(const Round &round) const {
    if (!isRound(round) || (course_ >= 0 && round.course != course_)) {
        return false;
    }
    if (isGold(round)) {
        return !isShown(round, false) || (repairs_ && hasNoTime(round));
    }
    return !repairs_;
}

void Winner::choose() {
    while (at_ < places && !isNext(roundAt(at_))) {
        at_++;
    }
    if (at_ >= places) {
        stop("Nothing is left here.");
        return;
    }
    round_ = roundAt(at_++);
    before_ = goldsOf(round_.course);
    if (isGold(round_) && !hasNoTime(round_)) { /* only the map does not know */
        step_ = Step::Check;
        return;
    }
    const Course &course = courses[round_.course];
    menu::natives::rangeUnlock.call(course.place, course.id, levelIdOf(round_));
    menu::natives::rangeBegin.call(course.place, course.id, levelIdOf(round_));
    step_ = Step::Finish;
}

void Winner::check() {
    const int32_t now = goldsOf(round_.course);
    const bool isWon = isGold(round_) || now > before_;
    const bool shows = isShown(round_, isWon);
    char text[176];
    TextWriter(text).append("range: ", courseNames[round_.course], ", ", levelNames[static_cast<int32_t>(round_.level)],
                            ": gold ", before_, " to ", now, isWon ? ", won" : ", NOT WON",
                            shows ? ", on the map" : ", NOT ON THE MAP", ", best ",
                            statistic(bestTimeStat, levelIdOf(round_), courses[round_.course].id));
    log(text);
    step_ = Step::Choose;
    if (!isWon) {
        stop("The game did not count it, so this stops here.");
    } else if (!shows) {
        stop("The game counts it, but does not show it. Open this course once, leave it, then try again.");
    } else if (++won_ >= most_) {
        stop("Done.");
    }
}

namespace {

/* --- The page ---------------------------------------------------------------------------------- */

int32_t chosenCourse;

void writeGolds(TextWriter &out, int32_t course) {
    const int32_t golds = goldsOf(course);
    if (golds < 0) {
        out.append("-");
    } else {
        out.append(golds, " of ", roundsOf(course));
    }
}

/* A press while it runs only stops it. */
bool isReady() {
    if (Winner::one().isOn()) {
        Winner::one().stop("Stopped.");
        return false;
    }
    if (goldsOf(-1) < 0) {
        showHelp("The game does not count medals now. Try again when your save is loaded.");
        return false;
    }
    return true;
}

/* Asks again when another course is chosen than at the first press. */
template <int32_t most> void winHere() {
    static SecondPress second;
    static int32_t asked;
    if (chosenCourse != asked) {
        second = {};
        asked = chosenCourse;
    }
    char question[128];
    TextWriter(question).append("This cannot be undone. Press again for ", most == 1 ? "one gold" : "all gold", " at ",
                                courseNames[chosenCourse], ".");
    if ((Winner::one().isOn() || second.confirms(question)) && isReady()) {
        Winner::one().start(chosenCourse, most);
    }
}

void winAll() {
    static SecondPress second;
    if (Winner::one().isOn() || second.confirms("This cannot be undone. Press again for gold everywhere.")) {
        if (isReady()) {
            Winner::one().start(-1, allRounds);
        }
    }
}

void repairAll() {
    if (isReady()) {
        Winner::one().repair();
    }
}

constexpr Item items[] = {
    Section("Save your game in another slot first"),
    Info("Gold medals", [](TextWriter &out) { writeGolds(out, -1); }).needs(needs<rangeNeeds>),
    Choice("Course", chosenCourse, courseNames),
    Info("Gold at this course", [](TextWriter &out) { writeGolds(out, chosenCourse); }).needs(needs<rangeNeeds>),
    Action("Win one gold here", winHere<1>)
        .about("Save your game afterwards and load that save, which opens locked rounds. Not while a round is running.")
        .needs(needs<rangeWinNeeds>),
    Action("Win all gold here", winHere<allRounds>)
        .about("Every level of this course. Also unlocks them.")
        .needs(needs<rangeWinNeeds>),
    Action("Win every gold medal", winAll)
        .about("Both ranges, about 25 seconds. Press again to stop. May give trophies.")
        .needs(needs<rangeWinNeeds>),
    Action("Repair medals that do not show", repairAll)
        .about("For gold from this menu before version 1.31 that the map does not show. Then save your game and load that save.")
        .needs(needs<rangeWinNeeds>),
};

} // namespace

} // namespace ranges

const Page rangesPage = {.title = "Shooting ranges", .items = ranges::items, .hasFixedRows = true};

/* The next save must not get the medals. */
constexpr Events rangesEvents = {.playEnded = [] { ranges::Winner::one().cancel(); }};

const Feature rangesFeature = {.init = [] { ranges::chosenCourse = 0; }, .events = &rangesEvents, .stop = rangesEvents.playEnded};
