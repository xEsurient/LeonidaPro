#pragma once

#include "core/outfit_abi.hpp"
#include "fake_natives.hpp"
#include "fake_texts.hpp"
#include "game.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <iterator>
#include <vector>

namespace ol::test {

/*
 * The clothes of the player, which natives change like in the game:
 *
 *     FakeWardrobe wardrobe;
 *     wardrobe.sell(Cap, ClothesSlot::Hats, FakeWardrobe::men);
 *     wardrobe.wear({Cap});
 */
class FakeWardrobe {
  public:
    static constexpr uint32_t garment = 0xc2286f01;
    static constexpr uint32_t body = 0xb9b40a57;

    static constexpr uint32_t men = 0xba83522e;
    static constexpr uint32_t women = 0x207ec4af;

    static constexpr uint32_t tattoo = 0x81da4472;
    static constexpr uint32_t usualStyle = 0x44e21c90;

    FakeWardrobe() {
        current_ = this;
        connect();
    }

    FakeWardrobe(const FakeWardrobe &) = delete;
    FakeWardrobe &operator=(const FakeWardrobe &) = delete;

    /* A piece that exists, but that no shop has. */
    void add(uint32_t id, ClothesSlot slot) {
        pieces_.push_back({.id = id, .slot = slot});
        connect();
    }

    void sell(uint32_t id, ClothesSlot slot, uint32_t tag = 0, uint32_t group = garment, uint32_t kind = 0) {
        const auto place = std::ranges::find_if(items_, [id](const Item &item) { return item.id >= id; });
        items_.insert(place, {.id = id, .group = group, .kind = {kind}, .tag = {tag, 0}});
        add(id, slot);
    }

    /* The ways to wear a piece, which the game lists with its pattern. In those of `open`, skin shows. */
    void setStylesOf(uint32_t id, const std::vector<uint32_t> &styles, const std::vector<uint32_t> &open = {}) {
        Pattern &pattern = patterns_.emplace_back();
        pattern.styles = styles;
        pattern.all = {.key = 0x1c65c1aa, .valueCount = static_cast<uint16_t>(styles.size()), .values = pattern.styles.data()};
        for (const uint32_t style : open) {
            pattern.ways.push_back({.style = style, .properties = &openProperty, .propertyCount = 1});
        }
        const uint32_t patternId = 0x70000000 | id;
        std::ranges::find(pieces_, id, &Piece::id)->pattern = patternId;
        pieces_.push_back({.id = patternId,
                           .wayCount = static_cast<uint32_t>(open.size()),
                           .ways = pattern.ways.data(),
                           .properties = &pattern.all,
                           .propertyCount = 1});
        connect();
    }

    /* A garment has its colour as the name of the item. */
    void name(uint32_t id, const std::string &garmentName, const std::string &colour) {
        const auto place = std::ranges::find_if(described_, [id](const Described &item) { return item.id >= id; });
        described_.insert(place, {.id = id,
                                  .keys = {texts_.add(colour), texts_.add(garmentName)},
                                  .fields = {{.kind = colourField}, {.kind = garmentField}}});
        connect();
    }

    void wear(const std::vector<uint32_t> &ids) {
        worn_.clear();
        std::ranges::transform(ids, std::back_inserter(worn_),
                               [](uint32_t id) { return StyledPiece{.id = id, .style = usualStyle}; });
        connect();
    }

    /* Somebody else, with this number and handle, and their own clothes. */
    void addOther(uint32_t number, uint64_t handle, const std::vector<uint32_t> &ids) {
        other_ = {.number = number, .handle = handle};
        std::ranges::transform(ids, std::back_inserter(other_.worn),
                               [](uint32_t id) { return StyledPiece{.id = id, .style = usualStyle}; });
        connect();
    }

    [[nodiscard]] std::vector<uint32_t> wornByOther() const {
        std::vector<uint32_t> ids;
        std::ranges::transform(other_.worn, std::back_inserter(ids), &StyledPiece::id);
        std::ranges::sort(ids);
        return ids;
    }

