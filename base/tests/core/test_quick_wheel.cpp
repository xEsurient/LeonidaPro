#include "check.hpp"
#include "fake_gfx.hpp"
#include "fake_keyboard.hpp"
#include "game.hpp"
#include "menu.hpp"
#include "row_path_text.hpp"

#include "core/controls.hpp"
#include "core/nav.hpp"
#include "core/notice.hpp"
#include "core/page_tree.hpp"
#include "core/wheel.hpp"
#include "core/wheel_view.hpp"

#include "ol/hash.hpp"

#include <string>
#include <string_view>

using namespace ol;

namespace {

constexpr uint32_t left = buttons::padLeft;
constexpr uint32_t hold = buttons::r3 | left;
constexpr Stick up = {.x = 0, .y = -128};
constexpr Stick down = {.x = 0, .y = 127};
constexpr Stick right = {.x = 127, .y = 0};

int32_t health;

/* A menu that has the wheel, with nothing on it at first. */
class Wheel {
  public:
    explicit Wheel(const char *settings = "button_hints=1\n") {
        test::useQuickWheel(true);
        test::start(settings);
        health = 100;
        test::put(natives::entityHealth, +[](NativeContext *context) { context->result[0].i = health; });
        test::frame();
    }

    Wheel(const Wheel &) = delete;
    Wheel &operator=(const Wheel &) = delete;

    ~Wheel() {
        test::frame();
        test::useQuickWheel(false);
    }

    /* Presses Triangle on a row of the page "Inner Page" or the first one. */
    static void add(const char *label, bool isInner = true) {
        test::openMenu();
        if (isInner) {
            CHECK(test::choose("Inner"));
        }
        CHECK(test::select(label));
        test::press(buttons::triangle);
        CHECK(test::choose("Quick wheel"));
        CHECK(isArrangingWheel());
        test::press(buttons::cross);
        CHECK(!isArrangingWheel());
        test::press(buttons::circle);
        if (isInner) {
            test::press(buttons::circle);
        }
        test::press(test::openCombo);
        CHECK(!isMenuOpen());
    }

    static void open() {
        test::frame(buttons::r3);
        test::frame(hold);
        CHECK(isQuickWheelOpen());
    }

    static void pointAndLetGo(const Stick &stick) {
        test::frame(left, stick);
        test::frame();
    }
};

/* Whether the menu shows a message with this in it. */
bool says(std::string_view text) {
    const char *const notice = currentNotice();
    return notice && std::string_view(notice).find(text) != std::string_view::npos;
}

/* Whether the game got the stick in the last frame. */
bool seesRightStick() {
    return test::game.seenStick.x != 0 || test::game.seenStick.y != 0;
}

} // namespace

TEST(aSwitchOnTheWheel) {
    const Wheel wheel;
    Wheel::add("Flag");
    CHECK(test::flag);

    Wheel::open();
    CHECK(test::shows(">Quick wheel<"));
    CHECK(test::shows(">Flag<"));
    CHECK(!test::shows(">Empty<"));
    test::frame(left, down); /* the only one is all around */
    CHECK(test::shows(">Let go to switch it off<"));
    test::frame();
    CHECK(!isQuickWheelOpen());
    CHECK(!test::flag);
    CHECK(test::shows(">Flag<"));
    CHECK(test::shows(">Off<"));
    test::game.clock += 2'000'000;
    test::frame();
    test::frame();
    CHECK(!test::shows(">Off<"));
    test::frame();
    CHECK(!test::shows(">Quick wheel<"));
    CHECK(test::game.saved.find("flag=0\n") != std::string::npos);
}

TEST(theWheelIsKeptInTheSettings) {
    std::string saved;
    {
        const Wheel wheel;
        Wheel::add("Flag");
        saved = test::game.saved;
    }
    const Wheel wheel(saved.c_str());
    Wheel::open();
    Wheel::pointAndLetGo(up);
    CHECK(!test::flag);
}

