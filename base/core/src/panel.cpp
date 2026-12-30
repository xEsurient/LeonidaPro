#include "core/panel.hpp"

namespace ol {

namespace {

/* The game's safe area. */
constexpr int32_t safeLeft = 192;
constexpr int32_t safeRight = 3648;
constexpr int32_t safeTop = 108;
constexpr int32_t safeBottom = 2052;

/* Panel edges at zero offset. */
constexpr int32_t anchorLeft = 231;
constexpr int32_t anchorRight = 3609;
constexpr int32_t anchorTop = 367;

constexpr int32_t footerHeight = 65;
constexpr float hintsHeight = 58.0F;
constexpr float stripGap = 8.0F;        /* between the panel and what stands above or under it */
constexpr int32_t categoriesShare = 60; /* percent of the width of the page */
constexpr int32_t categoriesGap = 14;
constexpr int32_t cardWidth = 520;
constexpr int32_t cardGap = 42;
constexpr int32_t fullRow = 56; /* lowest row that fits text and icons at full size */

/* The precise design, in stage units of a menu at a scale of 115%. All of it is in pairs of units, which are whole pixels
 * of a television with 1080 lines. */
namespace precise {

constexpr int32_t scale = 115;
constexpr int32_t anchorTop = 366;
constexpr int32_t title = 74;
constexpr int32_t row = 56; /* where the present one has layout::row.initial */
constexpr int32_t heading = 54;
constexpr int32_t footer = 108;
constexpr int32_t footerGap = 18; /* above its line */
constexpr int32_t noFooter = 16;
constexpr int32_t radius = 14;
constexpr int32_t hints = 58;
constexpr int32_t stripGap = 12;
constexpr int32_t cardBar = 68; /* the title and the caption of the card */

} // namespace precise

int32_t inPairs(int32_t size, int32_t part, int32_t whole) {
    const int32_t pair = 2 * whole;
    return 2 * (((size * part) + (pair / 2)) / pair);
}

int32_t precisely(const Theme &theme, int32_t size) {
    return inPairs(size, theme.scale, precise::scale);
}

/* Rounds halves down, so the default header is exactly as high as its image. */
int32_t scaled(const Theme &theme, int32_t size) {
    return ((size * theme.scale) + 49) / 100;
}

/* A size that both designs have. */
int32_t sizeOf(const Theme &theme, int32_t size) {
    return isPrecise(theme) ? inPairs(size, theme.scale, 100) : scaled(theme, size);
}

int32_t rowOf(const Theme &theme) {
    return isPrecise(theme) ? inPairs(precise::row * theme.row, theme.scale, precise::scale * layout::row.initial)
                            : scaled(theme, theme.row);
}

int32_t headingOf(const Theme &theme) {
    return isPrecise(theme) ? inPairs(precise::heading * theme.row, theme.scale, precise::scale * layout::row.initial)
                            : rowOf(theme);
}

int32_t titleOf(const Theme &theme) {
    return isPrecise(theme) ? precisely(theme, precise::title) : rowOf(theme);
}

int32_t topOf(const Theme &theme) {
    return isPrecise(theme) ? precise::anchorTop : anchorTop;
}

bool hasCategories(const Theme &theme) {
    return theme.style == static_cast<int32_t>(MenuStyle::Categories);
}

/* 0 for one that is switched off. In a narrow panel of categories it is lower, so that the name in the banner keeps away from
 * its edges, unless the player wants it higher than usual. */
int32_t headerOf(const Theme &theme) {
    constexpr int32_t shareForName = 52; /* percent of the width: the name is 1.8 times as wide as the header is high */
    const int32_t most = theme.width * categoriesShare / 100 * shareForName / 100;
    const bool isLowered = hasCategories(theme) && theme.header <= layout::header.initial && theme.header > most;
    return theme.showsHeader ? sizeOf(theme, isLowered ? most : theme.header) : 0;
}

int32_t footerOf(const Theme &theme) {
    if (isPrecise(theme)) {
        return precisely(theme, theme.showsFooter ? precise::footer : precise::noFooter);
    }
    return theme.showsFooter ? scaled(theme, footerHeight) : 0;
}

bool hasHintsInside(const Theme &theme) {
    return hasCategories(theme) && theme.hints == static_cast<int32_t>(HintPlace::UnderMenu);
}

/* Beside the categories, which have the picture, the page starts with its title bar. */
int32_t pageHeaderOf(const Theme &theme) {
    return hasCategories(theme) ? 0 : headerOf(theme);
}

/* It starts level with the title bar of the categories, below their picture. */
int32_t abovePage(const Theme &theme) {
    return hasCategories(theme) ? headerOf(theme) : 0;
}

/* The footer beside the categories is for the hints. */
int32_t pageFooterOf(const Theme &theme) {
    if (!hasCategories(theme)) {
        return footerOf(theme);
    }
    if (isPrecise(theme)) {
        return precisely(theme, hasHintsInside(theme) ? precise::footer : precise::noFooter);
    }
    return hasHintsInside(theme) ? scaled(theme, footerHeight) : 0;
}

int32_t heightOf(const Theme &theme, int32_t rowCount, int32_t header, int32_t footer) {
    return header + titleOf(theme) + (rowCount * rowOf(theme)) + footer;
}

/* Of the panel with the header, which is the highest one. */
int32_t menuHeight(const Theme &theme, int32_t rowCount) {
    return heightOf(theme, rowCount, headerOf(theme), footerOf(theme));
}

int32_t categoriesWidth(const Theme &theme) {
    return sizeOf(theme, theme.width * categoriesShare / 100);
}

/* What the categories add to the width of the menu. */
int32_t besidePage(const Theme &theme) {
    return hasCategories(theme) ? categoriesWidth(theme) + sizeOf(theme, categoriesGap) : 0;
}

/* They keep to the edge of the screen the menu is on. */
bool areCategoriesRight(const Theme &theme) {
    return theme.anchor == static_cast<int32_t>(Anchor::Right);
}

/* From the left edge of the menu to the page. */
int32_t leftOfPage(const Theme &theme) {
    return areCategoriesRight(theme) ? 0 : besidePage(theme);
}

int32_t menuWidth(const Theme &theme) {
    return besidePage(theme) + sizeOf(theme, theme.width);
}

/* Of the left edge of the menu. */
int32_t anchorOf(const Theme &theme) {
    const int32_t width = menuWidth(theme);
    switch (static_cast<Anchor>(theme.anchor)) {
    case Anchor::Left:
        return anchorLeft;
    case Anchor::Centre:
        return (static_cast<int32_t>(stageWidth) - width) / 2;
    default:
        return anchorRight - width;
    }
}

int32_t anchorX(const Theme &theme) {
    const int32_t left = anchorOf(theme);
    return isPrecise(theme) ? left + (left % 2) : left;
}

int32_t inWholePixels(const Theme &theme, int32_t place) {
    return isPrecise(theme) ? place - (place % 2) : place;
}

/* What the headings in sight take less than other rows. */
int32_t lossOf(const Theme &theme, const RowShape &shape) {
    int32_t loss = 0;
    for (uint32_t rest = shape.isPart ? 0 : shape.headings; rest != 0; rest &= rest - 1) {
        loss += rowOf(theme) - headingOf(theme);
    }
    return loss;
}

/* The part of a box below another one. */
Box below(const Box &box, float height) {
    return {.x = box.x, .y = box.bottom(), .width = box.width, .height = height};
}

} // namespace

int32_t Panel::fittingRows(const Theme &theme) {
    const int32_t wanted = topOf(theme) + theme.offsetY;
    const int32_t top = wanted < safeTop ? safeTop : wanted;
    const int32_t space = safeBottom - top - menuHeight(theme, 0);
    return clamp(space / rowOf(theme), 1, theme.rows);
}

int32_t Panel::rowsBeside(const Theme &theme, int32_t categoryRows) {
    const int32_t space =
        menuHeight(theme, categoryRows) - abovePage(theme) - heightOf(theme, 0, pageHeaderOf(theme), pageFooterOf(theme));
    return clamp(space / rowOf(theme), 1, mostRows);
}

/* It is put where at least one row fits. fittingRows() keeps the others on the screen. */
Panel::Panel(const Theme &theme, int32_t rowCount, const RowShape &shape)
    : hintsInside(hasHintsInside(theme)), radius(static_cast<float>(scaled(theme, theme.radius))),
      scale(static_cast<float>(theme.scale) / 100.0F), content(scale), rowCount(rowCount),
      isPrecise(ol::isPrecise(theme)) {
    const int32_t headerSize = pageHeaderOf(theme);
    const int32_t footerSize = pageFooterOf(theme);
    left = static_cast<float>(
        inWholePixels(theme, clamp(anchorX(theme) + theme.offsetX, safeLeft, safeRight - menuWidth(theme))));
    right = left + static_cast<float>(menuWidth(theme));
    top = static_cast<float>(
        inWholePixels(theme, clamp(topOf(theme) + theme.offsetY, safeTop, safeBottom - menuHeight(theme, 1))));
    frame = {
        .x = left + static_cast<float>(leftOfPage(theme)),
        .y = top + static_cast<float>(abovePage(theme)),
        .width = static_cast<float>(sizeOf(theme, theme.width)),
        .height = static_cast<float>(heightOf(theme, rowCount, headerSize, footerSize)),
    };
    if (isPrecise) {
        useShape(theme, shape);
        radius = at(static_cast<float>(precise::radius * theme.radius) / static_cast<float>(layout::radius.initial));
    }
    divide(theme, headerSize, footerSize);
    hints = {
        .x = frame.x,
        .y = frame.bottom() + (scale * stripGap),
        .width = frame.width,
        .height = scale * hintsHeight,
    };
    if (isPrecise) {
        hints.y = frame.bottom() + whole(precise::stripGap);
        hints.height = whole(precise::hints);
    }
    if (hintsInside) {
        hints = footer;
        if (isPrecise) {
            hints.y += whole(precise::footerGap);
            hints.height -= whole(precise::footerGap);
        }
    } else if (theme.hints == static_cast<int32_t>(HintPlace::ScreenBottom)) {
        hints.x = static_cast<float>(safeLeft);
        hints.y = static_cast<float>(safeBottom);
        hints.width = static_cast<float>(safeRight - safeLeft);
    }
    if (theme.row < fullRow) {
        content *= static_cast<float>(theme.row) / static_cast<float>(fullRow);
    }
}

/* The heights of the headings. */
void Panel::useShape(const Theme &theme, const RowShape &shape) {
    headings = shape.headings;
    headingLoss = static_cast<float>(rowOf(theme) - headingOf(theme));
    frame.height -= static_cast<float>(lossOf(theme, shape));
}

Panel Panel::ofCategories(const Theme &theme, const Panel &page, int32_t rowCount, const RowShape &shape) {
    const int32_t headerSize = headerOf(theme);
    const int32_t footerSize = footerOf(theme);
    Panel panel = page;
    panel.rowCount = rowCount;
    panel.frame.width = static_cast<float>(categoriesWidth(theme));
    panel.frame.x = areCategoriesRight(theme) ? page.right - panel.frame.width : page.left;
    panel.frame.y = page.top;
    panel.frame.height = static_cast<float>(heightOf(theme, rowCount, headerSize, footerSize));
    if (panel.isPrecise) {
        panel.useShape(theme, shape);
    }
    panel.divide(theme, headerSize, footerSize);
    return panel;
}

/* The highest strip decides, so that going to a row with a shorter text does not move it to the other side. */
Box Panel::strip(const Theme &theme, float height, float highest) const {
    const float gap = isPrecise ? whole(precise::stripGap) : scale * stripGap;
    const auto place = static_cast<HintPlace>(theme.hints);
    const float menuBottom = place == HintPlace::UnderMenu && !hintsInside ? hints.bottom() : frame.bottom();
    const float lowest = static_cast<float>(safeBottom) - (place == HintPlace::ScreenBottom ? gap : 0.0F);
    Box strip = {.x = frame.x, .y = menuBottom + gap, .width = frame.width, .height = height};
    if (strip.y + highest <= lowest) {
        return strip;
    }
    strip.y = frame.y - gap - height;
    if (frame.y - gap - highest < static_cast<float>(safeTop)) {
        strip.height = 0.0F;
    }
    return strip;
}

/* Puts the parts into the frame. */
void Panel::divide(const Theme &theme, int32_t headerHeight, int32_t footerHeight) {
    const auto rowHeight = static_cast<float>(rowOf(theme));
    header = frame;
    header.height = static_cast<float>(headerHeight);
    titleBar = below(header, static_cast<float>(titleOf(theme)));
    firstRow = below(titleBar, rowHeight);
    footer = frame;
    footer.height = static_cast<float>(footerHeight);
    footer.y = frame.bottom() - footer.height;
}

Card::Card(const Theme &theme, const Panel &panel) {
    const auto gap = static_cast<float>(sizeOf(theme, cardGap));
    const auto width = static_cast<float>(sizeOf(theme, cardWidth));
    const float pictureHeight = panel.isPrecise ? static_cast<float>(inPairs(cardWidth, theme.scale, 200)) : width * 0.5F;
    const float titleHeight = panel.isPrecise ? panel.whole(precise::cardBar) : panel.titleBar.height;
    const auto captionHeight = panel.isPrecise ? titleHeight : static_cast<float>(scaled(theme, footerHeight));
    const float height = titleHeight + pictureHeight + captionHeight;
    const float lowest = static_cast<float>(safeBottom) - height;
    frame = {
        .x = panel.left - gap - width,
        .y = panel.frame.y < lowest ? panel.frame.y : lowest,
        .width = width,
        .height = height,
    };
    if (frame.x < static_cast<float>(safeLeft)) {
        frame.x = panel.right + gap;
    }
    title = frame;
    title.height = titleHeight;
    picture = below(title, pictureHeight);
    caption = below(picture, captionHeight);
}

void fitOffsets(Theme &theme) {
    const Panel panel(theme, 1);
    theme.offsetX = static_cast<int32_t>(panel.left) - anchorX(theme);
    theme.offsetY = static_cast<int32_t>(panel.top) - topOf(theme);
}

} // namespace ol
