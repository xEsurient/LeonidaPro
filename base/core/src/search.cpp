#include "core/search.hpp"

#include "core/keyboard.hpp"
#include "core/page_set.hpp"
#include "core/row_id.hpp"
#include "ol/feature.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

constexpr int32_t mostRowsFound = 100; /* with the headings */
constexpr int32_t mostPages = 1000;
constexpr int32_t mostLists = 64;

const Page *start; /* where the last search started */
char searched[(longestTyped * 3) + 1];
char title[sizeof searched + 8];

/* The pages with an `opened` function on the way to a row, from the outside in. They have to be opened again before the
 * row is used, as others fill the same rows. */
struct OpenedPages {
    static constexpr int32_t most = 4;

    const Page *pages[most] = {};

    [[nodiscard]] bool isEmpty() const { return !pages[0]; }

    /* Returns false when there is no room for one more. */
    bool add(const Page &page) {
        for (const Page *&place : pages) {
            if (!place) {
                place = &page;
                return true;
            }
        }
        return false;
    }

    void openAll() const {
        for (const Page *page : pages) {
            if (page) {
                page->opened(*page);
            }
        }
    }
};

struct Origin {
    const Page *page = nullptr;
    int32_t row = 0;
    OpenedPages opened;
    Texture (*picture)(const Item &item) = nullptr; /* of the page then, as another list may use the page later */
};

Item found[mostRowsFound];
char labels[mostRowsFound][128];        /* the pages may write others over theirs */
Origin origins[mostRowsFound];         /* of each row. A heading has no page */

Texture pictureOf(const Item &item) {
    const auto picture = origins[&item - found].picture;
    return picture ? picture(item) : Texture{};
}

Page results = {.title = title, .picture = pictureOf};

/* Whether a text starts with a word, which ends at a space. */
bool startsWithWord(const char *text, const char *word) {
    while (*word != '\0' && *word != ' ') {
        if (*text == '\0' || nextPlainLetter(text) != nextPlainLetter(word)) {
            return false;
        }
    }
    return true;
}

bool hasWord(const char *text, const char *word) {
    for (; *text != '\0'; nextPlainLetter(text)) {
        if (startsWithWord(text, word)) {
            return true;
        }
    }
    return false;
}

/* Each word is in the label, or in the words that the item is also found by. */
bool hasAllWords(const Item &item, const char *words) {
    const char *const more = item.searchWords() ? item.searchWords() : "";
    while (*words != '\0') {
        if (*words != ' ' && !hasWord(item.label(), words) && !hasWord(more, words)) {
            return false;
        }
        while (*words != '\0' && *words != ' ') {
            words++;
        }
        while (*words == ' ') {
            words++;
        }
    }
    return true;
}

/* Whether a text has a word as one of its own, from its first letter to its last. */
bool hasWholeWord(const char *text, const char *word) {
    const auto isEnd = [](char letter) { return letter == '\0' || letter == ' '; };
    while (*text != '\0') {
        const char *rest = text;
        const char *wanted = word;
        while (!isEnd(*wanted) && !isEnd(*rest) && nextPlainLetter(rest) == nextPlainLetter(wanted)) {
        }
        if (isEnd(*wanted) && isEnd(*rest)) {
            return true;
        }
        while (!isEnd(*text)) {
            text++;
        }
        while (*text == ' ') {
            text++;
        }
    }
    return false;
}

/* Whether a word of the text is a whole one of those that the item is also found by, such as a make. */
bool isNamedBy(const Item &item, const char *words) {
    if (!item.searchWords()) {
        return false;
    }
    while (*words != '\0') {
        if (*words != ' ' && hasWholeWord(item.searchWords(), words)) {
            return true;
        }
        while (*words != '\0' && *words != ' ') {
            words++;
        }
        while (*words == ' ') {
            words++;
        }
    }
    return false;
}

/* Finds the rows that lead from one page to another. It does not open any page on the way. */
class WayFinder {
  public:
    explicit WayFinder(const Page &wanted) : wanted_(wanted) {}

