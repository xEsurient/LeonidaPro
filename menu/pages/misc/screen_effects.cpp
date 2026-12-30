#include "misc/screen_effects.hpp"

#include "common/common.hpp"
#include "common/picture_change.hpp"

using namespace ol;

namespace {

/* The game's own names, one after another, with a space for each underscore. As one text they take the least memory. */

constexpr char playerNames[] =
    "Consume CokeBad\0" "Consume CokeGood\0" "Consume Weed\0" "Drug Mandy ComeDown\0" "Drug Mandy ComingDown\0"
    "Drug Mandy ComingUp\0" "Drug Mandy FeelingIt\0" "Drug Mandy FirstTingle\0" "Drug Mandy LoosingTheFeeling\0"
    "Drug Mandy Spangled\0" "heartbeat\0" "heartbeat anim\0" "hell2TripWorld\0" "hellTrip\0"
    "hellTrip animated\0" "hellTrip2 animated\0" "hellTrip2 postFX\0" "LOGtrip\0" "LOGtrip End\0"
    "MKU breathe\0" "MKU breatheDOF\0" "MKU drugtrip\0" "MKU drugtrip animated\0" "MKU drugtrip intro\0"
    "MKU drugtripClean\0" "MKU drugtripDirty\0" "MKU drugtripRedroom\0" "Player Adrenaline\0" "Player Buff\0"
    "Player BulletTime\0" "Player DrugsCocaineBump\0" "Player DrugTripTest\0" "Player DrunkLevelUp\0"
    "Player FoMo\0" "Player HealthAdrenalinShot\0" "Player HealthHit\0" "Player HealthImpact\0"
    "Player HealthLow\0" "Player HealthLowCritical\0" "Player Irredeemable\0" "Player MeleeDodge\0"
    "Player PedKill\0" "Player Rampage\0" "Player RampageIntro\0" "Player StaminaDepleted\0";

constexpr char photoNames[] =
    "PhotoMode FilterSpecial05\0" "PhotoMode FilterSpecial06\0" "PhotoMode FilterSpecial07\0"
    "PhotoMode FilterSpecial08\0" "PhotoMode FilterSpecial09\0" "PhotoMode FilterSpecial10\0"
    "PhotoMode TransformMirrorX\0";

constexpr char cheatNames[] =
    "Cheat Code 00\0" "Cheat Code 01\0" "Cheat Code 02\0" "Cheat Code 03\0" "Cheat Code 04\0" "Cheat Code 05\0"
    "Cheat Code 05 anim\0" "Cheat Code 07\0" "Cheat Code 08\0" "Cheat Code 09\0" "Cheat Code 10\0"
    "Cheat Code 10 anim\0" "Cheat Code 11\0" "Cheat Code 12\0" "Cheat Code 13\0" "Cheat Code 15\0";

constexpr char missionNames[] =
    "ArcadeGame BFYB Base\0" "ArcadeGame SideScroller Base\0" "ArcadeGame SideScroller Super\0"
    "ArcadeShooter Base\0" "ArcadeShooter SlowMo\0" "Game MeditationDistractionBase\0"
    "Game MeditationDistractionLoss\0" "Game MeditationEndFail\0" "Game MeditationEndSuccess\0"
    "Mission BilFinale SpecialFocus\0" "Mission BilFun ClubDrugs\0" "Mission BilFun LightAnims\0"
    "Mission BilHouseAtt Concussion\0" "Mission IEHauntedWarehouse Poss\0"
    "Mission IEUFOAbductionDamageFireRoom\0" "Mission IEUFOAbductionDamageRadiationRoom\0"
    "Mission IEUFOAbductionMilk\0" "Mission MisterMangrove\0" "Mission MisterMangrove Fly\0"
    "Mission MoneyEscort Molly\0" "Mission RusWheel EscapePulse\0" "Mission RusWheel JasonInjured\0"
    "MissionFlashback\0" "MissionSlowdownClarity\0" "MissionSlowdownPulse\0" "PartyMode 01\0" "RacePulse\0";

constexpr char lensNames[] =
    "CamViewfinderClarity\0" "droneCamBase\0" "Equipment BugCamLens\0" "Equipment CCTVLens\0"
    "Equipment DroneHit\0" "Equipment DroneLens\0" "Equipment ScopeBinoculars\0" "Equipment ScopeSniper\0"
    "EquipmentBorescope\0" "EquipmentNightVision\0" "HintCamHighlight\0" "Overlay ArcadeCabinetCRT\0"
    "Overlay DoorPeepHole\0" "Overlay DroneDesat\0" "Overlay Telescope\0" "Vehicle FuelBoost\0"
    "Vehicle FuelBoostIntro\0" "Vehicle NitrousBoost\0" "Weapon Taser\0";

constexpr char sceneNames[] =
    "Mode HiContrast\0" "Mode OutofBounds\0" "Respawn Pulse\0" "Respawn TempBad\0" "Respawn TempGood\0"
    "Respawn TempNeutral\0" "RespawnEstablisher\0" "RespawnEstablisherBad\0" "RespawnEstablisherGood\0"
    "Switch Pulse\0" "Switch Skycam LessClouds\0" "Switch Skycam Loop\0" "Transition BustedWastedBW\0"
    "Transition BustedWastedIntro\0" "Transition KillCam\0" "Transition RaceOutroCam\0" "Transition WBF Base\0"
    "Transition WBF Pulse\0" "Dense fog\0" "Dust\0" "ExConDisc GhostHotel\0" "ExConDrugs CircleHell Base\0"
    "ExConPuzzle Malibu\0" "Haze\0" "Heavy haze\0" "hell2Trip\0" "Mist\0" "Pitch black\0" "Sea fog\0" "Smog\0"
    "SuperjumpTrip new\0";

struct EffectGroup {
    const char *title;
    List<const char> names;
};

/* Without the zero that ends the text itself. */
template <int32_t size> constexpr List<const char> namesIn(const char (&text)[size]) {
    return {text, size - 1};
}

constexpr EffectGroup groups[] = {
    {.title = "Player", .names = namesIn(playerNames)},
    {.title = "Photo filters", .names = namesIn(photoNames)},
    {.title = "Cheats", .names = namesIn(cheatNames)},
    {.title = "Missions and games", .names = namesIn(missionNames)},
    {.title = "Lenses and boosts", .names = namesIn(lensNames)},
    {.title = "Scenes and weather", .names = namesIn(sceneNames)},
};

constexpr int32_t countIn(const EffectGroup &group) {
    int32_t found = 0;
    for (const char letter : group.names) {
        found += letter == '\0' ? 1 : 0;
    }
    return found;
}

constexpr int32_t largestGroup() {
    int32_t most = 0;
    for (const EffectGroup &group : groups) {
        most = countIn(group) > most ? countIn(group) : most;
    }
    return most;
}

/* --- What is shown --------------------------------------------------------------------------- */

constexpr uint32_t none = 0;
constexpr IntRange strengthRange = {.min = 10, .max = 100, .step = 10, .initial = 100};

uint32_t chosen;
const char *chosenName;
int32_t strength;

uint32_t shown;
int32_t shownStrength;

/* The game shows one at a time, also for its missions, so ours waits for their end. */
void frame() {
    const uint32_t wanted = isMissionOn() ? none : chosen;
    if (wanted == shown && (wanted == none || strength == shownStrength)) {
        return;
    }
    if (wanted == none) {
        menu::natives::screenEffectClear.call();
    } else {
        menu::natives::screenEffect.call(wanted);
        menu::natives::screenEffectStrength.call(static_cast<float>(strength) / 100.0F);
    }
    shown = wanted;
    shownStrength = strength;
}

/* --- The pages ------------------------------------------------------------------------------- */

uint32_t effectNamed(const char *name) {
    char full[64] = {};
    for (size_t i = 0; name[i] != '\0' && i < sizeof full - 1; i++) {
        full[i] = name[i] == ' ' ? '_' : name[i];
    }
    return textKeyOf(full);
}

/* The game skips some of its changes. */
bool isSwitchedOff(uint32_t effect) {
    constexpr uintptr_t flagsField = 0x48;
    constexpr uint32_t off = 0x40;
    const PictureChange *const change = findPictureChange(effect);
    return change && (memory::read<uint32_t>(reinterpret_cast<uintptr_t>(change) + flagsField) & off) != 0;
}

constexpr auto effectNeeds =
    listOf<menu::natives::screenEffect, menu::natives::screenEffectClear, menu::natives::screenEffectStrength>;

void choose(const CatalogEntry &entry) {
    chosen = static_cast<uint32_t>(entry.id);
    chosenName = entry.name;
    if (isMissionOn()) {
        showHelp("It appears after the mission.");
    }
}

extern Page groupPages[count(groups)];

/* One group is open at a time, so all of them share the entries. */
void openGroup(const Page &page) {
    static CatalogEntry entries[largestGroup()];
    static CatalogGroup group;
    static Catalog catalog;
    const auto index = static_cast<int32_t>(&page - groupPages);
    int32_t used = 0;
    const char *name = groups[index].names.begin();
    while (name != groups[index].names.end()) {
        const uint32_t effect = effectNamed(name);
        if (!isSwitchedOff(effect)) {
            entries[used++] = {.name = name, .id = effect};
        }
        while (*name++ != '\0') {
        }
    }
    group = {.name = page.title, .entries = {entries, used}};
    catalog = {.groups = {&group, 1}, .choose = choose, .needs = needs<effectNeeds>};
    catalog.openGroup(groupPages[index], 0);
}

constexpr Page groupPage(int32_t index) {
    return {.title = groups[index].title, .opened = openGroup, .keepsRows = true};
}

Page groupPages[] = {groupPage(0), groupPage(1), groupPage(2), groupPage(3), groupPage(4), groupPage(5)};

void writeChosen(TextWriter &out) {
    out.append(chosen == none ? "None" : chosenName);
}

constexpr Item groupRow(int32_t index) {
    return Submenu(groups[index].title, groupPages[index]);
}

constexpr Setting settings[] = {{"screen_effect_strength", strength, strengthRange}};

constexpr Item items[] = {
    Info("Shown", writeChosen).about("One at a time. It pauses during missions, and a load ends it."),
    Action("No screen effect", stopScreenEffect).icon(icons::cross).needs(needs<effectNeeds>),
    Number("Strength", strength, strengthRange, "%").needs(needs<effectNeeds>),
    Section("The game's own names. Some of them do nothing."),
    groupRow(0),
    groupRow(1),
    groupRow(2),
    groupRow(3),
    groupRow(4),
    groupRow(5),
};

/* After a death the game has taken it away, so it is shown anew. */
constexpr Events events = {.playEnded = stopScreenEffect, .playerRevived = [] { shown = none; }};

} // namespace

void stopScreenEffect() {
    chosen = none;
}

const Feature screenEffectsFeature = {.settings = settings, .frame = frame, .events = &events, .stop = stopScreenEffect};

const Page screenEffectsPage = {.title = "Screen effects", .items = items};
