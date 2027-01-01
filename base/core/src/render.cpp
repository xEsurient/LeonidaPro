#include "core/render.hpp"

#include "core/atomic.hpp"
#include "core/explanation.hpp"
#include "core/hud.hpp"
#include "core/images.hpp"
#include "core/own_look.hpp"
#include "core/panel.hpp"
#include "core/play.hpp"
#include "core/precise.hpp"
#include "core/row_objects.hpp"
#include "core/view.hpp"
#include "core/widget.hpp"
#include "ol/color.hpp"
#include "ol/feature.hpp"
#include "ol/game.hpp"
#include "ol/gfx.hpp"
#include "ol/log.hpp"

namespace ol {

namespace {

constexpr uint32_t white = 0xFFFFFF;
constexpr uint32_t noteColor = 0xA8A8A8;
constexpr double backdropAlpha = 0.60; /* behind what stands outside of the panel */

constexpr float edgeThickness = 2.45F; /* of a bar */

double opacity(int32_t percent) {
    return static_cast<double>(percent) * 0.01;
}

/* A theme can choose what the initial value of a setting gives. From there it goes to both ends as usual. */
int32_t opacityFrom(int32_t percent, int32_t initial, int32_t usual) {
    if (percent <= initial) {
        return usual * percent / initial;
    }
    return usual + ((100 - usual) * (percent - initial) / (100 - initial));
}

double barOpacity(const Theme &theme, int32_t usual) {
    return opacity(opacityFrom(theme.barOpacity, layout::barOpacity.initial, usual));
}

double titleOpacity(const Theme &theme) {
    return barOpacity(theme, detailsOf(theme).titleOpacity);
}

/* Dark texts are for a light background, and a dark scene must not shine through that. */
int32_t panelOpacity(const Theme &theme) {
    constexpr int32_t leastBehindDarkText = 85;
    const uint32_t text = colorOf(theme, ColoredPart::RowText);
    const bool isDark = contrastOf(text, white) > contrastOf(text, 0);
    const int32_t percent =
        opacityFrom(theme.backgroundOpacity, layout::backgroundOpacity.initial, detailsOf(theme).sheetOpacity);
    return isDark && percent < leastBehindDarkText ? leastBehindDarkText : percent;
}

Accent controlsOf(const Theme &theme) {
    return {.left = colorOf(theme, ColoredPart::ControlsLeft), .right = colorOf(theme, ColoredPart::ControlsRight)};
}

/* Text of a bar. */
TextSpan titleSpan(const Theme &theme, const char *text, int32_t size) {
    return {
        .text = text,
        .size = size,
        .color = colorOf(theme, ColoredPart::TitleText),
        .font = static_cast<TextFont>(theme.titleFont),
    };
}

/* The three texts of a title bar. */
struct TitleTexts {
    gfx::Text left;
    gfx::Text middle;
    gfx::Text right;

    bool create(const gfx::Object &menu, const gfx::TextShadow &shadow) {
        return left.create(menu, shadow) && middle.create(menu, shadow) && right.create(menu, shadow);
    }

    void hide() const {
        left.setVisible(false);
        middle.setVisible(false);
        right.setVisible(false);
    }

    void release() {
        left.release();
        middle.release();
        right.release();
    }

    void place(const Panel &panel, const Theme &theme, const char *leftText, const char *middleText,
               const char *rightText) const;
};

void TitleTexts::place(const Panel &panel, const Theme &theme, const char *leftText, const char *middleText,
                       const char *rightText) const {
    const int32_t size = fontSize(panel, textSize);
    const Box line = textLine(panel.titleBar, size);
    Box leftBox = line;
    leftBox.x += panel.scale * paddingLeft;
    leftBox.width *= 0.4F;
    Box rightBox = line;
    rightBox.x += line.width * 0.6F;
    rightBox.width = (line.width * 0.4F) - (panel.scale * paddingRight);
    const auto html = [&](Align align, const char *text) { return Html(align, titleSpan(theme, text, size)); };
    left.place(html(Align::Left, leftText).text(), leftBox);
    middle.place(html(Align::Center, middleText).text(), line, middleText[0] != '\0');
    right.place(html(Align::Right, rightText).text(), rightBox);
}

/* What is cut to the shape of a panel. */
struct PanelArt {
    gfx::MaskedLayer layer;
    gfx::Shape bars; /* behind the title and the selected row */
    gfx::Image header;
    gfx::Image footer;
    int32_t look = 0;    /* that the pictures are of, or are to be of soon */
    int32_t renders = 0; /* since that was chosen */
    bool wasComplete = false;

    bool create(const gfx::Object &menu) {
        return layer.create(menu) && bars.create(layer) && header.create(layer) && footer.create(layer);
    }

    /* Another theme can have other pictures. It gets them once it stays chosen for a moment, as going through all
     * themes, or all shades of a color, would load each. The menu stays there while they load, but not before it had any. */
    bool load(int32_t chosen) {
        const int32_t settleRenders = isMadeLook(chosen) ? 15 : 10;
        constexpr int32_t mostWaits = 180; /* for the loader. Without it, the menu has no pictures rather than not to be there */
        if (look != chosen) {
            look = chosen;
            renders = 0;
        }
        renders += renders < mostWaits ? 1 : 0;
        if ((renders >= settleRenders || !wasComplete) && bringPictures(look)) {
            header.show(headerUrl(look).text(), static_cast<uint32_t>(look));
            footer.show(footerUrl(look).text(), static_cast<uint32_t>(look));
        }
        header.poll();
        footer.poll();
        wasComplete = wasComplete || (header.isLoaded() && footer.isLoaded()) || (renders == mostWaits && !bringPictures(look));
        return wasComplete;
    }

