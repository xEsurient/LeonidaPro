#include "ol/clothes.hpp"
#include "core/outfit_abi.hpp"

#include "core/item_catalog.hpp"
#include "core/item_text.hpp"
#include "core/person_look.hpp"
#include "core/spawn.hpp"
#include "ol/game.hpp"
#include "ol/game_text.hpp"
#include "ol/outfit.hpp"
#include "ol/person.hpp"

namespace ol {

namespace {

constexpr uint32_t waitFrames = 300;
constexpr uint32_t usualStyle = 0x44e21c90;
constexpr uint32_t forMen = 0xba83522e; /* tags of items */
constexpr uint32_t forWomen = 0x207ec4af;

bool isGarmentSlot(ClothesSlot slot) {
    switch (slot) {
    case ClothesSlot::TShirts:
    case ClothesSlot::TankTops:
    case ClothesSlot::CropTops:
    case ClothesSlot::Corsets:
    case ClothesSlot::BaseTops:
    case ClothesSlot::Shirts:
    case ClothesSlot::Sweatshirts:
    case ClothesSlot::Hoodies:
    case ClothesSlot::Jackets:
    case ClothesSlot::Gilets:
    case ClothesSlot::BodyArmour:
    case ClothesSlot::ArmourArms:
    case ClothesSlot::Vests:
    case ClothesSlot::Coats:
    case ClothesSlot::Trousers:
    case ClothesSlot::Shorts:
    case ClothesSlot::Skirts:
    case ClothesSlot::BaseBottoms:
    case ClothesSlot::ArmourLegs:
    case ClothesSlot::Undies:
    case ClothesSlot::Underwear:
    case ClothesSlot::Dresses:
    case ClothesSlot::Overalls:
    case ClothesSlot::Swimsuits:
    case ClothesSlot::Costumes:
    case ClothesSlot::Bodysuit:
    case ClothesSlot::Lingerie:
    case ClothesSlot::Towel:
    case ClothesSlot::Shoes:
    case ClothesSlot::Boots:
    case ClothesSlot::Socks:
    case ClothesSlot::Hats:
    case ClothesSlot::Helmets:
    case ClothesSlot::Masks:
    case ClothesSlot::FaceCloths:
    case ClothesSlot::Headbands:
    case ClothesSlot::Headphones:
    case ClothesSlot::Goggles:
    case ClothesSlot::Sunglasses:
    case ClothesSlot::Glasses:
    case ClothesSlot::Gloves:
    case ClothesSlot::Watches:
    case ClothesSlot::Bracelets:
    case ClothesSlot::LeftBracelets:
    case ClothesSlot::Rings:
    case ClothesSlot::Necklaces:
    case ClothesSlot::Earrings:
    case ClothesSlot::LobePiercings:
    case ClothesSlot::LeftEarPiercings:
    case ClothesSlot::RightEarPiercings:
    case ClothesSlot::NosePiercings:
    case ClothesSlot::LipPiercings:
    case ClothesSlot::LeftBrowPiercings:
    case ClothesSlot::RightBrowPiercings:
    case ClothesSlot::Grillz:
    case ClothesSlot::Anklets:
    case ClothesSlot::Aprons:
    case ClothesSlot::BackPacks:
    case ClothesSlot::Badges:
    case ClothesSlot::BagStraps:
    case ClothesSlot::Camera:
    case ClothesSlot::Cape:
    case ClothesSlot::GunStraps:
    case ClothesSlot::HolstersLeg:
    case ClothesSlot::Lights:
    case ClothesSlot::Medical:
    case ClothesSlot::Slings:
    case ClothesSlot::Suspenders:
    case ClothesSlot::Tapes:
    case ClothesSlot::Wigs:
    case ClothesSlot::Neckwear:
    case ClothesSlot::HairAccessories:
        return true;
    default:
        return false;
    }
}

/* NPC-only pieces are not always in the item catalog, so fall back to their slot.
 * Unknown slots are body parts or tattoos, which must stay on. */
bool isGarmentPiece(const ClothesPiece &piece, const ItemCatalog &catalog) {
    if (isGarmentSlot(piece.slot)) {
        return true;
    }
    return catalog.find(piece.id).group == ItemGroup::Garment;
}

/* --- All pieces of the game ------------------------------------------------------------------------ */

/* The game's table of them, by id. */
struct PieceTable {
    uint8_t unknown[0x10];
    uintptr_t pieces;
    uint32_t groupCount;
    uint32_t unknown2;
    uintptr_t groups;
};

/* Says where up to 16 pieces are in the table. */
struct PieceGroup {
    struct Entry {
        uint32_t id;
        uint32_t index;
        uint32_t unknown;
    };

