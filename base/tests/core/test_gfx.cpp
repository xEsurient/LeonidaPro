#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "core/images.hpp"
#include "core/own_look.hpp"
#include "core/render.hpp"
#include "core/view.hpp"
#include "ol/gfx.hpp"
#include "ol/ol.hpp"

#include <cstring>

using namespace ol;

namespace {

constexpr int32_t settle = FakeMovie::settleRenders;
constexpr int32_t ready = FakeMovie::readyRenders;

FakeMovie makeHud(uint32_t children = 10) {
    return {FakeMovie::hudPath, children};
}

void show(const Page &page, int32_t visibleRows = 8) {
    Navigation navigation(page, visibleRows, test::openCombo);
    navigation.update(nextInput({}, test::openCombo, test::openCombo, {}, {}));
    publishView(navigation, config.theme);
}

const ViewRow &shownRow(int32_t index) {
    static View view;
    CHECK(copyView(view));
    return view.rows[index];
}

bool shows(const char *text) {
    return fakeGfx.text.find(text) != std::string::npos;
}

} // namespace

TEST(ignoresOtherMovies) {
    test::startWithoutHud();
    FakeMovie map(FakeMovie::mapPath, 20);
    FakeMovie copy = makeHud(5);
    map.render(settle * 3);
    copy.render(settle * 3);
    CHECK(fakeGfx.lastContext == nullptr);
    CHECK(!isRenderReady());
}

TEST(waitsForTheHudToSettle) {
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    hud.render(settle - 1);
    CHECK_EQUAL(fakeGfx.builds, 0);
    hud.render(5);
    CHECK_EQUAL(fakeGfx.builds, 1);
    CHECK(fakeGfx.lastContext == hud.context());
    CHECK(isRenderReady());
    CHECK_EQUAL(fakeGfx.movedValues, 0);
}

namespace {

/* What a feature opens in the HUD. */
struct Opened {
    gfx::Object root;
    gfx::Shape shape;
    int32_t renders;
    int32_t gone;
};

Opened opened;

} // namespace

TEST(aFeatureUsesTheShapesOfTheGame) {
    test::startWithoutHud();
    opened.renders = 0;
    const uint64_t shape = addFakeObject(0, {.name = "a shape with a long name", .numbers = {{"width", 604.0}}});
    test::onRender = [] {
        char name[8];
        opened.shape.releaseShape();
        CHECK(opened.root.openRoot());
        CHECK(!opened.shape.openShape(opened.root, 200));
        CHECK(opened.shape.openShape(opened.root, 0));
        opened.shape.readText("name", name);
        CHECK_EQUAL(std::string(name), "a shape");
        CHECK_EQUAL(opened.shape.number("width"), 604.0);
        opened.shape.clear();
        opened.shape.drawEllipse({.width = 10.0F, .height = 20.0F}, 0xFFFFFF);
        opened.renders++;
    };
    test::onHudGone = [] {
        opened.shape.forgetShape();
        opened.gone++;
    };
    FakeMovie hud = makeHud();
    hud.render(settle + 2);
    CHECK_EQUAL(opened.renders, 3);
    CHECK_EQUAL(fakeGfx.movedValues, 0);
    CHECK_EQUAL(fakeGfx.unreleasedTexts, 0);
    CHECK_EQUAL(fakeGfx.objects[shape].drawn.size(), 1U);

    const int32_t gone = opened.gone;
    hud.replaceWith(nullptr);
    hud.render(1);
    CHECK_EQUAL(opened.gone, gone + 1);
    CHECK_EQUAL(opened.renders, 3);
    test::onRender = nullptr;
    test::onHudGone = nullptr;
}