    /* Makes these clothes an outfit of the game. The game only knows some pieces while that outfit is loaded or worn.
     */
    void wearOutfit(const std::vector<uint32_t> &ids, const std::vector<uint32_t> &onlyInOutfit) {
        onlyInOutfit_ = onlyInOutfit;
        setWornOutfit({.id = gameOutfitId, .variant = outfitVariant});
        test::put(
            addresses::outfitLoad,
            +[](const detail::GameOutfit *, int32_t, void *, UnusedOptions) { current_->loads++; });
        test::put(addresses::outfitRelease, +[](const detail::GameOutfit *) { current_->loads--; });
        wear(ids);
    }

    /* Gives a piece to an outfit of somebody else. The game only knows the piece while that outfit is loaded. */
    void lend(uint32_t id, ClothesSlot slot, uint64_t model, uint32_t variant) {
        lenders_.push_back({.model = model, .variant = variant, .piece = id});
        test::put(addresses::outfitFind, findOutfit);
        test::put(
            addresses::outfitLoad,
            +[](const detail::GameOutfit *outfit, int32_t, void *, UnusedOptions) { countLoad(*outfit, 1); });
        test::put(addresses::outfitRelease, +[](const detail::GameOutfit *outfit) { countLoad(*outfit, -1); });
        add(id, slot);
    }

    /* Another way to wear a piece that is worn. */
    void restyle(uint32_t id, uint32_t style) { std::ranges::find(worn_, id, &StyledPiece::id)->style = style; }

    /* How many lent outfits nobody has released. */
    [[nodiscard]] int32_t lent() const {
        int32_t all = 0;
        for (const Lender &lender : lenders_) {
            all += lender.loads;
        }
        return all;
    }

    [[nodiscard]] std::vector<uint32_t> worn() const {
        std::vector<uint32_t> ids;
        std::ranges::transform(worn_, std::back_inserter(ids), &StyledPiece::id);
        std::ranges::sort(ids);
        return ids;
    }

    [[nodiscard]] uint32_t styleOf(uint32_t id) const {
        const auto piece = std::ranges::find(worn_, id, &StyledPiece::id);
        return piece == worn_.end() ? 0 : piece->style;
    }

    bool hasRoom = true;  /* for another draft */
    bool isLoaded = true; /* whether the game has what it needs for new outfits */
    bool canLend = true;  /* whether the outfits of others finish loading */
    int32_t drafts = 0;   /* that nobody has freed */
    int32_t loads = 0;    /* of the outfit of the game, that nobody has released */

  private:
    static constexpr uint32_t draftNumber = 0x00050001;
    static constexpr uint32_t noDraft = 0x0000ffff;
    static constexpr uint32_t colourField = 0x73186832;
    static constexpr uint32_t garmentField = 0x00dca6e6;
    static constexpr uint64_t outfitId = 0x1122334455667788;
    static constexpr uint64_t gameOutfitId = 0x2233445566778899;
    static constexpr uint32_t outfitVariant = 7;

    struct StyledPiece {
        uint32_t id;
        uint32_t style;
    };

    struct Lender {
        uint64_t model;
        uint32_t variant;
        uint32_t piece;
        int32_t loads = 0;

        /* As in the game, the lower half is the variant. */
        [[nodiscard]] uint64_t id() const { return (model << 32U) | variant; }
    };

    struct Item {
        uint32_t id;
        uint32_t group;
        uint32_t kind[8];
        uint32_t tag[2];
    };

    struct Field {
        uint32_t kind;
        const uint32_t *values;
        uint16_t count;
    };

    struct Described {
        uint32_t id;
        uint32_t keys[2];
        Field fields[2];
    };

    struct DescribedEntry {
        uint32_t id;
        uint8_t unknown1[0xc];
        const Field *fields;
        uint16_t fieldCount;
        uint8_t unknown2[0x16];
    };