    uint8_t states[16];
    Entry entries[16];
};

struct PieceInfo {
    uint32_t id;
    uint32_t pattern; /* the piece that this one is a colour of */
    uint8_t unknown1[0x4];
    uint32_t wayCount;
    uintptr_t ways;
    ClothesSlot slot;
    uint8_t unknown2[0x14];
    uintptr_t properties;
    uint16_t propertyCount;
    uint8_t unknown3[0x1e];
};

/* One of the ways to wear a piece. */
struct PieceWay {
    uint32_t style;
    uint8_t unknown1[0xa4];
    uintptr_t properties;
    uint16_t propertyCount;
    uint8_t unknown2[0x6];
};

/* Something the game says about a piece or a way to wear it, such as its tags. */
struct PieceProperty {
    uint32_t key;
    uint32_t unknown1;
    uint16_t valueCount;
    uint8_t unknown2[0x6];
    uintptr_t values;
};

static_assert(offsetof(PieceTable, groups) == 0x20, "the table of clothes must match the game");
static_assert(sizeof(PieceGroup) == 0xd0, "the table of clothes must match the game");
static_assert(offsetof(PieceInfo, properties) == 0x30, "the table of clothes must match the game");
static_assert(sizeof(PieceInfo) == 0x58, "the table of clothes must match the game");
static_assert(sizeof(PieceWay) == 0xb8, "the table of clothes must match the game");
static_assert(sizeof(PieceProperty) == 0x18, "the table of clothes must match the game");

/* Empty for a piece that the game does not have. */
PieceInfo infoOf(uint32_t piece) {
    auto *const find = addresses::outfitPieceFind.function<uintptr_t(uintptr_t table, uint32_t id)>();
    const uintptr_t info = find ? find(addresses::outfitPieces.get(), piece) : 0;
    return info ? memory::read<PieceInfo>(info) : PieceInfo{};
}

ClothesSlot slotOf(uint32_t piece) {
    return infoOf(piece).slot;
}

template <typename Visit> void visitAllPieces(Visit visit) {
    constexpr uint8_t isFree = 0x80;
    const auto table = memory::read<PieceTable>(addresses::outfitPieces.get());
    for (uint32_t i = 0; table.groups != 0 && i < table.groupCount; i++) {
        const auto group = memory::read<PieceGroup>(table.groups + (i * sizeof(PieceGroup)));
        for (int32_t place = 0; place < count(group.states); place++) {
            if ((group.states[place] & isFree) == 0) {
                visit(memory::read<PieceInfo>(table.pieces + (group.entries[place].index * sizeof(PieceInfo))));
            }
        }
    }
}

bool isWearable(const CatalogItem &item) {
    return item.group == ItemGroup::Garment || item.group == ItemGroup::Body;
}

MadeFor madeForOf(const CatalogItem &item) {
    MadeFor madeFor = MadeFor::Anyone;
    visitTags(item, [&](uint32_t tag) {
        if (tag == forMen) {
            madeFor = MadeFor::Men;
        } else if (tag == forWomen) {
            madeFor = MadeFor::Women;
        }
    });
    return madeFor;
}

/* --- Tattoos ---------------------------------------------------------------------------------------- */

constexpr uint32_t tattoo = 0x81da4472; /* a kind of item */

struct TattooSlot {
    uint32_t slot;
    TattooArea area;
};

constexpr TattooSlot tattooSlots[] = {
    {.slot = textKeyOf("tattoofacebrowlt"), .area = TattooArea::Head},
    {.slot = textKeyOf("tattoofaceearltbck"), .area = TattooArea::Head},
    {.slot = textKeyOf("tattoofaceearltlwr"), .area = TattooArea::Head},
    {.slot = textKeyOf("tattoofaceearrtfrt"), .area = TattooArea::Head},
    {.slot = textKeyOf("tattoofaceearrtlwr"), .area = TattooArea::Head},
    {.slot = textKeyOf("tattoofacetemplert"), .area = TattooArea::Head},
    {.slot = textKeyOf("tattooneckbck"), .area = TattooArea::Neck},
    {.slot = textKeyOf("tattooneckctr"), .area = TattooArea::Neck},
    {.slot = textKeyOf("tattoonecklt"), .area = TattooArea::Neck},
    {.slot = textKeyOf("tattooneckrt"), .area = TattooArea::Neck},
    {.slot = textKeyOf("tattoochestctr"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattoochestfull"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattoochestlt"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattoochestrt"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattootorsoctr"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattootorsofrt"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattootorsort"), .area = TattooArea::Chest},
    {.slot = textKeyOf("tattoostomach"), .area = TattooArea::Stomach},
    {.slot = textKeyOf("tattoostomachctr"), .area = TattooArea::Stomach},
    {.slot = textKeyOf("tattoobackctr"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobackfull"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobacklwr"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobacklwrctr"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobackmid"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobackupr"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobackuprctr"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobackuprlt"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattoobackuprrt"), .area = TattooArea::Back},
    {.slot = textKeyOf("tattooarmelbowltbck"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmlwrltbck"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmlwrltinn"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmlwrltout"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmshoulderlt"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmsleevelt"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmuprltbck"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmuprltfrt"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmuprltout"), .area = TattooArea::LeftArm},
    {.slot = textKeyOf("tattooarmelbowrtbck"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmlwrrt"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmlwrrtbck"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmlwrrtinn"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmlwrrtout"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmshoulderrt"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmsleevert"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmuprrtbck"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmuprrtinn"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattooarmuprrtout"), .area = TattooArea::RightArm},
    {.slot = textKeyOf("tattoohandfingerslt"), .area = TattooArea::Hands},
    {.slot = textKeyOf("tattoohandfingersrt"), .area = TattooArea::Hands},
    {.slot = textKeyOf("tattoohandlt"), .area = TattooArea::Hands},
    {.slot = textKeyOf("tattoohandrt"), .area = TattooArea::Hands},
    {.slot = textKeyOf("tattoohandthumbrt"), .area = TattooArea::Hands},
    {.slot = textKeyOf("tattoolegkneelt"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleglwrlt"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleglwrltbck"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleglwrltfrt"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleglwrltout"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattoolegsleevelt"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleguprltbck"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleguprltfrt"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattooleguprltout"), .area = TattooArea::LeftLeg},
    {.slot = textKeyOf("tattoolegkneert"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattoolegkneertbck"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattoolegkneertlt"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleglwrrt"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleglwrrtbck"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleglwrrtinn"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleglwrrtout"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattoolegsleevert"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattoolegsleevertlt"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleguprrtbck"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleguprrtfrt"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleguprrtlt"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleguprrtltbck"), .area = TattooArea::RightLeg},
    {.slot = textKeyOf("tattooleguprrtout"), .area = TattooArea::RightLeg},
};

TattooArea tattooAreaOf(const CatalogItem &item, ClothesSlot slot) {
    if (item.group != ItemGroup::Body || memory::read<uint32_t>(item.type) != tattoo) {
        return TattooArea::None;
    }
    for (const TattooSlot &known : tattooSlots) {
        if (known.slot == static_cast<uint32_t>(slot)) {
            return known.area;
        }
    }
    return TattooArea::Other;
}

/* --- What a person wears --------------------------------------------------------------------------- */

using detail::Look;

struct WornPiece {
    uintptr_t info;
    uintptr_t choice;
    uint8_t unknown[0x18];
};

static_assert(sizeof(WornPiece) == 0x28, "what people wear must match the game");

struct StyledPiece {
    uint32_t id;
    uint32_t style;
};

/* Calls `visit` for each piece until it returns true. */
template <typename Visit> void visitWorn(const Entity &wearer, Visit visit) {
    constexpr uint32_t inGroup = 3;
    const uintptr_t look = detail::lookOf(wearer);
    const uint32_t count = look ? memory::read<uint32_t>(look + offsetof(Look, count)) : 0;
    for (uint32_t i = 0; i < count && i < mostClothesOnPerson; i++) {
        const uintptr_t group =
            memory::readPointer(look + offsetof(Look, groups) + ((i / inGroup) * sizeof(uintptr_t)));
        const auto worn = memory::read<WornPiece>(group + ((i % inGroup) * sizeof(WornPiece)));
        if (group != 0 && worn.choice != 0 && visit(memory::read<StyledPiece>(worn.choice))) {
            return;
        }
    }
}

ClothesPiece wornPieceOf(const StyledPiece &worn, ClothesSlot slot) {
    return {.id = worn.id, .slot = slot, .style = worn.style, .madeFor = madeForOf(ItemCatalog().find(worn.id))};
}

/* --- Ways to wear a piece ------------------------------------------------------------------------- */

/* From OpenLeonidaMenu. In the memory of game 01.003.001 one garment in five has no usual way: two in three shoes, almost
 * all shirts and every hoodie. In a way that it does not have, the game shows it with holes or stretched parts. */

constexpr uint32_t allStyles = 0x1c65c1aa; /* properties: the ways to wear a piece */
constexpr uint32_t allTags = 0x2f77d9;
constexpr uint32_t isOpenTag = 0x74077ca0; /* of a way: the game wants something under it */

/* The properties of a piece or of a way with this key. */
template <typename Owner, typename Use> void eachValue(const Owner &owner, uint32_t key, const Use &use) {
    constexpr uint32_t most = 32;
    for (uint32_t i = 0; owner.properties != 0 && i < owner.propertyCount && i < most; i++) {
        const auto property = memory::read<PieceProperty>(owner.properties + (i * sizeof(PieceProperty)));
        for (uint32_t k = 0; property.key == key && property.values != 0 && k < property.valueCount && k < most; k++) {
            use(memory::read<uint32_t>(property.values + (k * sizeof(uint32_t))));
        }
    }
}

/* Whether skin shows when a piece is worn like this without anything under it. */
bool isOpen(const PieceInfo &piece, uint32_t style) {
    constexpr uint32_t mostWays = 64;
    bool isFound = false;
    for (uint32_t i = 0; piece.ways != 0 && i < piece.wayCount && i < mostWays; i++) {
        const auto way = memory::read<PieceWay>(piece.ways + (i * sizeof(PieceWay)));
        if (way.style == style) {
            eachValue(way, allTags, [&](uint32_t tag) { isFound = isFound || tag == isOpenTag; });
        }
    }
    return isFound;
}

/* Lower is better. */
int32_t rankOf(uint32_t style) {
    constexpr uint32_t ofShortShirts = 0xd0e9dcbf;
    constexpr uint32_t ofLongShirts = 0x88b2d58c;
    if (style == usualStyle) {
        return 0;
    }
    if (style == ofShortShirts || style == ofLongShirts) {
        return 1;
    }
    const bool isHoodUp = style == textKeyOf("hoodup") || style == textKeyOf("open_hoodup"); /* a hat goes through it */
    return isHoodUp ? 3 : 2;
}

struct Ways {
    uint32_t best = usualStyle; /* also when the game lists none */
    bool hasUsual = false;
};

/* The game lists them with the piece, or else with its pattern. `isAlone` is without anything under it. */
Ways waysOf(uint32_t id, bool isAlone) {
    constexpr int32_t open = 4; /* worse than all that are closed */
    constexpr int32_t worst = 2 * open;
    const PieceInfo piece = infoOf(id);
    const PieceInfo pattern = piece.pattern != 0 ? infoOf(piece.pattern) : PieceInfo{};
    Ways ways;
    int32_t rank = worst;
    const auto look = [&](uint32_t style) {
        const bool isBare = isAlone && (isOpen(piece, style) || isOpen(pattern, style));
        const int32_t rankHere = rankOf(style) + (isBare ? open : 0);
        ways.hasUsual = ways.hasUsual || style == usualStyle;
        if (rankHere < rank) {
            rank = rankHere;
            ways.best = style;
        }
    };
    eachValue(piece, allStyles, look);
    if (rank == worst) {
        eachValue(pattern, allStyles, look);
    }
    ways.hasUsual = ways.hasUsual || rank == worst;
    return ways;
}

/* The one that somebody picked. Older saved outfits can have the usual one for a piece without it. */
uint32_t styleFor(const ClothesPiece &piece, bool isAlone) {
    if (piece.style != 0 && piece.style != usualStyle) {
        return piece.style;
    }
    const Ways ways = waysOf(piece.id, isAlone);
    return piece.style != 0 && ways.hasUsual ? piece.style : ways.best;
}

/* --- Changes ---------------------------------------------------------------------------------------- */

/* An outfit that scripts fill piece by piece. The game has room for some of these. */
struct Draft {
    uint64_t id;
    uint32_t variant;
    uint8_t unknown1[0x40];
    uint32_t count;
    uintptr_t pieces;
    uint8_t unknown2[0x28];
};

static_assert(offsetof(Draft, count) == 0x4c, "outfit drafts must match the game");
static_assert(sizeof(Draft) == 0x80, "outfit drafts must match the game");

using UnusedOptions = detail::OutfitLoadOptions;

constexpr ClothesSlot tops[] = {
    ClothesSlot::TShirts, ClothesSlot::TankTops,    ClothesSlot::CropTops, ClothesSlot::Corsets,
    ClothesSlot::Shirts,  ClothesSlot::Sweatshirts, ClothesSlot::Hoodies,
};
/* What covers the body under something open. */
constexpr ClothesSlot underTops[] = {
    ClothesSlot::TShirts,   ClothesSlot::TankTops, ClothesSlot::CropTops, ClothesSlot::Corsets,  ClothesSlot::Dresses,
    ClothesSlot::Swimsuits, ClothesSlot::Costumes, ClothesSlot::Bodysuit, ClothesSlot::Lingerie,
};
constexpr ClothesSlot bottoms[] = {
    ClothesSlot::Trousers,
    ClothesSlot::Shorts,
    ClothesSlot::Skirts,
    ClothesSlot::BaseBottoms,
};
constexpr ClothesSlot notUnderJackets[] = {
    ClothesSlot::Shirts,
    ClothesSlot::Sweatshirts,
    ClothesSlot::Hoodies,
};
constexpr ClothesSlot inOnePiece[] = {
    ClothesSlot::Dresses,
    ClothesSlot::Overalls,
    ClothesSlot::Swimsuits,
    ClothesSlot::Costumes,
};

bool contains(List<const ClothesSlot> slots, ClothesSlot wanted) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const ClothesSlot slot : slots) {
        if (slot == wanted) {
            return true;
        }
    }
    return false;
}

/* Whether a new piece takes the place of one that is worn. The game replaces most of what does not go together, but only
 * when it puts the outfit on. */
bool replaces(ClothesSlot added, ClothesSlot worn) {
    if (added == worn) {
        return true;
    }
    if (added == ClothesSlot::Jackets) {
        return contains(notUnderJackets, worn);
    }
    if (contains(notUnderJackets, added) && worn == ClothesSlot::Jackets) {
        return true;
    }
    if (contains(tops, added) || contains(bottoms, added)) {
        return contains(inOnePiece, worn);
    }
    return contains(inOnePiece, added) &&
           (contains(inOnePiece, worn) || contains(tops, worn) || contains(bottoms, worn));
}

/* Changes the clothes of one person at a time. */
class Tailor {
  public:
    bool start(const Entity &wearer, List<const ClothesPiece> putOn, List<const ClothesSlot> takeOff,
               bool dressed = true) {
        if (isBusy_ || !wearer || !areKnown(needs<Clothes::needs>)) {
            return false;
        }
        draft_ = natives::outfitDraftCreate.call<uint32_t>(0, 0);
        if ((draft_ & noDraft) == noDraft) {
            return false;
        }
        wearer_ = Person(wearer.handle());
        started_ = pacedFrames();
        isBusy_ = natives::outfitDraftCopy.call<bool>(wearer_, draft_) && fill(putOn, takeOff, dressed) && load();
        if (!isBusy_) {
            free();
        }
        return isBusy_;
    }