/* For a feature that draws an instrument, such as a speedometer. */
TEST(aFeatureDrawsPolygonsAndALineOfText) {
    static struct {
        gfx::Object root;
        gfx::Shape shape;
        gfx::TextShadow shadow;
        gfx::Text text;
        bool isMade;
    } made;
    fakeGfx.isRecording = true;
    test::startWithoutHud();
    __builtin_memset(static_cast<void *>(&made), 0, sizeof made);
    test::onRender = [] {
        if (!made.isMade) {
            made.isMade = made.root.openRoot() && made.shape.create(made.root) && made.shadow.create() && made.text.create(made.root, made.shadow);
        }
        const gfx::Point first[] = {{.x = 1.0F, .y = 2.0F}, {.x = 3.0F, .y = 4.0F}, {.x = 5.0F, .y = 6.0F}};
        const gfx::Point second[] = {{.x = 7.0F, .y = 8.0F}, {.x = 9.0F, .y = 10.0F}, {.x = 11.0F, .y = 12.0F}};
        made.shape.clear();
        made.shape.beginPolygons(0x123456, 0.5);
        made.shape.addPolygon(first);
        made.shape.addPolygon(second);
        made.shape.endPolygons();
        made.text.placeLine({.x = 100.0F, .y = 200.0F, .width = 300.0F, .height = 80.0F, .align = Align::Right},
                            {.text = "a & b", .size = 40, .color = 0xABCDEF});
    };
    FakeMovie hud = makeHud();
    hud.render(ready);
    test::onRender = nullptr;
    int32_t shapes = 0;
    int32_t texts = 0;
    for (const auto &[number, object] : fakeGfx.objects) {
        texts += object.html == R"(<p align="right"><font face="$font30" size="40" color="#ABCDEF">a &amp; b</font></p>)" ? 1 : 0;
        if (object.calls.size() != 8 || object.calls[0].name != "beginFill" || object.calls[0].numbers[0] != 0x123456) {
            continue;
        }
        shapes++;
        CHECK_EQUAL(object.calls[1].name, "moveTo");
        CHECK_EQUAL(object.calls[3].name, "lineTo");
        CHECK_EQUAL(object.calls[3].numbers[1], 6.0);
        CHECK_EQUAL(object.calls[4].name, "moveTo");
        CHECK_EQUAL(object.calls[7].name, "endFill");
    }
    CHECK_EQUAL(shapes, 1);
    CHECK_EQUAL(texts, 1);
    fakeGfx.isRecording = false;
}

TEST(aFeatureDrawsBehindTheMenu) {
    test::startWithoutHud();
    const auto behindMenu = [] { return fakeGfx.objects[0].children.front(); };
    test::onRender = [] {
        opened.shape.releaseShape();
        CHECK(opened.shape.create(opened.root));
        CHECK(gfx::addBehindMenu(opened.shape));
    };
    test::onHudGone = [] { opened.shape.forgetShape(); };
    FakeMovie hud = makeHud();
    hud.render(settle + 2);
    CHECK(fakeGfx.objects[0].children.size() > 1); /* the menu is in front of it */
    CHECK(!fakeGfx.objects[behindMenu()].children.empty());
    test::onRender = [] { gfx::removeBehindMenu(opened.shape); };
    const size_t drawings = fakeGfx.objects[behindMenu()].children.size();
    hud.render(1);
    CHECK_EQUAL(fakeGfx.objects[behindMenu()].children.size(), drawings - 1);
    test::onRender = nullptr;
    test::onHudGone = nullptr;
}

TEST(rebuildsAfterAReload) {
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    hud.render(settle);
    CHECK_EQUAL(fakeGfx.builds, 1);

    /* Same holder and context, new movie: the old objects must not be touched again. */
    FakeMovie next = makeHud();
    next.shareContextOf(hud);
    hud.replaceWith(&next);
    const int32_t draws = fakeGfx.draws;
    hud.render(settle - 1);
    CHECK_EQUAL(fakeGfx.draws, draws);
    CHECK_EQUAL(fakeGfx.builds, 1);
    CHECK(!isRenderReady());
    hud.render(5);
    CHECK_EQUAL(fakeGfx.builds, 2);
    CHECK(isRenderReady());
}

TEST(triesAgainWhenTheHudWasNotReady) {
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    fakeGfx.isBroken = true;
    hud.render(settle + 5);
    CHECK_EQUAL(fakeGfx.builds, 1);
    CHECK(!isRenderReady());

    fakeGfx.isBroken = false;
    hud.render(5);
    CHECK_EQUAL(fakeGfx.builds, 1);
    test::frames(60);
    hud.render(5);
    CHECK_EQUAL(fakeGfx.builds, 2);
    CHECK(isRenderReady());
}

TEST(dropsTheTargetWhileTheMovieIsGone) {
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    hud.render(settle);
    hud.replaceWith(nullptr);
    hud.render(1);
    CHECK(!isRenderReady());
    /* The movie coming back at the same address is still a new movie. */
    hud.replaceWith(&hud);
    hud.render(settle);
    CHECK_EQUAL(fakeGfx.builds, 2);
}

