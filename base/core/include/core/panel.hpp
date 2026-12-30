#pragma once

#include "ol/box.hpp"
#include "ol/theme.hpp"

/* Where the menu panel, the one with the categories and its parts go on the stage. */

namespace ol {

/* Whether it is drawn in that design: see MenuDesign. */
inline bool isPrecise(const Theme &theme) {
    return theme.design == static_cast<int32_t>(MenuDesign::Precise);
}

/* Which of the rows in sight are headings, for a design in which those have another height. */
struct RowShape {
    uint32_t headings = 0; /* a bit for each row, the first one for the first row */
    bool isPart = false;   /* the page has more rows. The panel is then as high as without headings, so that it does not
                              move while the page scrolls */
};

struct Panel {
    Box frame;
    Box header;
    Box titleBar;
    Box firstRow;
    Box footer;
    Box hints; /* what the buttons do, outside of the frame unless hintsInside */
    bool hintsInside = false;
    float left; /* edges of the whole menu, with the categories */
    float right;
    float top;
    float radius;
    float scale;   /* of paddings and lines */
    float content; /* of text and icons, which shrink to fit low rows */
    int32_t rowCount;
    bool isPrecise;          /* see MenuDesign */
    uint32_t headings = 0;
    float headingLoss = 0.0F; /* how much lower they are than other rows */

    Panel(const Theme &theme, int32_t rowCount, const RowShape &shape = {});

    /* The panel with the categories. The page starts level with its title bar. It is left of the page, or right
     * of it in a menu on the right of the screen. */
    static Panel ofCategories(const Theme &theme, const Panel &page, int32_t rowCount, const RowShape &shape = {});

    [[nodiscard]] Box row(int32_t index) const {
        Box row = firstRow.moved(0.0F, static_cast<float>(index) * firstRow.height);
        if (headings != 0) {
            for (int32_t i = 0; i < index; i++) {
                row.y -= isHeading(i) ? headingLoss : 0.0F;
            }
            row.height -= isHeading(index) ? headingLoss : 0.0F;
        }
        return row;
    }

    [[nodiscard]] bool isHeading(int32_t index) const { return ((headings >> static_cast<uint32_t>(index)) & 1U) != 0; }

    /* For the precise design, whose lengths are those of a menu at 115 percent. The second one is in whole pixels of a
     * television with 1080 lines, and at least one: a thinner line would flicker. */
    [[nodiscard]] float at(float length) const { return scale * length / 1.15F; }
    [[nodiscard]] float whole(float length) const {
        const auto pixels = static_cast<int32_t>((at(length) * 0.5F) + 0.5F);
        return static_cast<float>(pixels > 0 ? 2 * pixels : 2);
    }

    /* The size of a text in it, which shrinks with low rows. */
    [[nodiscard]] int32_t letters(float size) const { return static_cast<int32_t>((content * size / 1.15F) + 0.5F); }

    /* A strip as wide as the panel: under it and the hints, or above it when there is no room for the highest one.
     * Without room there either, its height is 0. */
    [[nodiscard]] Box strip(const Theme &theme, float height, float highest) const;

    /* How many rows fit on the screen, up to the user's limit. */
    static int32_t fittingRows(const Theme &theme);

    /* How many rows a page may show without being higher than the panel with the categories. */
    static int32_t rowsBeside(const Theme &theme, int32_t categoryRows);

  private:
    void useShape(const Theme &theme, const RowShape &shape);
    void divide(const Theme &theme, int32_t headerHeight, int32_t footerHeight);
};

/* The card beside the menu: a title, a picture twice as wide as high, and a caption. */
struct Card {
    Box frame;
    Box title;
    Box picture;
    Box caption;

    Card(const Theme &theme, const Panel &panel);
};

/* Pulls the offsets back to where the panel stops at the edge of the screen. */
void fitOffsets(Theme &theme);

} // namespace ol
