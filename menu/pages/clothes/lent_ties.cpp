#include "clothes/lent_ties.hpp"

using namespace ol;

namespace ties {

namespace {

enum class Style : uint32_t {
    Usual = textKeyOf("base"),
    OverShirt = 0xd9f54b42,
    UnderClosedJacket = 0xa5366f0e,
};

constexpr uint32_t closedJacket = textKeyOf("c_long_jacket"); /* a style of jackets */

struct Tie {
    uint32_t id;
    const char *name;
    uint64_t model; /* who has it, in which outfit */
    uint32_t variant;
    Style withoutJacket;
};

constexpr uint64_t manager = hashOf("a_m_m_aa_corporate_formal_mixed_high_00");
constexpr uint64_t clerk = hashOf("s_m_x_aa_officeworkermid_00");

/* The styles are those that the game's own outfits use. The second kind of tie has none for a shirt alone. */
// NOLINTBEGIN(modernize-use-designated-initializers): a table in the order of Tie
constexpr Tie all[] = {
    {0xc2919766, "Navy, checked", manager, textKeyOf("outfit_16"), Style::OverShirt},
    {0xad67515e, "Black", manager, textKeyOf("outfit_35"), Style::OverShirt},
    {0xb54c9cc9, "Purple", manager, textKeyOf("outfit_02"), Style::OverShirt},
    {0x30e9ad6f, "Orange, checked", clerk, textKeyOf("outfit_05"), Style::OverShirt},
    {0x758db4b1, "Burgundy, striped", clerk, textKeyOf("outfit_06"), Style::OverShirt},
    {0x5f304f78, "Grey, striped", clerk, textKeyOf("outfit_09"), Style::OverShirt},
    {0x59c8054d, "Dark red", clerk, textKeyOf("outfit_26"), Style::Usual},
    {0xa062151c, "Navy 1", manager, textKeyOf("outfit_25"), Style::Usual},
    {0x8e9a38e4, "Navy 2", clerk, textKeyOf("outfit_12"), Style::Usual},
    {0x4b6ea218, "Pink, striped", manager, textKeyOf("outfit_10"), Style::Usual},
    {0x460ae0e1, "Black, patterned", manager, textKeyOf("outfit_12"), Style::Usual},
    {0xa32feb54, "Grey", clerk, textKeyOf("outfit_10"), Style::Usual},
    {0xa653f3fd, "Charcoal", clerk, textKeyOf("outfit_22"), Style::Usual},
};
// NOLINTEND(modernize-use-designated-initializers)
static_assert(ol::count(all) == count);

struct Loan {
    Outfit outfit;
    uint32_t start = 0;
    Person wearer; /* once they have it on */
};

Loan loans[count];

constexpr int32_t nothing = -1;
int32_t wanted = nothing;
bool isTakingBack;
Person wantedFor;
bool isForPlayer = true;
uint32_t busyAt;
uint32_t fittedFor; /* the jacket that the tie was last put on with */

const Tie &at(int32_t tie) {
    return List<const Tie>(all)[tie];
}

/* What somebody wears. The game does not know a tie any more whose outfit is gone, so this looks for the id. */
ClothesPiece wornTie(const Person &person, uint32_t id) {
    static ClothesPiece room[mostClothesOnPerson];
    for (const ClothesPiece &piece : person.clothes().pieces(room)) {
        if (piece.id == id) {
            return piece;
        }
    }
    return {};
}

void giveBack(Loan &loan) {
    if (loan.outfit) {
        loan.outfit.release();
    }
    loan = {};
}

Style styleWith(int32_t tie, const ClothesPiece &jacket) {
    if (!jacket) {
        return at(tie).withoutJacket;
    }
    return jacket.style == closedJacket ? Style::UnderClosedJacket : Style::Usual;
}

uint32_t markOf(const ClothesPiece &jacket) {
    return jacket.id ^ jacket.style;
}

bool isPlayer(const Person &person) {
    return person == Person(Player::current().handle());
}

bool putOn(int32_t tie, const Person &person) {
    const Clothes clothes = person.clothes();
    const ClothesPiece jacket = clothes.pieceIn(ClothesSlot::Jackets);
    if (isPlayer(person)) {
        fittedFor = markOf(jacket);
    }
    busyAt = pacedFrames();
    return clothes.putOn({.id = at(tie).id,
                          .slot = ClothesSlot::Neckwear,
                          .style = static_cast<uint32_t>(styleWith(tie, jacket)),
                          .madeFor = MadeFor::Men});
}

void putOnWanted() {
    constexpr uint32_t mostLoadFrames = 300;
    if (!wantedFor || (isForPlayer && !isPlayer(wantedFor))) {
        wanted = nothing;
        return;
    }
    if (Clothes::isChanging()) {
        return;
    }
    const Tie &tie = at(wanted);
    Loan &loan = loans[wanted];
    if (!loan.outfit) {
        /* Without this variant, the game would load another one, which has no tie. */
        if (Outfit::exists(tie.model, tie.variant)) {
            loan = {.outfit = Outfit::startLoading(tie.model, tie.variant), .start = pacedFrames(), .wearer = {}};
        }
        if (!loan.outfit) {
            wanted = nothing;
            showHelp("The game does not have this one.");
            return;
        }
    }
    if (loan.outfit.isLoaded()) {
        if (!putOn(wanted, wantedFor)) {
            showHelp("The game refused it.");
        }
        loan.wearer = wantedFor;
        wanted = nothing;
    } else if (pacedFrames() - loan.start > mostLoadFrames) {
        giveBack(loan);
        wanted = nothing;
        showHelp("It did not load. Try again.");
    }
}

/* Gives back what nobody wears any more. The other character may still be around with one. */
void returnUnused() {
    const Person player(Player::current().handle());
    for (int32_t tie = 0; tie < count; tie++) {
        Loan &loan = loans[tie];
        if (!loan.outfit) {
            continue;
        }
        if (wornTie(player, at(tie).id)) {
            loan.wearer = player;
        } else if (!loan.wearer || !wornTie(loan.wearer, at(tie).id)) {
            giveBack(loan);
        }
    }
}

/* One at a time, as the game changes one person at a time. Returns false when there is nobody left. */
bool takeOneBack() {
    for (int32_t tie = 0; tie < count; tie++) {
        const Loan &loan = loans[tie];
        if (loan.outfit && loan.wearer && wornTie(loan.wearer, at(tie).id)) {
            busyAt = pacedFrames();
            return loan.wearer.clothes().takeOff(ClothesSlot::Neckwear);
        }
    }
    return false;
}

/* Another jacket was put on, or it was taken off. */
void refit() {
    const Clothes clothes = Player::current().clothes();
    const ClothesPiece worn = clothes.pieceIn(ClothesSlot::Neckwear);
    const int32_t tie = find(worn.id);
    if (tie < 0 || !loans[tie].outfit) {
        return;
    }
    const ClothesPiece jacket = clothes.pieceIn(ClothesSlot::Jackets);
    if (markOf(jacket) != fittedFor) {
        fittedFor = markOf(jacket);
        if (worn.style != static_cast<uint32_t>(styleWith(tie, jacket))) {
            putOn(tie, Person(Player::current().handle()));
        }
    }
}

bool isAnyLent() {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Loan &loan : loans) {
        if (loan.outfit) {
            return true;
        }
    }
    return false;
}

} // namespace