TEST(followsTheHudToAnotherHolder) {
    test::startWithoutHud();
    FakeMovie first = makeHud();
    FakeMovie second = makeHud(12);
    first.render(settle);
    for (int32_t i = 0; i < settle * 2; i++) {
        first.render(1);
        second.render(1);
    }
    CHECK_EQUAL(fakeGfx.builds, 1);
    CHECK(fakeGfx.lastContext == first.context());
    second.render(settle);
    CHECK_EQUAL(fakeGfx.builds, 2);
    CHECK(fakeGfx.lastContext == second.context());
}

TEST(showsTheMenuOnlyWithItsImages) {
    test::startWithoutHud();
    fakeGfx.imageWidth = 0.0;
    FakeMovie hud = makeHud();
    hud.render(settle + 40);
    CHECK_EQUAL(fakeGfx.loaders, 5 + (4 * mostRows));
    CHECK(fakeGfx.loads >= 3);
    CHECK(!isRenderReady());
    test::frame();
    test::frame(test::openCombo);
    hud.render(1);
    CHECK_EQUAL(fakeGfx.loaderResizes, 0);
    CHECK_EQUAL(fakeGfx.text, "");

    fakeGfx.imageWidth = 806.0;
    hud.render(1);
    CHECK(isRenderReady());
    test::frame();
    test::frame(test::openCombo);
    hud.render(20);
    CHECK(fakeGfx.loaderResizes > 0);
    CHECK(shows("Main Page"));
    const int32_t loads = fakeGfx.loads;
    hud.render(40);
    CHECK_EQUAL(fakeGfx.loads, loads);
}

TEST(reloadsAnIconOnlyWhenItChanges) {
    static constexpr Item first[] = {Info("A", nullptr).icon(0x030615b8)};
    static constexpr Item second[] = {Info("B", nullptr).icon(0xd337c4a6)};
    static constexpr Page firstPage = {.title = "One", .items = first};
    static constexpr Page secondPage = {.title = "Two", .items = second};
    test::startWithoutHud();
    show(firstPage);
    FakeMovie hud = makeHud();
    hud.render(ready + 15);
    CHECK_EQUAL(fakeGfx.url, "img://7862371198674901435/50730424");
    CHECK_EQUAL(fakeGfx.loads, 6); /* the headers and footers of both panels, the scene and the icon */
    CHECK_EQUAL(fakeGfx.unloads, 0);

    show(secondPage);
    hud.render(20);
    CHECK_EQUAL(fakeGfx.url, "img://7862371198674901435/-751319898");
    CHECK_EQUAL(fakeGfx.loads, 7);
    CHECK_EQUAL(fakeGfx.unloads, 1);
}

TEST(anIconCanHaveAColor) {
    static constexpr Item colored[] = {Info("A", nullptr).icon(0x030615b8, 0xff0033)};
    static constexpr Item plain[] = {Info("B", nullptr).icon(0x030615b8)};
    static constexpr Page coloredPage = {.title = "One", .items = colored};
    static constexpr Page plainPage = {.title = "Two", .items = plain};
    test::startWithoutHud();
    show(coloredPage);
    FakeMovie hud = makeHud();
    hud.render(ready + 1);
    CHECK_EQUAL(fakeGfx.tint[0], 1.0);
    CHECK_EQUAL(fakeGfx.tint[1], 0.0);
    CHECK_EQUAL(fakeGfx.tint[2], 0.2);

    show(plainPage);
    hud.render(1);
    CHECK_EQUAL(fakeGfx.tint[1], 1.0);
    CHECK_EQUAL(fakeGfx.tint[2], 1.0);
}

TEST(anIconCanHaveAnotherBehindIt) {
    static constexpr Item items[] = {Info("A", nullptr).icon(0x030615b8, 0, 0x1f3e1660)};
    static constexpr Page page = {.title = "One", .items = items};
    test::startWithoutHud();
    show(page);
    FakeMovie hud = makeHud();
    hud.render(ready + 15);
    CHECK_EQUAL(fakeGfx.loads, 7); /* the headers and footers of both panels, the scene and both icons */
}