    struct Entry {
        uint32_t id;
        uint32_t unknown1;
        const uint32_t *type;
        uint64_t unknown2;
        uint32_t group;
        uint8_t unknown3[0x1c];
        const uint32_t *tags;
        uint16_t tagCount;
        uint8_t unknown4[0x26];
    };

    struct Property {
        uint32_t key;
        uint32_t unknown;
        uint16_t valueCount;
        const uint32_t *values;
    };

    struct Way {
        uint32_t style;
        uint8_t unknown[0xa4];
        const Property *properties;
        uint16_t propertyCount;
    };

    static constexpr uint32_t openTags[] = {5, 0x74077ca0};
    static constexpr Property openProperty = {.key = 0x2f77d9, .unknown = 0, .valueCount = 2, .values = openTags};

    struct Pattern {
        std::vector<uint32_t> styles;
        Property all;
        std::vector<Way> ways;
    };

    struct Piece {
        uint32_t id;
        uint32_t pattern;
        uint8_t unknown1[0x4];
        uint32_t wayCount;
        const Way *ways;
        ClothesSlot slot;
        uint8_t unknown2[0x14];
        const Property *properties;
        uint16_t propertyCount;
        uint8_t unknown3[0x1e];
    };

    struct Group {
        uint8_t states[16];
        uint32_t entries[16][3];
    };

    struct Table {
        uint8_t unknown[0x10];
        const Piece *pieces;
        uint32_t groupCount;
        const Group *groups;
    };

    struct WornEntry {
        const void *info;
        const StyledPiece *choice;
        uint8_t unknown[0x18];
    };

    struct WornGroup {
        WornEntry entries[3];
    };

    struct WornOutfit {
        uint8_t unknown[0x178];
        uint64_t id;
        uint32_t variant;
    };

    struct Look {
        uint8_t unknown[0x154];
        uint32_t outfitCount;
        const WornOutfit *const *outfits;
        uint32_t count;
        const WornGroup *groups[64];
    };

    struct Draft {
        uint64_t id;
        uint32_t variant;
        uint8_t unknown1[0x40];
        uint32_t count;
        const StyledPiece *pieces;
        uint8_t unknown2[0x28];
    };

    using UnusedOptions = detail::OutfitLoadOptions;

    static_assert(sizeof(DescribedEntry) == 0x30);
    static_assert(sizeof(Entry) == 0x68);
    static_assert(sizeof(Draft) == 0x80);
    static_assert(offsetof(Look, groups) == 0x168);
    static_assert(offsetof(Table, groups) == 0x20);

    struct Other {
        uint32_t number = 0;
        uint64_t handle = 0;
        std::vector<StyledPiece> worn;
        std::vector<WornGroup> groups;
        Look look = {};
    };

    static void show(Look &look, std::vector<WornGroup> &groups, const std::vector<StyledPiece> &worn) {
        groups.assign((worn.size() / 3) + 1, {});
        look.count = static_cast<uint32_t>(worn.size());
        for (uint32_t i = 0; i < worn.size(); i++) {
            groups[i / 3].entries[i % 3].choice = &worn[i];
            look.groups[i / 3] = &groups[i / 3];
        }
    }

    static bool isOther(const NativeContext *context) {
        return current_->other_.handle != 0 && context->args[0].u == current_->other_.handle;
    }

    void setWornOutfit(const detail::GameOutfit &outfit) {
        wornOutfit_ = {.id = outfit.id, .variant = outfit.variant};
        look_.outfitCount = 1;
        look_.outfits = &wornOutfitPointer_;
    }

    [[nodiscard]] bool isKnown(uint32_t piece) const {
        const bool isInOutfit = std::ranges::find(onlyInOutfit_, piece) != onlyInOutfit_.end();
        return isLent(piece) && (!isInOutfit || loads > 0 || wornOutfit_.id == gameOutfitId);
    }