    [[nodiscard]] bool isBusy() const { return isBusy_; }

    void update() {
        if (!isBusy_) {
            return;
        }
        const bool isLoaded = outfit_.isLoaded();
        if (isLoaded && wearer_) {
            wearer_.wearEdited(outfit_);
        }
        if (isLoaded || pacedFrames() - started_ > waitFrames) {
            free();
        }
    }

    void reset() { isBusy_ = false; }

    void stop() {
        if (isBusy_) {
            free();
        }
    }

  private:
    static constexpr uint32_t noDraft = 0xffff;
    static constexpr int32_t mostRemoved = 64; /* nobody wears more garments */

    [[nodiscard]] uintptr_t address() const {
        return addresses::outfitDrafts.get() + ((draft_ & noDraft) * sizeof(Draft));
    }

    [[nodiscard]] uint32_t pieceIn(ClothesSlot slot) const {
        const auto draft = memory::read<Draft>(address());
        for (uint32_t i = 0; i < draft.count; i++) {
            const auto piece = memory::read<StyledPiece>(draft.pieces + (i * sizeof(StyledPiece)));
            if (slotOf(piece.id) == slot) {
                return piece.id;
            }
        }
        return 0;
    }

    void removeFrom(ClothesSlot slot) const {
        if (const uint32_t piece = pieceIn(slot)) {
            natives::outfitDraftRemove.call(draft_, piece);
        }
    }

