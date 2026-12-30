#include "clothes/clothes.hpp"

#include "common/common.hpp"
#include "common/double.hpp"

using namespace ol;

namespace {

/* --- What there is to choose --------------------------------------------------------------------- */

struct Kind {
    const char *name = "";
    ClothesSlot slot = ClothesSlot::None;
    TattooArea area = TattooArea::None; /* or else a slot */
    bool stays = false;                 /* there must be one */
};

struct KindGroup {
    const char *name = "";
    uint32_t icon = 0;
    List<const Kind> kinds;
};

using enum ClothesSlot;

constexpr Kind tops[] = {
    {"T-shirts", TShirts},       {"Tank tops", TankTops}, {"Crop tops and bras", CropTops}, {"Corsets", Corsets},
    {"Shirts", Shirts},          {"Sweatshirts", Sweatshirts}, {"Hoodies", Hoodies},        {"Jackets", Jackets},
    {"Vests", Gilets},           {"Body armour", BodyArmour},
};
constexpr Kind bottoms[] = {{"Trousers", Trousers}, {"Shorts", Shorts}, {"Skirts", Skirts}};
constexpr Kind wholes[] = {{"Dresses", Dresses}, {"Overalls", Overalls}, {"Swimsuits", Swimsuits}, {"Costumes", Costumes}};
constexpr Kind feet[] = {{"Shoes", Shoes}, {"Boots", Boots}, {"Socks", Socks}};
constexpr Kind head[] = {
    {"Hats", Hats},           {"Helmets", Helmets}, {"Masks", Masks},           {"Face cloths", FaceCloths}, {"Headbands", Headbands},
    {"Headphones", Headphones}, {"Goggles", Goggles}, {"Sunglasses", Sunglasses}, {"Glasses", Glasses},
};
constexpr Kind extras[] = {
    {"Gloves", Gloves},       {"Watches", Watches},     {"Bracelets", Bracelets}, {"Left bracelets", LeftBracelets},
    {"Rings", Rings},         {"Necklaces", Necklaces}, {"Earrings", Earrings},   {"Nose piercings", NosePiercings},
    {"Lip piercings", LipPiercings}, {"Grillz", Grillz},
};
constexpr Kind hair[] = {
    {"Hair", Hair, TattooArea::None, true}, {"Hair colour", HairColour, TattooArea::None, true},
    {"Beard", Beard},                       {"Beard colour", BeardColour, TattooArea::None, true},
    {"Moustache", Moustache},               {"Chin beard", ChinBeard},
    {"Sideburns", Chops},                   {"Stubble", Stubble},
    {"Eyebrows", Brows, TattooArea::None, true}, {"Chest hair", ChestHair},
};
constexpr Kind face[] = {
    {"Eyes", Eyes, TattooArea::None, true}, {"Lashes", Lashes},       {"Full make-up", FullMakeup}, {"Blush", Blush},
    {"Eyeliner", Eyeliner},                 {"Eyeshadow", Eyeshadow}, {"Lipstick", Lipstick},       {"Fingernails", Fingernails},
    {"Toenails", Toenails},
};
constexpr Kind tattoos[] = {
    {"Head", None, TattooArea::Head},         {"Neck", None, TattooArea::Neck},          {"Chest", None, TattooArea::Chest},
    {"Stomach", None, TattooArea::Stomach},   {"Back", None, TattooArea::Back},          {"Left arm", None, TattooArea::LeftArm},
    {"Right arm", None, TattooArea::RightArm}, {"Hands", None, TattooArea::Hands},       {"Left leg", None, TattooArea::LeftLeg},
    {"Right leg", None, TattooArea::RightLeg},
};

constexpr KindGroup kindGroups[] = {
    {"Tops", icons::hanger, tops},       {"Bottoms", icons::hanger, bottoms}, {"In one piece", icons::hanger, wholes},
    {"Feet", icons::hanger, feet},       {"Head", icons::mask, head},         {"Accessories", icons::star, extras},
    {"Hair and beard", icons::brush, hair}, {"Face and nails", icons::brush, face}, {"Tattoos", icons::brush, tattoos},
};

constexpr int32_t mostKinds = 80;

bool isShownFirst; /* on somebody else */

/* --- The pieces of one kind ---------------------------------------------------------------------- */

const Kind *shownKind;
List<ClothesPiece> pieces;
Page kindPages[mostKinds];
const Kind *kindOf[mostKinds];

void choose(const Item &item);

/* Hair, tattoos and the like have one, garments have not. */
Texture pictureOfRow(const Item &item) {
    return pictureOf(item.context<ClothesPiece>());
}


/* A check mark for what they wear. */
void writeRows() {
    if (clothesRows::owner != kindPages) {
        return; /* another list uses them now */
    }
    const List<Item> rows = clothesRows::rows;
    static ClothesPiece wornRoom[mostClothesOnPerson];
    const List<ClothesPiece> worn = shownClothes().pieces(wornRoom);
    for (int32_t i = 0; i < pieces.size(); i++) {
        rows[i] = Action(clothesRows::labels[i], choose).with(&pieces[i]).needs(needs<Clothes::needs>);
        for (const ClothesPiece &other : worn) {
            if (other == pieces[i]) {
                rows[i] = rows[i].icon(icons::check);
            }
        }
    }
}

void choose(const Item &item) {
    const auto &piece = item.context<ClothesPiece>();
    if (isShownFirst) {
        showing::clothes(piece, shownKind != nullptr && shownKind->stays, writeRows);
        return;
    }
    const Clothes clothes = Player::current().clothes();
    if (Clothes::isChanging()) {
        showHelp("Still changing the last one.");
        return;
    }
    const bool isOn = clothes.pieceIn(piece.slot) == piece;
    if (isOn && shownKind != nullptr && shownKind->stays) {
        return;
    }
    if (!(isOn ? clothes.takeOff(piece.slot) : clothes.putOn(piece))) {
        showHelp("The game refused it.");
        return;
    }
    Scheduler::later({.seconds = 1.0F}, writeRows);
}

void writeLabel(int32_t index) {
    const ClothesPiece &piece = pieces[index];
    TextWriter label(clothesRows::labels[index]);
    const char *const name = nameOf(piece);
    label.append(name != nullptr ? name : "Without a name");
    if (const char *const colour = colourOf(piece)) {
        label.append(", ", colour);
    }
    if (name == nullptr) {
        label.append(" ", index + 1);
    }
}

void openKind(const Page &page) {
    const auto index = static_cast<int32_t>(&page - kindPages);
    static const Item nothing[] = {Section("Nothing here for this character")};
    shownKind = kindOf[index];
    pieces = {};
    clothesRows::owner = kindPages;
    if (areKnown(needs<Clothes::needs>)) {
        pieces = shownKind->area != TattooArea::None
                     ? tattoosFor(shownKind->area, clothesRows::pieces)
                     : clothesFor(shownKind->slot, Player::current().clothes().madeFor(), clothesRows::pieces);
    }
    for (int32_t i = 0; i < pieces.size(); i++) {
        writeLabel(i);
    }
    writeRows();
    kindPages[index].items = pieces.size() > 0 ? List<const Item>(clothesRows::rows, pieces.size()) : List<const Item>(nothing);
}

/* --- The pages above ----------------------------------------------------------------------------- */

Item kindItems[mostKinds];
Page groupPages[count(kindGroups)];
Item groupItems[count(kindGroups)];

extern Page listPage;

void openList(const Page & /*page*/) {
    int32_t used = 0;
    for (int32_t group = 0; group < count(kindGroups); group++) {
        const int32_t first = used;
        for (const Kind &kind : kindGroups[group].kinds) {
            kindOf[used] = &kind;
            kindPages[used] = {.title = kind.name, .opened = openKind, .picture = pictureOfRow};
            kindItems[used] = Submenu(kind.name, kindPages[used]).needs(needs<Clothes::needs>);
            used++;
        }
        groupPages[group] = {.title = kindGroups[group].name, .items = {&kindItems[first], used - first}};
        groupItems[group] = Submenu(kindGroups[group].name, groupPages[group]).icon(kindGroups[group].icon);
    }
    listPage.items = groupItems;
}

Page listPage = {.title = "Wardrobe", .opened = openList, .keepsRows = true};

constexpr Item items[] = {
    Submenu("Wardrobe", listPage)
        .icon(icons::hanger)
        .about("Cross puts a piece on, and takes off the one with a check mark."),
    Toggle("Show it on somebody else first (test)", isShownFirst)
        .icon(icons::person)
        .onChange(showing::sendAway)
        .needs(needs<Clothes::needs, showing::needs>)
        .about("Somebody like you wears it, and you stay as you are. For the wardrobe, clothes from the street and saved outfits. They "
               "go when you close the menu."),
    Submenu("From people in the street", streetClothesPage)
        .icon(icons::mask)
        .about("Hats, glasses, masks, ties and more that no shop has. Cross again takes one off."),
    Submenu("Saved outfits", outfitsPage)
        .icon(icons::star)
        .about("Keeps what you wear now, to put it on again later. Lucia and Jason have their own."),
    Submenu("Body shape", bodyShapePage).icon(icons::dumbbell).about("Fat and muscle, for the whole body or a part of it."),
};

constexpr Setting settings[] = {{"clothes_shown_first", isShownFirst, false}};

} // namespace

const Feature wardrobeFeature = {.settings = settings, .switches = Switches::Stay};

bool isOnSomebodyElse() {
    return isShownFirst;
}

Clothes shownClothes() {
    const Person model = showing::model();
    return isShownFirst && model ? model.clothes() : Player::current().clothes();
}

const Page *clothesRows::owner;
ClothesPiece clothesRows::pieces[mostClothesInSlot];
Item clothesRows::rows[mostClothesInSlot];
char clothesRows::labels[mostClothesInSlot][labelSize];

const Page clothesPage = {.title = "Clothes and looks", .items = items};
