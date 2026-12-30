#include "clothes/clothes.hpp"

#include "common/fixed_list.hpp"

using namespace ol;

/* The game builds a body from pieces that it wears like clothes: one for the fat of the belly, for example, out of a
 * row from thin to fat. So this changes them in the same way as the wardrobe does. */

namespace {

struct Part {
    const char *name;
    ClothesSlot slot;
};

constexpr Part parts[] = {
    {"Body fat", ClothesSlot{0x2f4a4518}},      {"Muscle", ClothesSlot{0x0fb7213c}},
    {"Chest fat", ClothesSlot{0xa0247e2d}},     {"Chest muscle", ClothesSlot{0xf40f8855}},
    {"Belly fat", ClothesSlot{0x79e3b7fc}},     {"Belly muscle", ClothesSlot{0x8b6ed8a8}},
    {"Back fat", ClothesSlot{0x472d14af}},      {"Back muscle", ClothesSlot{0xfabd7980}},
    {"Shoulder fat", ClothesSlot{0xbd8b3095}},  {"Shoulder muscle", ClothesSlot{0x4267dd15}},
    {"Upper arm fat", ClothesSlot{0x6a110f78}}, {"Upper arm muscle", ClothesSlot{0x89082bae}},
    {"Forearm fat", ClothesSlot{0x06ace83b}},   {"Forearm muscle", ClothesSlot{0x209f6d73}},
    {"Butt fat", ClothesSlot{0x767601ee}},      {"Butt muscle", ClothesSlot{0x127bfc6a}},
    {"Thigh fat", ClothesSlot{0x5cd3731a}},     {"Thigh muscle", ClothesSlot{0x90dcc65a}},
    {"Calf fat", ClothesSlot{0xb9cb66e9}},      {"Calf muscle", ClothesSlot{0x3d021a99}},
    {"Neck fat", ClothesSlot{0x455c2057}},      {"Neck muscle", ClothesSlot{0x0d1e1e17}},
};

/* --- The pieces of each part ----------------------------------------------------------------------- */

struct Piece {
    uint32_t id;
    uint32_t place; /* in the game's table, which has them in order */
};

using Row = FixedList<Piece, 32>;

Row rows[count(parts)];
int32_t values[count(parts)]; /* 0 is the normal body */
IntRange ranges[count(parts)];

/* A row of this size goes both ways: what adds comes first, then what takes away, then the normal one. In the others
 * the normal one is the last too. */
constexpr int32_t bothWays = 21;
constexpr int32_t mostEachWay = 10;

uint32_t pieceAt(int32_t part, int32_t value) {
    const Row &row = rows[part];
    const int32_t place = value > 0 ? value - 1 : value < 0 ? mostEachWay - 1 - value : row.size() - 1;
    return place >= 0 && place < row.size() ? row[place].id : 0;
}

void sortIn(Row &row, const Piece &piece) {
    int32_t index = row.size();
    while (index > 0 && row[index - 1].place > piece.place) {
        index--;
    }
    row.insert(index, piece);
}

/* Goes through the game's table of everything that can be worn. */
void readRows() {
    constexpr uint32_t mostGroups = 0x10000;
    constexpr uintptr_t pieceSize = 0x58;
    constexpr uintptr_t pieceSlot = 0x18;
    constexpr uint8_t isFree = 0x80;
    struct Group {
        uint8_t states[16];
        uint32_t entries[16][3]; /* id, place, unknown */
    };
    for (Row &row : rows) {
        row.clear();
    }
    const uintptr_t table = addresses::outfitPieces.get();
    const uintptr_t pieces = memory::readPointer(table + 0x10);
    const auto groupCount = memory::read<uint32_t>(table + 0x18);
    const uintptr_t groups = memory::readPointer(table + 0x20);
    if (pieces == 0 || groups == 0 || groupCount > mostGroups) {
        return;
    }
    for (uint32_t i = 0; i < groupCount; i++) {
        const auto group = memory::read<Group>(groups + (i * sizeof(Group)));
        for (int32_t k = 0; k < count(group.states); k++) {
            if ((group.states[k] & isFree) != 0) {
                continue;
            }
            const Piece piece = {.id = group.entries[k][0], .place = group.entries[k][1]};
            const auto slot = memory::read<ClothesSlot>(pieces + (piece.place * pieceSize) + pieceSlot);
            for (int32_t part = 0; part < count(parts); part++) {
                if (parts[part].slot == slot) {
                    sortIn(rows[part], piece);
                }
            }
        }
    }
}

/* On the row of a part, when the piece belongs there. */
void showPiece(int32_t part, uint32_t id) {
    for (int32_t value = ranges[part].min; value <= ranges[part].max; value++) {
        if (id != 0 && pieceAt(part, value) == id) {
            values[part] = value;
        }
    }
}

/* Calls `visit` with the id of everything the player wears, from an outfit draft: the game copies the body into it too. */
template <typename Visit> void visitWorn(Visit visit) {
    constexpr uint32_t noDraft = 0xffff;
    constexpr uintptr_t draftSize = 0x80;
    constexpr uint32_t mostPieces = 255;
    const auto draft = natives::outfitDraftCreate.call<uint32_t>(0, 0);
    if ((draft & noDraft) == noDraft) {
        return;
    }
    if (natives::outfitDraftCopy.call<bool>(Player::current(), draft)) {
        const uintptr_t data = addresses::outfitDrafts.get() + ((draft & noDraft) * draftSize);
        const auto worn = memory::read<uint32_t>(data + 0x4c);
        const uintptr_t list = memory::readPointer(data + 0x50);
        for (uint32_t i = 0; list != 0 && worn <= mostPieces && i < worn; i++) {
            if (const auto id = memory::read<uint32_t>(list + (i * sizeof(uint64_t)))) {
                visit(id);
            }
        }
    }
    natives::outfitDraftFree.call(draft);
}

void readValues() {
    visitWorn([](uint32_t id) {
        for (int32_t part = 0; part < count(parts); part++) {
            showPiece(part, id);
        }
    });
}

void open(const Page & /*page*/) {
    for (int32_t &value : values) {
        value = 0;
    }
    for (IntRange &range : ranges) {
        range = {};
    }
    if (!areKnown(needs<Clothes::needs>) || !Player::current()) {
        return;
    }
    readRows();
    for (int32_t part = 0; part < count(parts); part++) {
        const int32_t size = rows[part].size();
        if (size == bothWays) {
            ranges[part] = {.min = -mostEachWay, .max = mostEachWay};
        } else if (size > 1) {
            ranges[part] = {.min = 0, .max = size - 1};
        }
    }
    readValues();
}

/* --- Bodies that are kept -------------------------------------------------------------------------- */

constexpr int32_t people = 2;
constexpr uint64_t models[people] = {0x6b13b6b43f959856, 0xfbf1dae41545b75d}; /* Lucia, Jason */
constexpr int32_t savedCount = 3;
constexpr const char *savedNames[] = {"Body 1", "Body 2", "Body 3", nullptr};
static_assert(count(savedNames) == savedCount + 1);

/* What a body is made of besides the parts above. The first is its build, which a normal body may have alone. The list is
 * from OpenLeonidaMenu. */
constexpr ClothesSlot otherSlots[] = {
    ClothesSlot{0x1e047664}, ClothesSlot{0x17602c9c}, ClothesSlot{0xe52a2d00}, ClothesSlot{0x1f4b44fb},
    ClothesSlot{0x7bea1930}, ClothesSlot{0xe6ddd8d7}, ClothesSlot{0xe740422f}, ClothesSlot{0x7adb761f},
    ClothesSlot{0x3cb669d0}, ClothesSlot{0xaf401fa6}, ClothesSlot{0xfec9c3cd}, ClothesSlot{0x6dd0c267},
    ClothesSlot{0x19e080d1}, ClothesSlot{0xfc5db08d}, ClothesSlot{0xc3f0ff7d}, ClothesSlot{0x1bf7abf8},
    ClothesSlot{0x1a1d2a69},
};

/* The id of the piece in each slot, or 0 where there is none: the parts, then the others. All are 0 when nothing is
 * saved. */
constexpr int32_t bodySize = count(parts) + count(otherSlots);
using Body = uint32_t[bodySize];

ClothesSlot slotAt(int32_t place) {
    return place < count(parts) ? parts[place].slot : otherSlots[place - count(parts)];
}

uint32_t ownBodies[people * bodySize]; /* from before the menu changed them */
uint32_t savedBodies[people * savedCount * bodySize];
int32_t chosenBody;

uint32_t *ownBody(int32_t person) {
    return ownBodies + (person * bodySize);
}

uint32_t *savedBody(int32_t person) {
    return savedBodies + (((person * savedCount) + chosenBody) * bodySize);
}

bool isEmpty(const uint32_t *body) {
    for (int32_t place = 0; place < bodySize; place++) {
        if (body[place] != 0) {
            return false;
        }
    }
    return true;
}

void copyBody(const uint32_t *from, uint32_t *to) {
    for (int32_t place = 0; place < bodySize; place++) {
        to[place] = from[place];
    }
}

/* Returns false when the game does not have it now. */
bool readBody(Body &body, bool isLogged = true) {
    for (uint32_t &id : body) {
        id = 0;
    }
    int32_t found = 0;
    const auto keep = [&](uint32_t id, ClothesSlot slot) {
        for (int32_t place = 0; place < bodySize; place++) {
            if (slotAt(place) == slot) {
                body[place] = id;
                found++;
            }
        }
    };
    static ClothesPiece room[mostClothesOnPerson];
    const List<ClothesPiece> worn = Player::current().clothes().pieces(room);
    for (const ClothesPiece &piece : worn) {
        keep(piece.id, piece.slot);
    }
    const bool isFromDraft = found == 0;
    if (isFromDraft) {
        visitWorn([&](uint32_t id) { keep(id, pieceOf(id).slot); });
    }
    if (isLogged) {
        char text[96];
        TextWriter(text).append("body: ", found, " pieces among ", worn.size(), " worn",
                                isFromDraft ? ", from a draft" : "");
        log(text);
    }
    return !isEmpty(body);
}

/* --- Changing it ----------------------------------------------------------------------------------- */

Task bodyCheck; /* runs while a whole body is on its way */

/* Keeps the player's own body before the first change of it. */
bool change(List<const ClothesPiece> pieces, List<const ClothesSlot> takeOff) {
    if (Clothes::isChanging()) {
        showHelp("Still changing the last one.");
        return false;
    }
    const int32_t person = storyPersonNow();
    Body before;
    const bool isToKeep = person >= 0 && isEmpty(ownBody(person)) && readBody(before);
    if (pieces.size() == 0 || !Player::current().clothes().change(pieces, takeOff)) {
        showHelp("The game refused it.");
        return false;
    }
    if (isToKeep) {
        copyBody(before, ownBody(person));
    }
    bodyCheck.cancel(); /* that body is not what the player wants any more */
    return true;
}

bool putOn(List<const ClothesPiece> pieces) {
    return change(pieces, {});
}

/* A whole body, also without what it does not have. */
bool putOnBody(const uint32_t *body) {
    FixedList<ClothesPiece, bodySize> pieces;
    FixedList<ClothesSlot, bodySize> others;
    Body now;
    readBody(now);
    for (int32_t place = 0; place < bodySize; place++) {
        if (body[place] != 0) {
            pieces.add({.id = body[place], .slot = slotAt(place)});
        } else if (now[place] != 0) {
            others.add(slotAt(place));
        }
    }
    if (!change(pieces, others)) {
        return false;
    }
    for (int32_t part = 0; part < count(parts); part++) {
        values[part] = 0;
        showPiece(part, body[part]);
    }
    return true;
}

uint32_t expected[bodySize];
int32_t expectedFor;
bool isExpectedOwn;
int32_t checksLeft;

/* The game may leave out some pieces, or never have loaded them, and only shows that later. So the own body is only
 * forgotten once the player has it. */
void checkBody() {
    if (Clothes::isChanging()) {
        return;
    }
    Body now;
    bool isThere = storyPersonNow() == expectedFor && readBody(now, false);
    for (int32_t place = 0; isThere && place < bodySize; place++) {
        isThere = expected[place] == 0 || now[place] == expected[place];
    }
    if (!isThere && --checksLeft > 0) {
        return;
    }
    bodyCheck.cancel();
    if (!isThere) {
        showHelp(isExpectedOwn ? "The game did not put all of it back. It is still kept, so you can try again."
                               : "The game did not put all of it on. Try again.");
        return;
    }
    if (isExpectedOwn) {
        for (int32_t place = 0; place < bodySize; place++) { /* the next change keeps the one of that time */
            ownBody(expectedFor)[place] = 0;
        }
    }
    showHelp(isExpectedOwn ? "Your own body is back." : "Saved body put on.");
}

/* After putOnBody. */
void expectBody(const uint32_t *body, int32_t person, bool isOwn) {
    constexpr int32_t mostChecks = 24;
    copyBody(body, expected);
    expectedFor = person;
    isExpectedOwn = isOwn;
    checksLeft = mostChecks;
    bodyCheck = Scheduler::every({.frames = 5}, checkBody);
}

/* The person, or -1 after saying why not. */
int32_t personToKeep() {
    const int32_t person = storyPersonNow();
    if (person < 0) {
        showHelp("Only for Lucia and Jason as they are, not for another model.");
    }
    return person;
}

void putBack() {
    const int32_t person = personToKeep();
    if (person < 0) {
        return;
    }
    if (isEmpty(ownBody(person))) {
        showHelp("Nothing is kept, as the menu has not changed this body yet. Normal body takes changes away.");
    } else if (putOnBody(ownBody(person))) {
        expectBody(ownBody(person), person, true);
    }
}

void saveBody() {
    const int32_t person = personToKeep();
    Body now;
    if (person < 0) {
        return;
    }
    if (Clothes::isChanging() || !readBody(now)) {
        showHelp("The game does not have it now. Try again.");
        return;
    }
    copyBody(now, savedBody(person));
    showHelp("Body saved.");
}

void useSaved() {
    const int32_t person = personToKeep();
    if (person < 0) {
        return;
    }
    if (isEmpty(savedBody(person))) {
        showHelp("Nothing is saved there for this person.");
    } else if (putOnBody(savedBody(person))) {
        expectBody(savedBody(person), person, false);
    }
}

void writeSaved(TextWriter &out) {
    const int32_t person = storyPersonNow();
    out.append(person < 0 ? "-" : isEmpty(savedBody(person)) ? "Empty" : "Saved");
}

void apply(const Item &item) {
    const auto part = static_cast<int32_t>(item.number().value - values);
    const ClothesPiece piece = {.id = pieceAt(part, values[part]), .slot = parts[part].slot};
    putOn({&piece, piece ? 1 : 0});
}

void makeNormal() {
    FixedList<ClothesPiece, count(parts)> normal;
    for (int32_t part = 0; part < count(parts); part++) {
        if (const uint32_t id = pieceAt(part, 0)) {
            normal.add({.id = id, .slot = parts[part].slot});
        }
    }
    if (putOn(normal)) {
        for (int32_t &value : values) {
            value = 0;
        }
    }
}

constexpr Item row(int32_t part) {
    return Number(parts[part].name, values[part], ranges[part])
        .about("0 is normal. Press Cross to use it.")
        .onConfirm(apply)
        .needs(needs<Clothes::needs>);
}

constexpr Item partItems[] = {
    Section("Chest, belly and back"), row(2), row(3), row(4), row(5), row(6), row(7),
    Section("Shoulders and arms"), row(8), row(9), row(10), row(11), row(12), row(13),
    Section("Legs"), row(14), row(15), row(16), row(17), row(18), row(19),
    Section("Neck"), row(20), row(21),
};
constexpr Page partsPage = {.title = "Parts of the body", .items = partItems, .opened = open, .hasFixedRows = true};

constexpr Item items[] = {
    row(0),
    row(1),
    Submenu("Parts of the body", partsPage).icon(icons::person).about("Fat and muscle of the chest, belly, back, arms, legs and neck."),
    Section("Back to normal"),
    Action("Normal body", makeNormal).icon(icons::person).needs(needs<Clothes::needs>),
    Action("Put my own body back", putBack)
        .icon(icons::heart)
        .about("The body from before the menu changed it. It is kept by itself, for Lucia and Jason each.")
        .needs(needs<Clothes::needs>),
    Section("Saved bodies"),
    Choice("Saved body", chosenBody, savedNames).about("Lucia and Jason have three each."),
    Info("What is in it", writeSaved).id("in_it"),
    Action("Save this body there", saveBody)
        .about("Replaces what is there. Only fat and muscle, not clothes.")
        .needs(needs<Clothes::needs>),
    Action("Put it on", useSaved).about("The saved body that is chosen above.").needs(needs<Clothes::needs>),
};
static_assert(count(items) + count(partItems) == count(parts) + 13, "one row for each part");

constexpr Setting settings[] = {
    {"body_own", ownBodies},
    {"body_saved", savedBodies},
    {"body_chosen", chosenBody, savedNames, 0},
};

} // namespace

int32_t storyPersonNow() {
    const uint64_t model = Player::current().model();
    for (int32_t i = 0; i < people; i++) {
        if (models[i] == model) {
            return i;
        }
    }
    return -1;
}

/* The next save has another body, so the kept one stays kept. */
constexpr Events bodyEvents = {.playEnded = [] { bodyCheck.cancel(); }};

const Feature bodyShapeFeature = {.settings = settings, .events = &bodyEvents, .stop = endsByItself};

const Page bodyShapePage = {.title = "Body shape", .items = items, .opened = open, .hasFixedRows = true};