    [[nodiscard]] bool isLent(uint32_t piece) const {
        const auto lender = std::ranges::find(lenders_, piece, &Lender::piece);
        return lender == lenders_.end() || (lender->loads > 0 && canLend);
    }

    static Lender *lenderOf(uint64_t outfit) {
        const auto lender =
            std::ranges::find_if(current_->lenders_, [=](const Lender &one) { return one.id() == outfit; });
        return lender == current_->lenders_.end() ? nullptr : &*lender;
    }

    /* Another variant of the model when there is no such one. */
    static detail::GameOutfit findOutfit(uint64_t model, uint32_t variant) {
        for (const Lender &lender : current_->lenders_) {
            if (lender.model == model && lender.variant == variant) {
                return {.id = lender.id(), .variant = variant};
            }
        }
        return {.id = model << 32U, .variant = 0};
    }

    static void countLoad(const detail::GameOutfit &outfit, int32_t change) {
        Lender *const lender = lenderOf(outfit.id);
        (lender ? lender->loads : current_->loads) += change;
    }

    /* Makes all pointers right again. */
    void connect() {
        entries_.clear();
        for (const Item &item : items_) {
            entries_.push_back({
                .id = item.id,
                .type = item.kind,
                .group = item.group,
                .tags = item.tag,
                .tagCount = 1,
            });
        }
        describedEntries_.clear();
        for (Described &item : described_) {
            item.fields[0].values = &item.keys[0];
            item.fields[1].values = &item.keys[1];
            item.fields[0].count = 1;
            item.fields[1].count = 1;
            describedEntries_.push_back({.id = item.id, .fields = item.fields, .fieldCount = 2});
        }
        const void *described = describedEntries_.data();
        const auto describedCount = static_cast<uint16_t>(describedEntries_.size());
        std::memcpy(catalog_ + 0x110, &described, sizeof described);
        std::memcpy(catalog_ + 0x118, &describedCount, sizeof describedCount);

        groups_.assign((pieces_.size() / 8) + 1, {});
        for (Group &group : groups_) {
            std::ranges::fill(group.states, 0x80);
        }
        for (uint32_t i = 0; i < pieces_.size(); i++) {
            groups_[i / 8].states[i % 8] = 1;
            groups_[i / 8].entries[i % 8][0] = pieces_[i].id;
            groups_[i / 8].entries[i % 8][1] = i;
        }
        table_ = {
            .pieces = pieces_.data(), .groupCount = static_cast<uint32_t>(groups_.size()), .groups = groups_.data()};

        show(look_, wornGroups_, worn_);
        show(other_.look, other_.groups, other_.worn);
        drafts_[1].count = static_cast<uint32_t>(draft_.size());
        drafts_[1].pieces = draft_.data();

        const void *entries = entries_.data();
        const auto count = static_cast<uint16_t>(entries_.size());
        const uint32_t number = 5;
        std::memcpy(catalog_ + 0x58, &entries, sizeof entries);
        std::memcpy(catalog_ + 0x60, &count, sizeof count);
        std::memcpy(fake::playerObject + 0x9c, &number, sizeof number);
        test::put(values::entityId, 0x9c);
        test::put(addresses::itemCatalog, &catalogPointer_);
        test::put(addresses::outfitPieces, &table_);
        test::put(addresses::outfitPieceFind, find);
        test::put(
            addresses::personLook,
            +[](uint32_t number) -> uintptr_t {
                const bool isOfOther = current_->other_.number != 0 && number == current_->other_.number;
                return reinterpret_cast<uintptr_t>(isOfOther ? &current_->other_.look : &current_->look_);
            });
        test::put(addresses::outfitDrafts, drafts_);
        test::put(addresses::outfitDraftLoad, load);
        test::put(natives::outfitDraftCreate, create);
        test::put(natives::outfitDraftCopy, copy);
        test::put(natives::outfitDraftAdd, addToDraft);
        test::put(natives::outfitDraftRemove, removeFromDraft);
        test::put(natives::outfitDraftFree, +[](NativeContext *) { current_->drafts--; });
        test::put(
            natives::outfitLoaded, +[](NativeContext *context) {
                const uint64_t id = context->args[0].u;
                const Lender *const lender = lenderOf(id);
                const bool isOfModel = id != 0 && (id & 0xffffffffU) == 0; /* see findOutfit() */
                context->result[0].u = id == gameOutfitId || isOfModel || (current_->isLoaded && id == outfitId) ||
                                       (lender && lender->loads > 0 && current_->canLend);
            });
        test::put(natives::pedWear, dress);
    }

