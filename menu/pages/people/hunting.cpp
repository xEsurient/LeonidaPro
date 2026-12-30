#include "people/hunting.hpp"

#include "common/common.hpp"
#include "teleport/teleport.hpp"

using namespace ol;

namespace {

/* The game's names for how an animal looks. They come from its own table, which says for each carcass that Bret buys
 * which model and which of these it is from. */
namespace looks {

constexpr uint32_t usual = 0x31979dc0;
constexpr uint32_t golden = 0x7f21440f;
constexpr uint32_t black = 0x155bc5e5;
constexpr uint32_t blackPanther = 0x682b579c;
constexpr uint32_t blackBobcat = 0xa6459cf5;
constexpr uint32_t silver = 0x0e658dd8;
constexpr uint32_t white = 0x692beb5d;
constexpr uint32_t albinoRaccoon = 0x0d90395a;
constexpr uint32_t albinoAlligator = 0x735b5d86;
constexpr uint32_t albinoCaiman = 0x4853f938;
constexpr uint32_t piebald = 0x10064acf;
constexpr uint32_t spottedBoar = 0xe473de47;
constexpr uint32_t sootSpotted = 0x3203de5e;
constexpr uint32_t gulfCoast = 0x55913da0;
constexpr uint32_t blueAxanthic = 0x64c31b74;
constexpr uint32_t superRed = 0x0556aa28;
constexpr uint32_t mosaic = 0x828d6805;

} // namespace looks

// clang-format off
constexpr DeckAnimal deck1[] = {
    {"Whitetail Buck", 0x7527005b005c813e, looks::usual, Hunt::Large},
    {"Whitetail Doe", 0x46d06c3afd2299e8, 0, Hunt::Large},
};
constexpr DeckAnimal deck2[] = {
    {"Leonida Wild White Tom", 0xa13f54b1af590a18, looks::white, Hunt::Small},
    {"Eastern Spotted Skunk", 0xd4895eb93b0b210d, 0, Hunt::Small},
    {"Wild Boar", 0x63cd79fa8e9a2350, looks::usual, Hunt::Pickup},
};
constexpr DeckAnimal deck3[] = {
    {"Cane Toad", 0x1d114e22446c969d, 0, Hunt::Small},
    {"Nutria", 0x7f0c451f063187d9, 0, Hunt::Small},
    {"Nile Monitor", 0x09df2a8fea549fc7, 0, Hunt::Small},
};
constexpr DeckAnimal deck4[] = {
    {"Golden Fox", 0x124bf883a1e481bb, looks::golden, Hunt::Medium},
    {"Eastern Diamondback Rattlesnake", 0xda416cd962204047, 0, Hunt::Small},
    {"Nine-Banded Armadillo", 0xb2c77ae94d15791c, 0, Hunt::Small},
};
constexpr DeckAnimal deck5[] = {
    {"Northern Black Coyote", 0xdf44df5198caf527, looks::black, Hunt::Medium},
    {"Black Fox", 0x540996c4036dda07, looks::black, Hunt::Medium},
    {"Leonida Black Panther", 0x26417f50d0746fe7, looks::blackPanther, Hunt::Large},
};
constexpr DeckAnimal deck6[] = {
    {"American Crocodile", 0x4f1ea219daa1fd01, 0, Hunt::Pickup},
    {"Leonida Cottonmouth", 0x00b008b15630f9f8, 0, Hunt::Small},
    {"Marsh Rabbit", 0x006b6dfc5eeb3e19, 0, Hunt::Small},
};
constexpr DeckAnimal deck7[] = {
    {"Northern Albino Raccoon", 0xfb70e5f41a8eb361, looks::albinoRaccoon, Hunt::Small},
    {"Canada Goose", 0x19c29f14560b5178, 0, Hunt::Small},
    {"White River Otter", 0xce236e48e657b076, looks::white, Hunt::Small},
};
constexpr DeckAnimal deck8[] = {
    {"Gloriana Opossum", 0x8c685ea75a1c78d2, 0, Hunt::Small},
    {"Spotted Wild Boar", 0x63cd79fa8e9a2350, looks::spottedBoar, Hunt::Pickup},
    {"American Black Bear", 0x77dc3510037dce9b, 0, Hunt::Pickup},
};
constexpr DeckAnimal deck9[] = {
    {"Gulf Coast Box Turtle", 0x397755239c9bed8e, looks::gulfCoast, Hunt::Small},
    {"Blue Axanthic Iguana", 0xf5afab9d3dc3d199, looks::blueAxanthic, Hunt::Small},
    {"Leonida Black Bobcat", 0xfc68e808b510f820, looks::blackBobcat, Hunt::Medium},
};
constexpr DeckAnimal deck10[] = {
    {"Round-Tailed Muskrat", 0x96c46ff5b2df4d34, 0, Hunt::Small},
    {"Albino American Alligator", 0xd824844d21a18524, looks::albinoAlligator, Hunt::Large},
    {"Mosaic Mottled Duck", 0x13abf047dda07fbd, looks::mosaic, Hunt::Small},
};
constexpr DeckAnimal deck11[] = {
    {"Super Red Iguana", 0xf5afab9d3dc3d199, looks::superRed, Hunt::Small},
    {"Softshell Turtle", 0x5b60c3986164bfbb, 0, Hunt::Small},
    {"Piebald Whitetail Buck", 0x7527005b005c813e, looks::piebald, Hunt::Large},
};
constexpr DeckAnimal deck12[] = {
    {"Northern Silver Coyote", 0xdf44df5198caf527, looks::silver, Hunt::Medium},
    {"Soot-Spotted Cottontail Rabbit", 0x11407ce84a6c4684, looks::sootSpotted, Hunt::Small},
    {"Albino Spectacled Caiman", 0x60b6b703517ae350, looks::albinoCaiman, Hunt::Medium},
};
constexpr DeckAnimal deck13[] = {{"Unique Panther", 0xe33c86ae4646cb4e, 0, Hunt::Pickup}};
constexpr DeckAnimal deck14[] = {{"Unique Coyote", 0x5bdb951fd578a409, 0, Hunt::Medium}};
constexpr DeckAnimal deck15[] = {{"Unique Fox", 0x45b215f3e2e37c29, 0, Hunt::Medium}};

constexpr Deck allDecks[] = {
    {"Adrenal Glands and Venison", deck1},
    {"Hog Endocrine Glands", deck2},
    {"Cane Toad Venom Glands", deck3},
    {"Rattlesnake Venom, Armadillo Shell", deck4},
    {"Black Fur and Predator Glands", deck5},
    {"Crocodile Meat, Cottonmouth Glands", deck6},
    {"White Fur and Feathers", deck7},
    {"Boar Meat and Bear Meat", deck8},
    {"Turtle Shells and Iguana Genes", deck9},
    {"Musk Glands and Gator Skin", deck10},
    {"Iguana Glands and Turtle Meat", deck11},
    {"Rare Pelts and Rarer Glands", deck12},
    {"Unique Panther", deck13},
    {"Unique Coyote", deck14},
    {"Unique Fox", deck15},
};
// clang-format on

constexpr const char *deckNames[] = {"1", "2",  "3",  "4",  "5",  "6",  "7",  "8",
                                     "9", "10", "11", "12", "13", "14", "15", nullptr};
static_assert(count(deckNames) == count(allDecks) + 1);

constexpr int32_t mostInDeck = 3;
constexpr uint64_t bretsShop = 3335; /* in the list of places */

int32_t deck;

/* --- Putting them there ------------------------------------------------------------------------ */

/* One that was made here. It falls to the ground first, and holds still from then on until it is dead. */
struct Still {
    Person animal;
    uint32_t since = 0;
    bool isFrozen = false;
};

constexpr int32_t mostStill = 24;
constexpr uint32_t settling = 60; /* frames, for it to land */

Still still[mostStill];

struct Order {
    const DeckAnimal *animal = nullptr;
    Vec3 place;
    Vec3 forward;
};

Order orders[mostInDeck];
int32_t orderCount;
int32_t nextOrder;
const DeckAnimal *making; /* what the game is working on, or nullptr */
bool isUnwanted;          /* it was removed before it appeared */
uint32_t makingSince;

void letGo(Still &each) {
    if (each.isFrozen) {
        each.animal.setFrozen(false);
    }
    each = {};
}

void keepStill() {
    for (Still &each : still) {
        if (!each.animal) {
            each = {};
        } else if (!each.animal.isAlive()) {
            letGo(each); /* or the carcass would hang there */
        } else if (!each.isFrozen && pacedFrames() - each.since >= settling) {
            each.animal.setFrozen(true);
            each.isFrozen = true;
        }
    }
}

void useNew(const Person &animal) {
    if (!making) {
        animal.remove(); /* later than anybody waited for it */
        return;
    }
    const DeckAnimal &wanted = *making;
    making = nullptr;
    if (isUnwanted) {
        animal.remove();
        return;
    }
    char line[128];
    TextWriter(line).append("hunting: ", wanted.name, animal ? " made" : " NOT made", ", look ", Hex{wanted.outfit},
                            wanted.outfit == 0 || Outfit::exists(wanted.model, wanted.outfit) ? " known" : " UNKNOWN");
    log(line);
    if (!animal) {
        TextWriter(line).append("The game could not make this one: ", wanted.name);
        showHelp(line);
        return;
    }
    menu::natives::pedIgnoreEvents.call(animal, true); /* neither runs away nor attacks */
    animal.stop();
    for (Still &each : still) {
        if (!each.animal) {
            each = {.animal = animal, .since = pacedFrames(), .isFrozen = false};
            return;
        }
    }
}

void makeNext() {
    constexpr uint32_t longest = 600; /* frames. A loading screen can end the work without an answer. */
    if (making && pacedFrames() - makingSince > longest) {
        making = nullptr;
    }
    if (making || nextOrder >= orderCount) {
        return;
    }
    const Order &order = orders[nextOrder];
    if (requestPerson({.model = order.animal->model,
                       .position = order.place,
                       .forward = order.forward,
                       .outfit = order.animal->outfit},
                      useNew)) {
        making = order.animal;
        isUnwanted = false;
        makingSince = pacedFrames();
        nextOrder++;
    }
}

/* Side by side in front of the player, who sees them from the side and so where the heart is. */
void put(List<const DeckAnimal> animals) {
    constexpr float ahead = 9.0F;
    constexpr float between = 3.5F;
    if (making || nextOrder < orderCount) {
        showHelp("Wait for the last ones to appear.");
        return;
    }
    const Player player = Player::current();
    const Vec3 forward = player.forward().horizontal().normalized();
    const Vec3 right = {.x = forward.y, .y = -forward.x, .z = 0.0F};
    const float first = -between * static_cast<float>(animals.size() - 1) * 0.5F;
    orderCount = nextOrder = 0;
    for (const DeckAnimal &animal : animals) {
        const Vec3 way = forward * ahead + right * (first + (between * static_cast<float>(orderCount)));
        orders[orderCount++] = {
            .animal = &animal,
            .place = alongGround(player.position(), way) + Vec3{.z = 1.0F},
            .forward = right,
        };
    }
    if (areKnown(needs<Inventory::itemNeeds>) && player.inventory().isOf(Wearer::Lucia)) {
        showHelp("Bret only deals with Jason. Switch to Jason before you shoot them.");
    }
}

void putDeck() {
    put(allDecks[deck].animals);
}

void removeLiving() {
    orderCount = nextOrder = 0;
    isUnwanted = making != nullptr;
    for (Still &each : still) {
        if (each.animal && each.animal.isAlive()) {
            const Person animal = each.animal;
            letGo(each);
            animal.remove();
        }
    }
}

/* --- The page ---------------------------------------------------------------------------------- */

const char *adviceFor(Hunt hunt) {
    switch (hunt) {
    case Hunt::Small:
        return "W-22";
    case Hunt::Medium:
        return "Mediator";
    case Hunt::Large:
        return "SM-69";
    case Hunt::Pickup:
        return "SM-69, then photo";
    }
    return "";
}

template <int32_t place> void writeAnimal(TextWriter &out) {
    const List<const DeckAnimal> animals = allDecks[deck].animals;
    if (place < animals.size()) {
        out.append(animals[place].name, " (", adviceFor(animals[place].hunt), ")");
    } else {
        out.append("-");
    }
}

template <int32_t place> void putOne() {
    const List<const DeckAnimal> animals = allDecks[deck].animals;
    if (place < animals.size()) {
        put({&animals[place], 1});
    } else {
        showHelp("This deck has fewer animals.");
    }
}

constexpr Setting settings[] = {
    {"hunting_deck", deck, deckNames, 0},
};

constexpr auto huntingNeeds =
    listOf<personNeeds, menu::natives::pedIgnoreEvents, natives::pedStopTasks, natives::entityFreeze,
           natives::entityHealth, natives::surfaceHeight>;

constexpr Item items[] = {
    Choice("Deck", deck, deckNames)
        .icon(icons::star)
        .onConfirm(putDeck)
        .about("Bret's decks, in his order. He only gives you the next one after you finish the one before."),
    Info("He wants", [](TextWriter &out) { out.append(allDecks[deck].name); }),
    Info("First", writeAnimal<0>),
    Info("Second", writeAnimal<1>),
    Info("Third", writeAnimal<2>),
    Section("Put them in front of you"),
    Action("The whole deck", putDeck)
        .about("They stand still. Shoot each one once, in the head or heart: Bret buys no ruined ones.")
        .needs(needs<huntingNeeds>),
    Action("Only the first", putOne<0>).needs(needs<huntingNeeds>),
    Action("Only the second", putOne<1>).needs(needs<huntingNeeds>),
    Action("Only the third", putOne<2>).needs(needs<huntingNeeds>),
    Action("Remove the living ones", removeLiving)
        .about("What you shot stays where it is.")
        .needs(needs<Entity::removeNeeds, natives::entityFreeze>),
    Section("Hand them in, as Jason"),
    Action("Go to Bret", [] { goToPlace(bretsShop); })
        .about("Drive there with them in the trunk. Where it says photo, take one and move on.")
        .needs(needs<Player::teleportNeeds>),
};

} // namespace

const List<const Deck> decks = allDecks;

const Page huntingPage = {.title = "Hunting for Bret", .items = items};

bool isHuntingAnimal(const Person &person) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Still &each : still) {
        if (each.animal && each.animal == person) {
            return true;
        }
    }
    return false;
}

/* The next save must not get the rest. One that is on its way finds nobody waiting for it, and is taken away. */
constexpr Events huntingEvents = {.playEnded = [] {
    orderCount = nextOrder = 0;
    making = nullptr;
    isUnwanted = false;
}};

const Feature huntingFeature = {
    .settings = settings,
    .init =
        [] {
            orderCount = nextOrder = 0;
            making = nullptr;
            isUnwanted = false;
            for (Still &each : still) {
                each = {};
            }
        },
    .frame =
        [] {
            makeNext();
            keepStill();
        },
    .events = &huntingEvents,
    .stop =
        [] {
            orderCount = nextOrder = 0;
            isUnwanted = making != nullptr;
        },
};