    /* Takes out what the new pieces take the place of. Returns it, in room that the next call uses again. */
    [[nodiscard]] List<const ClothesPiece> makeRoomFor(List<const ClothesPiece> putOn) const {
        static ClothesPiece removed[mostRemoved];
        int32_t used = 0;
        const auto draft = memory::read<Draft>(address());
        for (uint32_t i = 0; i < draft.count && used < count(removed); i++) {
            const auto piece = memory::read<StyledPiece>(draft.pieces + (i * sizeof(StyledPiece)));
            const ClothesSlot slot = slotOf(piece.id);
            const auto isRival = [slot](const ClothesPiece &added) { return replaces(added.slot, slot); };
            if (slot != ClothesSlot::None && isAny(putOn, isRival)) {
                removed[used++] = {.id = piece.id, .slot = slot, .style = piece.style};
            }
        }
        for (int32_t i = 0; i < used; i++) {
            natives::outfitDraftRemove.call(draft_, removed[i].id);
        }
        return {removed, used};
    }

    /* Returns false when the game refuses all of them. What had to make room for a refused one stays on. */
    [[nodiscard]] bool addInPlace(List<const ClothesPiece> putOn) const {
        const List<const ClothesPiece> removed = makeRoomFor(putOn);
        bool isAnyAdded = false;
        for (const ClothesPiece &piece : putOn) {
            isAnyAdded |= add(piece, putOn);
        }
        for (const ClothesPiece &old : removed) {
            const auto isInItsPlace = [&](const ClothesPiece &added) {
                return replaces(added.slot, old.slot) && has(added.id);
            };
            if (!isAny(putOn, isInItsPlace)) {
                add(old);
            }
        }
        return isAnyAdded;
    }

