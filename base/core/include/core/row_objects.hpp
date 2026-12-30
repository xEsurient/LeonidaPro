#pragma once

#include "core/html.hpp"
#include "core/view.hpp"
#include "core/widget.hpp"
#include "ol/gfx.hpp"

/* The texts and icons of the rows, which every design puts in its own places. */

namespace ol {

/* Text for one text field. */
class Html {
  public:
    Html(Align align, const TextSpan &span) {
        TextWriter out(text_);
        writeHtmlLine(out, align, {&span, 1});
    }

    Html(const TextSpan &name, int32_t position, int32_t count) {
        TextWriter out(text_);
        writeHtmlChoice(out, name, position, count);
    }

    [[nodiscard]] const char *text() const { return text_; }

  private:
    char text_[htmlCapacity];
};

/* Layout of the present design, in stage units at a scale of 100%. */
inline constexpr float textSize = 34.0F;
inline constexpr float paddingLeft = 13.7F;
inline constexpr float paddingRight = 17.1F;

inline int32_t fontSize(const Panel &panel, float size) {
    return static_cast<int32_t>(panel.content * size);
}

/* How the texts of all rows look. */
struct RowStyle {
    uint32_t heading;
    uint32_t label;
    uint32_t value;
    TextFont font;
    uint32_t disabled;
    uint32_t disabledSelected;

    [[nodiscard]] uint32_t disabledOf(const ViewRow &row) const { return row.selected ? disabledSelected : disabled; }
};

/* A line of text goes in the middle of a box, or around the height y of a box that has no height. The field always has one,
 * as the engine leaves out letters that it has no room for, and in a field with a height of 0 that is all of them. */
inline Box textLine(const Box &box, int32_t size) {
    constexpr float lineHeight = 1.45F; /* of the font size */
    constexpr float roomy = 2.0F;
    Box line = box.moved(0.0F, (box.height - (static_cast<float>(size) * lineHeight)) * 0.5F);
    if (box.height <= 0.0F) {
        line.height = static_cast<float>(size) * roomy;
    }
    return line;
}

/* A name that is too long for its row gets a little smaller. When that is not enough, its end is left out, and in the
 * selected row it moves along. It measures only when something changed, not in each render. */
class LongLabel {
  public:
    void place(const gfx::Text &field, const Box &row, const TextSpan &span, bool isMoving);

  private:
    [[nodiscard]] bool fits(const gfx::Text &field, const TextSpan &span) const;
    void fit(const gfx::Text &field, const TextSpan &span);
    void cut(const gfx::Text &field, TextSpan span);
    void move(const gfx::Text &field, const Box &row, TextSpan span);
    [[nodiscard]] int32_t after(int32_t letter) const;

    char text_[sizeof(ViewRow::label)] = {};
    char short_[sizeof(ViewRow::label) + 4] = {}; /* with the dots */
    float room_ = 0.0F;
    int32_t wanted_ = 0; /* the size that it would like to have */
    TextFont font_ = {};
    int32_t size_ = 0;
    bool isCut_ = false;
    int32_t first_ = 0; /* the letter that it has moved to */
    bool isAtEnd_ = false;
    int32_t renders_ = 0; /* since it moved */
};

/* The objects of one row. */
struct RowObjects {
    LongLabel longLabel;
    gfx::Text label;
    gfx::Text value;
    gfx::Image iconBack;
    gfx::Image icon;
    gfx::Tint iconTint;
    uint32_t iconColor = 0;

    bool createIcons(const gfx::Object &menu) {
        return iconBack.create(menu) && icon.create(menu) && iconTint.create(icon.object());
    }

    bool createTexts(const gfx::Object &menu, const gfx::TextShadow &shadow) {
        return label.create(menu, shadow) && value.create(menu, shadow);
    }

    void hideIcon() const {
        icon.hide();
        iconBack.hide();
    }

    void hide() const {
        label.setVisible(false);
        value.setVisible(false);
        hideIcon();
    }

    void release() {
        label.release();
        value.release();
        iconBack.release();
        icon.release();
        iconTint.release();
    }

    /* Around a point. */
    void placeIcon(const Icon &look, float x, float y, float size);
    void updateIcon(const Panel &panel, const Box &box, const Icon &look);
    void updateHeading(const RowPainter &painter, const RowStyle &style, int32_t index, const ViewRow &row) const;
    void update(const RowPainter &painter, const RowStyle &style, int32_t index, const ViewRow &row);

  private:
    void updateValue(const RowPainter &painter, const RowStyle &style, int32_t index, const ViewRow &row,
                     float labelEnd) const;
    void showChoice(const Box &box, const TextSpan &name, const ViewRow &row, float space) const;
};

/* Hides it for texture 0. */
void showIcon(gfx::Image &image, uint32_t texture, const Box &box);

} // namespace ol