    void release() {
        header.release();
        footer.release();
        bars.releaseShape();
        layer.releaseLayer();
    }
};

/* How the hints stand in their line. */
struct HintLook {
    float icon;     /* the size of the picture */
    float iconRoom; /* what it takes of the line */
    float iconGap;
    float gap; /* between two hints */
    bool isLeft;
    uint32_t button;
    uint32_t action;
};

/* What one button does. */
struct HintObjects {
    gfx::ButtonIcon icon;
    gfx::Text text;
    float width = 0.0F; /* of the text */
};

void showPart(const gfx::Image &image, const Box &box, bool visible) {
    if (visible) {
        image.place(box);
    } else {
        image.hide();
    }
}

/* Where an image goes that keeps its shape. The panel cuts off what is too wide, evenly around `middle`, a part of the width
 * of the image, as far as its edges allow. */
Box filled(const Box &box, float imageWidth, float imageHeight, float middle = 0.5F) {
    const float width = box.height * imageWidth / imageHeight;
    if (width <= box.width) {
        return box;
    }
    const float cut = clamp((width * middle) - (box.width * 0.5F), 0.0F, width - box.width);
    return {.x = box.x - cut, .y = box.y, .width = width, .height = box.height};
}

/* The header in a narrow panel, with the whole name if there is room for it. */
Box narrowHeader(const Panel &panel, const Theme &theme) {
    const LookParts look = partsOf(lookOf(theme));
    return filled(panel.header, 700.0F, 190.0F, look.hasOwnHeader ? 0.5F : nameMiddleOf(look.banner));
}

/* Everything the menu has in the movie. The game destroys it together with the movie. */
class MenuObjects {
  public:
    /* Builds the objects, unless they are there. The game may still be setting up its HUD, in which case building
     * works a moment later. */
    bool prepare();
    [[nodiscard]] const gfx::Object &behindMenu() const { return behindMenu_; }

    /* The objects are gone with their movie, so they are forgotten rather than released. */
    void forget() { __builtin_memset(static_cast<void *>(this), 0, sizeof *this); }

    /* For when the movie stays. */
    void leave();

    /* Loads what is not there yet. Returns whether the menu can be shown. */
    bool loadImages(int32_t look);

    void updateOverlay(const Overlay &overlay);
    void updateMenu(const View &view);
    void logTexts(const Theme &theme);
    void hideMenu() const { menu_.setVisible(false); }

  private:
    void release();

    bool build();
    bool buildBackground();
    bool buildFront();
    bool buildCard();

    void clearPanels() const;
    void drawPanel(const Panel &panel, const PanelArt &art, const Theme &theme) const;
    void useColors(const Theme &theme, ColoredPart left, ColoredPart right, double alpha) const;
    void updateCategories(const Panel &page, const View &view, const RowStyle &style);
    void updateHints(const Panel &panel, const View &view);
    void drawStrip(const Box &box, const Panel &panel, const Theme &theme) const;
    float placeHints(const Box &line, const View &view, float size, const HintLook &look);
    void updatePreciseMenu(const View &view);
    void updatePreciseCategories(const Panel &page, const View &view, const PreciseColors &colors);
    void updatePreciseCard(const PrecisePainter &painter, const View &view);
    void updatePreciseHints(const PrecisePainter &painter, const View &view);
    void drawPrecisePanel(const PrecisePainter &painter, const PanelArt &art) const;
    void hideUnusedHints(const View &view) const;
    void drawShadow(const Box &box, float radius, float size, float drop, const double (&alphas)[8]) const;
    void drawPreciseShadow(const Panel &panel, const Box &box) const;
    void updateCategoryButtons(const Panel &panel, const Theme &theme);
    void drawBar(const gfx::Shape &shape, const Box &box) const;
    void drawEdges(const gfx::Shape &shape, const Box &box, float thickness) const;
    void drawPageEdges(const Panel &panel, const Theme &theme) const;
    void drawBars(const gfx::Shape &shape, const Panel &panel, const Theme &theme, List<const ViewRow> rows) const;
    void updateCard(const Panel &panel, const View &view) const;