TEST(aPageOnTheWheelOpensTheMenuThere) {
    const Wheel wheel;
    Wheel::add("Inner", false);
    Wheel::open();
    test::frame(left, up);
    CHECK(test::shows(">Let go to open<"));
    test::frame();
    CHECK(isMenuOpen());
    test::frame();
    CHECK(test::shows(">Inner Page<"));
    test::press(buttons::circle);
    CHECK(test::shows(">Main Page<"));
    CHECK(isMenuOpen());
}

TEST(theGameDoesNotSeeWhatOpensTheWheel) {
    const Wheel wheel;
    test::frame(buttons::r3);
    CHECK_EQUAL(test::frame(hold), hold); /* there is nothing on it */
    CHECK(!padInput().isPressed(left));
    CHECK(!isQuickWheelOpen());
    CHECK(test::game.help.find("The quick wheel is empty") != std::string::npos);
    test::frame();
    Wheel::add("Flag");

    test::frame(buttons::r3);
    CHECK_EQUAL(test::frame(hold), hold);
    constexpr uint32_t driving = buttons::r2 | buttons::l2;
    CHECK_EQUAL(test::frame(left | driving, right) & (left | driving), left);
    CHECK(!seesRightStick());
    CHECK(!padInput().isHeld(hold));
    CHECK_EQUAL(padInput().rightStick.x, 0);

    /* A stick that is still tilted does not turn the camera at once. */
    test::frame(0, right);
    test::frame(0, right);
    CHECK(!seesRightStick());
    test::frame();
    test::frame();
    test::frame(0, right);
    CHECK(seesRightStick());
    CHECK_EQUAL(padInput().rightStick.x, 127);
}

TEST(aMessageTakesThePlaceOfTheExplanation) {
    const Wheel wheel("show_explanations=0\n");
    test::openMenu();
    CHECK(test::choose("Inner"));
    CHECK(test::select("Flag"));
    showNotice("Something happened");
    test::frame();
    test::frame();
    CHECK(test::shows(">Something happened<"));
    test::game.clock += 5'000'000;
    test::frame();
    test::frame();
    CHECK(!says("Something happened"));
}

TEST(aSliceStaysChosenWithoutTheStick) {
    const Wheel wheel;
    Wheel::add("Flag");
    Wheel::open();
    for (int32_t i = 0; i < 10; i++) {
        test::frame(left);
    }
    test::frame();
    CHECK(!isQuickWheelOpen());
    CHECK(test::flag); /* nothing was chosen */

    Wheel::open();
    test::frame(left, up);
    for (int32_t i = 0; i < 100; i++) {
        test::frame(left);
    }
    CHECK(test::shows(">Let go to switch it off<"));
    test::frame();
    CHECK(!test::flag);

    /* The next time, nothing is chosen at first. */
    Wheel::open();
    test::frame();
    CHECK(!test::flag);
}

TEST(theWheelClosesWithoutUsingAnything) {
    const Wheel wheel;
    Wheel::add("Flag");
    const auto closes = [](auto &&act) {
        Wheel::open();
        test::frame(left, up);
        act();
        CHECK(!isQuickWheelOpen());
        test::frame(left, up);
        test::frame();
        test::frame();
        CHECK(test::flag);
        CHECK(!isQuickWheelOpen());
    };
    closes([] { CHECK_EQUAL(test::frame(left | buttons::circle, up) & buttons::circle, buttons::circle); });
    closes([] { CHECK_EQUAL(test::frame(left | buttons::options, up) & buttons::options, 0U); });
    closes([] {
        health = 0;
        test::frame(left, up);
        health = 100;
    });
    closes([] {
        test::game.clock += 5'000'000; /* the pause menu */
        test::frame();
    });
    closes([] {
        test::game.isHudVisible = false; /* a scene */
        for (int32_t i = 0; i < 40; i++) {
            test::frame(left, up);
        }
        test::game.isHudVisible = true;
    });
    closes([] {
        test::frame(left | test::openCombo, up);
        CHECK(isMenuOpen());
        test::frame();
        test::press(test::openCombo);
        CHECK(!isMenuOpen());
    });
    closes([] {
        test::game.loading = 1;
        test::frame(left, up);
        test::game.loading = 0;
        test::frames(60);
    });
}