    static uintptr_t find(uintptr_t /*table*/, uint32_t id) {
        const auto piece = std::ranges::find(current_->pieces_, id, &Piece::id);
        const bool isThere = piece != current_->pieces_.end() && current_->isLent(id);
        return isThere ? reinterpret_cast<uintptr_t>(&*piece) : 0;
    }

    static void create(NativeContext *context) {
        context->result[0].u = current_->hasRoom ? draftNumber : noDraft;
        current_->drafts += current_->hasRoom ? 1 : 0;
        current_->draft_.clear();
        current_->connect();
    }

    static void copy(NativeContext *context) {
        current_->draft_ = isOther(context) ? current_->other_.worn : current_->worn_;
        std::erase_if(current_->draft_, [](const StyledPiece &piece) { return !current_->isKnown(piece.id); });
        current_->connect();
        context->result[0].u = 1;
    }

    /* Another style of the same piece replaces the one before. */
    static void addToDraft(NativeContext *context) {
        const uint64_t added = context->args[1].u;
        const StyledPiece piece = {.id = static_cast<uint32_t>(added), .style = static_cast<uint32_t>(added >> 32U)};
        if (find(0, piece.id) == 0 || !current_->isKnown(piece.id)) {
            context->result[0].u = 0;
            return;
        }
        std::erase_if(current_->draft_, [piece](const StyledPiece &other) { return other.id == piece.id; });
        current_->draft_.push_back(piece);
        current_->connect();
        context->result[0].u = 1;
    }

    static void removeFromDraft(NativeContext *context) {
        const auto id = static_cast<uint32_t>(context->args[1].u);
        std::erase_if(current_->draft_, [id](const StyledPiece &piece) { return piece.id == id; });
        current_->connect();
    }

    static bool load(uint32_t draft, int32_t options, UnusedOptions /*unused*/) {
        current_->drafts_[1].id = outfitId;
        current_->drafts_[1].variant = outfitVariant;
        return draft == draftNumber && options == 6;
    }

    static void dress(NativeContext *context) {
        if (context->args[2].u == outfitId && context->args[3].u == outfitVariant) {
            (isOther(context) ? current_->other_.worn : current_->worn_) = current_->draft_;
            if (!isOther(context)) {
                current_->setWornOutfit({.id = outfitId, .variant = outfitVariant});
            }
            current_->connect();
        }
    }

    static inline FakeWardrobe *current_ = nullptr;

    std::deque<Item> items_; /* sorted by id */
    std::vector<Entry> entries_;
    FakeTexts texts_;
    std::deque<Described> described_; /* sorted by id */
    std::vector<DescribedEntry> describedEntries_;
    std::vector<Piece> pieces_;
    std::deque<Pattern> patterns_;
    std::vector<Group> groups_;
    std::vector<StyledPiece> worn_;
    std::vector<StyledPiece> draft_;
    std::vector<WornGroup> wornGroups_;
    Table table_ = {};
    WornOutfit wornOutfit_ = {};
    const WornOutfit *wornOutfitPointer_ = &wornOutfit_;
    std::vector<uint32_t> onlyInOutfit_;
    std::vector<Lender> lenders_;
    Look look_ = {};
    Other other_;
    Draft drafts_[2] = {};
    alignas(8) uint8_t catalog_[0x120] = {};
    const void *catalogPointer_ = catalog_;
};

} // namespace ol::test
