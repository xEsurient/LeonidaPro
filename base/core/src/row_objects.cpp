#include "core/row_objects.hpp"

#include "core/images.hpp"
#include "ol/icons.hpp"

namespace ol {

namespace {

constexpr uint32_t white = 0xFFFFFF;

/* In stage units at a scale of 100%. */
constexpr float headingSize = 32.0F;
constexpr float labelAfterIcon = 66.0F;
constexpr float labelAfterMark = 48.0F;
constexpr float iconSize = 42.75F;
constexpr float iconMiddle = 36.7F;
constexpr float markSize = 28.0F;
constexpr float markMiddle = 27.0F;
constexpr float submenuArrow = 45.0F; /* what it takes at the right end */

/* A disc of one color on another disc gets a thin edge from it, so that it can be seen on a ground of its own color. */
constexpr float insideEdge = 0.86F;

constexpr bool hasEdge(const Icon &look) {
    return look.texture == icons::disc && (look.back == icons::disc || look.back == icons::discDark);
}

} // namespace

/* The engine leaves some room at both ends of a field. */
bool LongLabel::fits(const gfx::Text &field, const TextSpan &span) const {
    constexpr float ends = 5.0F;
    field.place(Html(Align::Left, span).text(), {.width = room_, .height = static_cast<float>(span.size) * 2.0F});
    return field.textWidth() + ends <= room_;
}

/* The start of the next letter, which can be more than one byte. */
int32_t LongLabel::after(int32_t letter) const {
    letter++;
    while ((static_cast<uint8_t>(text_[letter]) & 0xC0U) == 0x80U) {
        letter++;
    }
    return letter;
}

/* As many letters as there is room for. */
void LongLabel::cut(const gfx::Text &field, TextSpan span) {
    int32_t starts[sizeof text_];
    int32_t letters = 0;
    for (int32_t at = 0; text_[at] != '\0'; at = after(at)) {
        starts[letters++] = at;
    }
    span.text = short_;
    const auto shorten = [&](int32_t kept) {
        int32_t end = starts[kept];
        while (end > 0 && text_[end - 1] == ' ') {
            end--;
        }
        TextWriter out(short_);
        for (int32_t i = 0; i < end; i++) {
            out.append(text_[i]);
        }
        out.append("...");
    };
    int32_t good = 0;
    int32_t bad = letters;
    while (bad - good > 1) {
        const int32_t middle = (good + bad) / 2;
        shorten(middle);
        (fits(field, span) ? good : bad) = middle;
    }
    shorten(good);
}

void LongLabel::fit(const gfx::Text &field, const TextSpan &span) {
    constexpr float sizes[] = {1.0F, 0.9F, 0.8F};
    TextSpan smaller = span;
    isCut_ = false;
    for (const float part : sizes) {
        smaller.size = size_ = static_cast<int32_t>(static_cast<float>(span.size) * part);
        if (fits(field, smaller)) {
            return;
        }
    }
    isCut_ = text_[0] != '\0';
    if (isCut_) {
        cut(field, smaller);
    }
}

/* Letter by letter, with a rest at both ends. */
void LongLabel::move(const gfx::Text &field, const Box &row, TextSpan span) {
    constexpr int32_t rest = 45; /* renders */
    constexpr int32_t step = 5;
    renders_++;
    if (renders_ >= (first_ == 0 || isAtEnd_ ? rest : step)) {
        renders_ = 0;
        first_ = isAtEnd_ ? 0 : after(first_);
        span.text = &text_[first_];
        isAtEnd_ = first_ != 0 && fits(field, span);
    }
    span.text = &text_[first_];
    field.place(Html(Align::Left, span).text(), row);
}

void LongLabel::place(const gfx::Text &field, const Box &row, const TextSpan &span, bool isMoving) {
    if (room_ != row.width || wanted_ != span.size || font_ != span.font || !sameText(text_, span.text)) {
        TextWriter(text_).append(span.text);
        room_ = row.width;
        wanted_ = span.size;
        font_ = span.font;
        fit(field, span);
        isMoving = false; /* from the start */
    }
    TextSpan shown = span;
    shown.size = size_;
    const Box line = textLine(row, size_);
    if (isCut_ && isMoving) {
        shown.text = text_;
        move(field, line, shown);
        return;
    }
    first_ = 0;
    isAtEnd_ = false;
    renders_ = 0;
    shown.text = isCut_ ? short_ : text_;
    field.place(Html(Align::Left, shown).text(), line);
}

void showIcon(gfx::Image &image, uint32_t texture, const Box &box) {
    if (texture == 0) {
        image.hide();
        return;
    }
    image.show(iconUrl(texture).text(), texture);
    image.poll();
    image.place(box);
}

void RowObjects::updateIcon(const Panel &panel, const Box &box, const Icon &look) {
    const float size = panel.content * (look.isMark != 0 ? markSize : iconSize);
    placeIcon(look, box.x + (panel.scale * (look.isMark != 0 ? markMiddle : iconMiddle)), box.y + (box.height * 0.5F), size);
}

void RowObjects::placeIcon(const Icon &look, float x, float y, float size) {
    const Box place = {.x = x - (size * 0.5F), .y = y - (size * 0.5F), .width = size, .height = size};
    showIcon(iconBack, look.back, place);
    const float inner = hasEdge(look) ? size * insideEdge : size;
    showIcon(icon, look.texture, {.x = x - (inner * 0.5F), .y = y - (inner * 0.5F), .width = inner, .height = inner});
    if (iconColor != look.color) {
        iconColor = look.color;
        iconTint.set(look.color ? look.color : white);
    }
}

void RowObjects::updateHeading(const RowPainter &painter, const RowStyle &style, int32_t index,
                               const ViewRow &row) const {
    const Panel &panel = painter.panel();
    const int32_t size = fontSize(panel, headingSize);
    const Html html(Align::Center, {.text = row.label, .size = size, .color = style.heading, .font = style.font});
    label.place(html.text(), textLine(panel.row(index), size));
    value.setVisible(false);
    hideIcon();
    painter.drawHeadingLines(index, label.textWidth());
}

/* Shows a choice with its position, or only one of them when both would cover the label. A long name gets smaller. */
void RowObjects::showChoice(const Box &box, const TextSpan &name, const ViewRow &row, float space) const {
    const float gap = static_cast<float>(name.size) * 0.4F;
    const auto fits = [&] { return value.textWidth() + gap < space; };
    if (row.choices > 0) {
        value.place(Html(name, row.position, row.choices).text(), box);
        if (fits()) {
            return;
        }
    }
    value.place(Html(Align::Right, name).text(), box, name.text[0] != '\0');
    if (fits()) {
        return;
    }
    constexpr float smaller[] = {0.85F, 0.7F, 0.55F};
    for (const float part : smaller) {
        TextSpan small = name;
        small.size = static_cast<int32_t>(static_cast<float>(name.size) * part);
        value.place(Html(Align::Right, small).text(), box);
        if (fits()) {
            return;
        }
    }
    if (row.choices == 0) {
        value.setVisible(false);
        return;
    }
    const TextSpan none = {.text = "", .size = name.size, .color = name.color};
    value.place(Html(none, row.position, row.choices).text(), box);
    value.setVisible(fits());
}

/* The value and the control. `labelEnd` is where the label ends. */
void RowObjects::updateValue(const RowPainter &painter, const RowStyle &style, int32_t index, const ViewRow &row,
                             float labelEnd) const {
    const Panel &panel = painter.panel();
    const int32_t size = fontSize(panel, textSize);
    const TextSpan text = {
        .text = row.value,
        .size = size,
        .color = row.disabled ? style.disabledOf(row) : style.value,
        .font = style.font,
    };
    Align align = Align::Right;
    Box box = textLine(panel.row(index), size);
    const float right = box.right();
    box.width -= panel.scale * paddingRight;
    switch (row.control) {
    case Control::Submenu:
        painter.drawSubmenuArrow(index);
        break;
    case Control::Switch:
        painter.drawSwitch(index, row.on);
        break;
    case Control::Slider:
        painter.drawSlider(index, labelEnd, row.fill);
        align = Align::Center;
        box.width = 2.0F * panel.scale * RowPainter::sliderTextMiddle;
        box.x = right - box.width;
        break;
    case Control::Choice:
        painter.drawChoiceArrows(index);
        box.width = right - box.x - (panel.scale * RowPainter::choiceTextEnd);
        showChoice(box, text, row, box.right() - labelEnd);
        return;
    default:
        break;
    }
    value.place(Html(align, text).text(), box, row.value[0] != '\0');
}

void RowObjects::update(const RowPainter &painter, const RowStyle &style, int32_t index, const ViewRow &row) {
    const Panel &panel = painter.panel();
    const Box box = panel.row(index);
    const int32_t size = fontSize(panel, textSize);
    const float indent = panel.scale * (row.icon.texture == 0   ? paddingLeft
                                        : row.icon.isMark != 0 ? labelAfterMark
                                                               : labelAfterIcon);
    updateIcon(panel, box, row.icon);

    const bool isSubmenu = row.control == Control::Submenu;
    Box text = box;
    text.x += indent;
    text.width -= indent + (panel.scale * (isSubmenu ? submenuArrow : paddingRight));
    const TextSpan name = {
        .text = row.label, .size = size, .color = row.disabled ? style.disabledOf(row) : style.label, .font = style.font};
    if (row.value[0] == '\0' && (isSubmenu || row.control == Control::None)) {
        longLabel.place(label, text, name, row.selected);
    } else {
        label.place(Html(Align::Left, name).text(), textLine(text, size));
    }
    const float labelEnd = text.x + label.textWidth();
    updateValue(painter, style, index, row, row.changed ? painter.drawChangedDot(index, labelEnd) : labelEnd);
}

} // namespace ol
