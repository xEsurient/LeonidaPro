#include "clothes/clothes.hpp"

#include "clothes/lent_ties.hpp"
#include "common/double.hpp"
#include "common/fixed_list.hpp"
#include "common/named_slots.hpp"

using namespace ol;

/* Clothes and accessories that somebody wore, under a name. Hair, make-up, tattoos and the body stay as they are. */

namespace {

constexpr int32_t people = 2; /* see storyPersonNow() */
constexpr int32_t outfitsEach = 8;
constexpr int32_t outfitCount = people * outfitsEach;
constexpr int32_t mostPieces = 40;
constexpr int32_t perPiece = 2; /* its id and how it is worn */

/* About 550 bytes each in the settings, 9 KB for all. The ones of Lucia come first. */
uint32_t outfits[outfitCount][mostPieces * perPiece];
char names[outfitCount][NamedSlots::nameSize];

void writeRows();

NamedSlots slots("outfit", outfits, names, writeRows);

/* The person, or -1 after saying why not. */
int32_t personToDress() {
    const int32_t person = storyPersonNow();
    if (person < 0) {
        showHelp("Only for Lucia and Jason as they are, not for another model.");
    } else if (Clothes::isChanging() || ties::isWaiting()) {
        showHelp("Still changing the last one.");
        return -1;
    }
    return person;
}

/* --- Saving ------------------------------------------------------------------------------------------ */

/* Returns false after saying why not. What was there stays then. */
bool keepWorn(int32_t outfit) {
    static ClothesPiece room[mostClothesOnPerson];
    const List<ClothesPiece> worn = Player::current().clothes().garments(room);
    if (worn.size() == 0) {
        showHelp("You wear no clothes that can be saved.");
        return false;
    }
    if (worn.size() > mostPieces) {
        showHelp("You wear too many things at once to save them.");
        return false;
    }
    static uint32_t numbers[mostPieces * perPiece];
    for (int32_t i = 0; i < worn.size(); i++) {
        numbers[i * perPiece] = worn[i].id;
        numbers[(i * perPiece) + 1] = worn[i].style;
    }
    return slots.keep(outfit, {numbers, worn.size() * perPiece}, (outfit % outfitsEach) + 1);
}

/* --- Putting on -------------------------------------------------------------------------------------- */

Task outfitCheck; /* runs while an outfit is on its way */
int32_t expected;
int32_t checksLeft;

struct Count {
    int32_t worn = 0;
    int32_t all = 0;
};

/* A tie from the street comes a moment later, by itself. */
int32_t tieIn(int32_t outfit) {
    for (int32_t i = 0; i < mostPieces; i++) {
        const int32_t tie = ties::find(outfits[outfit][i * perPiece]);
        if (tie >= 0) {
            return tie;
        }
    }
    return -1;
}

Count countWorn(int32_t outfit) {
    static ClothesPiece room[mostClothesOnPerson];
    const List<ClothesPiece> worn = Player::current().clothes().garments(room);
    Count result;
    for (int32_t i = 0; i < mostPieces; i++) {
        const uint32_t id = outfits[outfit][i * perPiece];
        if (id == 0 || ties::find(id) >= 0) {
            continue;
        }
        result.all++;
        for (const ClothesPiece &piece : worn) {
            if (piece.id == id) {
                result.worn++;
                break;
            }
        }
    }
    return result;
}

/* The game may leave out some pieces, and only shows that later. */
void checkOutfit() {
    if (Clothes::isChanging()) {
        return;
    }
    if (storyPersonNow() != expected / outfitsEach) {
        outfitCheck.cancel(); /* somebody else is played now */
        return;
    }
    const Count count = countWorn(expected);
    if (count.worn < count.all && --checksLeft > 0) {
        return;
    }
    outfitCheck.cancel();
    char text[160];
    TextWriter out(text);
    if (count.worn == count.all) {
        out.append(names[expected], " is on.");
    } else {
        out.append("The game left out ", count.all - count.worn, " of the ", count.all,
                   " pieces. It only knows some of them at times, so try again later.");
    }
    showHelp(text);
}

/* All of it but a tie from the street, instead of what they wear. */
bool dress(const Person &person, int32_t outfit) {
    static ClothesPiece room[mostClothesOnPerson];
    FixedList<ClothesPiece, mostPieces> pieces;
    FixedList<ClothesSlot, mostClothesOnPerson> emptied;
    const Clothes clothes = person.clothes();
    for (const ClothesPiece &worn : clothes.garments(room)) {
        emptied.add(worn.slot);
    }
    for (int32_t i = 0; i < mostPieces; i++) {
        const uint32_t id = outfits[outfit][i * perPiece];
        ClothesPiece piece = pieceOf(id);
        if (piece && ties::find(id) < 0) {
            piece.style = outfits[outfit][(i * perPiece) + 1];
            pieces.add(piece);
        }
    }
    /* Without any piece, this would only undress them. */
    return !pieces.isEmpty() && clothes.change(pieces, emptied);
}

void putOn(int32_t outfit) {
    if (!dress(Person(Player::current().handle()), outfit)) {
        showHelp("The game refused it.");
        return;
    }
    if (const int32_t tie = tieIn(outfit); tie >= 0) {
        wearTie(tie);
    }
    constexpr int32_t mostChecks = 24;
    expected = outfit;
    checksLeft = mostChecks;
    outfitCheck.cancel();
    outfitCheck = Scheduler::every({.frames = 5}, checkOutfit);
}

/* --- The page of one outfit --------------------------------------------------------------------------- */

int32_t shown;
Page outfitPages[outfitCount];

int32_t outfitToShow;

bool showOutfit(const Person &person) {
    const int32_t tie = tieIn(outfitToShow);
    return dress(person, outfitToShow) && (tie < 0 || ties::wear(tie, person));
}

/* Whether the outfit of the page is still there and for who is played now. Says why not. */
bool isForPlayer() {
    const int32_t person = personToDress();
    if (person < 0) {
        return false;
    }
    if (person != shown / outfitsEach || slots.isEmpty(shown)) {
        showHelp("Open this page again: this outfit is for the other one, or it is gone.");
        return false;
    }
    return true;
}

constexpr Item outfitItems[] = {
    Action("Put this outfit on",
           [] {
               if (!isForPlayer()) {
                   return;
               }
               if (isOnSomebodyElse()) {
                   outfitToShow = shown;
                   showing::clothes(showOutfit, nullptr);
               } else {
                   putOn(shown);
               }
           })
        .icon(icons::hanger)
        .needs(needs<Clothes::needs>)
        .about("Takes off what is not part of it. Hair, make-up and tattoos stay."),
    Action("Rename this outfit",
           [] {
               if (!slots.isEmpty(shown)) {
                   slots.askName(shown);
               }
           })
        .needs(needs<typingNeeds>),
    Action("Replace it with what I wear now",
           [] {
               if (isForPlayer() && slots.confirms(shown, "replace") && keepWorn(shown)) {
                   showHelp("Outfit saved.");
               }
           })
        .needs(needs<Clothes::needs>)
        .about("Asks once more before it does."),
    Action("Delete this outfit",
           [] {
               if (!slots.isEmpty(shown) && slots.confirms(shown, "delete")) {
                   slots.clear(shown);
                   showHelp("The outfit is gone.");
                   requestBack();
               }
           })
        .icon(icons::cross)
        .about("Asks once more before it does. What you wear stays on."),
};

/* --- The page of all ---------------------------------------------------------------------------------- */

void saveNew() {
    const int32_t person = personToDress();
    if (person < 0) {
        return;
    }
    for (int32_t i = 0; i < outfitsEach; i++) {
        const int32_t outfit = (person * outfitsEach) + i;
        if (!slots.isEmpty(outfit)) {
            continue;
        }
        if (keepWorn(outfit)) {
            char text[128];
            TextWriter(text).append("Saved as ", slots.nameOf(outfit), ".");
            showHelp(text);
            slots.askName(outfit);
        }
        return;
    }
    showHelp("All places are taken. Replace or delete an outfit first.");
}

constexpr int32_t fixedRows = 2;
Item items[fixedRows + outfitsEach];

void writeRows() {
    const int32_t person = storyPersonNow();
    const List<Item> rows = items;
    int32_t used = 0;
    rows[used++] = Action("Save what I wear now", saveNew)
                       .icon(icons::plus)
                       .about("Clothes and accessories, 8 outfits each. You can give it a name.")
                       .needs(needs<Clothes::needs>);
    rows[used++] = Section(person < 0    ? "Only for Lucia and Jason as they are"
                           : person == 0 ? "Outfits of Lucia"
                                         : "Outfits of Jason");
    for (int32_t i = 0; person >= 0 && i < outfitsEach; i++) {
        const int32_t outfit = (person * outfitsEach) + i;
        if (slots.isEmpty(outfit)) {
            continue;
        }
        outfitPages[outfit] = {.title = names[outfit], .items = outfitItems, .opened = [](const Page &page) {
                                   shown = static_cast<int32_t>(&page - outfitPages);
                               }};
        rows[used++] = Submenu(names[outfit], outfitPages[outfit]);
    }
    outfitsPage.items = {items, used};
}

/* --- Settings ----------------------------------------------------------------------------------------- */

constexpr NumberedKeys<outfitCount> pieceKeys("outfit");
constexpr NumberedKeys<outfitCount> nameKeys("outfit_name");

template <typename T, T... i> struct Settings {
    // NOLINTNEXTLINE(readability-identifier-naming): a constant, which the linter does not see in a template
    static constexpr Setting table[] = {
        {pieceKeys.text[i], outfits[i]}...,
        {nameKeys.text[i], names[i]}...,
    };
};

using AllSettings = __make_integer_seq<Settings, int32_t, outfitCount>;

constexpr Events events = {.playEnded = [] { outfitCheck.cancel(); }};

} // namespace

Page outfitsPage = {.title = "Saved outfits", .opened = [](const Page & /*page*/) { writeRows(); }};

const Feature outfitsFeature = {.settings = AllSettings::table, .events = &events, .stop = [] { outfitCheck.cancel(); }};
