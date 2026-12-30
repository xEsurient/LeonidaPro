#pragma once

#include "core/panel.hpp"
#include "core/row_objects.hpp"
#include "core/view.hpp"
#include "ol/gfx.hpp"

/* The precise design: near black, with groups of rows on cards, thin lines, and what is on in the last line. Its lengths are
 * in stage units of a menu at 115 percent: see Panel::at. */

namespace ol {

/* Sizes of texts, about those of the present design, which has 34 at a scale of 100% for rows, values and titles. */
namespace lengths {

inline constexpr float rowText = 39.0F;
inline constexpr float valueText = 37.0F;
inline constexpr float headingText = 36.0F;
inline constexpr float titleText = 39.0F;
inline constexpr float pathText = 36.0F; /* also of the place in the page, and of the caption of the card */
inline constexpr float hintText = 32.0F; /* also of the explanation */
inline constexpr float countText = 31.0F; /* the first line of the last one, and the second */
inline constexpr float smallText = 28.0F;
inline constexpr float titleMiddle = 38.0F; /* from the top of the bar */

} // namespace lengths

struct PreciseColors {
    uint32_t background;
    uint32_t card;
    uint32_t line;    /* between rows */
    uint32_t edge;    /* of a card */
    uint32_t outline; /* of the panel */
    uint32_t off;     /* what is not filled of a control */
    uint32_t offSelected;
    uint32_t knob;
    uint32_t faint; /* arrows */
    uint32_t track; /* of the scroll bar, and what moves on it */
    uint32_t thumb;
    uint32_t title;
    uint32_t label;
    uint32_t value;
    uint32_t soft;
    uint32_t heading;
    uint32_t disabled;
    uint32_t accent;    /* light enough for a thin line on a card */
    uint32_t selection; /* the line around the selected row */
    uint32_t selected;  /* its fill */
    double alpha;       /* of the background */
    TextFont titleFont;
    TextFont rowFont;
};

/* The colors that the player chose stay. All others are the same in every theme but for the accent. */
PreciseColors preciseColorsOf(const Theme &theme);

/* Draws on one panel. */
class PrecisePainter {
  public:
    PrecisePainter(const Panel &panel, const gfx::Shape &shape, const PreciseColors &colors)
        : panel_(panel), shape_(shape), colors_(colors) {}

    /* Behind everything: a sheet with a thin edge. */
    void drawSheet(const gfx::Shape &sheet, const Box &box, double alpha) const;

    /* The line under the header. */
    void drawHeaderLine() const;
    void drawCards(List<const ViewRow> rows, bool isFocused) const;
    void drawScrollbar(int32_t scroll, int32_t total) const;
    void drawFooterLine() const;

    /* The card beside the menu. */
    void drawPictureCard(const gfx::Shape &sheet, const Card &card) const;

    /* The page before, an arrow, the page and the place in it. */
    void placeTitle(const gfx::Text &path, const gfx::Text &title, const gfx::Text &position, LongLabel &longTitle,
                    const View &view) const;

    /* In the middle of the bar, for the categories. */
    void placeName(const gfx::Text &field, const char *name) const;

    void updateRows(RowObjects (&objects)[mostRows], List<const ViewRow> rows) const;

    /* A line of text whose left or right end is at x, around the height y. */
    void place(const gfx::Text &field, Align align, const TextSpan &span, float x, float y, float room) const;

    [[nodiscard]] const Panel &panel() const { return panel_; }
    [[nodiscard]] const gfx::Shape &shape() const { return shape_; }
    [[nodiscard]] const PreciseColors &colors() const { return colors_; }

  private:
    void drawOutlined(const gfx::Shape &shape, const Box &box, float radius, uint32_t line, uint32_t fill) const;
    void drawArrow(float x, float y, float size, float thickness, float side, uint32_t color) const;
    void updateRow(RowObjects &object, const Box &box, const ViewRow &row) const;
    void updateValue(const RowObjects &object, const Box &box, const ViewRow &row, float labelEnd) const;
    void placeChoice(const gfx::Text &field, const ViewRow &row, const TextSpan &span, float x, float y, float room) const;
    void drawSwitch(float right, float middle, bool isOn) const;
    void drawSlider(float right, float middle, float left, const ViewRow &row) const;

    const Panel &panel_;
    const gfx::Shape &shape_;
    const PreciseColors &colors_;
};

/* The last line of the menu: how many features are on and which, the version, and who made it. */
class LastLine {
  public:
    bool create(const gfx::Object &menu, const gfx::TextShadow &shadow);
    void release();
    void hide() const;
    void show(const PrecisePainter &painter, const View &view);

  private:
    /* What the names were cut for. */
    struct Fit {
        ActiveList list;
        float room = 0.0F;
        int32_t size = 0;
        TextFont font = TextFont::Condensed;
    };

    void fit(const PrecisePainter &painter);
    void write(int32_t names);
    [[nodiscard]] bool fits(const PrecisePainter &painter) const;

    gfx::Text count_;
    gfx::Text names_;
    gfx::Text version_;
    gfx::Text credit_;
    Fit fit_;
    bool isFitted_ = false;
    char text_[200] = {};
};

} // namespace ol