const char *nameOf(int32_t tie) {
    return at(tie).name;
}

uint32_t idOf(int32_t tie) {
    return at(tie).id;
}

int32_t find(uint32_t id) {
    for (int32_t tie = 0; tie < count; tie++) {
        if (at(tie).id == id) {
            return tie;
        }
    }
    return nothing;
}

void wear(int32_t tie) {
    if (!wear(tie, Person(Player::current().handle()))) {
        showHelp("The game refused it.");
    }
}

bool wear(int32_t tie, const Person &person) {
    isTakingBack = false;
    wanted = tie;
    wantedFor = person;
    isForPlayer = isPlayer(person);
    busyAt = pacedFrames();
    return tie >= 0 || person.clothes().takeOff(ClothesSlot::Neckwear);
}

bool isWaiting() {
    return wanted != nothing;
}

bool isBusy() {
    return isWaiting() || isAnyLent();
}

void takeBack() {
    wanted = nothing;
    isTakingBack = isAnyLent();
}

void update() {
    constexpr uint32_t settleFrames = 60; /* clothes are on some frames after the game is done with them */
    constexpr uint32_t framesBetween = 15;
    if (isWaiting()) {
        putOnWanted();
        return;
    }
    if (!isAnyLent()) {
        isTakingBack = false;
        return;
    }
    if (Clothes::isChanging()) {
        busyAt = pacedFrames();
        return;
    }
    if (!hasPaceAdvanced() || pacedFrames() % framesBetween != 0 || pacedFrames() - busyAt < settleFrames) {
        return;
    }
    if (isTakingBack && takeOneBack()) {
        return;
    }
    returnUnused();
    if (!isTakingBack) {
        refit();
    }
}

void forget() {
    for (Loan &loan : loans) {
        loan = {};
    }
    wanted = nothing;
    isTakingBack = false;
    fittedFor = 0;
}

} // namespace ties
