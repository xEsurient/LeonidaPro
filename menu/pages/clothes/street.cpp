#include "clothes/clothes.hpp"

#include "camera/camera.hpp"
#include "clothes/lent_ties.hpp"
#include "clothes/street_list.hpp"
#include "common/common.hpp"
#include "common/double.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

/* What only people in the street have: hats, glasses, masks and more. No shop and no wardrobe of the game has them, but the
 * game can put them on by their ids. Ties are another matter, see lent_ties.hpp. */

namespace {

constexpr int32_t jason = 1; /* see storyPersonNow() */
constexpr int32_t people = 2;

/* For each kind and person, what they wore there before the first piece from here, or 0. */
uint32_t before[people * streetKindCount];

/* Jason's tie, to put it on again after a load: the game does not know it then. 0 for none. */
uint32_t keptTie[1];
bool isSeen; /* it was on since Jason came into play or it was picked */

/* --- What is worn --------------------------------------------------------------------------------- */

Clothes clothesNow() {
    return Player::current().clothes();
}

const StreetKind &kindAt(int32_t kind) {
    return streetKinds()[kind];
}

List<const StreetPiece> piecesFor(int32_t kind, int32_t person) {
    if (person < 0) {
        return {};
    }
    return person == jason ? kindAt(kind).men : kindAt(kind).women;
}

bool isFromStreet(int32_t kind, int32_t person, uint32_t id) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const StreetPiece &piece : piecesFor(kind, person)) {
        if (piece.id == id) {
            return true;
        }
    }
    return false;
}

uint32_t &beforeAt(int32_t kind, int32_t person) {
    return before[(person * streetKindCount) + kind];
}

bool canChange() {
    if (Clothes::isChanging() || ties::isWaiting()) {
        showHelp("Still changing the last one.");
        return false;
    }
    return true;
}

/* --- The pieces of one kind ----------------------------------------------------------------------- */

Page kindPages[streetKindCount];
int32_t shownKind;
int32_t shownCount; /* of clothesRows, with the headings, which have no piece */

void choose(const Item &item);

/* A check mark for what the player wears. */
void writeRows() {
    if (!longList::isTakenBy(kindPages)) {
        return; /* the wardrobe uses them now */
    }
    static ClothesPiece room[mostClothesOnPerson];
    const List<ClothesPiece> worn = shownClothes().pieces(room);
    for (int32_t i = 0; i < shownCount; i++) {
        const ClothesPiece &piece = clothesRows::pieces[i];
        const char *const label = clothesRows::labelAt(i);
        Item &row = longList::rows[i];
        if (!piece) {
            row = Section(label);
            continue;
        }
        row = Action(label, choose).with(&piece).needs(needs<Clothes::needs>);
        for (const ClothesPiece &other : worn) {
            if (other == piece) {
                row = row.icon(icons::check);
            }
        }
    }
}

void choose(const Item &item) {
    const auto &piece = item.context<ClothesPiece>();
    const int32_t person = storyPersonNow();
    if (!isFromStreet(shownKind, person, piece.id)) {
        showHelp("Open this page again: these are for the other one.");
        return;
    }
    if (isOnSomebodyElse()) { /* with the player's model, so what fits the player fits them */
        showing::clothes(piece, false, writeRows);
        return;
    }
    if (!canChange()) {
        return;
    }
    const Clothes clothes = clothesNow();
    const ClothesPiece worn = clothes.pieceIn(piece.slot);
    uint32_t &own = beforeAt(shownKind, person);
    bool isDone = false;
    if (worn == piece) {
        const ClothesPiece last = pieceOf(own);
        isDone = last ? clothes.putOn(last) : clothes.takeOff(piece.slot);
    } else {
        isDone = clothes.putOn(piece);
        if (isDone && !isFromStreet(shownKind, person, worn.id)) {
            own = worn.id;
        }
    }
    if (!isDone) {
        showHelp("The game refused it.");
        return;
    }
    Scheduler::later({.seconds = 1.0F}, writeRows);
}

/* Returns where its label goes, or nullptr when there is no room. */
char *addRow(const ClothesPiece &piece) {
    if (shownCount >= mostClothesInSlot) {
        return nullptr;
    }
    clothesRows::pieces[shownCount] = piece;
    return clothesRows::labelAt(shownCount++);
}

/* Copied, as the game's texts do not stay. */
void writeName(TextWriter &out, uint32_t like, const char *otherwise) {
    const char *const name = like != 0 ? nameOf(ClothesPiece{.id = like}) : nullptr;
    out.append(name != nullptr ? name : otherwise);
}