    gfx::Object root_;
    gfx::Object behindMenu_;
    gfx::Object menu_;
    gfx::Shape shadowShape_;
    gfx::MaskedLayer blurLayer_; /* the blurred scene, cut to the panel */
    gfx::Image blur_;
    gfx::Tint blurTint_;
    gfx::Shape sheet_; /* over the blurred scene */
    PanelArt art_;
    PanelArt categoriesArt_;
    gfx::Shape marks_; /* the controls on the rows; see widget.hpp */
    gfx::Gradient gradient_;
    gfx::TextShadow textShadow_;
    TitleTexts title_;
    TitleTexts categoriesTitle_;
    HintObjects hints_[Hints::most];
    ExplanationText explanation_;
    gfx::ButtonIcon categoryButtons_[2]; /* L1 and R1 */
    RowObjects rows_[mostRows];
    RowObjects categories_[mostRows];
    gfx::MaskedLayer cardLayer_; /* the bars around the preview picture */
    gfx::Shape cardSheet_;       /* behind the texts, and behind a picture with holes */
    gfx::Text cardTexts_[2];     /* title and caption */
    gfx::Text overlay_[mostOverlayLines];
    LastLine lastLine_; /* of the precise design, like the two labels */
    LongLabel longTitle_;
    LongLabel longCardTitle_;
    bool wasPrecise_ = false;
    int32_t loggedDesign_ = 0; /* and 1, as 0 is none */
    int32_t overlayUsed_ = 0; /* how many lines have had a text; the others show nothing */
    bool ready_ = false;
    uint32_t failures_ = 0; /* how often building it failed */
    uint32_t retryAt_ = 0;  /* the frame */
};

bool MenuObjects::prepare() {
    constexpr uint32_t mostTries = 20;
    constexpr uint32_t retryFrames = 60;
    if (ready_) {
        return true;
    }
    const uint32_t failures = failures_;
    const bool tooEarly = failures > 0 && static_cast<int32_t>(frameNumber() - retryAt_) < 0;
    if (failures >= mostTries || tooEarly) {
        return false;
    }
    ready_ = build();
    if (ready_) {
        log("[ol] gfx ui ready");
        return true;
    }
    forget();
    failures_ = failures + 1;
    retryAt_ = frameNumber() + retryFrames;
    return false;
}

void MenuObjects::leave() {
    if (ready_) {
        root_.removeChild(menu_);
        root_.removeChild(behindMenu_);
        for (const gfx::Text &line : overlay_) {
            root_.removeChild(line);
        }
        release();
    }
    forget();
}

void MenuObjects::release() {
    for (gfx::Text &line : overlay_) {
        line.release();
    }
    for (int32_t i = 0; i < mostRows; i++) {
        rows_[i].release();
        categories_[i].release();
    }
    for (HintObjects &hint : hints_) {
        hint.icon.release();
        hint.text.release();
    }
    for (gfx::ButtonIcon &button : categoryButtons_) {
        button.release();
    }
    for (gfx::Text &text : cardTexts_) {
        text.release();
    }
    cardSheet_.releaseShape();
    cardLayer_.releaseLayer();
    explanation_.release();
    lastLine_.release();
    title_.release();
    categoriesTitle_.release();
    textShadow_.release();
    gradient_.release();
    marks_.releaseShape();
    art_.release();
    categoriesArt_.release();
    sheet_.releaseShape();
    blurTint_.release();
    blur_.release();
    blurLayer_.releaseLayer();
    shadowShape_.releaseShape();
    menu_.release();
    behindMenu_.release();
    root_.release();
}

/* What is added first is behind the rest: what a feature draws, then the overlay, then the menu. */
bool MenuObjects::build() {
    if (!root_.openRoot() || !menu_.create("flash.display.Sprite") || !textShadow_.create()) {
        log("[ol] gfx root failed");
        return false;
    }
    if (!behindMenu_.create("flash.display.Sprite") || !root_.addChild(behindMenu_)) {
        log("[ol] gfx layer behind the menu failed");
        return false;
    }
    for (gfx::Text &line : overlay_) {
        if (!line.create(root_, textShadow_)) {
            log("[ol] gfx overlay text failed");
            return false;
        }
    }
    if (!root_.addChild(menu_) || !buildBackground()) {
        log("[ol] gfx background failed");
        return false;
    }
    if (!buildFront()) {
        log("[ol] gfx rows failed");
        return false;
    }
    if (!buildCard()) {
        log("[ol] gfx preview card failed");
        return false;
    }
    hideMenu();
    return true;
}

bool MenuObjects::buildBackground() {
    constexpr double blurBrightness = 0.45;
    if (!shadowShape_.create(menu_) || !blurLayer_.create(menu_) || !blur_.create(blurLayer_) ||
        !blurTint_.create(blurLayer_) || !sheet_.create(menu_)) {
        return false;
    }
    blurTint_.set(blurBrightness, blurBrightness, blurBrightness);
    blur_.show(urls::blur);

    return categoriesArt_.create(menu_) && art_.create(menu_);
}

bool MenuObjects::buildFront() {
    for (int32_t i = 0; i < mostRows; i++) {
        if (!rows_[i].createIcons(menu_) || !categories_[i].createIcons(menu_)) {
            return false;
        }
    }
    if (!marks_.create(menu_) || !gradient_.create() || !title_.create(menu_, textShadow_) ||
        !categoriesTitle_.create(menu_, textShadow_)) {
        return false;
    }
    for (HintObjects &hint : hints_) {
        if (!hint.text.create(menu_, textShadow_)) {
            return false;
        }
    }
    if (!explanation_.create(menu_, textShadow_) || !lastLine_.create(menu_, textShadow_)) {
        return false;
    }
    for (int32_t i = 0; i < mostRows; i++) {
        if (!rows_[i].createTexts(menu_, textShadow_) || !categories_[i].createTexts(menu_, textShadow_)) {
            return false;
        }
    }
    return true;
}

bool MenuObjects::buildCard() {
    return cardLayer_.create(menu_) && cardSheet_.create(cardLayer_) && cardTexts_[0].create(menu_, textShadow_) &&
           cardTexts_[1].create(menu_, textShadow_);
}

bool MenuObjects::loadImages(int32_t look) {
    const bool hasArt = art_.load(look);
    const bool hasCategoriesArt = categoriesArt_.load(look);
    blur_.poll();
    return hasArt && hasCategoriesArt && blur_.isLoaded();
}

/* For what is drawn with the gradient from now on. */
void MenuObjects::useColors(const Theme &theme, ColoredPart left, ColoredPart right, double alpha) const {
    gradient_.setColors({.left = colorOf(theme, left), .right = colorOf(theme, right)}, alpha);
}

void MenuObjects::clearPanels() const {
    shadowShape_.clear();
    blurLayer_.mask().clear();
    sheet_.clear();
    blur_.place({.x = 0.0F, .y = 0.0F, .width = stageWidth, .height = stageHeight});
}

/* Soft and black, and falls slightly downwards. */
void MenuObjects::drawShadow(const Box &box, float radius, float size, float drop, const double (&alphas)[8]) const {
    for (int32_t i = 0; i < count(alphas); i++) {
        const float grow = size * (1.0F - (static_cast<float>(i) / static_cast<float>(count(alphas))));
        shadowShape_.drawRound(box.grown(grow).moved(0.0F, drop), radius + grow, 0, alphas[i]);
    }
}

/* A tinted sheet over the blurred scene, on a shadow. */
void MenuObjects::drawPanel(const Panel &panel, const PanelArt &art, const Theme &theme) const {
    constexpr double alphas[] = {0.07, 0.08, 0.09, 0.10, 0.11, 0.12, 0.13, 0.15};
    drawShadow(panel.frame, panel.radius, panel.scale * 31.5F, panel.scale * 3.5F, alphas);
    blurLayer_.mask().drawRound(panel.frame, panel.radius, white);
    art.layer.mask().clear();
    art.layer.mask().drawRound(panel.frame, panel.radius, white);
    sheet_.drawRound(panel.frame, panel.radius, colorOf(theme, ColoredPart::Background),
                     opacity(panelOpacity(theme)));
}

/* All hints in the middle of a line, or from its left end. Returns how wide they are together. */
float MenuObjects::placeHints(const Box &line, const View &view, float size, const HintLook &look) {
    const float hintGap = look.gap;
    const auto whole = static_cast<int32_t>(size);
    const auto font = static_cast<TextFont>(view.theme.rowFont);
    float width = -hintGap;
    for (int32_t i = 0; i < view.hints.count; i++) {
        width += look.iconRoom + look.iconGap + hints_[i].width + hintGap;
    }
    float x = line.x + (look.isLeft ? 0.0F : (line.width - width) * 0.5F);
    for (int32_t i = 0; i < view.hints.count; i++) {
        HintObjects &hint = hints_[i];
        const auto &[picture, button, action] = view.hints.list[i];
        const Box icon = {
            .x = x + ((look.iconRoom - look.icon) * 0.5F),
            .y = line.y + ((line.height - look.icon) * 0.5F),
            .width = look.icon,
            .height = look.icon,
        };
        const bool hasIcon = hint.icon.show(menu_, picture, icon);
        const TextSpan spans[] = {
            {.text = hasIcon ? "" : button, .size = whole, .color = look.button, .font = font},
            {.text = hasIcon ? "" : "  ", .size = whole, .color = look.button, .font = font},
            {.text = action, .size = whole, .color = look.action, .font = font},
        };
        char html[htmlCapacity];
        TextWriter out(html);
        writeHtmlLine(out, Align::Left, spans);
        const float start = hasIcon ? look.iconRoom + look.iconGap : 0.0F;
        const Box text = {.x = x + start, .y = line.y, .width = line.width, .height = line.height};
        hint.text.place(html, textLine(text, whole));
        hint.width = hint.text.textWidth();
        x += start + hint.width + hintGap;
    }
    return width;
}

void MenuObjects::hideUnusedHints(const View &view) const {
    for (int32_t i = view.hints.count; i < Hints::most; i++) {
        hints_[i].icon.hide();
        hints_[i].text.setVisible(false);
    }
}

/* One line in the footer, or on a strip of its own. That is as wide as the panel, or as the text at the bottom of the
 * screen. */
void MenuObjects::updateHints(const Panel &panel, const View &view) {
    constexpr float hintSize = 28.0F;
    constexpr float padding = 20.0F;
    constexpr uint32_t actionColor = 0xD2D2D2;
    hideUnusedHints(view);
    if (view.hints.count == 0) {
        return;
    }
    /* The first time finds out how wide the texts are. */
    const float room = panel.hints.width - (2.0F * panel.scale * padding);
    const float size = panel.scale * hintSize;
    const auto placeAt = [&](float letters) {
        return placeHints(panel.hints, view, letters,
                          {.icon = letters * 1.5F,
                           .iconRoom = letters * 1.5F,
                           .iconGap = letters * 0.35F,
                           .gap = letters * 1.1F,
                           .isLeft = false,
                           .button = colorOf(view.theme, ColoredPart::RowText),
                           .action = readable(actionColor, colorOf(view.theme, ColoredPart::Background), readableText)});
    };
    placeAt(size);
    float width = placeAt(size);
    if (width > room) {
        placeAt(size * room / width);
        width = placeAt(size * room / width);
    }
    if (panel.hintsInside) {
        return;
    }
    Box strip = panel.hints;
    if (view.theme.hints == static_cast<int32_t>(HintPlace::ScreenBottom)) {
        strip.width = width + (2.0F * panel.scale * padding);
        strip.x += (panel.hints.width - strip.width) * 0.5F;
    }
    drawStrip(strip, panel, view.theme);
}

/* Behind a text that stands outside of the panel. */
void MenuObjects::drawStrip(const Box &box, const Panel &panel, const Theme &theme) const {
    constexpr double stripAlpha = 0.88; /* the white texts are read against a bright sky too */
    sheet_.drawRound(box, clamp(panel.radius, 0.0F, box.height * 0.5F), colorOf(theme, ColoredPart::Background),
                     stripAlpha);
}

/* The title bar of the categories, with the buttons that go through them at its ends. */
void MenuObjects::updateCategoryButtons(const Panel &panel, const Theme &theme) {
    const float size = panel.content * 46.0F;
    const float padding = panel.scale * paddingLeft;
    const Box &bar = panel.titleBar;
    const Box left = {
        .x = bar.x + padding,
        .y = bar.y + ((bar.height - size) * 0.5F),
        .width = size,
        .height = size,
    };
    const Box right = left.moved(bar.width - size - (2.0F * padding), 0.0F);
    const bool hasLeft = categoryButtons_[0].show(menu_, gfx::ButtonPicture::L1, left);
    const bool hasRight = categoryButtons_[1].show(menu_, gfx::ButtonPicture::R1, right);
    categoriesTitle_.place(panel, theme, hasLeft ? "" : "L1", "Categories", hasRight ? "" : "R1");
}

void MenuObjects::drawBar(const gfx::Shape &shape, const Box &box) const {
    gradient_.place(box);
    shape.drawRound(box, 0.0F, gradient_);
}

/* Along the top and the bottom of a bar. */
void MenuObjects::drawEdges(const gfx::Shape &shape, const Box &box, float thickness) const {
    Box edge = box;
    edge.height = thickness;
    drawBar(shape, edge);
    drawBar(shape, edge.moved(0.0F, box.height - thickness));
}

/* Beside the categories, the footer has the hints and the title bar has bright edges. */
void MenuObjects::drawPageEdges(const Panel &panel, const Theme &theme) const {
    constexpr double edgeAlpha = 0.8;
    useColors(theme, ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight, titleOpacity(theme) * 0.5);
    drawBar(art_.bars, panel.footer);
    useColors(theme, ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight, edgeAlpha);
    drawEdges(art_.bars, panel.titleBar, panel.scale * edgeThickness);
}

void MenuObjects::drawBars(const gfx::Shape &shape, const Panel &panel, const Theme &theme,
                           List<const ViewRow> rows) const {
    const ThemeDetails &details = detailsOf(theme);
    const double alpha = barOpacity(theme, details.selectionOpacity);
    shape.clear();
    useColors(theme, ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight, titleOpacity(theme));
    drawBar(shape, panel.titleBar);
    for (int32_t i = 0; i < rows.size(); i++) {
        if (!rows[i].selected) {
            continue;
        }
        const Box row = panel.row(i);
        useColors(theme, ColoredPart::SelectionLeft, ColoredPart::SelectionRight, alpha);
        drawBar(shape, row);
        useColors(theme, ColoredPart::SelectionLeft, ColoredPart::SelectionRight, opacity(details.edgeOpacity));
        drawEdges(shape, row, panel.scale * edgeThickness);
    }
}

void MenuObjects::updateCard(const Panel &panel, const View &view) const {
    cardLayer_.setVisible(view.card);
    cardTexts_[0].setVisible(view.card);
    cardTexts_[1].setVisible(view.card);
    if (!view.card) {
        return;
    }
    const Card card(view.theme, panel);
    cardLayer_.mask().clear();
    cardLayer_.mask().drawRound(card.frame, panel.radius, white);
    cardSheet_.clear();
    cardSheet_.drawRound(card.picture, 0.0F, colorOf(view.theme, ColoredPart::Background), backdropAlpha);
    useColors(view.theme, ColoredPart::TitleBarLeft, ColoredPart::TitleBarRight, titleOpacity(view.theme));

    const char *selected = "";
    for (int32_t i = 0; i < view.rowCount; i++) {
        if (view.rows[i].selected) {
            selected = view.rows[i].label;
        }
    }
    const char *const texts[] = {selected, view.isCardOfUsual ? "Has a special look" : view.title};
    const Box boxes[] = {card.title, card.caption};
    const int32_t size = fontSize(panel, textSize);
    for (int32_t i = 0; i < count(texts); i++) {
        drawBar(cardSheet_, boxes[i]);
        cardTexts_[i].place(Html(Align::Center, titleSpan(view.theme, texts[i], size)).text(),
                            textLine(boxes[i], size));
    }
}

void updateRows(RowObjects (&objects)[mostRows], const RowPainter &painter, const RowStyle &style,
                List<const ViewRow> rows) {
    for (int32_t i = 0; i < mostRows; i++) {
        if (i >= rows.size()) {
            objects[i].hide();
        } else if (rows[i].section) {
            objects[i].updateHeading(painter, style, i, rows[i]);
        } else {
            objects[i].update(painter, style, i, rows[i]);
        }
    }
}

/* The panel with the first page. Its shapes for the rows join those of the menu. */
void MenuObjects::updateCategories(const Panel &page, const View &view, const RowStyle &style) {
    const List<const ViewRow> rows = {view.categories, view.categoryCount};
    const Panel panel = Panel::ofCategories(view.theme, page, rows.size());
    const bool isShown = rows.size() > 0;
    categoriesArt_.layer.setVisible(isShown);
    if (isShown) {
        drawPanel(panel, categoriesArt_, view.theme);
        showPart(categoriesArt_.header, narrowHeader(panel, view.theme), view.theme.showsHeader);
        showPart(categoriesArt_.footer, filled(panel.footer, 700.0F, 65.0F), view.theme.showsFooter);
        drawBars(categoriesArt_.bars, panel, view.theme, rows);
        updateCategoryButtons(panel, view.theme);
    } else {
        categoriesTitle_.hide();
        categoryButtons_[0].hide();
        categoryButtons_[1].hide();
    }
    useColors(view.theme, ColoredPart::ControlsLeft, ColoredPart::ControlsRight, 1.0);
    const RowPainter painter(panel, marks_, gradient_, {.accent = style.value, .arrows = style.value, .details = detailsOf(view.theme), .controls = controlsOf(view.theme)});
    RowStyle quiet = style;
    quiet.value = noteColor;
    updateRows(categories_, painter, quiet, rows);
}

/* --- The precise design ---------------------------------------------------------------------- */

/* What stands outside of the panel has no blurred scene behind it. */
double stripAlpha(const PreciseColors &colors) {
    constexpr double least = 0.9;
    return colors.alpha > least ? colors.alpha : least;
}

/* Wider and lighter than that of the present design. */
void MenuObjects::drawPreciseShadow(const Panel &panel, const Box &box) const {
    constexpr double alphas[] = {0.015, 0.011, 0.016, 0.024, 0.032, 0.042, 0.051, 0.058};
    drawShadow(box, panel.radius, panel.at(48.0F), panel.at(8.0F), alphas);
}

void MenuObjects::drawPrecisePanel(const PrecisePainter &painter, const PanelArt &art) const {
    const Panel &panel = painter.panel();
    const float edge = panel.whole(1.0F);
    drawPreciseShadow(panel, panel.frame);
    blurLayer_.mask().drawRound(panel.frame, panel.radius, white);
    art.layer.mask().clear();
    art.layer.mask().drawRound(panel.frame.grown(-edge), panel.radius > edge ? panel.radius - edge : 0.0F, white);
    painter.drawSheet(sheet_, panel.frame, painter.colors().alpha);
    art.bars.clear();
}

/* The panel with the first page. It has the last line, as the page has the hints there. */
void MenuObjects::updatePreciseCategories(const Panel &page, const View &view, const PreciseColors &colors) {
    const List<const ViewRow> rows = {view.categories, view.categoryCount};
    const Panel panel = Panel::ofCategories(view.theme, page, rows.size(), shapeOf(rows.begin(), rows.size(), rows.size()));
    const PrecisePainter painter(panel, categoriesArt_.bars, colors);
    const bool isShown = rows.size() > 0;
    categoriesArt_.layer.setVisible(isShown);
    painter.updateRows(categories_, rows);
    if (!isShown) {
        categoriesTitle_.hide();
        categoryButtons_[0].hide();
        categoryButtons_[1].hide();
        return;
    }
    drawPrecisePanel(painter, categoriesArt_);
    painter.drawCards(rows, false);
    showPart(categoriesArt_.header, narrowHeader(panel, view.theme), view.theme.showsHeader);
    categoriesArt_.footer.hide();
    if (view.theme.showsHeader) {
        painter.drawHeaderLine();
    }
    const float size = panel.at(48.0F);
    const Box left = {
        .x = panel.frame.x + panel.at(22.0F),
        .y = panel.titleBar.y + panel.at(lengths::titleMiddle) - (size * 0.5F),
        .width = size,
        .height = size,
    };
    const Box right = left.moved(panel.frame.width - size - (2.0F * panel.at(22.0F)), 0.0F);
    const auto placeEnd = [&](const gfx::Text &text, bool hasPicture, Align align, const char *name, float x) {
        const TextSpan span = {
            .text = name, .size = panel.letters(lengths::pathText), .color = colors.soft, .font = colors.titleFont};
        painter.place(text, align, span, x, panel.titleBar.y + panel.at(lengths::titleMiddle), panel.frame.width);
        text.setVisible(!hasPicture);
    };
    placeEnd(categoriesTitle_.left, categoryButtons_[0].show(menu_, gfx::ButtonPicture::L1, left), Align::Left, "L1",
             left.x);
    placeEnd(categoriesTitle_.right, categoryButtons_[1].show(menu_, gfx::ButtonPicture::R1, right), Align::Right,
             "R1", right.right());
    painter.placeName(categoriesTitle_.middle, "Categories");
    if (view.theme.showsFooter) {
        lastLine_.show(painter, view);
    }
}

void MenuObjects::updatePreciseHints(const PrecisePainter &painter, const View &view) {
    const Panel &panel = painter.panel();
    const PreciseColors &colors = painter.colors();
    hideUnusedHints(view);
    if (view.hints.count == 0) {
        return;
    }
    const float side = panel.at(28.0F);
    const bool isAtBottom = view.theme.hints == static_cast<int32_t>(HintPlace::ScreenBottom) && !panel.hintsInside;
    Box line = panel.hints;
    line.x += side;
    line.width -= 2.0F * side;
    const auto placeAt = [&](float letters) {
        return placeHints(line, view, letters,
                          {.icon = letters * 1.45F,
                           .iconRoom = letters * 1.2F,
                           .iconGap = letters * 0.32F,
                           .gap = letters * 1.2F,
                           .isLeft = !isAtBottom,
                           .button = colors.label,
                           .action = colors.value});
    };
    /* The first time finds out how wide the texts are. */
    const float size = panel.at(lengths::hintText);
    placeAt(size);
    float width = placeAt(size);
    if (width > line.width) {
        placeAt(size * line.width / width);
        width = placeAt(size * line.width / width);
    }
    if (panel.hintsInside) {
        painter.drawFooterLine();
        return;
    }
    Box strip = panel.hints;
    if (isAtBottom) {
        strip.width = width + (2.0F * side);
        strip.x += (panel.hints.width - strip.width) * 0.5F;
    }
    painter.drawSheet(sheet_, strip, stripAlpha(colors));
}

void MenuObjects::updatePreciseCard(const PrecisePainter &painter, const View &view) {
    cardLayer_.setVisible(view.card);
    cardTexts_[0].setVisible(view.card);
    cardTexts_[1].setVisible(view.card);
    if (!view.card) {
        return;
    }
    const Panel &panel = painter.panel();
    const PreciseColors &colors = painter.colors();
    const Card card(view.theme, panel);
    cardLayer_.mask().clear();
    cardLayer_.mask().drawRound(card.frame, panel.radius, white);
    cardSheet_.clear();
    drawPreciseShadow(panel, card.frame);
    painter.drawPictureCard(cardSheet_, card);

    const char *selected = "";
    for (int32_t i = 0; i < view.rowCount; i++) {
        if (view.rows[i].selected) {
            selected = view.rows[i].label;
        }
    }
    const float side = panel.at(28.0F);
    const float x = card.frame.x + side;
    const float room = card.frame.width - (2.0F * side);
    longCardTitle_.place(
        cardTexts_[0], {.x = x, .y = card.title.y + (card.title.height * 0.5F), .width = room},
        {.text = selected, .size = panel.letters(lengths::titleText), .color = colors.title, .font = colors.titleFont}, false);
    painter.place(cardTexts_[1], Align::Left,
                  {.text = view.isCardOfUsual ? "Has a special look" : view.title,
                   .size = panel.letters(lengths::pathText),
                   .color = colors.soft,
                   .font = colors.titleFont},
                  x, card.caption.y + (card.caption.height * 0.5F), room);
}

void MenuObjects::updatePreciseMenu(const View &view) {
    const Theme &theme = view.theme;
    const List<const ViewRow> rows = {view.rows, view.rowCount};
    const Panel panel(theme, rows.size(), shapeOf(view.rows, view.rowCount, view.total));
    const PreciseColors colors = preciseColorsOf(theme);
    const PrecisePainter painter(panel, art_.bars, colors);
    const bool hasCategories = view.categoryCount > 0;
    wasPrecise_ = true;
    clearPanels();
    marks_.clear();
    if (!theme.showsFooter) {
        lastLine_.hide();
    }
    updatePreciseCategories(panel, view, colors);

    drawPrecisePanel(painter, art_);
    painter.drawCards(rows, true);
    showPart(art_.header, panel.header, theme.showsHeader && !hasCategories);
    art_.footer.hide();
    if (theme.showsHeader && !hasCategories) {
        painter.drawHeaderLine();
    }
    painter.placeTitle(title_.left, title_.middle, title_.right, longTitle_, view);
    if (theme.showsFooter && !hasCategories) {
        lastLine_.show(painter, view);
    }
    updatePreciseHints(painter, view);
    const Box explained = explanation_.show(
        view.explanation, panel, theme, {.size = panel.at(lengths::hintText), .side = panel.at(28.0F), .color = colors.value});
    if (explained.height > 0.0F) {
        painter.drawSheet(sheet_, explained, stripAlpha(colors));
    }
    updatePreciseCard(painter, view);
    if (theme.showsScrollbar) {
        painter.drawScrollbar(view.scroll, view.total);
    }
    painter.updateRows(rows_, rows);
    menu_.setVisible(true);
}

/* Once for each design that is chosen: what the engine made of a text, for when nothing of it can be seen. */
void MenuObjects::logTexts(const Theme &theme) {
    if (loggedDesign_ == theme.design + 1) {
        return;
    }
    loggedDesign_ = theme.design + 1;
    const auto logText = [&](const char *name, const gfx::Text &text) {
        const auto part = [&](const char *member) { return static_cast<int32_t>(text.number(member)); };
        char line[160];
        TextWriter out(line);
        out.append("look: design ", theme.design, ", ", name, " at ", part("x"), " ", part("y"), ", field ")
            .append(part("width"), " x ", part("height"), ", letters ", part("textWidth"), " x ", part("textHeight"));
        log(out.text());
    };
    logText("title", title_.middle);
    logText("first row", rows_[0].label);
}

void MenuObjects::updateMenu(const View &view) {
    const Theme &theme = view.theme;
    if (isPrecise(theme)) {
        updatePreciseMenu(view);
        return;
    }
    if (wasPrecise_) {
        lastLine_.hide();
    }
    const List<const ViewRow> rows = {view.rows, view.rowCount};
    const Panel panel(theme, rows.size());
    const RowStyle style = {
        .heading = colorOf(theme, ColoredPart::HeadingText),
        .label = colorOf(theme, ColoredPart::RowText),
        .value = colorOf(theme, ColoredPart::ValueText),
        .font = static_cast<TextFont>(theme.rowFont),
        .disabled = detailsOf(theme).disabled,
        .disabledSelected = detailsOf(theme).disabledSelected,
    };
    const bool hasCategories = view.categoryCount > 0;
    clearPanels();
    marks_.clear();
    updateCategories(panel, view, style);

    drawPanel(panel, art_, theme);
    drawBars(art_.bars, panel, theme, rows);
    showPart(art_.header, panel.header, theme.showsHeader && !hasCategories);
    showPart(art_.footer, panel.footer, theme.showsFooter && !panel.hintsInside && panel.footer.height > 0.0F);
    if (hasCategories) {
        drawPageEdges(panel, theme);
    }
    title_.place(panel, theme, hasCategories ? "" : view.version, view.title, view.position);
    updateHints(panel, view);
    const Box explained = explanation_.show(view.explanation, panel, theme);
    if (explained.height > 0.0F) {
        drawStrip(explained, panel, theme);
    }
    updateCard(panel, view);

    useColors(theme, ColoredPart::ControlsLeft, ColoredPart::ControlsRight, 1.0);
    const RowPainter painter(panel, marks_, gradient_,
                             {.accent = colorOf(theme, ColoredPart::ControlsLeft), .arrows = style.value, .details = detailsOf(theme), .controls = controlsOf(theme)});
    if (theme.showsScrollbar) {
        if (accentOf(theme).details) { /* like the selected row, it says where you are, and the controls what is on */
            useColors(theme, ColoredPart::SelectionLeft, ColoredPart::SelectionRight, 1.0);
        }
        painter.drawScrollbar(view.scroll, view.total);
        useColors(theme, ColoredPart::ControlsLeft, ColoredPart::ControlsRight, 1.0);
    }
    updateRows(rows_, painter, style, rows);
    menu_.setVisible(true);
}

void MenuObjects::updateOverlay(const Overlay &overlay) {
    for (int32_t i = 0; i < overlay.count; i++) {
        const auto &[box, html] = overlay.lines[i];
        overlay_[i].place(html, {.x = box.x, .y = box.y, .width = box.width, .height = box.height});
    }
    for (int32_t i = overlay.count; i < overlayUsed_; i++) {
        overlay_[i].setVisible(false);
    }
    if (overlayUsed_ < overlay.count) {
        overlayUsed_ = overlay.count;
    }
}

/* Render-thread state. The view is too large for that thread's stack. */
MenuObjects objects;
View view = {};

/* Shared with the tick. */
Atomic<bool> complete; /* all images were there in the last render */
Atomic<uint32_t> lastRender;
Atomic<bool> isToLeave;
Atomic<bool> hasLeft;
Atomic<bool> isAnyLeft;

void dropObjects() {
    complete.store(false);
    objects.forget();
    for (const Feature *feature : menuDefinition.features) {
        if (feature->hudGone) {
            feature->hudGone();
        }
    }
}

void renderFeatures() {
    for (const Feature *feature : menuDefinition.features) {
        if (feature->render) {
            feature->render();
        }
    }
}

void takeOutOfHud() {
    complete.store(false);
    for (const Feature *feature : menuDefinition.features) {
        if (feature->leaveHud) {
            feature->leaveHud();
        }
    }
    objects.leave();
    isAnyLeft.store(gfx::isAnyValueLinked());
    hasLeft.store(true);
}

} // namespace

void resetRendering() {
    gfx::init();
    resetHud();
    dropObjects();
    lastRender.store(0);
    isToLeave.store(false);
    hasLeft.store(false);
    isAnyLeft.store(false);
}

void leaveHud() {
    isToLeave.store(true);
}

bool hasLeftHud() {
    return hasLeft.load();
}

bool isStillInHud() {
    return isAnyLeft.load();
}

bool isRenderReady() {
    constexpr uint32_t staleFrames = 30; /* without a HUD render, after which the menu counts as off screen */
    return complete.load() && frameNumber() - lastRender.load() <= staleFrames;
}

void renderMenu(const void *holder) {
    void *movie = holder ? selectHud(holder, dropObjects) : nullptr;
    gfx::setMovie(movie);
    if (isToLeave.load()) {
        if (movie && !hasLeft.load()) {
            takeOutOfHud();
        }
        return;
    }
    if (!movie || !objects.prepare() || !copyView(view)) {
        return;
    }
    renderFeatures();
    /* The game clears its GFx display list every frame, so everything is set again on every render,
     * not only when it changes. Otherwise it flashes for a single frame and disappears. */
    const bool loaded = objects.loadImages(lookOf(view.theme));
    if (loaded) {
        lastRender.store(frameNumber());
        if (!complete.exchange(true)) {
            log("[ol] gfx menu ready");
        }
    }
    objects.updateOverlay(view.overlay);
    if (!view.menuOpen || !loaded || isGamePaused()) {
        objects.hideMenu();
        return;
    }
    objects.updateMenu(view);
    objects.logTexts(view.theme);
    if (view.hasPicture) {
        restorePreview(view.picture);
    }
}

bool gfx::addBehindMenu(const Object &child) {
    return objects.behindMenu().addChild(child);
}

void gfx::removeBehindMenu(const Object &child) {
    objects.behindMenu().removeChild(child);
}

} // namespace ol