TEST(theWheelDoesNotOpenBehindTheMenu) {
    const Wheel wheel;
    Wheel::add("Flag");
    test::openMenu();
    test::press(hold);
    CHECK(!isQuickWheelOpen());
    CHECK(isMenuOpen());
}

TEST(whatElseUsesTheButtonsGoesFirst) {
    {
        const Wheel wheel("quick_wheel_button=3\n"); /* what opens the menu */
        CHECK(says("The quick wheel is on R3 + D-pad Left now"));
        test::openMenu();
        CHECK(!isQuickWheelOpen());
    }
    const Wheel wheel;
    Wheel::add("Flag");
    hideWhileHeld(buttons::r3, left);
    test::frame();
    test::frame(buttons::r3);
    test::frame(hold);
    CHECK(!isQuickWheelOpen());
    CHECK(padInput().isPressed(left));
    hideWhileHeld(0, 0);
}

TEST(theWheelsButtonsSkipThoseOfTheMenu) {
    const Wheel wheel;
    test::openMenu();
    CHECK(test::choose("Wheel"));
    CHECK(test::select("Hold to open"));
    for (const char *name : {"R3 + D-pad Down", "R3 + D-pad Up", "R3 + D-pad Left"}) {
        test::press(buttons::padRight);
        test::frame();
        CHECK(test::shows(name));
    }
    test::press(buttons::padLeft);
    test::frame();
    CHECK(test::shows("R3 + D-pad Up"));
}

TEST(theHintTellsWhatCanBeAdded) {
    const Wheel wheel;
    test::openMenu();
    CHECK(test::choose("Inner"));
    test::frame();
    CHECK(test::shows(">Add to<"));
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, buttons::triangle);
    test::frames(2);
    CHECK(test::shows(">Add to: Flag<"));
    CHECK(test::shows(">Off, 0 of 8 used<"));
    CHECK(!test::shows(">Hotkey<")); /* this menu only has the wheel */
    test::press(buttons::circle);
    CHECK(test::select("Speed"));
    test::press(buttons::triangle);
    test::frame();
    CHECK(test::shows(">Not for a number<"));
    CHECK(test::choose("Quick wheel"));
    CHECK(!isArrangingWheel());
}

TEST(theRingHasASliceForEachRow) {
    const Wheel wheel;
    Wheel::add("Flag");
    Wheel::add("Inner", false);
    Wheel::open();
    test::frame(left, right);
    CHECK(test::shows(">Let go to open<")); /* the lower half begins there */
    test::frame(left, up);
    CHECK(test::shows(">Let go to switch it off<"));
    test::frame(left, down);
    test::frame();
    CHECK(isMenuOpen());
    CHECK(test::flag);
}

TEST(theWheelOpensInEitherOrder) {
    const Wheel wheel;
    Wheel::add("Flag");
    CHECK_EQUAL(test::frame(left), 0U); /* on its own it belongs to the game */
    CHECK_EQUAL(test::frame(hold), hold);
    CHECK(isQuickWheelOpen());
    Wheel::pointAndLetGo(up);
    CHECK(!isQuickWheelOpen());
    CHECK(!test::flag);
}

TEST(theRowsOfTheWheelCanBeArranged) {
    const Wheel wheel;
    Wheel::add("Flag");
    Wheel::add("Inner", false);
    test::openMenu();
    CHECK(test::choose("Wheel"));
    test::frame();
    CHECK(test::shows(">2 of 8<"));
    CHECK(test::choose("Arrange the wheel"));
    test::frame();
    CHECK(test::shows(">Cross: pick it up<"));
    CHECK(!test::shows(">Arrange the wheel<")); /* the menu makes room */
    test::frame(0, up);
    CHECK(!seesRightStick());

    test::press(buttons::padRight); /* the first one becomes the second */
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("inner/flag"));
    test::press(buttons::padRight); /* and goes on at the top */
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    test::press(buttons::padDown); /* the other one */
    test::press(buttons::square);
    CHECK_EQUAL(wheelPaths().size(), 1);
    CHECK(isArrangingWheel());
    test::press(buttons::square);
    CHECK_EQUAL(wheelPaths().size(), 0);
    CHECK(!isArrangingWheel());
    CHECK(isMenuOpen());
    test::frame();
    CHECK(test::shows(">0 of 8<"));
    CHECK(test::choose("Arrange the wheel"));
    CHECK(says("The wheel is empty"));
}