void addPieces(int32_t kind, int32_t person) {
    const List<const StreetPiece> pieces = piecesFor(kind, person);
    int32_t first = 0;
    while (first < pieces.size()) {
        const uint32_t like = pieces[first].like;
        int32_t end = first;
        while (end < pieces.size() && pieces[end].like == like) {
            end++;
        }
        const bool isOnlyOne = first == 0 && end == pieces.size();
        if (char *const heading = isOnlyOne ? nullptr : addRow({})) {
            TextWriter label(heading, clothesRows::labelSize);
            writeName(label, like, "Without a name");
        }
        for (int32_t i = first; i < end; i++) {
            const ClothesPiece piece = pieceOf(pieces[i].id);
            char *const text = piece && piece.slot == kindAt(kind).slot ? addRow(piece) : nullptr;
            if (!text) {
                continue; /* not in this version of the game */
            }
            TextWriter label(text, clothesRows::labelSize);
            writeName(label, like, kindAt(kind).one);
            if (end - first > 1) {
                label.append(" ", i - first + 1);
            }
            if (pieces[i].colour != 0) {
                if (const char *const colour = colourOf(ClothesPiece{.id = pieces[i].colour})) {
                    label.append(", ", colour);
                }
            }
        }
        first = end;
    }
}

void openKind(const Page &page) {
    static const Item nothing[] = {Section("Nothing here for this character")};
    shownKind = static_cast<int32_t>(&page - kindPages);
    shownCount = 0;
    longList::take(kindPages);
    if (areKnown(needs<Clothes::needs>)) {
        addPieces(shownKind, storyPersonNow());
    }
    writeRows();
    kindPages[shownKind].items = shownCount > 0 ? List<const Item>(longList::rows, shownCount) : List<const Item>(nothing);
}

/* --- Ties ------------------------------------------------------------------------------------------- */

Item tieRows[ties::count];
int32_t tieNumbers[ties::count];
bool wasWaiting;

void writeTies() {
    const uint32_t worn = shownClothes().pieceIn(ClothesSlot::Neckwear).id;
    for (int32_t i = 0; i < ties::count; i++) {
        Item &row = tieRows[i];
        row = row.icon(worn == ties::idOf(i) ? icons::check : icons::none);
    }
}

int32_t tieToShow;

/* The game has to load it first, so it comes some frames later. */
bool showTie(const Person &person) {
    const bool isOn = person.clothes().pieceIn(ClothesSlot::Neckwear).id == ties::idOf(tieToShow);
    wasWaiting = !isOn;
    return ties::wear(isOn ? -1 : tieToShow, person);
}

void chooseTie(const Item &item) {
    const auto tie = item.context<int32_t>();
    if (storyPersonNow() != jason) {
        showHelp("Ties are only for Jason.");
        return;
    }
    if (isOnSomebodyElse()) {
        if (!ties::isWaiting()) {
            tieToShow = tie;
            showing::clothes(showTie, writeTies);
        }
        return;
    }
    if (!canChange()) {
        return;
    }
    const bool isOn = clothesNow().pieceIn(ClothesSlot::Neckwear).id == ties::idOf(tie);
    keptTie[0] = isOn ? 0 : ties::idOf(tie);
    isSeen = false;
    ties::wear(isOn ? -1 : tie);
    wasWaiting = !isOn;
    if (isOn) {
        Scheduler::later({.seconds = 1.0F}, writeTies);
    }
}

void openTies(const Page & /*page*/) {
    for (int32_t i = 0; i < ties::count; i++) {
        tieNumbers[i] = i;
        tieRows[i] = Action(ties::nameOf(i), chooseTie)
                                     .with(&tieNumbers[i])
                                     .needs(needs<ties::needs>)
                                     .about("Goes with a shirt. It takes a moment to load.");
    }
    if (areKnown(needs<ties::needs>)) {
        writeTies();
    }
}

Page tiesPage = {.title = "Ties", .items = tieRows, .opened = openTies, .hasFixedRows = true};

/* --- All of it -------------------------------------------------------------------------------------- */