TEST(aChoiceCanHaveAnIconForEachName) {
    static const char *const names[] = {"Clear", "Rain", nullptr};
    static constexpr Icon looks[] = {{.texture = 1}, {.texture = 2, .color = 3, .back = 4}};
    static int32_t choice;
    static constexpr Item items[] = {Choice("Weather", choice, names).icons(looks)};
    static constexpr Page page = {.title = "World", .items = items};
    test::startWithoutHud();
    choice = 0;
    show(page);
    CHECK_EQUAL(shownRow(0).icon.texture, 1);
    choice = 1;
    show(page);
    CHECK_EQUAL(shownRow(0).icon.texture, 2);
    CHECK_EQUAL(shownRow(0).icon.color, 3);
    CHECK_EQUAL(shownRow(0).icon.back, 4);
}

TEST(rowsShowTheirControls) {
    static const char *const names[] = {"Clear", "Rain", "Fog", nullptr};
    static constexpr IntRange range = {.min = -10, .max = 30, .step = 1, .initial = 0};
    static constexpr FloatRange floatRange = {.min = 1.0F, .max = 3.0F, .step = 0.5F, .initial = 1.0F, .decimals = 1};
    static constexpr Page inner = {.title = "Inner"};
    static bool on = true;
    static int32_t number = 0;
    static int32_t choice = 1;
    static float size = 9.0F;
    static constexpr Item items[] = {
        Toggle("Switch", on),
        Number("Number", number, range, "%"),
        Choice("Weather", choice, names),
        Number("Size", size, floatRange),
        Submenu("Inner", inner),
        Choice("Missing", choice, names).needs(needs<addresses::warp>),
        Choice("Only the name", choice, names).withoutPosition(),
    };
    static constexpr Page page = {.title = "Controls", .items = items};
    test::startWithoutHud();
    test::remove(addresses::warp);
    show(page);
    CHECK_EQUAL(shownRow(0).control, Control::Switch);
    CHECK(shownRow(0).on);
    CHECK_EQUAL(shownRow(1).control, Control::Slider);
    CHECK_EQUAL(shownRow(1).fill, 0.25F);
    CHECK_EQUAL(shownRow(2).control, Control::Choice);
    CHECK_EQUAL(shownRow(2).position, 2);
    CHECK_EQUAL(shownRow(2).choices, 3);
    CHECK_EQUAL(shownRow(3).fill, 1.0F);
    CHECK_EQUAL(shownRow(4).control, Control::Submenu);
    CHECK(shownRow(5).disabled);
    CHECK_EQUAL(shownRow(5).control, Control::None);
    CHECK_EQUAL(shownRow(6).control, Control::Choice);
    CHECK_EQUAL(shownRow(6).choices, 0);
}

TEST(valuesThatAreNotNormalHaveADot) {
    static constexpr IntRange range = {.min = 0, .max = 10, .step = 1, .initial = 0};
    static constexpr FloatRange floatRange = {.min = 0.5F, .max = 2.0F, .step = 0.25F, .initial = 1.0F, .decimals = 2};
    static int32_t other = 7;
    static constexpr Item items[] = {
        Number("Speed", test::speed, range),
        Number("Size", test::size, floatRange),
        Choice("Color", test::color, accentNames),
        Number("Not a setting", other, range),
        Toggle("Flag", test::flag),
    };
    static constexpr Page page = {.title = "Changed", .items = items};
    test::startWithoutHud();
    show(page);
    for (int32_t i = 0; i < count(items); i++) {
        CHECK(!shownRow(i).changed);
    }
    test::speed = 4;
    test::size = 1.25F;
    test::color = 2;
    test::flag = !test::flag;
    show(page);
    CHECK(shownRow(0).changed);
    CHECK(shownRow(1).changed);
    CHECK(shownRow(2).changed);
    CHECK(!shownRow(3).changed);
    CHECK(!shownRow(4).changed);
}

TEST(aChoiceBetweenNumbersShowsOnlyItsName) {
    static const char *const names[] = {"x1", "x2", nullptr};
    static int32_t choice = 1;
    static constexpr Item items[] = {Choice("Speed", choice, names).withoutPosition()};
    static constexpr Page page = {.title = "Car", .items = items};
    test::startWithoutHud();
    show(page);
    FakeMovie hud = makeHud();
    hud.render(ready + 1);
    CHECK(shows(">x2</font>"));
    CHECK(!shows(">x2   2</font>"));
}

TEST(aChoiceShowsItsPositionWhenThereIsRoom) {
    static const char *const names[] = {"Clear", "Rain", nullptr};
    static int32_t choice = 1;
    static constexpr Item items[] = {Choice("Weather", choice, names)};
    static constexpr Page page = {.title = "World", .items = items};
    test::startWithoutHud();
    show(page);
    FakeMovie hud = makeHud();
    hud.render(ready + 1);
    CHECK(shows(">Rain   2</font>"));
    CHECK(!shows(">Rain</font>"));
    fakeGfx.textWidth = 400.0;
    hud.render(1);
    CHECK(shows(">Rain</font>"));
}

