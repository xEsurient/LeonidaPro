#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"
#include "menu.hpp"

using namespace ol;

namespace {

constexpr TextBox box = {.x = 10.0F, .y = 20.0F, .width = 300.0F, .height = 60.0F, .align = Align::Right};

} // namespace

TEST(hooksFollowTheGame) {
    test::inits = 0;
    test::start();
    CHECK_EQUAL(test::inits, 0); /* only on the script thread, so with the first tick */
    test::frames(2);
    CHECK_EQUAL(test::inits, 1);

    test::frameCalls = 0;
    test::backgroundCalls = 0;
    test::frame();
    CHECK_EQUAL(test::frameCalls, 1);
    CHECK_EQUAL(test::backgroundCalls, 1);
    test::game.loading = 1;
    test::frame();
    CHECK_EQUAL(test::frameCalls, 1);
    CHECK_EQUAL(test::backgroundCalls, 2);
}

TEST(overlayTextLastsOneFrame) {
    test::start();
    test::onFrame = [] {
        const TextSpan spans[] = {
            {.text = "<b>", .size = 40, .color = 0x123456},
            {.text = " & more", .size = 20, .color = 0xFFFFFF},
        };
        showOverlayText(box, spans);
    };
    test::frame();
    CHECK(test::shows(R"(<p align="right"><font face="$font30" size="40" color="#123456">&lt;b&gt;</font>)"));
    CHECK(test::shows(" &amp; more</font></p>"));
    test::onFrame = nullptr;
    test::frame();
    CHECK_EQUAL(fakeGfx.text, "");
}

TEST(asianLettersGetAFontThatHasThem) {
    static TextSpan span;
    test::start();
    test::onFrame = [] { showOverlayText(box, List<const TextSpan>(&span, 1)); };
    const auto isShownIn = [](const char *text, TextFont font, const char *face) {
        span = {.text = text, .size = 20, .color = 0xFFFFFF, .font = font};
        test::frame();
        return test::shows((std::string("face=\"") + face + "\"").c_str());
    };
    CHECK(isShownIn("日本", TextFont::Condensed, "$font11"));
    CHECK(isShownIn("Ab カ", TextFont::Headline, "$font11"));
    CHECK(isShownIn("한국", TextFont::Handwriting, "$font11"));
    CHECK(isShownIn("日本", TextFont::Bold, "$font13"));
    CHECK(isShownIn("Été – łódź", TextFont::Condensed, "$font30"));
    CHECK(isShownIn("Жизнь", TextFont::Condensed, "$font30"));
}

TEST(overlayHasLimits) {
    static int32_t accepted;
    test::start();
    test::onFrame = [] {
        const std::string longText(600, 'x');
        const TextSpan tooLong[] = {{.text = longText.c_str(), .size = 20, .color = 0}};
        const TextSpan fits[] = {{.text = "ok", .size = 20, .color = 0}};
        CHECK(!showOverlayText(box, tooLong));
        accepted = 0;
        for (int32_t i = 0; i < mostOverlayLines + 3; i++) {
            accepted += showOverlayText(box, fits) ? 1 : 0;
        }
    };
    test::frame();
    test::onFrame = nullptr;
    CHECK_EQUAL(accepted, mostOverlayLines);
    CHECK(!test::shows("xx"));
}