    /* Adds their names to the path. Returns false when there is no way. */
    bool follow(const Page &from, RowPath &path) {
        if (!visit(from, 0)) {
            return false;
        }
        for (int32_t i = 0; i < depth_; i++) {
            char id[rowIdCapacity];
            TextWriter out(id);
            writeRowId(out, *pages_[i], *rows_[i]);
            path = path.with(id);
        }
        return depth_ == 0 || path;
    }

  private:
    // NOLINTNEXTLINE(misc-no-recursion): never deeper than mostSteps
    bool visit(const Page &page, int32_t depth) {
        if (&page == &wanted_) {
            depth_ = depth;
            return true;
        }
        if (depth == FoundPage::mostSteps || isOnWay(page, depth)) {
            return false;
        }
        pages_[depth] = &page;
        for (const Item &item : page.items) {
            const bool leadsOn = item.kind() == ItemKind::Submenu && item.isAvailable() &&
                                 (&item.page() == &wanted_ || !item.page().opened || item.page().hasFixedRows);
            if (leadsOn) {
                rows_[depth] = &item;
                if (visit(item.page(), depth + 1)) {
                    return true;
                }
            }
        }
        return false;
    }

    /* Some pages lead back to others. */
    [[nodiscard]] bool isOnWay(const Page &page, int32_t depth) const {
        for (int32_t i = 0; i < depth; i++) {
            if (pages_[i] == &page) {
                return true;
            }
        }
        return false;
    }

    const Page &wanted_;
    const Page *pages_[FoundPage::mostSteps] = {};
    const Item *rows_[FoundPage::mostSteps] = {};
    int32_t depth_ = 0;
};

/* Goes through a page and the ones below it. Long lists come last, so that they leave room for the other rows. */
class Finder {
  public:
    enum class Rows : uint8_t { All, WithMoreWords, Others };

    /* Adds what it finds below the rows that are there already. */
    void visitAll(const Page &first, Rows wanted) {
        wanted_ = wanted;
        seen_.clear();
        listCount_ = 0;
        OpenedPages opened;
        if (first.opened && (isSteady(first) || first.usesLongList)) {
            opened.add(first);
        }
        visit(first, opened);
        for (int32_t i = 0; i < listCount_; i++) {
            const Page &list = *lists_[i];
            seen_.forgetOpened(); /* each list goes to them again */
            OpenedPages listOpened;
            listOpened.add(list);
            list.opened(list);
            visit(list, listOpened);
        }
    }

    [[nodiscard]] int32_t rows() const { return rows_; }

    /* Whether the text names what a found row is also found by. */
    [[nodiscard]] bool hasNamedRow() const { return hasNamedRow_; }

  private:
    [[nodiscard]] bool isWanted(const Item &item) const {
        return wanted_ == Rows::All || (wanted_ == Rows::WithMoreWords) == (item.searchWords() != nullptr);
    }

    // NOLINTNEXTLINE(misc-no-recursion): it goes to each page once for a list
    void visit(const Page &page, const OpenedPages &opened) {
        if (!seen_.add(page)) {
            return;
        }
        addRowsOf(page, opened);
        for (const Item &item : page.items) {
            if (item.kind() == ItemKind::Submenu && item.isAvailable()) {
                visitBelow(item.page(), opened);
            }
        }
    }

    // NOLINTNEXTLINE(misc-no-recursion): as above
    void visitBelow(const Page &page, OpenedPages opened) {
        if (!page.opened) {
            visit(page, opened);
        } else if (!isSteady(page)) {
            return;
        } else if (page.keepsRows && opened.isEmpty()) {
            if (listCount_ < mostLists) {
                lists_[listCount_++] = &page;
            }
        } else if (opened.add(page)) {
            page.opened(page);
            visit(page, opened);
        }
    }

    void addRowsOf(const Page &page, const OpenedPages &opened) {
        bool hasHeading = &page == start && rows_ == 0;
        for (int32_t row = 0; row < page.items.size(); row++) {
            const Item &item = page.items[row];
            if (item.kind() == ItemKind::Section || !isWanted(item) || !hasAllWords(item, searched)) {
                continue;
            }
            hasNamedRow_ = hasNamedRow_ || isNamedBy(item, searched);
            constexpr int32_t mostAtOnce = 3; /* a heading, a row, and the note at the end */
            if (rows_ + mostAtOnce > mostRowsFound) {
                if (!isFull_) {
                    add(Info("There is more: add a word", nullptr), {});
                }
                isFull_ = true;
                return;
            }
            if (!hasHeading) {
                addHeading(page, opened);
                hasHeading = true;
            }
            add(item, {.page = &page, .row = row, .opened = opened});
        }
    }

