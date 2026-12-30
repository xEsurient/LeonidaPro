#include "core/precise.hpp"

#include "core/own_look.hpp"
#include "ol/color.hpp"
#include "ol/feature.hpp"

namespace ol {

namespace {

constexpr double nearlyFull = 0.9; /* an opacity from which on nothing shines through that can be seen */

constexpr float labelLeft = 30.0F; /* also from the right edge to the end of a row */
constexpr float labelAfterIcon = 80.0F;
constexpr float labelAfterMark = 66.0F;
constexpr float iconMiddle = 49.0F;
constexpr float iconSize = 42.0F;
constexpr float markSize = 29.0F;
constexpr float edgeText = 26.0F; /* of the title, the headings, and the last line */
constexpr float cardSide = 12.0F;
constexpr float cardRadius = 10.0F;
constexpr float thin = 1.2F;
constexpr float strong = 2.4F;

constexpr float choiceTextEnd = 24.0F;
constexpr float switchWidth = 54.0F;
constexpr float sliderStart = 270.0F;
constexpr float sliderEnd = 98.0F;
constexpr float shortestSlider = 100.0F;
constexpr float gap = 14.0F; /* between a label and what follows */

constexpr float readableLine = 5.6F; /* the contrast of a thin line in the color of a theme */

uint32_t ownColor(const Theme &theme, ColoredPart part, uint32_t usual) {
    const uint32_t own = theme.colors[static_cast<int32_t>(part)];
    return own != noColor ? own : usual;
}

/* 40 percent in the settings is what this design has at first. From there it goes to both ends as usual. */
double backgroundAlpha(int32_t percent) {
    constexpr double usual = 0.97;
    constexpr int32_t initial = layout::backgroundOpacity.initial;
    if (percent <= initial) {
        return usual * percent / initial;
    }
    return usual + ((1.0 - usual) * (percent - initial) / (100 - initial));
}

} // namespace

PreciseColors preciseColorsOf(const Theme &theme) {
    const Accent &accent = accentOf(theme);
    const ThemeDetails::Precise &usual = detailsOf(theme).precise;
    const uint32_t usualBackground = usual.background;
    const uint32_t usualText = usual.title;
    const bool isOwn = isOwnAccent(theme);
    const uint32_t background = ownColor(theme, ColoredPart::Background, isOwn ? accent.background : usualBackground);
    const uint32_t text = isOwn ? accent.text : usualText;
    PreciseColors colors = {
        .background = usualBackground,
        .card = usual.card,
        .line = usual.line,
        .edge = usual.edge,
        .outline = usual.outline,
        .off = usual.off,
        .offSelected = usual.offSelected,
        .knob = usual.knob,
        .faint = usual.faint,
        .track = usual.track,
        .thumb = usual.thumb,
        .title = usualText,
        .label = usual.label,
        .value = usual.value,
        .soft = usual.soft,
        .heading = usual.heading,
        .disabled = usual.disabled,
        .accent = accent.left,
        .selection = 0,
        .selected = 0,
        .alpha = backgroundAlpha(theme.backgroundOpacity),
        .titleFont = static_cast<TextFont>(theme.titleFont),
        .rowFont = static_cast<TextFont>(theme.rowFont),
    };
    if (background != usualBackground || text != usualText) {
        colors.background = background;
        colors.card = mixed(background, text, 0.05F);
        colors.line = mixed(background, text, 0.13F);
        colors.edge = mixed(background, text, 0.16F);
        colors.outline = mixed(background, text, 0.2F);
        colors.off = mixed(background, text, 0.2F);
        colors.offSelected = mixed(background, text, 0.28F);
        colors.faint = mixed(background, text, 0.54F);
        colors.track = mixed(background, text, 0.11F);
        colors.thumb = mixed(background, text, 0.46F);
        colors.title = text;
        colors.label = mixed(background, text, 0.95F);
        colors.value = mixed(background, text, 0.81F);
        colors.soft = mixed(background, text, 0.64F);
        colors.heading = colors.soft;
        colors.knob = colors.soft;
    }
    /* That of the first theme was chosen by eye. */
    constexpr uint32_t firstAccent = 0xE8486F;
    constexpr uint32_t firstAsLine = 0xF0708F;
    const auto asLine = [&](uint32_t color) {
        return color == firstAccent && background == usualBackground ? firstAsLine : readable(color, colors.card, readableLine);
    };
    const auto lineOf = [&](ColoredPart part, uint32_t chosen) {
        const bool isChosen = chosen != 0 && background == usualBackground && ownColor(theme, part, noColor) == noColor;
        return isChosen ? chosen : asLine(ownColor(theme, part, accent.left));
    };
    colors.accent = lineOf(ColoredPart::ControlsLeft, usual.accent);
    colors.selection = lineOf(ColoredPart::SelectionLeft, usual.selection);
    const float share =
        static_cast<float>(usual.selectionShare) * 0.01F * static_cast<float>(theme.barOpacity) / static_cast<float>(layout::barOpacity.initial);
    colors.selected = mixed(colors.card, colors.selection, share);
    colors.title = ownColor(theme, ColoredPart::TitleText, colors.title);
    colors.heading = ownColor(theme, ColoredPart::HeadingText, colors.heading);
    colors.label = ownColor(theme, ColoredPart::RowText, colors.label);
    colors.value = ownColor(theme, ColoredPart::ValueText, colors.value);
    return colors;
}

/* Two filled shapes, as the engine is only asked for those. */
void PrecisePainter::drawOutlined(const gfx::Shape &shape, const Box &box, float radius, uint32_t line,
                                  uint32_t fill) const {
    const float edge = panel_.whole(line == colors_.selection ? strong : thin);
    shape.drawRound(box, radius, line);
    shape.drawRound(box.grown(-edge), radius > edge ? radius - edge : 0.0F, fill);
}

void PrecisePainter::drawSheet(const gfx::Shape &sheet, const Box &box, double alpha) const {
    const float edge = panel_.whole(thin);
    const float radius = clamp(panel_.radius, 0.0F, box.height * 0.5F);
    const float inner = radius > edge ? radius - edge : 0.0F;
    if (alpha >= nearlyFull) {
        sheet.drawRound(box, radius, colors_.outline, alpha);
    } else { /* the other way would shine through */
        sheet.drawFrame(box, radius, edge, colors_.outline);
    }
    sheet.drawRound(box.grown(-edge), inner, colors_.background, alpha);
}

void PrecisePainter::drawHeaderLine() const {
    const Box line = {
        .x = panel_.header.x,
        .y = panel_.header.bottom(),
        .width = panel_.header.width,
        .height = panel_.whole(thin),
    };
    shape_.drawRound(line, 0.0F, colors_.outline);
}

/* The rows between two headings are on one card. `isFocused` is not for the categories, whose selected row only says which
 * page is shown. */
void PrecisePainter::drawCards(List<const ViewRow> rows, bool isFocused) const {
    const float side = panel_.whole(cardSide);
    const float line = panel_.whole(thin);
    const float share = panel_.radius / panel_.at(14.0F);
    const float radius = panel_.at(cardRadius) * share;
    for (int32_t first = 0; first < rows.size(); first++) {
        if (rows[first].section) {
            continue;
        }
        int32_t last = first;
        while (last + 1 < rows.size() && !rows[last + 1].section) {
            last++;
        }
        Box card = panel_.row(first);
        card.x += side;
        card.width -= 2.0F * side;
        const Box row = card;
        card.height = panel_.row(last).bottom() - card.y;
        drawOutlined(shape_, card, radius, colors_.edge, colors_.card);
        for (int32_t i = first + 1; i <= last; i++) {
            if (!rows[i].selected && !rows[i - 1].selected) {
                const float left = panel_.at(rows[i].icon.texture != 0 && rows[i].icon.isMark == 0 ? labelAfterIcon : labelLeft);
                const Box between = {
                    .x = panel_.frame.x + left,
                    .y = panel_.row(i).y,
                    .width = panel_.frame.width - left - panel_.at(labelLeft),
                    .height = line,
                };
                shape_.drawRound(between, 0.0F, colors_.line);
            }
        }
        for (int32_t i = first; i <= last; i++) {
            if (rows[i].selected) {
                const Box selected = row.moved(0.0F, static_cast<float>(i - first) * row.height);
                drawOutlined(shape_, selected, radius, isFocused ? colors_.selection : colors_.edge, colors_.selected);
            }
        }
        first = last;
    }
}

void PrecisePainter::drawScrollbar(int32_t scroll, int32_t total) const {
    if (total <= panel_.rowCount) {
        return;
    }
    const float side = panel_.whole(6.0F);
    const float bottom = panel_.row(panel_.rowCount - 1).bottom();
    const Box track = {
        .x = panel_.frame.right() - (2.0F * panel_.whole(5.0F)) + 2.0F,
        .y = panel_.firstRow.y + side,
        .width = panel_.whole(4.0F),
        .height = bottom - panel_.firstRow.y - (2.0F * side),
    };
    const float item = track.height / static_cast<float>(total);
    Box thumb = track;
    thumb.y += item * static_cast<float>(scroll);
    thumb.height = item * static_cast<float>(panel_.rowCount);
    shape_.drawRound(track, track.width * 0.5F, colors_.track);
    shape_.drawRound(thumb, track.width * 0.5F, colors_.thumb);
}

void PrecisePainter::drawFooterLine() const {
    const float edge = panel_.whole(thin);
    const Box line = {
        .x = panel_.frame.x + edge,
        .y = panel_.footer.y + panel_.whole(18.0F),
        .width = panel_.frame.width - (2.0F * edge),
        .height = edge,
    };
    shape_.drawRound(line, 0.0F, colors_.outline);
}

void PrecisePainter::drawPictureCard(const gfx::Shape &sheet, const Card &card) const {
    const float edge = panel_.whole(thin);
    drawSheet(sheet, card.frame, colors_.alpha > nearlyFull ? colors_.alpha : nearlyFull);
    Box picture = card.picture;
    picture.x += edge;
    picture.width -= 2.0F * edge;
    sheet.drawRound(picture, 0.0F, colors_.card);
    Box line = picture;
    line.height = edge;
    sheet.drawRound(line, 0.0F, colors_.edge);
    sheet.drawRound(line.moved(0.0F, picture.height - edge), 0.0F, colors_.edge);
}

void PrecisePainter::place(const gfx::Text &field, Align align, const TextSpan &span, float x, float y,
                           float room) const {
    const Box box = {.x = align == Align::Right ? x - room : x, .y = y, .width = room};
    field.place(Html(align, span).text(), textLine(box, span.size));
}

/* The page before is left out when the title needs its room. */
void PrecisePainter::placeTitle(const gfx::Text &path, const gfx::Text &title, const gfx::Text &position,
                                LongLabel &longTitle, const View &view) const {
    const float left = panel_.frame.x + panel_.at(edgeText);
    const float right = panel_.frame.right() - panel_.at(edgeText);
    const float middle = panel_.titleBar.y + panel_.at(lengths::titleMiddle);
    const TextFont font = colors_.titleFont;
    place(position, Align::Right,
          {.text = view.position, .size = panel_.letters(lengths::pathText), .color = colors_.soft, .font = font}, right, middle,
          (right - left) * 0.4F);
    const float room = right - left - position.textWidth() - panel_.at(24.0F);
    const Box box = {.x = left, .y = middle, .width = room};
    char name[sizeof(ViewRow::label)]; /* as much as a long label takes */
    TextWriter(name).append(view.title);
    longTitle.place(title, box, {.text = name, .size = panel_.letters(lengths::titleText), .color = colors_.title, .font = font},
                    false);
    if (view.path[0] == '\0') {
        path.setVisible(false);
        return;
    }
    place(path, Align::Left, {.text = view.path, .size = panel_.letters(lengths::pathText), .color = colors_.soft, .font = font},
          left, middle, room);
    const float before = path.textWidth();
    const float start = before + panel_.at(35.0F);
    if (start + title.textWidth() > room) {
        path.setVisible(false);
        return;
    }
    title.set("x", left + start);
    drawArrow(left + before + panel_.at(17.0F), middle, 6.0F, 2.4F, 1.0F, colors_.thumb);
}

void PrecisePainter::placeName(const gfx::Text &field, const char *name) const {
    const TextSpan span = {
        .text = name, .size = panel_.letters(lengths::titleText), .color = colors_.title, .font = colors_.titleFont};
    const Box box = {
        .x = panel_.frame.x,
        .y = panel_.titleBar.y + panel_.at(lengths::titleMiddle),
        .width = panel_.frame.width,
    };
    field.place(Html(Align::Center, span).text(), textLine(box, span.size));
}

/* ">" for side 1 and "<" for -1, in lines that go down at 45 degrees. */
void PrecisePainter::drawArrow(float x, float y, float size, float thickness, float side, uint32_t color) const {
    const float across = panel_.at(thickness) * 1.414F;
    const float height = panel_.at(size);
    shape_.drawArrow(x + (side * (height + across) * 0.5F), y, side * (height + across), 2.0F * height, side * across,
                     color, 1.0);
}

void PrecisePainter::updateRows(RowObjects (&objects)[mostRows], List<const ViewRow> rows) const {
    for (int32_t i = 0; i < mostRows; i++) {
        RowObjects &object = objects[i];
        if (i >= rows.size()) {
            object.hide();
            continue;
        }
        const Box box = panel_.row(i);
        if (!rows[i].section) {
            updateRow(object, box, rows[i]);
            continue;
        }
        object.value.setVisible(false);
        object.hideIcon();
        place(object.label, Align::Left,
              {.text = rows[i].label,
               .size = panel_.letters(lengths::headingText),
               .color = colors_.heading,
               .font = colors_.rowFont},
              box.x + panel_.at(edgeText), box.y + (box.height * 0.5F) + panel_.at(1.0F),
              box.width - (2.0F * panel_.at(edgeText)));
    }
}

/* A long name gets smaller. When that is not enough, only its number is shown, or nothing. */
void PrecisePainter::placeChoice(const gfx::Text &field, const ViewRow &row, const TextSpan &span, float x, float y,
                                 float room) const {
    constexpr float sizes[] = {1.0F, 0.85F, 0.7F, 0.55F};
    const float width = panel_.frame.width;
    for (const float part : sizes) {
        TextSpan smaller = span;
        smaller.size = static_cast<int32_t>(static_cast<float>(span.size) * part);
        place(field, Align::Right, smaller, x, y, width);
        if (field.textWidth() < room) {
            return;
        }
    }
    char number[24];
    TextWriter(number).append(row.position, " / ", row.choices);
    TextSpan short_ = span;
    short_.text = number;
    place(field, Align::Right, short_, x, y, width);
    if (row.choices == 0 || field.textWidth() >= room) {
        field.setVisible(false);
    }
}

void PrecisePainter::drawSwitch(float right, float middle, bool isOn) const {
    const float height = 2.0F * panel_.whole(15.0F * panel_.content / panel_.scale);
    const float width = panel_.at(switchWidth);
    const float knob = height * 19.0F / 26.0F;
    const Box box = {.x = right - width, .y = middle - (height * 0.5F), .width = width, .height = height};
    shape_.drawRound(box, height * 0.5F, isOn ? colors_.accent : colors_.off);
    shape_.drawEllipse({.x = (isOn ? box.right() - (height * 0.5F) : box.x + (height * 0.5F)) - (knob * 0.5F),
                        .y = middle - (knob * 0.5F),
                        .width = knob,
                        .height = knob},
                       isOn ? colors_.card : colors_.knob);
}

/* A thin line with a small bar on it. */
void PrecisePainter::drawSlider(float right, float middle, float left, const ViewRow &row) const {
    const float height = panel_.whole(4.0F);
    const Box line = {.x = left, .y = middle - (height * 0.5F), .width = right - left, .height = height};
    Box part = line;
    part.width *= row.fill;
    shape_.drawRound(line, height * 0.5F, row.selected ? colors_.offSelected : colors_.off);
    if (part.width >= height) {
        shape_.drawRound(part, height * 0.5F, colors_.accent);
    }
    const float half = panel_.at(3.0F);
    const Box knob = {
        .x = part.right() - half,
        .y = middle - panel_.whole(9.0F),
        .width = 2.0F * half,
        .height = 2.0F * panel_.whole(9.0F),
    };
    shape_.drawRound(knob, half, colors_.title);
}

void PrecisePainter::updateRow(RowObjects &object, const Box &box, const ViewRow &row) const {
    const bool isMark = row.icon.isMark != 0;
    const float middle = box.y + (box.height * 0.5F);
    const float left = box.x + panel_.at(row.icon.texture == 0 ? labelLeft : isMark ? labelAfterMark : labelAfterIcon);
    const float right = box.right() - panel_.at(labelLeft);
    object.placeIcon(row.icon, box.x + panel_.at(iconMiddle), middle,
                     static_cast<float>(panel_.letters(isMark ? markSize : iconSize)));

    /* What the control needs in any case. The rest is for the label. */
    float taken = 0.0F;
    bool isAlone = row.value[0] == '\0';
    switch (row.control) {
    case Control::Submenu:
        taken = 12.0F + gap;
        break;
    case Control::Switch:
        taken = switchWidth + gap;
        break;
    case Control::Slider:
        taken = sliderEnd + shortestSlider + gap;
        isAlone = true;
        break;
    default:
        break;
    }
    const uint32_t color = row.disabled ? colors_.disabled : row.selected ? colors_.title : colors_.label;
    const TextSpan name = {.text = row.label, .size = panel_.letters(lengths::rowText), .color = color, .font = colors_.rowFont};
    const float room = right - left - panel_.at(taken);
    if (isAlone) {
        object.longLabel.place(object.label, {.x = left, .y = middle, .width = room}, name, row.selected);
    } else {
        place(object.label, Align::Left, name, left, middle, room);
    }
    float labelEnd = left + object.label.textWidth();
    if (row.changed) {
        const float size = panel_.at(8.0F);
        labelEnd += panel_.at(12.0F);
        shape_.drawEllipse({.x = labelEnd, .y = middle - (size * 0.5F), .width = size, .height = size}, colors_.accent);
        labelEnd += size;
    }
    updateValue(object, box, row, labelEnd + panel_.at(gap));
    /* In a narrow menu, a long name leaves room for the text at the right. */
    if (!isAlone && (row.control == Control::None || row.control == Control::Submenu || row.control == Control::Switch)) {
        const float rest = room - object.value.textWidth() - panel_.at(gap);
        if (rest > 0.0F && object.label.textWidth() > rest) {
            object.longLabel.place(object.label, {.x = left, .y = middle, .width = rest}, name, row.selected);
        }
    }
}

/* `left` is where the value and the control may begin. */
void PrecisePainter::updateValue(const RowObjects &object, const Box &box, const ViewRow &row, float left) const {
    const float middle = box.y + (box.height * 0.5F);
    const float right = box.right() - panel_.at(labelLeft);
    const bool isPlain = row.control == Control::None || row.control == Control::Submenu;
    TextSpan text = {
        .text = row.value,
        .size = panel_.letters(lengths::valueText),
        .color = row.disabled ? colors_.disabled : isPlain ? colors_.soft : row.selected ? colors_.title : colors_.value,
        .font = colors_.rowFont,
    };
    float end = right;
    if (row.control == Control::Submenu) {
        drawArrow(right - panel_.at(4.0F), middle, 7.0F, 2.6F, 1.0F, row.selected ? colors_.accent : colors_.faint);
        end -= panel_.at(12.0F + gap);
    } else if (row.control == Control::Switch) {
        drawSwitch(right, middle, row.on);
        end -= panel_.at(switchWidth + gap);
    } else if (row.control == Control::Choice) {
        if (!row.selected) {
            placeChoice(object.value, row, text, right, middle, right - left);
            return;
        }
        end -= panel_.at(choiceTextEnd);
        drawArrow(right - panel_.at(4.0F), middle, 7.0F, 3.0F, 1.0F, colors_.accent);
        placeChoice(object.value, row, text, end, middle, end - left - panel_.at(choiceTextEnd));
        const float width = object.value.textWidth();
        drawArrow(end - width - panel_.at(16.0F), middle, 7.0F, 3.0F, -1.0F, colors_.accent);
        return;
    }
    if (text.text[0] == '\0') {
        object.value.setVisible(false);
    } else {
        place(object.value, Align::Right, text, end, middle, box.width);
    }
    if (row.control == Control::Slider) {
        const float usual = panel_.at(sliderEnd);
        const float needed = object.value.textWidth() + panel_.at(gap);
        const float to = right - (needed > usual ? needed : usual);
        const float from = clamp(left, right - panel_.at(sliderStart), to - panel_.at(shortestSlider * 0.5F));
        drawSlider(to, middle, from, row);
    }
}

bool LastLine::create(const gfx::Object &menu, const gfx::TextShadow &shadow) {
    return count_.create(menu, shadow) && names_.create(menu, shadow) && version_.create(menu, shadow) &&
           credit_.create(menu, shadow);
}

void LastLine::release() {
    count_.release();
    names_.release();
    version_.release();
    credit_.release();
}

void LastLine::hide() const {
    count_.setVisible(false);
    names_.setVisible(false);
    version_.setVisible(false);
    credit_.setVisible(false);
}

/* The first names, and how many others there are. */
void LastLine::write(int32_t names) {
    TextWriter out(text_);
    for (int32_t i = 0; i < names; i++) {
        out.append(i > 0 ? ", " : "", fit_.list.names[i]);
    }
    if (names < fit_.list.count) {
        out.append(" and ", fit_.list.count - names, " more");
    }
}

bool LastLine::fits(const PrecisePainter &painter) const {
    painter.place(names_, Align::Left, {.text = text_, .size = fit_.size, .font = fit_.font}, 0.0F, 0.0F,
                  2.0F * fit_.room);
    return names_.textWidth() <= fit_.room;
}

/* As many whole names as there is room for. Without room for one, the number of them has to do. */
void LastLine::fit(const PrecisePainter &painter) {
    constexpr int32_t most = 12; /* with short names, more than the widest menu has room for */
    for (int32_t names = fit_.list.count < most ? fit_.list.count : most; names > 0; names--) {
        write(names);
        if (fits(painter)) {
            return;
        }
    }
    text_[0] = '\0';
}

void LastLine::show(const PrecisePainter &painter, const View &view) {
    const Panel &panel = painter.panel();
    const PreciseColors &colors = painter.colors();
    const float left = panel.frame.x;
    const float right = panel.frame.right() - panel.at(edgeText);
    const float middle = panel.footer.bottom() - panel.at(45.0F);
    const float apart = panel.at(17.0F);
    const char *const credit = menuDefinition.credit;
    const auto span = [&](const char *text, float size, uint32_t color) {
        return TextSpan{.text = text, .size = panel.letters(size), .color = color, .font = colors.rowFont};
    };
    painter.drawFooterLine();

    const bool isAny = view.active.count > 0;
    char count[32];
    TextWriter out(count);
    if (isAny) {
        out.append(view.active.count, view.active.count == 1 ? " feature on" : " features on");
    } else {
        out.append("Nothing is on");
    }
    /* In a narrow panel, both sides get smaller together. */
    const float start = left + panel.at(70.0F);
    const float between = panel.at(20.0F);
    float part = 1.0F;
    float taken = 0.0F;
    for (;; part -= 0.05F) {
        painter.place(count_, Align::Left, span(count, lengths::countText * part, isAny ? colors.label : colors.soft), start, middle,
                      panel.frame.width);
        painter.place(version_, Align::Right, span(view.version, lengths::smallText * part, colors.soft), right,
                      credit ? middle - apart : middle, panel.frame.width);
        taken = version_.textWidth();
        if (credit) {
            painter.place(credit_, Align::Right, span(credit, lengths::smallText * part, colors.value), right, middle + apart,
                          panel.frame.width);
            const float width = credit_.textWidth();
            taken = width > taken ? width : taken;
        }
        if (start + count_.textWidth() + between + taken <= right || part < 0.65F) {
            break;
        }
    }

    const float ring = panel.at(14.0F);
    const float x = left + panel.at(42.0F);
    const uint32_t color = isAny ? colors.accent : colors.offSelected;
    const Box circle = {.x = x - ring, .y = middle - ring, .width = 2.0F * ring, .height = 2.0F * ring};
    if (colors.alpha >= nearlyFull) {
        painter.shape().drawEllipse(circle, color);
        painter.shape().drawEllipse(circle.grown(-panel.whole(2.2F)), colors.background);
    } else {
        painter.shape().drawFrame(circle, ring, panel.whole(2.2F), color);
    }
    if (isAny) {
        painter.shape().drawCheck(x, middle, panel.at(14.0F), panel.at(2.4F), color);
    }

    const float room = right - taken - between - start;
    const int32_t size = panel.letters(lengths::smallText * part);
    if (!isFitted_ || fit_.room != room || fit_.size != size || fit_.font != colors.rowFont ||
        __builtin_memcmp(&fit_.list, &view.active, sizeof fit_.list) != 0) {
        __builtin_memcpy(&fit_.list, &view.active, sizeof fit_.list);
        fit_.room = room;
        fit_.size = size;
        fit_.font = colors.rowFont;
        fit(painter);
        isFitted_ = true;
    }
    if (text_[0] == '\0') {
        names_.setVisible(false);
        return;
    }
    count_.set("y", textLine({.y = middle - apart}, panel.letters(lengths::countText * part)).y);
    painter.place(names_, Align::Left, span(text_, lengths::smallText * part, colors.soft), start, middle + apart, 2.0F * room);
}

} // namespace ol