void putOwnBack() {
    const int32_t person = storyPersonNow();
    if (person < 0) {
        showHelp("Only for Lucia and Jason as they are, not for another model.");
        return;
    }
    if (!canChange()) {
        return;
    }
    static ClothesPiece room[mostClothesOnPerson];
    FixedList<ClothesPiece, streetKindCount> own;
    FixedList<ClothesSlot, streetKindCount + 1> emptied;
    for (const ClothesPiece &worn : clothesNow().pieces(room)) {
        if (person == jason && ties::find(worn.id) >= 0) {
            emptied.add(ClothesSlot::Neckwear);
        }
        for (int32_t kind = 0; kind < streetKindCount; kind++) {
            if (!isFromStreet(kind, person, worn.id)) {
                continue;
            }
            if (const ClothesPiece last = pieceOf(beforeAt(kind, person))) {
                own.add(last);
            } else {
                emptied.add(kindAt(kind).slot);
            }
        }
    }
    if (own.isEmpty() && emptied.isEmpty()) {
        showHelp("You wear nothing from here.");
    } else if (!clothesNow().change(own, emptied)) {
        showHelp("The game refused it.");
    } else {
        if (person == jason) {
            keptTie[0] = 0;
        }
        showHelp("Your own things are back.");
    }
}

/* --- The page above -------------------------------------------------------------------------------- */

constexpr int32_t fixedRows = 2;
Item items[fixedRows + streetKindCount + 2];

void open(const Page & /*page*/) {
    const int32_t person = storyPersonNow();
    const List<Item> all = items;
    int32_t used = 0;
    all[used++] = lookAtYourself;
    all[used++] = Action("Put my own things back", putOwnBack)
                      .icon(icons::heart)
                      .about("Takes off all that is from here. What you wore there before comes back.")
                      .needs(needs<Clothes::needs>);
    all[used++] = Section(person < 0 ? "Only for Lucia and Jason as they are" : "Kinds");
    if (person == jason) {
        all[used++] = Submenu("Ties", tiesPage).needs(needs<ties::needs>);
    }
    for (int32_t kind = 0; kind < streetKindCount; kind++) {
        if (piecesFor(kind, person).size() > 0) {
            kindPages[kind] = {.title = kindAt(kind).name, .opened = openKind, .usesLongList = true};
            all[used++] = Submenu(kindAt(kind).name, kindPages[kind]).needs(needs<Clothes::needs>);
        }
    }
    streetClothesPage.items = {items, used};
}

/* --- Ties after a load ----------------------------------------------------------------------------- */

Handle lastPlayer;
uint32_t arrivedAt;
bool hasArrived;

/* The game does not know the tie after a load, and the other character may come back without it. */
void putKeptTieOn() {
    constexpr uint32_t settleFrames = 90;
    const Handle now = Player::current().handle();
    if (now != lastPlayer) {
        lastPlayer = now;
        arrivedAt = pacedFrames();
        hasArrived = true;
        isSeen = false;
    }
    if (!hasArrived || pacedFrames() - arrivedAt < settleFrames || Clothes::isChanging() || ties::isWaiting()) {
        return;
    }
    hasArrived = false;
    const int32_t tie = ties::find(keptTie[0]);
    if (tie < 0 || storyPersonNow() != jason) {
        return;
    }
    const uint32_t worn = clothesNow().pieceIn(ClothesSlot::Neckwear).id;
    if (worn == 0 || worn == keptTie[0]) {
        ties::wear(tie);
    }
}

/* Once the game or the wardrobe took it off, it does not come back. */
void forgetLostTie() {
    constexpr uint32_t framesBetween = 30;
    if (keptTie[0] == 0 || hasArrived || !isEvery(framesBetween) || Clothes::isChanging() || ties::isWaiting() ||
        storyPersonNow() != jason) {
        return;
    }
    const bool isOn = clothesNow().pieceIn(ClothesSlot::Neckwear).id == keptTie[0];
    if (isSeen && !isOn) {
        keptTie[0] = 0;
    }
    isSeen = isOn;
}

void frame() {
    if (!areKnown(needs<ties::needs>)) {
        return;
    }
    putKeptTieOn();
    forgetLostTie();
    ties::update();
    if (wasWaiting && !ties::isWaiting()) {
        wasWaiting = false;
        Scheduler::later({.seconds = 1.0F}, writeTies);
    }
}

void init() {
    ties::forget();
    lastPlayer = {};
    hasArrived = isSeen = false;
    wasWaiting = false;
}

constexpr Events events = {.playStarted = [] { lastPlayer = {}; }};

constexpr Setting settings[] = {
    {"street_before", before},
    {"street_tie", keptTie},
};

} // namespace

Page streetClothesPage = {.title = "From people in the street", .opened = open, .keepsRows = true};

const Feature streetClothesFeature = {.settings = settings, .init = init, .frame = frame, .events = &events, .isBusy = ties::isBusy,
                                      .stop = returnTies};

void wearTie(int32_t tie) {
    keptTie[0] = ties::idOf(tie);
    isSeen = false;
    ties::wear(tie);
}

/* The other pieces stay on, like all clothes. A tie only is there because of what the menu borrowed. */
void returnTies() {
    keptTie[0] = 0;
    ties::takeBack();
}
