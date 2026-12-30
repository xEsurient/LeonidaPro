#include "items/items.hpp"

#include "common/common.hpp"
#include "items/giving.hpp"
#include "items/ground.hpp"
#include "items/item_model.hpp"

using namespace ol;

namespace {

constexpr const char *amountNames[] = {"1", "5", "10", "25", nullptr};
constexpr int32_t amounts[] = {1, 5, 10, 25};
int32_t amount;

void given(ItemId item, giving::Outcome outcome, int32_t arrived) {
    static char text[80];
    if (outcome == giving::Outcome::Some) {
        showHelp(TextWriter(text).append("You got ", arrived, ". There is no room for more.").text());
        return;
    }
    if (outcome != giving::Outcome::Given) {
        showHelp(giving::explain(outcome));
        return;
    }
    /* It arrives some frames later. */
    Scheduler::later({.seconds = 0.5F, .cancelOnLoad = true}, [item] {
        showHelp(TextWriter(text).append("You have ", Player::current().inventory().amountOf(item), " now.").text());
    });
}

void give(const CatalogEntry &entry) {
    if (!giving::start(static_cast<ItemId>(entry.id), amounts[amount], given)) {
        showHelp("Wait for the last one to arrive.");
    }
}

void giveBag() {
    const bool isStarted = giving::startBag([](worn_bag::Look look) {
        showHelp(look == worn_bag::Look::Shown   ? "You have a stash bag on your back."
                 : look == worn_bag::Look::NoCar ? "You have a stash bag, but nobody sees it yet. Get out, stand next to a car and try again."
                 : look == worn_bag::Look::NoBag ? "The game did not put a stash bag on your back."
                                                 : "You have a stash bag, but the game did not show it. Try again at the trunk of another car.");
    });
    if (!isStarted) {
        showHelp("Wait for the last one to arrive.");
    }
}

void clearBag() {
    const bool isStarted = giving::clearStuckBag([](giving::Stuck stuck) {
        showHelp(stuck == giving::Stuck::None   ? "There is no stuck bag."
                 : stuck == giving::Stuck::Gone ? "The stuck bag is gone."
                                                : "The game did not take the stuck bag away. It may have something in it.");
    });
    if (!isStarted) {
        showHelp("Wait for the last one to arrive.");
    }
}

bool isWithPrice(const char *name) {
    while (*name != 0 && *name != '$') {
        name++;
    }
    return *name != 0;
}

const char *gameNameOf(const CatalogEntry &entry) {
    if (isWithPrice(entry.name)) {
        return nullptr; /* the game calls all marked bills the same */
    }
    return nameOf(ClothesPiece{.id = static_cast<uint32_t>(entry.id)}); /* the same for every item that is no garment */
}

Texture pictureOfRow(const Item &item) {
    return itemPicture(static_cast<ItemId>(item.context<CatalogEntry>().id));
}

constexpr Item amountItem = Choice("How many", amount, amountNames).withoutPosition().about("When there is no room for all, you get as many as fit.");

void putDown(const CatalogEntry &entry) {
    ground::put(static_cast<ItemId>(entry.id), amounts[amount]);
}

extern Page listPage;
extern Page groundPage;

void fillList(Page &page, void (*chosen)(const CatalogEntry &entry), const OffsetId *needed) {
    static Catalog catalog;
    catalog = {
        .groups = itemGroups,
        .choose = chosen,
        .needs = needed,
        .above = &amountItem,
        .gameNameOf = gameNameOf,
        .pictureOf = pictureOfRow,
    };
    catalog.open(page);
}

Page listPage = {.title = "All items",
                 .opened = [](const Page & /*page*/) { fillList(listPage, give, needs<Inventory::itemNeeds>); },
                 .keepsRows = true};

Page groundPage = {.title = "Put on the ground",
                   .opened = [](const Page & /*page*/) { fillList(groundPage, putDown, needs<ground::putNeeds>); },
                   .keepsRows = true};

void giveKit() {
    constexpr uint32_t kit[] = {0xd2801c3f, 0x5d2bdb2e, 0x11b52f05, 0x54e65fba, 0x291f11d3}; /* First Aid Kit, Trauma Kit, Adrenaline, Lockpick, Bolt Cutters */
    const Inventory inventory = Player::current().inventory();
    int32_t given = 0;
    for (const uint32_t item : kit) {
        given += inventory.giveItem(static_cast<ItemId>(item)) ? 1 : 0;
    }
    static char text[48];
    showHelp(TextWriter(text).append("Items added: ", given, " of ", count(kit)).text());
}

/* The game's functions for pickups, and some others, crash when no script of the game is running at that moment. This tells
 * the log whether one is, from where the menu runs. */
void logScript() {
    if (addresses::objectNumber.isKnown()) {
        const uint32_t number = runningScript();
        char text[64];
        TextWriter(text).append("script: number ", static_cast<int32_t>(number), number == 0 ? ", none is running" : "");
        log(text);
    }
}

constexpr Setting settings[] = {{"items_amount", amount, amountNames, 0}};

constexpr Item items[] = {
    Submenu("All items", listPage).icon(icons::backpack).about("Save your game before you try new ones."),
    Action("Give a starter kit", giveKit)
        .icon(icons::toolbox)
        .about("First aid kit, trauma kit, adrenaline, lockpick and bolt cutters.")
        .needs(needs<Inventory::itemNeeds>),
    Action("Give me a stash bag", giveBag)
        .icon(icons::backpack)
        .about("Stand next to a car: the game hands it to you there. Drugs and jewelry go in it.")
        .needs(needs<Inventory::itemNeeds, Gun::partNeeds>),
    Action("Take away the stuck stash bag", clearBag)
        .icon(icons::cross)
        .about("For the bag that version 1.28 gave, which nobody sees.")
        .needs(needs<Inventory::itemNeeds, Gun::partNeeds>),
    Section("On the ground"),
    Submenu("Put an item on the ground", groundPage).icon(icons::arrowDown).about("Walk up to it to get it. Items without a look of their own lie there as a bag."),
    Action("Take away what lies there", ground::clear).icon(icons::cross),
};

} // namespace

const Feature itemsFeature = {.settings = settings, .init = logScript};

const Page itemsPage = {.title = "Items", .items = items};