TEST(longPagesHaveAScrollbar) {
    static constexpr Item items[] = {Info("A", nullptr), Info("B", nullptr), Info("C", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    show(page, 3);
    hud.render(ready + 1);
    const int32_t gradients = fakeGfx.gradients;
    show(page, 2);
    hud.render(1);
    CHECK_EQUAL(fakeGfx.gradients, gradients + 1);
}

TEST(theScrollbarAndIconsCanBeSwitchedOff) {
    static constexpr Item items[] = {Info("A", nullptr).icon(1), Info("B", nullptr), Info("C", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    show(page, 2);
    hud.render(ready + 1);
    const int32_t gradients = fakeGfx.gradients;
    CHECK_EQUAL(shownRow(0).icon.texture, 1);

    config.theme.showsScrollbar = false;
    config.theme.showsIcons = false;
    show(page, 2);
    hud.render(1);
    CHECK_EQUAL(fakeGfx.gradients, gradients - 1);
    CHECK_EQUAL(shownRow(0).icon.texture, 0);
}

TEST(iconsWithoutAColorGetTheOneOfTheTheme) {
    static constexpr Item items[] = {Info("A", nullptr).icon(1), Info("B", nullptr).icon(1, 0xff0033)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    config.theme.colors[static_cast<int32_t>(ColoredPart::Icons)] = 0;
    show(page, 2);
    hud.render(ready + 1);
    CHECK_EQUAL(shownRow(0).icon.color, 0x010101U);
    CHECK_EQUAL(shownRow(1).icon.color, 0xff0033U);
}

/* --- Images ---------------------------------------------------------------------------------- */

namespace {

struct Texture {
    uint32_t width;
    uint32_t height;
    uint64_t pitch;
    uint64_t size;
    uint8_t *data;
};

struct Vec2 {
    float x, y;
};

uint8_t pixels[512 * 4 * 4];
Texture shownTexture;
Vec2 blurSize;

/* The game's image object, with its texture at 0x38. */
alignas(8) uint8_t image[0x40];

void *fakeCreateImage(uint64_t /*a*/, uint64_t /*b*/, const uint32_t *size, uint64_t /*c*/, uint64_t /*d*/,
                      uint64_t /*e*/) {
    shownTexture = {
        .width = size[0], .height = size[1], .pitch = uint64_t{size[0]} * 4, .size = sizeof pixels, .data = pixels};
    putPointer(image, 0x38, &shownTexture);
    return image;
}

void *fakeWrapTexture(const void *manager, uint64_t /*dictionary*/, uint32_t texture, uint32_t flags, uint32_t /*a*/,
                      uint32_t /*b*/, Vec2 /*origin*/, Vec2 size) {
    CHECK(manager == image);
    CHECK_EQUAL(texture, 0xdd31fa76);
    CHECK_EQUAL(flags, 7);
    blurSize = size;
    return image;
}

/* Asks as the game does: a tagged pointer to a string with its text at 0xc. */
void *requestImage(const char *url, void *creator = nullptr, void *args = nullptr) {
    alignas(8) uint8_t string[0x80] = {};
    std::strcpy(reinterpret_cast<char *>(string) + 0xc, url);
    uintptr_t tagged = reinterpret_cast<uintptr_t>(string) | 1U;
    return ol_core_image(creator, args, &tagged);
}

uint32_t pixelAt(uint32_t x, uint32_t y) {
    const uint8_t *pixel = pixels + (((y * shownTexture.width) + x) * 4);
    return uint32_t{pixel[0]} << 16 | uint32_t{pixel[1]} << 8 | pixel[2];
}

} // namespace

TEST(servesOnlyItsOwnImages) {
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    CHECK(!requestImage("img://0/1936745588"));
    CHECK(!requestImage("img://0/18693754890"));

    for (const char *const url : {"img://0/1869375499", "img://0/1869375506", "img://0/186937550x", "img://1/1869375500", ""}) {
        CHECK(!requestImage(url));
    }

    CHECK(requestImage("img://0/1869375500"));
    CHECK_EQUAL(pixelAt(0, 1), 0x070809);
    CHECK_EQUAL(pixelAt(1, 1), 0x0A0B0C);
    CHECK_EQUAL(pixels[3], 255);
}

TEST(aMixedPictureHasTheColorsOfTheTheme) {
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    CHECK(requestImage("img://0/1869375504")); /* the third theme, from blue to dark blue */
    CHECK_EQUAL(pixelAt(0, 1), 0x090914); /* 7/255 and 8/255 of the blues, and 9/255 of the color of the texts */
    CHECK(requestImage("img://0/1869375505"));
    CHECK_EQUAL(pixelAt(0, 1), 0x090914);
}

/* The third theme has blues, a light color and white texts. */
TEST(eachBannerTakesTheColorsInItsOwnWay) {
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    BannerBox &banner = test::game.host.shared->banner;
    banner.there = static_cast<int32_t>(Banner::MapLines);
    CHECK(requestImage("img://0/1869375504")); /* the lines: 9/255 of the color of the texts */
    CHECK_EQUAL(pixelAt(0, 1), 0x090914);
    banner.there = static_cast<int32_t>(Banner::Wetlands);
    CHECK(requestImage("img://0/1869375704")); /* 7/255 and 8/255 of the blues, and 9/255 of the light color */
    CHECK_EQUAL(pixelAt(0, 1), 0x05090D);
    banner.there = static_cast<int32_t>(Banner::City);
    CHECK(requestImage("img://0/1869375904")); /* the city: a brightness of 7 is 1/255 of the left and 62/255 of the right */
    CHECK_EQUAL(pixelAt(0, 1), 0x000020);
    CHECK(requestImage("img://0/1869375900")); /* a theme without a light color shows it as it is */
    CHECK_EQUAL(pixelAt(0, 1), 0x070809);
}

TEST(servesTheHeaderOfThePlayer) {
    static uint8_t data[(Picture::colors * 3) + 9] = {0xAA, 0xBB, 0xCC};
    data[Picture::colors * 3] = 1;
    data[(Picture::colors * 3) + 1] = 4;
    data[(Picture::colors * 3) + 3] = 0xFB;
    data[(Picture::colors * 3) + 4] = 0xFF;
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    CHECK(!requestImage("img://0/1869385500")); /* look 5000 */
    test::game.host.ownHeader = {.data = data, .size = sizeof data, .width = 2, .height = 2};
    BannerBox &banner = test::game.host.shared->banner;
    for (const int32_t there : {0, BannerBox::none, BannerBox::ownHeader + 1}) { /* both share a room with the banners */
        banner.there = there;
        CHECK(!requestImage("img://0/1869385500"));
        CHECK(!requestImage("img://0/1869385501"));
    }
    banner.there = BannerBox::ownHeader;
    CHECK(!requestImage("img://0/1869375500"));
    CHECK(!requestImage("img://0/1869375501"));
    CHECK(requestImage("img://0/1869385500"));
    CHECK_EQUAL(pixelAt(0, 0), 0xAABBCC);
    CHECK(requestImage("img://0/1869385501")); /* its footer is the one of the theme */
    CHECK_EQUAL(pixelAt(0, 0), 0x010203);
    test::game.host.ownHeader = {};
}

TEST(theHeaderOfThePlayerIsAskedForAndBackAgain) {
    static constexpr Item items[] = {Info("A", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    static const uint8_t data[(Picture::colors * 3) + 1] = {};
    for (const int32_t design : {0, 1}) {
        test::startWithoutHud();
        test::game.host.ownHeader = {.data = data, .size = sizeof data, .width = 2, .height = 2};
        config.theme.design = design;
        config.theme.showsOwnHeader = false;
        BannerBox &banner = test::game.host.shared->banner;
        FakeMovie hud = makeHud();
        show(page);
        hud.render(ready + 1);
        CHECK_EQUAL(banner.wanted, 0);
        for (int32_t scene = 0; scene < bannerCount; scene++) {
            config.theme.banner = scene;
            for (const bool isOwn : {true, false}) {
                config.theme.showsOwnHeader = isOwn;
                const int32_t loads = fakeGfx.loads;
                test::game.bringsBanners = false;
                show(page);
                hud.render(30);
                CHECK_EQUAL(banner.wanted, scene + (isOwn ? BannerBox::ownHeader : 0));
                CHECK(shows(">A</font>")); /* with what it had */
                CHECK(fakeGfx.loads == loads || banner.wanted == banner.there);
                test::game.bringsBanners = true;
                hud.render(3);
                CHECK_EQUAL(fakeGfx.loads, loads + 4);
                CHECK_EQUAL(fakeGfx.url, footerUrl(lookOf(config.theme)).text());
            }
        }
        for (int32_t i = 0; i < 21; i++) { /* faster than it settles: only the last one counts */
            config.theme.showsOwnHeader = i % 2 == 0;
            show(page);
            hud.render(2);
            CHECK_EQUAL(banner.wanted, bannerCount - 1);
        }
        hud.render(30);
        CHECK_EQUAL(banner.there, bannerCount - 1 + BannerBox::ownHeader);
        banner.isOwnGone = 1; /* the loader cannot bring it any more */
        show(page);
        hud.render(30);
        CHECK_EQUAL(banner.there, bannerCount - 1);
        CHECK(config.theme.showsOwnHeader && shows(">A</font>"));
        CHECK_EQUAL(fakeGfx.url, footerUrl(lookOf(config.theme)).text());
    }
    test::startWithoutHud();
    test::game.host.ownHeader = {};
}

TEST(withoutTheLoaderTheMenuHasNoHeaderOfThePlayer) {
    static constexpr Item items[] = {Info("A", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    static const uint8_t data[(Picture::colors * 3) + 1] = {};
    test::startWithoutHud();
    test::game.host.ownHeader = {.data = data, .size = sizeof data, .width = 2, .height = 2};
    config.theme.showsOwnHeader = true;
    test::game.bringsBanners = false;
    FakeMovie hud = makeHud();
    show(page);
    hud.render(ready + 200);
    CHECK(shows(">A</font>"));
    CHECK_EQUAL(fakeGfx.loads, 1); /* the scene */
    test::game.host.ownHeader = {};
}

TEST(aDamagedPictureIsNotShown) {
    static int32_t released;
    static void *functions[4] = {};
    functions[3] = reinterpret_cast<void *>(+[](void * /*image*/) { released++; });
    static uint8_t data[(Picture::colors * 3) + 7] = {};
    data[Picture::colors * 3] = 1; /* two bytes, but four pixels are wanted */
    data[(Picture::colors * 3) + 1] = 2;
    data[(Picture::colors * 3) + 3] = 0xFD;
    data[(Picture::colors * 3) + 4] = 0xFF;
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    putPointer(image, 0, functions);
    released = 0;
    test::game.host.headers[0] = {.data = data, .size = sizeof data, .width = 2, .height = 2};
    CHECK(!requestImage("img://0/1869375500"));
    CHECK_EQUAL(released, 1);
}

TEST(anotherThemeGetsItsPicturesWhileTheMenuStays) {
    static constexpr Item items[] = {Info("A", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    show(page);
    hud.render(ready + 1);
    CHECK_EQUAL(fakeGfx.loads, 5); /* two headers, two footers and the scene */

    config.theme.accent = 1; /* only on the way to the next one */
    show(page);
    hud.render(5);
    config.theme.accent = 2;
    show(page);
    hud.render(9);
    CHECK_EQUAL(fakeGfx.loads, 5);
    fakeGfx.imageWidth = 0.0; /* the game takes its time */
    hud.render(1);
    CHECK_EQUAL(fakeGfx.unloads, 4);
    CHECK_EQUAL(fakeGfx.loads, 9);
    CHECK_EQUAL(fakeGfx.url, "img://0/1869375505");
    hud.render(3);
    CHECK(shows(">A</font>"));
    const int32_t resizes = fakeGfx.loaderResizes;
    fakeGfx.imageWidth = 64.0;
    hud.render(2);
    CHECK(fakeGfx.loaderResizes > resizes);

    config.theme.accent = 0;
    show(page);
    hud.render(3);
    config.theme.accent = 2; /* and back before anything was loaded */
    show(page);
    hud.render(30);
    CHECK_EQUAL(fakeGfx.unloads, 4);
}

/* Banner 1 stands for any other one. */
TEST(aPictureIsOnlyTakenWhileItsBannerIsThere) {
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    BannerBox &banner = test::game.host.shared->banner;
    for (const int32_t there : {1, BannerBox::none}) {
        banner.there = there;
        CHECK(!requestImage("img://0/1869375500"));
        CHECK(!requestImage("img://0/1869375501"));
    }
    banner.there = 0;
    CHECK(requestImage("img://0/1869375500"));
}

TEST(aPictureThatChangesWhileItIsReadIsNotShown) {
    static int32_t released;
    static void *functions[4] = {};
    functions[3] = reinterpret_cast<void *>(+[](void * /*image*/) { released++; });
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, +[](uint64_t a, uint64_t b, void *size, uint64_t c, uint64_t d, uint64_t e) {
        test::game.host.shared->banner.there = BannerBox::none; /* after the look at it, and before the pixels */
        return reinterpret_cast<void *(*)(uint64_t, uint64_t, void *, uint64_t, uint64_t, uint64_t)>(fakeCreateImage)(a, b, size, c, d, e);
    });
    putPointer(image, 0, functions);
    released = 0;
    CHECK(!requestImage("img://0/1869375500"));
    CHECK_EQUAL(released, 1);
}

TEST(theMenuWaitsForTheBanner) {
    static constexpr Item items[] = {Info("A", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    test::game.bringsBanners = false;
    BannerBox &banner = test::game.host.shared->banner;
    banner.wanted = banner.there = 1;
    FakeMovie hud = makeHud();
    show(page);
    hud.render(ready + 5);
    CHECK_EQUAL(banner.wanted, 0);
    CHECK_EQUAL(fakeGfx.loads, 1); /* the scene */
    CHECK(!shows(">A</font>"));
    banner.there = BannerBox::none;
    hud.render(5);
    CHECK_EQUAL(fakeGfx.loads, 1);
    banner.there = 0;
    hud.render(2);
    CHECK_EQUAL(fakeGfx.loads, 5);
    CHECK(shows(">A</font>"));
}

TEST(withoutTheLoaderTheMenuHasNoBanner) {
    static constexpr Item items[] = {Info("A", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    test::game.bringsBanners = false;
    BannerBox &banner = test::game.host.shared->banner;
    banner.there = 1;
    FakeMovie hud = makeHud();
    show(page);
    hud.render(ready + 100);
    CHECK(!shows(">A</font>"));
    hud.render(100);
    CHECK(shows(">A</font>"));
    CHECK_EQUAL(fakeGfx.loads, 1);
    banner.there = 0; /* it comes after all */
    hud.render(2);
    CHECK_EQUAL(fakeGfx.loads, 5);
    CHECK(shows(">A</font>"));
}

/* The old pictures stay until the new ones are there. */
TEST(anotherBannerIsAskedForOnceItStaysChosen) {
    static constexpr Item items[] = {Info("A", nullptr)};
    static constexpr Page page = {.title = "Letters", .items = items};
    test::startWithoutHud();
    FakeMovie hud = makeHud();
    show(page);
    hud.render(ready + 1);
    test::game.bringsBanners = false;
    BannerBox &banner = test::game.host.shared->banner;
    banner.wanted = banner.there = 1;
    config.theme.accent = 1;
    show(page);
    hud.render(5);
    CHECK_EQUAL(banner.wanted, 1);
    hud.render(300);
    CHECK_EQUAL(banner.wanted, 0);
    CHECK_EQUAL(fakeGfx.unloads, 0);
    CHECK(shows(">A</font>"));
    banner.there = 0;
    hud.render(1);
    CHECK_EQUAL(fakeGfx.unloads, 4);
}

TEST(servesTheBlurredScene) {
    constexpr const char *url = "img://0/1869375491";
    alignas(8) uint8_t creator[0x20] = {};
    alignas(8) uint8_t args[0x20] = {};
    test::startWithoutHud();
    test::put(addresses::gfxCreateImage, fakeCreateImage);
    test::put(addresses::gfxTextureImage, fakeWrapTexture);
    putPointer(creator, 0x10, image);
    args[0x10] = 7;
    CHECK(!requestImage(url, creator, args));
    test::game.blurSize[0] = 960;
    test::game.blurSize[1] = 540;
    CHECK(requestImage(url, creator, args) == image);
    CHECK_EQUAL(blurSize.x, 960.0F);
    CHECK_EQUAL(blurSize.y, 540.0F);
}

TEST(asksForBlurOnlyWhileOpen) {
    test::startWithoutHud();
    test::game.blurRequests = 2;
    FakeMovie hud = makeHud();
    hud.render(ready);
    test::frame();
    CHECK_EQUAL(test::game.blurRequests, 2);
    test::press(test::openCombo);
    CHECK_EQUAL(test::game.blurRequests, 3);
    test::press(test::openCombo);
    CHECK_EQUAL(test::game.blurRequests, 2);
}