    template <typename Test> static bool isAny(List<const ClothesPiece> pieces, const Test &test) {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const ClothesPiece &piece : pieces) {
            if (test(piece)) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool has(uint32_t id) const {
        const auto draft = memory::read<Draft>(address());
        for (uint32_t i = 0; i < draft.count; i++) {
            if (memory::read<StyledPiece>(draft.pieces + (i * sizeof(StyledPiece))).id == id) {
                return true;
            }
        }
        return false;
    }

    /* Whether nothing is under a piece in this slot, now or after `others` are put on. */
    [[nodiscard]] bool isAloneIn(ClothesSlot slot, List<const ClothesPiece> others) const {
        for (const ClothesSlot under : underTops) {
            const auto isUnder = [under](const ClothesPiece &other) { return other.slot == under; };
            if (!replaces(slot, under) && (pieceIn(under) != 0 || isAny(others, isUnder))) {
                return false;
            }
        }
        return true;
    }

    /* `others` are put on in the same change. */
    bool add(const ClothesPiece &piece, List<const ClothesPiece> others = {}) const {
        const uint32_t style = styleFor(piece, isAloneIn(piece.slot, others));
        return natives::outfitDraftAdd.call<bool>(draft_, piece.id | (uint64_t{style} << 32U));
    }

    /* Adds something simple from the shops. */
    bool addAnyFrom(ClothesSlot slot, MadeFor madeFor) const {
        const ItemCatalog catalog;
        for (uint32_t i = 0; i < catalog.size(); i++) {
            const CatalogItem item = catalog.at(i);
            if (item.group == ItemGroup::Garment && madeForOf(item) == madeFor && slotOf(item.id) == slot) {
                return add({.id = item.id, .slot = slot});
            }
        }
        return false;
    }

    struct Missing {
        bool top = false;
        bool bottom = false;
    };

    /* What somebody still needs before they go out. */
    template <typename IsWorn> static Missing missingFrom(MadeFor madeFor, const IsWorn &isWorn) {
        const auto isAnyWorn = [&](List<const ClothesSlot> slots) {
            // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
            for (const ClothesSlot slot : slots) {
                if (isWorn(slot)) {
                    return true;
                }
            }
            return false;
        };
        if (madeFor == MadeFor::Anyone || isAnyWorn(inOnePiece)) {
            return {};
        }
        const bool needsTop = madeFor == MadeFor::Women || isWorn(ClothesSlot::Jackets);
        return {.top = needsTop && !isAnyWorn(tops), .bottom = !isAnyWorn(bottoms)};
    }

    /* Before this change. */
    [[nodiscard]] bool wasDressed(MadeFor madeFor) const {
        const Clothes clothes = wearer_.clothes();
        const Missing missing =
            missingFrom(madeFor, [&](ClothesSlot slot) { return static_cast<bool>(clothes.pieceIn(slot)); });
        return !missing.top && !missing.bottom;
    }

    [[nodiscard]] bool addMissing(MadeFor madeFor) const {
        const Missing missing = missingFrom(madeFor, [this](ClothesSlot slot) { return pieceIn(slot) != 0; });
        return (!missing.top || addAnyFrom(ClothesSlot::TShirts, madeFor)) &&
               (!missing.bottom || addAnyFrom(ClothesSlot::Trousers, madeFor));
    }

    [[nodiscard]] bool fill(List<const ClothesPiece> putOn, List<const ClothesSlot> takeOff, bool dressed) const {
        for (const ClothesSlot slot : takeOff) {
            const auto isInstead = [slot](const ClothesPiece &added) { return added.slot == slot; };
            if (!isAny(putOn, isInstead)) { /* or else the old one stays until the new one is accepted */
                removeFrom(slot);
            }
        }
        if (putOn.size() > 0 && !addInPlace(putOn)) {
            return false;
        }
        /* Who is dressed stays dressed. Everybody else can put an outfit together piece by piece. */
        const MadeFor madeFor = wearer_.clothes().madeFor();
        return !dressed || !wasDressed(madeFor) || addMissing(madeFor);
    }

    [[nodiscard]] bool load() {
        constexpr int32_t options = 6;
        auto *const load = addresses::outfitDraftLoad.function<bool(uint32_t, int32_t, UnusedOptions)>();
        if (!load(draft_, options, {})) {
            return false;
        }
        const auto draft = memory::read<Draft>(address());
        outfit_ = {.id = draft.id, .variant = draft.variant};
        return true;
    }

    void free() {
        natives::outfitDraftFree.call(draft_);
        isBusy_ = false;
    }

    bool isBusy_ = false;
    uint32_t draft_ = 0;
    uint32_t started_ = 0;
    Person wearer_;
    Outfit outfit_;
};

Tailor tailor;

} // namespace

const char *nameOf(const ClothesPiece &piece) {
    const bool isGarment = ItemCatalog().find(piece.id).group == ItemGroup::Garment;
    return gameText(itemTextKey(piece.id, isGarment ? ItemText::Finish : ItemText::Name));
}

const char *colourOf(const ClothesPiece &piece) {
    const bool isGarment = ItemCatalog().find(piece.id).group == ItemGroup::Garment;
    return gameText(itemTextKey(piece.id, isGarment ? ItemText::Name : ItemText::Finish));
}

List<ClothesPiece> clothesFor(ClothesSlot slot, MadeFor wearer, List<ClothesPiece> room) {
    const ItemCatalog catalog;
    int32_t used = 0;
    for (uint32_t i = 0; i < catalog.size() && used < room.size(); i++) {
        const CatalogItem item = catalog.at(i);
        if (!isWearable(item) || slotOf(item.id) != slot) {
            continue;
        }
        const MadeFor madeFor = madeForOf(item);
        if (madeFor == wearer || madeFor == MadeFor::Anyone || wearer == MadeFor::Anyone) {
            room[used++] = {.id = item.id, .slot = slot, .madeFor = madeFor};
        }
    }
    if (used == 0) {
        visitAllPieces([&](const PieceInfo &piece) {
            if (piece.slot == slot && used < room.size()) {
                room[used++] = {.id = piece.id, .slot = slot};
            }
        });
    }
    return {room.begin(), used};
}

List<ClothesPiece> tattoosFor(TattooArea area, List<ClothesPiece> room) {
    const ItemCatalog catalog;
    int32_t used = 0;
    for (uint32_t i = 0; i < catalog.size() && used < room.size(); i++) {
        const CatalogItem item = catalog.at(i);
        const ClothesSlot slot = item.group == ItemGroup::Body ? slotOf(item.id) : ClothesSlot::None;
        if (slot != ClothesSlot::None && tattooAreaOf(item, slot) == area) {
            room[used++] = {.id = item.id, .slot = slot, .madeFor = madeForOf(item)};
        }
    }
    return {room.begin(), used};
}

ClothesPiece pieceOf(uint32_t id) {
    const ClothesSlot slot = slotOf(id);
    return slot == ClothesSlot::None ? ClothesPiece() : wornPieceOf({.id = id, .style = 0}, slot);
}

TattooArea tattooAreaOf(const ClothesPiece &piece) {
    return tattooAreaOf(ItemCatalog().find(piece.id), piece.slot);
}

ClothesPiece Clothes::pieceIn(ClothesSlot slot) const {
    ClothesPiece found;
    visitWorn(wearer_, [&](const StyledPiece &worn) {
        if (slotOf(worn.id) == slot) {
            found = wornPieceOf(worn, slot);
        }
        return static_cast<bool>(found);
    });
    return found;
}

List<ClothesPiece> Clothes::pieces(List<ClothesPiece> room) const {
    int32_t used = 0;
    visitWorn(wearer_, [&](const StyledPiece &worn) {
        if (used < room.size()) {
            room[used++] = wornPieceOf(worn, slotOf(worn.id));
        }
        return used == room.size();
    });
    return {room.begin(), used};
}

List<ClothesPiece> Clothes::garments(List<ClothesPiece> room) const {
    const ItemCatalog catalog;
    int32_t used = 0;
    for (const ClothesPiece &piece : pieces(room)) {
        if (isGarmentPiece(piece, catalog)) {
            room[used++] = piece;
        }
    }
    return {room.begin(), used};
}

MadeFor Clothes::madeFor() const {
    MadeFor result = MadeFor::Anyone;
    visitWorn(wearer_, [&](const StyledPiece &worn) {
        result = madeForOf(ItemCatalog().find(worn.id));
        return result != MadeFor::Anyone;
    });
    return result;
}

bool Clothes::change(List<const ClothesPiece> putOn, List<const ClothesSlot> takeOff) const {
    return tailor.start(wearer_, putOn, takeOff);
}

bool Clothes::strip() const {
    static ClothesPiece room[mostClothesOnPerson];
    static ClothesSlot slots[mostClothesOnPerson];
    int32_t count = 0;
    for (const ClothesPiece &piece : garments(room)) {
        if (count < mostClothesOnPerson) {
            slots[count++] = piece.slot;
        }
    }
    return tailor.start(wearer_, {}, {slots, count}, false);
}

bool Clothes::isChanging() {
    return tailor.isBusy();
}

void updateClothes() {
    tailor.update();
}

void resetClothes() {
    tailor.reset();
}

void stopClothes() {
    tailor.stop();
}

} // namespace ol