    /* Several lists have groups with the same names. */
    void addHeading(const Page &page, const OpenedPages &opened) {
        TextWriter heading(labels[rows_]);
        if (const Page *const list = opened.pages[0]; list && list != &page && list != start) {
            heading.append(list->title, ": ");
        }
        heading.append(page.title);
        add(Section(heading.text()), {});
    }

    void add(const Item &item, const Origin &origin) {
        const bool isShared = !origin.opened.isEmpty();
        found[rows_] = isShared ? item.named(TextWriter(labels[rows_]).append(item.label()).text()) : item;
        origins[rows_] = origin;
        origins[rows_++].picture = origin.page ? origin.page->picture : nullptr;
    }

    static inline PageSet<mostPages> seen_;
    static inline const Page *lists_[mostLists];
    int32_t listCount_ = 0;
    bool isFull_ = false;
    Rows wanted_ = Rows::All;
    bool hasNamedRow_ = false;
    int32_t rows_ = 0;
};

/* The row of an origin, whose pages are open. A page that is not steady may have other rows by now, so there it is the one
 * with the name that was found, or nullptr when that is gone. */
const Item *rowOf(const Origin &origin, const Item &item) {
    const List<const Item> rows = origin.page ? origin.page->items : List<const Item>{};
    if (!origin.page || !origin.page->usesLongList) {
        return rows.contains(origin.row) ? &rows[origin.row] : &item;
    }
    if (rows.contains(origin.row) && sameText(rows[origin.row].label(), item.label())) {
        return &rows[origin.row];
    }
    for (const Item &row : rows) {
        if (sameText(row.label(), item.label())) {
            return &row;
        }
    }
    return nullptr;
}

} // namespace

bool isSearchPage(const Page &page) {
    return &page == &results;
}

/* Pages share their rows, so those on the way are opened again first. */
PageRow openFound(const Item &item) {
    const Origin &origin = origins[&item - found];
    origin.opened.openAll();
    static constexpr Item gone = Info("", nullptr);
    const Item *const row = rowOf(origin, item);
    if (!row) {
        return {.page = &results, .item = &gone};
    }
    return {.page = row == &item ? &results : origin.page, .item = row};
}

/* From one opened page to the next, and then to the row. */
RowPath pathOfFound(const Item &item) {
    const PageRow row = openFound(item);
    if (row.page == &results) {
        return {};
    }
    const Page *from = &menuDefinition.firstPage;
    RowPath path;
    for (const Page *const page : origins[&item - found].opened.pages) {
        if (page && !WayFinder(*page).follow(*from, path)) {
            return {};
        }
        from = page ? page : from;
    }
    if (!WayFinder(*row.page).follow(*from, path)) {
        return {};
    }
    char id[rowIdCapacity];
    TextWriter out(id);
    writeRowId(out, *row.page, *row.item);
    return path.with(id);
}

const char *lastSearch() {
    return searched;
}

const Page &search(const Page &page, const char *text) {
    if (&page != &results) {
        start = &page;
    } else if (start->opened) {
        start->opened(*start); /* its rows may have changed since */
    }
    TextWriter(searched).append(text);
    TextWriter(title).append("Search: ", searched);
    Finder finder;
    finder.visitAll(*start, Finder::Rows::All);
    if (finder.hasNamedRow()) {
        /* The text names a make or the like: what it stands for goes above the other rows with that word. */
        finder = {};
        finder.visitAll(*start, Finder::Rows::WithMoreWords);
        finder.visitAll(*start, Finder::Rows::Others);
    }
    if (finder.rows() == 0) {
        found[0] = Info("Nothing found", nullptr);
        origins[0] = {};
        results.items = {found, 1};
    } else {
        results.items = {found, finder.rows()};
    }
    return results;
}

} // namespace ol