TEST(aRowIsPickedUpAndPutWhereThePlayerPoints) {
    const Wheel wheel("quick_wheel_rows=inner|inner/flag|pictures|garage\n");
    test::openMenu();
    CHECK(test::choose("Wheel"));
    CHECK(test::choose("Arrange the wheel"));
    test::frame(0, right); /* only looks at it */
    test::frame();
    CHECK_EQUAL(wheelPaths().at(1), RowPath("inner/flag"));
    test::press(buttons::cross);
    CHECK(test::shows(">Point where it goes<"));
    test::frame(0, down);
    test::frame();
    CHECK_EQUAL(wheelPaths().at(2), RowPath("inner/flag"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("pictures"));
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner"));
    test::frame(0, up); /* across the middle, the two change places */
    test::press(buttons::cross);
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    CHECK_EQUAL(wheelPaths().at(2), RowPath("inner"));
    CHECK(isArrangingWheel());
    test::frame(0, down); /* it stays where it was put */
    test::frame();
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    test::press(buttons::cross);
    test::press(buttons::circle); /* puts it down */
    CHECK(isArrangingWheel());
    test::press(buttons::circle);
    CHECK(!isArrangingWheel());
    CHECK_EQUAL(wheelPaths().size(), 4);
}

TEST(aNewRowIsInTheHandAtOnce) {
    const Wheel wheel("quick_wheel_rows=inner|pictures|garage\n");
    test::openMenu();
    CHECK(test::choose("Inner"));
    CHECK(test::select("Flag"));
    test::press(buttons::triangle);
    CHECK(test::choose("Quick wheel"));
    test::frame(0, up);
    test::press(buttons::cross);
    CHECK(!isArrangingWheel());
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    CHECK_EQUAL(wheelPaths().size(), 4);
}

namespace {

constexpr const char *const ideas[] = {"inner/flag", "inner/gone", "pictures", "garage", "harbor", "nearby", "hotkeys", "quick_access", "wheel", "inner"};
constexpr WheelGroup groups[] = {{.name = "Ideas", .paths = ideas}};
constexpr const char *const two[] = {"pictures", "inner/flag"};
constexpr WheelSet sets[] = {{.name = "Two", .about = "Two rows", .paths = two}};

} // namespace

TEST(rowsAreTickedOnOnePage) {
    const Wheel wheel("quick_wheel_rows=inner/flag\n");
    offerForWheel({.groups = groups, .sets = sets, .more = {}});
    test::openMenu();
    CHECK(test::choose("Wheel"));
    CHECK(test::choose("Choose what is on it"));
    test::frame();
    CHECK(test::shows(">On the wheel<"));
    CHECK(test::shows(">Ideas<"));
    CHECK(test::choose("Flag"));
    CHECK_EQUAL(wheelPaths().size(), 0);
    CHECK(test::choose("Flag"));
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    for (const char *name : {"Pictures", "Garage", "Harbor", "Nearby", "Hotkeys", "Quick access", "Wheel"}) {
        CHECK(test::choose(name));
    }
    CHECK_EQUAL(wheelPaths().size(), 8);
    CHECK(test::choose("Inner"));
    CHECK_EQUAL(wheelPaths().size(), 8);
    CHECK(says("The wheel is full"));
    CHECK(test::choose("Pictures"));
    CHECK_EQUAL(wheelPaths().size(), 7);
    CHECK_EQUAL(wheelPaths().find(RowPath("pictures")), RowPaths::none);
    CHECK(test::choose("Inner"));
    CHECK_EQUAL(wheelPaths().at(7), RowPath("inner"));
    offerForWheel({});
}

TEST(aReadyMadeWheelAsksBeforeItReplacesOne) {
    const Wheel wheel("quick_wheel_rows=inner|garage\n");
    offerForWheel({.groups = groups, .sets = sets, .more = {}});
    test::openMenu();
    CHECK(test::choose("Wheel"));
    CHECK(test::choose("Ready-made wheels"));
    CHECK(test::choose("Two"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("garage"));
    CHECK(says("Press Cross again"));
    test::press(buttons::cross);
    CHECK_EQUAL(wheelPaths().size(), 2);
    CHECK_EQUAL(wheelPaths().at(0), RowPath("pictures"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("inner/flag"));
    offerForWheel({});
}

TEST(theCardComesAndGoesByItself) {
    const Wheel wheel;
    showSwitched("Everything", false);
    test::game.clock += 500'000;
    test::frame();
    test::frame();
    CHECK(test::shows(">Everything<"));
    CHECK(test::shows(">Off<"));
    showSwitched("God mode", true);
    test::game.clock += 500'000;
    test::frame();
    test::frame();
    CHECK(test::shows(">God mode<"));
    CHECK(test::shows(">On<"));
    CHECK(!test::shows(">Everything<"));
    test::game.clock += 3'000'000;
    test::frame();
    test::frame();
    CHECK(!test::shows(">God mode<"));
}

namespace {

void showInFull(const char *name, bool isOn) {
    showSwitched(name, isOn);
    test::game.clock += 500'000;
    test::frame();
    test::frame();
}

} // namespace

TEST(thePillHasTheColorsThatThePlayerChose) {
    const Wheel wheel("color_selection_left=#112233\ncolor_selection_right=#445566\ncolor_options=#778899\ncolor_values=#AABBCC\n");
    showInFull("God mode", true);
    CHECK_EQUAL(fakeGfx.gradients, 1);
    CHECK(test::shows("#778899\">God mode<"));
    CHECK(test::shows("#AABBCC\">On<"));
    showInFull("God mode", false);
    CHECK_EQUAL(fakeGfx.gradients, 0);
    CHECK(!test::shows("#778899\">God mode<"));
    CHECK(!test::shows("#AABBCC\">Off<"));
    CHECK(test::shows(">Off<"));
    config.theme.colors[static_cast<int32_t>(ColoredPart::RowText)] = 0x102030;
    showInFull("God mode", true);
    CHECK(test::shows("#102030\">God mode<"));
}

namespace {

/* All that the wheel has drawn, without its texts. */
std::string drawing() {
    std::string all;
    for (const auto &[number, object] : fakeGfx.objects) {
        for (const FakeCall &call : object.calls) {
            all += call.name;
            for (const double part : call.numbers) {
                all += ' ' + std::to_string(part);
            }
            all += '|';
        }
    }
    return all;
}

int32_t amount = 7;
constexpr IntRange amounts = {.min = 0, .max = 9, .step = 1, .initial = 1};
constexpr Item amountRow = Number("Amount", amount, amounts);

} // namespace

TEST(eachDesignHasItsOwnNotification) {
    fakeGfx.isRecording = true;
    for (const auto &[design, style] : {std::pair(MenuDesign::Present, NoticeStyle::Pill), std::pair(MenuDesign::Precise, NoticeStyle::Medallion)}) {
        const std::string settings = "menu_design=" + std::to_string(static_cast<int32_t>(design)) + "\n";
        std::string byItself;
        {
            const Wheel wheel(settings.c_str());
            showInFull("God mode", true);
            byItself = drawing();
        }
        int32_t same = 0;
        for (int32_t i = 1; noticeStyleNames[i]; i++) {
            const Wheel wheel((settings + "notification_style=" + std::to_string(i) + "\n").c_str());
            showInFull("God mode", true);
            same += drawing() == byItself ? 1 : 0;
            CHECK_EQUAL(drawing() == byItself, i == static_cast<int32_t>(style));
        }
        CHECK_EQUAL(same, 1);
    }
    fakeGfx.isRecording = false;
}

TEST(everyNotificationSaysWhatTheRowIsNow) {
    for (int32_t i = 1; noticeStyleNames[i]; i++) {
        const bool isMenu = i == static_cast<int32_t>(NoticeStyle::SmallMenu);
        for (const uint32_t icon : {0U, 1234U}) {
            const Wheel wheel(("color_selection_left=#112233\nnotification_style=" + std::to_string(i) + "\n").c_str());
            for (const bool isOn : {true, false, true}) {
                showSwitched("God mode", isOn, icon);
                test::game.clock += 500'000;
                test::frames(2);
                CHECK(test::shows(">God mode<"));
                CHECK(test::shows(isMenu ? (isOn ? ">ON<" : ">OFF<") : (isOn ? ">On<" : ">Off<")));
                CHECK_EQUAL(fakeGfx.gradients > 0, isOn);
            }
            showChange(amountRow);
            test::game.clock += 500'000;
            test::frames(2);
            CHECK(test::shows(">Amount<"));
            CHECK(test::shows(">7<"));
            CHECK(!test::shows(">On<") && !test::shows(">ON<"));
            test::game.clock += 3'000'000;
            test::frames(2);
            CHECK(!test::shows(">Amount<"));
        }
    }
}

TEST(arrangingEndsWithTheMenu) {
    const Wheel wheel;
    Wheel::add("Flag");
    test::openMenu();
    CHECK(test::choose("Wheel"));
    CHECK(test::choose("Arrange the wheel"));
    CHECK(isArrangingWheel());
    test::press(test::openCombo);
    CHECK(!isArrangingWheel());
    CHECK(!isMenuOpen());
    Wheel::open();
}

TEST(aRowTakesThePlaceOfAnotherOnAFullWheel) {
    const char *const rows = "quick_wheel_rows=inner|pictures|wheel|quick_access|hotkeys|garage|harbor|nearby\n";
    const Wheel wheel(rows);
    test::openMenu();
    CHECK(test::choose("Inner"));
    test::press(buttons::triangle);
    test::frame();
    CHECK(test::shows(">Off, 8 of 8 used<"));
    CHECK(test::choose("Quick wheel"));
    test::frame();
    CHECK(test::shows(">Full: choose a place for<"));
    test::press(buttons::cross); /* none is chosen yet */
    CHECK_EQUAL(wheelPaths().find(RowPath("inner/flag")), RowPaths::none);
    test::press(buttons::padDown);
    test::press(buttons::padDown);
    CHECK(test::shows(">Cross: put here<"));
    test::press(buttons::cross);
    CHECK_EQUAL(wheelPaths().at(1), RowPath("inner/flag"));
    CHECK_EQUAL(wheelPaths().size(), 8);
    CHECK_EQUAL(wheelPaths().find(RowPath("pictures")), RowPaths::none);
    CHECK(!isArrangingWheel()); /* it is where the player wanted it */
}

TEST(aRowThatIsGoneHasNoSlice) {
    const Wheel wheel("quick_wheel_rows=inner/gone|inner/flag\n");
    Wheel::open();
    Wheel::pointAndLetGo(down); /* the only one is all around */
    CHECK(!test::flag);

    /* It stays saved, and can be taken off. */
    test::openMenu();
    CHECK(test::choose("Wheel"));
    CHECK(test::choose("Arrange the wheel"));
    test::frame();
    CHECK(test::shows("gone (gone)"));
    test::press(buttons::square);
    CHECK_EQUAL(wheelPaths().size(), 1);
}

/* As older versions saved a row: the hashes of the title of its page and of its label. */
static std::string oldKey(uint32_t page, uint32_t row) {
    constexpr std::string_view digits = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_";
    std::string text;
    for (const uint32_t number : {page, row}) {
        for (int32_t shift = 30; shift >= 0; shift -= 6) {
            text += digits[(number >> static_cast<uint32_t>(shift)) & 0x3fU];
        }
    }
    return text;
}

TEST(aWheelFromAnOlderVersionKeepsItsRows) {
    const Page &first = menuDefinition.firstPage;
    const Page &inner = first.items[0].page();
    const RowKey flag = keyOf(inner, inner.items[0]);
    const RowKey page = keyOf(first, first.items[0]);
    const Wheel wheel(("quick_wheel=" + oldKey(flag.page, flag.row) + oldKey(page.page, page.row) + "\n").c_str());
    CHECK_EQUAL(wheelPaths().size(), 2);
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    CHECK_EQUAL(wheelPaths().at(1), RowPath("inner"));
    test::press(test::openCombo);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("quick_wheel_rows=inner/flag|inner\n") != std::string::npos);
    CHECK(test::game.saved.find("quick_wheel=\n") != std::string::npos);
}

TEST(aMovedRowOfAnOlderVersionIsFoundAgain) {
    const uint32_t elsewhere = textKeyOf("Another title");
    const std::string twin = oldKey(elsewhere, textKeyOf("Twin"));
    const Wheel wheel(("quick_wheel=" + twin + oldKey(elsewhere, textKeyOf("Flag")) + "\n").c_str());
    CHECK_EQUAL(wheelPaths().size(), 1);
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    test::press(test::openCombo);
    test::press(test::openCombo);
    CHECK(test::game.saved.find("quick_wheel=" + twin + "\n") != std::string::npos); /* two rows have that name */
}

TEST(aRowFromASearchGoesOnTheWheel) {
    const Wheel wheel;
    fake::Keyboard::use();
    test::openMenu();
    test::press(buttons::r3);
    fake::Keyboard::confirm("flag");
    test::press(buttons::triangle);
    CHECK(test::choose("Quick wheel"));
    test::press(buttons::cross);
    CHECK_EQUAL(wheelPaths().at(0), RowPath("inner/flag"));
    test::press(test::openCombo);
    Wheel::open();
    Wheel::pointAndLetGo(up);
    CHECK(!test::flag);
}

TEST(aCarOnTheWheelStaysTheSameCar) {
    const Wheel wheel("quick_wheel_rows=garage/slow/truck|harbor/small/canoe\n");
    test::car = 0;
    Wheel::open();
    CHECK(test::shows(">Truck<"));
    Wheel::pointAndLetGo(up);
    CHECK_EQUAL(test::car, 22U);
    Wheel::open();
    Wheel::pointAndLetGo(down);
    CHECK_EQUAL(test::car, 1031U);
}

TEST(aMenuWithoutTheWheelKeepsTheButtons) {
    test::start("quick_wheel_rows=inner/flag\n");
    test::frame(buttons::r3);
    CHECK_EQUAL(test::frame(hold), 0U);
    CHECK(!isQuickWheelOpen());
    test::frame();
    test::openMenu();
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0U);
}

/* --- Finding rows ---------------------------------------------------------------------------- */

namespace {

bool first;
bool second;
int32_t openings;
extern const Page rootPage;
constexpr Item leafItems[] = {Toggle("Same", first), Section("Other"), Toggle("Same", second)};
constexpr Page leafPage = {
    .title = "Leaf",
    .items = leafItems,
    .opened = [](const Page & /*page*/) { openings++; },
    .hasFixedRows = true,
};
constexpr Page changingPage = {
    .title = "Changing",
    .items = leafItems,
    .opened = [](const Page & /*page*/) { openings++; },
};
constexpr Item branchItems[] = {Submenu("Back", rootPage), Submenu("Leaf", leafPage)};
constexpr Page branchPage = {.title = "Branch", .items = branchItems};
constexpr Item rootItems[] = {
    Section("Pages"),
    Submenu("Changing", changingPage),
    Submenu("Branch", branchPage),
    Submenu("Again", branchPage),
};
constexpr Page rootPage = {.title = "Root", .items = rootItems};

} // namespace

TEST(findsARowByItsPageAndLabel) {
    openings = 0;
    const FoundRow row = findRow(rootPage, keyOf(leafPage, leafItems[2]));
    CHECK(row.page == &leafPage);
    CHECK(row.item == &leafItems[2]);
    CHECK_EQUAL(row.stepCount, 2);
    CHECK_EQUAL(row.steps[0], 2);
    CHECK_EQUAL(row.steps[1], 1);
    CHECK(findRow(rootPage, keyOf(leafPage, leafItems[0])).item == leafItems);
    CHECK(!findRow(rootPage, keyOf(changingPage, leafItems[0])));
    CHECK(!findRow(rootPage, {}));
    CHECK_EQUAL(openings, 0);
}
