#include "check.hpp"

#include "fake_gfx.hpp"
#include "fake_natives.hpp"
#include "fake_pictures.hpp"
#include "game.hpp"
#include "real_text.hpp"

#include "core/active_list.hpp"
#include "core/images.hpp"
#include "core/notice.hpp"
#include "core/own_look.hpp"
#include "core/page_tree.hpp"
#include "core/nav.hpp"
#include "core/panel.hpp"
#include "core/precise.hpp"
#include "core/preview.hpp"
#include "core/row_path.hpp"
#include "core/view.hpp"
#include "core/wheel_view.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

/* The precise design with the real pages. */

using namespace ol;

namespace {

/* Two themes that a player made, as in test_look.cpp. */
const std::string exampleThemes = "my_theme_1=00G-x600xCGJ00HVg800z8ly00ydVA\nmy_theme_2=00QFVl00MhKY00ywhw00MhAk00QGcO\n";

constexpr uint64_t root = 0;

/* What was drawn, from back to front, as JSON. */
class Drawing {
  public:
    explicit Drawing(const std::string &path) : file_(path) {
        file_.precision(12);
        file_ << "[\n";
        add(root);
        file_ << "null]\n";
    }

  private:
    static std::string quoted(const std::string &text) {
        std::string out = "\"";
        for (const char letter : text) {
            if (letter == '"' || letter == '\\') {
                out += '\\';
            }
            out += letter;
        }
        return out + '"';
    }

    void add(uint64_t number) {
        const FakeObject &object = fakeGfx.objects[number];
        if (!object.isVisible) {
            return;
        }
        file_ << "{\"id\":" << number << ",\"kind\":" << quoted(object.kind) << ",\"html\":" << quoted(object.html)
              << ",\"url\":" << quoted(object.url) << ",\"mask\":" << object.mask << ",\"numbers\":{";
        const char *between = "";
        for (const auto &[name, value] : object.numbers) {
            file_ << between << quoted(name) << ':' << value;
            between = ",";
        }
        file_ << "},\"calls\":[";
        between = "";
        for (const FakeCall &call : object.calls) {
            file_ << between << '[' << quoted(call.name);
            for (const double value : call.numbers) {
                file_ << ',' << value;
            }
            file_ << ']';
            between = ",";
        }
        file_ << "]";
        const std::vector<uint64_t> children = object.children;
        file_ << ",\"children\":[";
        for (const uint64_t child : children) {
            add(child);
        }
        file_ << "null]},\n";
    }

    std::ofstream file_;
};

/* Only when a folder for them is given: MENU_PICTURES=<folder> build/tests/menu */
void draw(const std::string &name) {
    if (const char *const folder = std::getenv("MENU_PICTURES")) {
        const Drawing drawing(std::string(folder) + "/" + name + ".json");
    }
}

std::string withDesign(const std::string &settings = "") {
    return settings + "menu_design=1\n";
}

/* A line of the movie: a box that is filled, in stage units. */
struct Filled {
    Box box;
    double color;
};

std::vector<Filled> filledBoxes() {
    std::vector<Filled> boxes;
    for (const auto &[number, object] : fakeGfx.objects) {
        double color = 0.0;
        for (const FakeCall &call : object.calls) {
            if (call.name == "beginFill") {
                color = call.numbers.at(0);
            } else if (call.name == "drawRoundRect") {
                const std::vector<double> &n = call.numbers;
                boxes.push_back({.box = {.x = static_cast<float>(n[0]),
                                         .y = static_cast<float>(n[1]),
                                         .width = static_cast<float>(n[2]),
                                         .height = static_cast<float>(n[3])},
                                 .color = color});
            }
        }
    }
    return boxes;
}

/* All texts that can be seen, with the box around their letters. */
struct Shown {
    std::string text;
    Box box;
    int32_t size;
};

void findTexts(uint64_t number, std::vector<Shown> &out) {
    const FakeObject &object = fakeGfx.objects[number];
    if (!object.isVisible) {
        return;
    }
    if (!object.html.empty()) {
        std::string text;
        bool isTag = false;
        for (const char letter : object.html) {
            isTag = isTag || letter == '<';
            if (!isTag) {
                text += letter;
            }
            isTag = isTag && letter != '>';
        }
        const int32_t size = std::atoi(object.html.c_str() + object.html.find("size=\"") + 6);
        const auto length = static_cast<float>(test::realWidth(text, size));
        const auto numberOf = [&](const char *name) { return static_cast<float>(object.numbers.at(name)); };
        float x = numberOf("x");
        if (object.html.find("align=\"right\"") != std::string::npos) {
            x += numberOf("width") - length;
        } else if (object.html.find("align=\"center\"") != std::string::npos) {
            x += (numberOf("width") - length) / 2.0F;
        }
        const float middle = numberOf("y") + (static_cast<float>(size) * 0.725F);
        out.push_back({.text = text,
                       .box = {.x = x,
                               .y = middle - (static_cast<float>(size) * 0.36F),
                               .width = length,
                               .height = static_cast<float>(size) * 0.72F},
                       .size = size});
    }
    const std::vector<uint64_t> children = object.children;
    for (const uint64_t child : children) {
        findTexts(child, out);
    }
}

std::vector<Shown> shownTexts() {
    std::vector<Shown> texts;
    findTexts(root, texts);
    return texts;
}

bool cover(const Box &a, const Box &b) {
    constexpr float allowed = 1.0F;
    return a.x + allowed < b.right() && b.x + allowed < a.right() && a.y + allowed < b.bottom() &&
           b.y + allowed < a.bottom();
}

/* That no text covers another one or leaves the screen. */
void checkTexts(const std::string &where) {
    const std::vector<Shown> texts = shownTexts();
    CHECK(!texts.empty());
    for (size_t i = 0; i < texts.size(); i++) {
        const Shown &one = texts[i];
        if (one.text.empty()) {
            continue;
        }
        if (one.box.x < 100.0F || one.box.right() > 3740.0F || one.box.y < 60.0F || one.box.bottom() > 2140.0F) {
            CHECK_EQUAL(where + ": " + one.text, "on the screen");
        }
        for (size_t j = i + 1; j < texts.size(); j++) {
            if (!texts[j].text.empty() && cover(one.box, texts[j].box)) {
                CHECK_EQUAL(where + ": " + one.text + " | " + texts[j].text, "apart");
            }
        }
    }
}

/* So that rows look as they do on the console: every native does nothing, instead of not being known. For one frame. */
void frameWithNatives() {
    std::map<uint32_t, uint64_t> before;
    const auto lend = [&](int32_t from, int32_t to) {
        for (int32_t i = from; i <= to; i++) {
            uint64_t &place = test::game.host.offsets[i];
            if (place == unknownOffset) {
                before[static_cast<uint32_t>(i)] = place;
                place = reinterpret_cast<uintptr_t>(+[](NativeContext * /*context*/) {});
            }
        }
    };
    lend(natives::playerHandle.index, addresses::codeEnd.index - 1);
    lend(menu::natives::vehicleRandomPlate.index, menu::addresses::vehicleDrawing.index - 1);
    lend(menu::addresses::vehicleHandling.index, menu::addresses::handlingBody.index);
    for (const auto id : {addresses::vehicleCreate, addresses::entityLists, addresses::entityHandle, addresses::keyboardOpen,
                          addresses::keyboardState, addresses::keyboardBusy, addresses::keyboardText, addresses::systemScreen}) {
        lend(id.index, id.index);
    }
    test::frames(2);
    for (const auto &[index, place] : before) {
        test::game.host.offsets[index] = place;
    }
}

struct Cost {
    int32_t calls;
    int32_t sets;
};

/* Goes to a page of the first one, also when that is beside the menu. */
void go(const std::vector<const char *> &way) {
    for (size_t i = 0; i < way.size(); i++) {
        if (i > 0 || config.theme.style == static_cast<int32_t>(MenuStyle::Classic)) {
            CHECK(test::choose(way[i]));
            continue;
        }
        const std::string label = way[0];
        for (const Item &item : menuDefinition.firstPage.items) {
            if (item.kind() != ItemKind::Submenu) {
                continue;
            }
            if (label == item.label()) {
                break;
            }
            test::press(buttons::r1);
        }
    }
}

Cost costNow() {
    test::frames(20);
    frameWithNatives();
    return {.calls = fakeGfx.calls, .sets = fakeGfx.sets};
}

/* The number of a text in the last line of what is on. */
bool isOn(const char *count) {
    test::frames(2);
    return test::shows((std::string(">") + count + "<").c_str());
}

} // namespace

TEST(theDesignIsChosenAndSaved) {
    test::start();
    CHECK_EQUAL(config.theme.design, static_cast<int32_t>(MenuDesign::Present));
    test::openMenu();
    CHECK(!test::shows("xEsurient"));
    CHECK(test::choose("Settings"));
    CHECK(test::choose("Design"));
    test::frames(3);
    CHECK_EQUAL(config.theme.design, static_cast<int32_t>(MenuDesign::Precise));
    CHECK(test::shows(">Made by xEsurient<"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("menu_design=1\n") != std::string::npos);
    test::openMenu();
    CHECK(test::choose("Design"));
    test::frames(3);
    CHECK_EQUAL(config.theme.design, static_cast<int32_t>(MenuDesign::Present));
    CHECK(test::choose("Design"));
    CHECK(test::choose("Layout"));
    CHECK(test::choose("Reset layout"));
    CHECK_EQUAL(config.theme.design, static_cast<int32_t>(MenuDesign::Present));
}

namespace {

/* All switches of the menu, by the pages that have the same rows each time. */
std::map<bool *, std::string> allSwitches() {
    std::map<bool *, std::string> found;
    std::set<const Page *> seen;
    const std::function<void(const Page &)> visit = [&](const Page &page) {
        if (!seen.insert(&page).second) {
            return;
        }
        for (const Item &item : page.items) {
            if (item.kind() == ItemKind::Toggle) {
                found.emplace(&item.toggle(), item.label());
            } else if (item.kind() == ItemKind::Submenu && hasSameRows(item.page())) {
                visit(item.page());
            }
        }
    };
    visit(menuDefinition.firstPage);
    return found;
}

const char *nameOf(const std::string &label) {
    for (const ActiveName &name : menuDefinition.activeNames) {
        if (name.label == label) {
            return name.name;
        }
    }
    return nullptr;
}

} // namespace

/* An option has the key of its switch and one more word, such as "aimbot_animals". A new one has to be left out of the list, or to
 * count only with its switch. */
TEST(optionsCountOnlyWithTheirSwitch) {
    test::start(withDesign().c_str());
    const std::set<std::string> alone = {"vehicle_siren_mute"}; /* also for a siren that the game started */
    int32_t options = 0;
    for (const Feature *const feature : menuDefinition.features) {
        for (const Setting &main : feature->settings) {
            for (const Setting &option : feature->settings) {
                if (!main.toggle() || !option.toggle() || !std::string(option.key()).starts_with(std::string(main.key()) + "_") ||
                    alone.contains(option.key())) {
                    continue;
                }
                options++;
                const bool before = *option.toggle();
                turnSwitchesOff(true);
                *main.toggle() = false;
                *option.toggle() = true;
                ActiveList list;
                fillActive(list);
                if (list.count != 0) {
                    CHECK_EQUAL(std::string(option.key()), "only counted with its switch");
                }
                *option.toggle() = before;
            }
        }
    }
    CHECK(options > 15);
}

TEST(theAimbotOptionsFollowTheAimbot) {
    const test::RealTexts texts;
    test::start(withDesign("aimbot_animals=1\naimbot_enemies_only=1\n").c_str());
    test::openMenu();
    CHECK(isOn("Nothing is on"));
    for (const char *const main : {"Aimbot (hold L2)", "Aim snap", "Silent aim (shots find the target)"}) {
        for (const auto &[value, label] : allSwitches()) {
            *value = label == main || (*value && label.find("im") == std::string::npos) || label == "Enemies only" || label == "Target animals";
        }
        CHECK(isOn("3 features on"));
        ActiveList list;
        fillActive(list);
        CHECK_EQUAL(list.count, 3);
        CHECK_EQUAL(std::string(list.names[1]), "Aims at enemies only");
        CHECK_EQUAL(std::string(list.names[2]), "Aims at animals");
    }
}

/* All its names, to read them once: they stand alone in the last line. MENU_NAMES=1 prints them. */
TEST(theListNamesWhatTurnEverythingOffEnds) {
    const auto rules = [](const std::string &label, ActiveName::Rule rule) {
        return std::ranges::any_of(menuDefinition.activeNames,
                                   [&](const ActiveName &name) { return name.label == label && name.rule == rule; });
    };
    const auto mainsOf = [](const std::string &label) {
        std::vector<std::string> mains;
        for (const ActiveName &name : menuDefinition.activeNames) {
            for (const char *const with : name.with) {
                if (with && name.label == label) {
                    mains.emplace_back(with);
                }
            }
        }
        return mains;
    };
    test::start(withDesign().c_str());
    ActiveList list;
    fillActive(list);
    CHECK_EQUAL(list.count, 0);
    int32_t listed = 0;
    for (const auto &[value, label] : allSwitches()) {
        const bool before = *value;
        *value = true;
        ActiveList one;
        fillActive(one);
        const std::vector<std::string> mains = mainsOf(label);
        if (!mains.empty()) {
            CHECK_EQUAL(one.count, 0); /* an option alone does nothing */
        }
        for (const std::string &main : mains) {
            int32_t found = 0;
            for (const auto &[other, name] : allSwitches()) {
                if (name != main) {
                    continue;
                }
                found++;
                *other = true;
                one = {};
                fillActive(one);
                CHECK_EQUAL(one.count, 2); /* each of its switches is enough */
                *other = false;
            }
            CHECK_EQUAL(found, 1);
        }
        if (!mains.empty()) {
            const char *const name = nameOf(label);
            CHECK(name != nullptr && (std::string(one.names[0]) == name || std::string(one.names[1]) == name));
            one = {.count = 1, .names = {name}};
        }
        turnSwitchesOff(false); /* without what only changes the looks */
        const bool isEnded = !*value;
        *value = true;
        turnFeaturesOff();
        const bool isStopped = !*value;
        *value = before;
        CHECK(one.count <= 1);
        listed += one.count;
        if (one.count == 1 && std::getenv("MENU_NAMES")) {
            std::printf("%s: %s%s\n", label.c_str(), one.names[0], isStopped ? "" : " (stays on)");
        }
        if (one.count == 1) {
            CHECK(textLength(one.names[0]) <= 26);
            if (!isStopped && !rules(label, ActiveName::Rule::Always)) {
                CHECK_EQUAL(label, "ended by \"Turn everything off\", or not in the list");
            }
        } else if (isEnded && !rules(label, ActiveName::Rule::Never)) {
            CHECK_EQUAL(label, "in the list");
        }
    }
    CHECK_EQUAL(switchCount(), listed);
    CHECK(listed > 60);
    for (const ActiveName &name : menuDefinition.activeNames) {
        const auto all = allSwitches();
        CHECK(std::ranges::any_of(all, [&](const auto &each) { return each.second == name.label; }));
    }
}

TEST(theLastLineFollowsTheSwitches) {
    const test::RealTexts texts;
    test::start(withDesign().c_str());
    test::putRest(needs<Entity::invincibleNeeds>);
    test::openMenu();
    CHECK(isOn("Nothing is on"));
    CHECK(test::choose("Player"));
    CHECK(test::choose("God mode"));
    CHECK(isOn("1 feature on"));
    CHECK(test::shows(">God mode<"));
    test::press(buttons::cross);
    CHECK(isOn("Nothing is on"));
    /* whatever changes them, such as a hotkey, the wheel, or the feature itself */
    for (const auto &[value, label] : allSwitches()) {
        *value = *value || label == "Never wanted" || label == "God mode" || label == "Drift mode";
    }
    CHECK(isOn("3 features on"));
    CHECK(test::shows(">God mode, Never wanted, Drift mode<"));
    turnFeaturesOff();
    CHECK(isOn("Nothing is on"));
}

TEST(theFirstThemeHasTheColorOfThePicture) {
    test::start(withDesign().c_str());
    const uint32_t chosen = detailsOf(config.theme).precise.accent;
    CHECK_EQUAL(preciseColorsOf(config.theme).accent, chosen != 0 ? chosen : 0xF0708FU);
}

/* As many whole names as there is room for, then how many more there are. Without room for one, there is only the number. */
TEST(longListsAreCut) {
    const test::RealTexts texts(true);
    for (const char *const more : {"", "menu_style=1\n", "menu_style=1\nmenu_width=560\n", "menu_width=560\n", "menu_width=1000\nmenu_scale=150\n"}) {
        test::start(withDesign(more).c_str());
        test::openMenu();
        for (const auto &[value, label] : allSwitches()) {
            *value = true;
        }
        test::frames(3);
        CHECK(test::shows(" features on<"));
        const bool isNarrow = std::string(more).find("style") != std::string::npos; /* only how many, as no whole name fits */
        CHECK_EQUAL(test::shows(" more<"), !isNarrow);
        CHECK(!test::shows("..."));
        checkTexts(std::string("everything on, ") + more);
        turnFeaturesOff();
        for (const auto &[value, label] : allSwitches()) {
            *value = *value || label == "Drive through other vehicles";
        }
        test::frames(3);
        CHECK(isOn("1 feature on"));
        CHECK_EQUAL(test::shows("Drive throu"), !isNarrow);
        CHECK_EQUAL(test::shows(">Drive through vehicles<"), !isNarrow);
        checkTexts(std::string("a long name, ") + more);
    }
}

TEST(onlyWhatChangesTheGameIsInTheList) {
    const test::RealTexts texts;
    test::start(withDesign("sixty_fps=1\nno_bloom=1\noverlay=1\nesp_people=1\nfree_cam_inverted=1\n").c_str());
    test::openMenu();
    CHECK(isOn("Nothing is on"));
    test::press(test::openCombo);
    test::start(withDesign("esp=1\n").c_str());
    test::openMenu();
    CHECK(isOn("1 feature on"));
    CHECK(test::shows(">ESP<"));
}

/* Every page that has the same rows each time, and what is below it as far as it opens. */
void checkEveryPage(const char *settings, const char *name) {
    const test::RealTexts texts(true);
    test::start(withDesign(settings).c_str());
    test::openMenu();
    std::set<std::string> known;
    int32_t pages = 0;
    const bool hasCategories = config.theme.style == static_cast<int32_t>(MenuStyle::Categories);
    const auto look = [&] {
        test::frames(2);
        std::string first;
        int32_t rows = 0;
        do {
            std::vector<Shown> shown = shownTexts();
            std::string all;
            for (const Shown &each : shown) {
                all += each.text + "|";
            }
            checkTexts(std::string(name) + " page " + std::to_string(pages));
            test::press(buttons::padDown);
            rows++;
            if (rows == 1) {
                first = all;
            } else if (all == first) {
                break;
            }
        } while (rows < 60);
        pages++;
    };
    /* the first level and the pages under it */
    for (int32_t i = 0; i < menuDefinition.firstPage.items.size(); i++) {
        const Item &item = menuDefinition.firstPage.items[i];
        if (item.kind() != ItemKind::Submenu) {
            continue;
        }
        if (!hasCategories) {
            CHECK(test::choose(item.label()));
        } else if (pages > 0) {
            test::press(buttons::r1);
        }
        look();
        std::vector<std::string> below;
        for (const Item &row : item.page().items) {
            if (row.kind() == ItemKind::Submenu && row.isAvailable()) {
                below.emplace_back(row.label());
            }
        }
        for (const std::string &label : below) {
            if (known.insert(std::string(item.label()) + "/" + label).second && test::choose(label.c_str())) {
                look();
                test::press(buttons::circle);
            }
        }
        if (!hasCategories) {
            test::press(buttons::circle);
        }
    }
    CHECK(pages > 40);
    std::printf("    %s: %d pages looked at\n", name, pages);
}

TEST(everyPageFitsInTheNewDesign) {
    checkEveryPage("", "Precise");
}

TEST(everyPageFitsAtTheLargestScale) {
    checkEveryPage("menu_scale=150\nanchor=2\n", "Precise at 150");
}

TEST(everyPageFitsInTheNarrowestMenu) {
    checkEveryPage("menu_width=560\n", "Precise at a width of 560");
}

TEST(everyPageFitsBesideTheCategories) {
    checkEveryPage("menu_scale=80\nmenu_style=1\n", "Precise with categories");
}

/* All lines are at least a real pixel on a television with 1080 lines, and on whole ones. */
TEST(linesAreOnWholePixels) {
    const test::RealTexts texts(true);
    for (int32_t scale = layout::scale.min; scale <= layout::scale.max; scale += layout::scale.step) {
        for (const char *const more : {"", "menu_style=1\n", "anchor=2\nshow_header=0\n", "anchor=1\nrow_height=44\n", "offset_x=-333\noffset_y=77\n"}) {
            test::start(withDesign("menu_scale=" + std::to_string(scale) + "\n" + more).c_str());
            test::openMenu();
            go({"Settings"});
            test::frames(3);
            int32_t lines = 0;
            for (const auto &[box, color] : filledBoxes()) {
                const float thickness = std::min(box.width, box.height);
                if (color == 0.0 || thickness > 6.0F) {
                    continue; /* a shadow, or no line */
                }
                lines++;
                const bool isFlat = box.height < box.width;
                const float at = isFlat ? box.y : box.x;
                CHECK(thickness >= 2.0F);
                CHECK_EQUAL(std::fmod(thickness, 2.0F), 0.0F);
                CHECK_EQUAL(std::fmod(at, 2.0F), 0.0F);
            }
            CHECK(lines >= 5);
        }
    }
}

TEST(theNewDesignCostsAsMuchAsThePresentOne) {
    const test::RealTexts texts(true);
    const auto measure = [](const char *settings, const std::vector<const char *> &way) {
        test::start(settings);
        test::openMenu();
        go(way);
        return costNow();
    };
    const std::pair<const char *, std::vector<const char *>> pages[] = {
        {"Main Menu", {}}, {"Settings", {"Settings"}}, {"Handling", {"Vehicles", "Handling and drift"}}, {"Player", {"Player"}}};
    for (const char *const style : {"", "menu_style=1\n"}) {
        for (const auto &[name, way] : pages) {
            const Cost before = measure((std::string(style) + "player_god=1\nplayer_never_wanted=1\n").c_str(), way);
            const Cost after = measure(withDesign(std::string(style) + "player_god=1\nplayer_never_wanted=1\n").c_str(), way);
            std::printf("    %s%s: present %d calls and %d members, precise %d and %d\n", name, style[0] ? " with categories" : "", before.calls,
                        before.sets, after.calls, after.sets);
            CHECK(after.calls < before.calls * 2);
            CHECK(after.sets < before.sets + 100);
        }
    }
}

TEST(picturesOfTheDesign) {
    if (!std::getenv("MENU_PICTURES")) {
        return;
    }
    const test::RealTexts texts(true);
    const std::string on = "player_god=1\nplayer_never_wanted=1\nno_speed_cap=1\n";
    const auto open = [&](const std::string &name, const std::string &settings, const std::vector<const char *> &way,
                          const char *row = nullptr) {
        test::start(settings.c_str());
        test::openMenu();
        go(way);
        if (row) {
            CHECK(test::select(row));
        }
        for (const VehicleInfo &info : allVehicles()) {
            fake::loadedTextures.insert(info.picture.name);
        }
        test::frames(20);
        frameWithNatives();
        draw(name);
    };
    const auto both = [&](const std::string &name, const std::string &settings, const std::vector<const char *> &way,
                          const char *row = nullptr) {
        open(name, withDesign(on + settings), way, row);
        open(name + "-present", on + settings, way, row);
    };
    /* Only these pages: MENU_PAGES="aim=Weapons>Aimbot and recoil|Aim at;main=", each with the row to stand on behind the line. */
    if (const char *const wanted = std::getenv("MENU_PAGES"); wanted && wanted[0] != '\0') {
        std::istringstream list(wanted);
        const char *const settings = std::getenv("MENU_SETTINGS");
        for (std::string page; std::getline(list, page, ';');) {
            const size_t start = page.find('=');
            const size_t bar = page.find('|', start);
            const std::string row = bar == std::string::npos ? "" : page.substr(bar + 1);
            std::istringstream names(page.substr(start + 1, bar == std::string::npos ? bar : bar - start - 1));
            std::vector<std::string> steps;
            for (std::string name; std::getline(names, name, '>');) {
                steps.push_back(name);
            }
            std::vector<const char *> way;
            for (const std::string &step : steps) {
                way.push_back(step.c_str());
            }
            std::printf("    %s\n", page.c_str());
            both(page.substr(0, start), settings ? settings : "", way, row.empty() ? nullptr : row.c_str());
        }
        return;
    }
    both("settings", "", {"Settings"});
    for (const bool isFound : {true, false}) {
        for (const char *const design : {"", "-present"}) {
            StoreBox &box = test::game.host.shared->store;
            test::start(design[0] == '\0' ? withDesign().c_str() : "");
            test::openMenu();
            CHECK(test::choose("About"));
            TextWriter(box.texts.row).append(isFound ? "1.51.5, Payload Manager" : "None found");
            TextWriter(box.texts.text).append(isFound ? "Payload Manager: 1.51.5." : "There is no copy on this console. Press to save one for an autoloader: /data/leonidapro/LeonidaPro.elf.");
            TextWriter(box.texts.places).append(isFound ? "Payload Manager" : "/data/leonidapro/LeonidaPro.elf");
            TextWriter(box.texts.followers).append(isFound ? "Payload Manager" : "");
            box.texts.canUpdate = isFound ? 1 : 0;
            box.answer = {.number = box.wanted.number, .stage = StoreBox::Stage::Known};
            test::frame();
            CHECK(test::select("Stored copy"));
            test::frames(20);
            draw(std::string(isFound ? "about-older" : "about-none") + design);
        }
    }
    both("handling", "handling_on=1\nhandling_engine=180\n", {"Vehicles", "Handling and drift"}, "Engine strength");
    both("main", "", {});
    both("player", "", {"Player"}, "God mode");
    both("card", "", {"Vehicles", "Get a vehicle", "Sports cars (25)"}, "Banshee");
    both("categories", "menu_style=1\n", {"Player"}, "God mode");
    both("categories-left", "menu_style=1\nanchor=2\n", {"Vehicles"});
    for (int32_t banner = 0; banner < bannerCount; banner++) {
        const std::string number = std::to_string(banner);
        const std::string setting = "banner_scene=" + number + "\n";
        both("banner-" + number, setting, {"Settings"});
        both("categories-" + number, "menu_style=1\n" + setting, {"Player"}, "God mode");
        both("small-" + number, "menu_style=1\nmenu_width=560\n" + setting, {"Player"}, "God mode");
        for (int32_t i = 0; accentNames[i]; i++) {
            both("look-" + number + "-" + std::to_string(i), exampleThemes + setting + "accent=" + std::to_string(i) + "\n", {"Settings"});
        }
    }
    for (const char *const place : {"7", "8"}) {
        both(std::string("my-theme-") + place, exampleThemes + ("accent=" + std::string(place) + "\n"), {"Settings", "My theme"}, "Main colour");
        both(std::string("my-color-") + place, exampleThemes + ("accent=" + std::string(place) + "\n"), {"Settings", "My theme", "Main colour"}, "Strength");
    }
    test::start(withDesign(on).c_str());
    test::openMenu();
    CHECK(test::choose("Vehicles"));
    showNotice("Everything is off, and this is a notice of two lines that tells the player what has just happened in the game");
    test::frames(3);
    draw("notice");
    both("layout", "", {"Settings", "Layout"}, "Menu scale");
    for (const char *const scale : {"80", "100", "150"}) {
        open(std::string("settings-") + scale, withDesign(on + "menu_scale=" + scale + "\n"), {"Settings"});
    }
    for (int32_t i = 1; accentNames[i]; i++) {
        open(std::string("theme-") + std::to_string(i), withDesign(on + "accent=" + std::to_string(i) + "\n"), {"Settings"});
    }
    open("no-header", withDesign(on + "show_header=0\nanchor=2\n"), {"Teleport"});
    open("low-opacity", withDesign(on + "background_opacity=10\n"), {"Settings"});
}

TEST(theChosenNotificationIsShownAtOnce) {
    test::start("");
    test::openMenu();
    go({"Settings"});
    CHECK(!test::shows(">This is how it looks<"));
    CHECK(test::select("Notification style"));
    test::press(buttons::padRight);
    test::game.clock += 500'000;
    test::frames(2);
    CHECK_EQUAL(config.theme.notice, static_cast<int32_t>(NoticeStyle::Pill));
    CHECK(test::shows(">This is how it looks<"));
}

TEST(picturesOfTheWheel) {
    if (!std::getenv("MENU_PICTURES")) {
        return;
    }
    const test::RealTexts texts(true);
    const std::string rows = "player_god=1\nquick_wheel_rows=player/god_mode|weapons/endless_ammo|teleport/to_the_waypoint|world/weather|"
                             "vehicles/turn_it_upright|player/never_wanted|player/invisible|world/slow_motion\n";
    const auto settle = [] {
        for (int32_t i = 0; i < 20; i++) {
            test::frame(0);
        }
    };
    static int32_t gear = 0;
    static constexpr const char *const gearNames[] = {"L1 and R1", nullptr};
    static constexpr Item plain = Choice("Shift with", gear, gearNames);
    for (int32_t style = 1; noticeStyleNames[style]; style++) {
        for (const std::string &theme : {std::string("0"), std::string("6"), std::string("1")}) {
            for (const std::string &what : {std::string("on"), std::string("off"), std::string("bare"), std::string("value")}) {
                test::start((rows + "accent=" + theme + "\nnotification_style=" + std::to_string(style) + "\n").c_str());
                settle();
                if (what == "value") {
                    showChange(plain);
                } else if (what == "bare") {
                    showSwitched("First gear when you stop", true);
                } else {
                    showSwitched("God mode", what == "on", icons::heart);
                }
                test::game.clock += 600'000;
                test::frames(8);
                const std::string name = "card-" + std::to_string(style) + "-" + theme + "-" + what;
                draw(name);
                std::ofstream(std::string(std::getenv("MENU_PICTURES")) + "/" + name + ".colors")
                    << colorOf(config.theme, ColoredPart::SelectionLeft) << ' ' << colorOf(config.theme, ColoredPart::SelectionRight);
            }
        }
    }
    test::start(rows.c_str());
    settle();
    showSwitched("Everything", false, icons::cross);
    test::game.clock += 600'000;
    test::frames(8);
    draw("card-everything");
    test::openMenu();
    go({"Settings", "Quick wheel"});
    test::frames(3);
    frameWithNatives();
    draw("page-wheel");
    CHECK(test::choose("Choose what is on it"));
    test::frames(3);
    frameWithNatives();
    draw("page-choose");
    test::press(buttons::circle);
    CHECK(test::choose("Arrange the wheel"));
    test::frame(0, {.x = 127, .y = 0});
    test::frame(buttons::cross, {.x = 127, .y = 0});
    test::frames(2);
    draw("wheel-up");
}

/* The narrow panel of the categories shows the whole name of each banner, in both designs, unless the player made the header
 * higher than that allows. The picture always covers it. */
TEST(theCategoriesShowTheWholeName) {
    struct Name {
        float from, to; /* with the small line under it, as measured in the pictures of 806 */
    };
    const Name names[] = {{34, 426}, {248, 632}, {220, 604}};
    const test::RealTexts texts(true);
    for (const char *const design : {"", "menu_design=1\n"}) {
        for (const char *const size : {"", "menu_scale=80\n", "menu_scale=150\n", "menu_width=1000\n", "header_height=300\n", "menu_width=560\n"}) {
            for (int32_t banner = 0; banner < bannerCount; banner++) {
                const bool hasRoom = std::string(size).find("header") == std::string::npos;
                test::start((std::string(design) + size + "menu_style=1\nbanner_scene=" + std::to_string(banner) + "\n").c_str());
                test::openMenu();
                test::frames(20);
                const Panel panel = Panel::ofCategories(config.theme, Panel(config.theme, 5), 5);
                const std::string url = headerUrl(lookOf(config.theme)).text();
                int32_t headers = 0;
                for (const auto &[number, object] : fakeGfx.objects) {
                    if (!object.isVisible || !object.url.ends_with(url) || !object.numbers.contains("x")) {
                        continue;
                    }
                    headers++;
                    const double left = object.numbers.at("x");
                    const double width = object.numbers.at("width");
                    CHECK(left <= panel.header.x + 0.1 && left + width >= panel.header.right() - 0.1);
                    const Name &name = names[banner];
                    const double before = left + (name.from * width / 806.0) - panel.header.x;
                    const double after = panel.header.right() - (left + (name.to * width / 806.0));
                    if (hasRoom) {
                        CHECK(before >= 8.0 && after >= 8.0);
                    } else {
                        CHECK(std::abs(before - after) < 14.0); /* as little as can be at each side */
                    }
                }
                CHECK_EQUAL(headers, 1);
            }
        }
    }
}

/* Square on each of the rows that change the look. */
TEST(theRowsOfTheLookCanBeReset) {
    const std::tuple<std::vector<const char *>, const char *, const int32_t *> rows[] = {
        {{"Settings"}, "Theme", &config.theme.accent},
        {{"Settings"}, "Banner", &config.theme.banner},
        {{"Settings"}, "Design", &config.theme.design},
    };
    for (const auto &[way, row, value] : rows) {
        test::start("");
        test::openMenu();
        go(way);
        CHECK(test::select(row));
        const int32_t before = *value;
        test::press(buttons::padRight);
        CHECK(*value != before);
        test::press(buttons::square);
        CHECK_EQUAL(*value, before);
    }
}

/* A long walk with any buttons, while the design, the banner, the theme and the layout change under it and loading screens come. */
TEST(anythingCanChangeWhileTheMenuIsOpen) {
    const test::RealTexts texts(true);
    const char *const steps = std::getenv("MENU_STEPS");
    const int32_t most = steps ? std::atoi(steps) : 1500;
    test::start(withDesign("menu_scale=80\n").c_str());
    uint32_t seed = 12345;
    const auto any = [&](int32_t count) {
        seed = (seed * 1103515245U) + 12345U;
        return static_cast<int32_t>((seed >> 16U) % static_cast<uint32_t>(count));
    };
    constexpr uint32_t pressed[] = {buttons::padUp, buttons::padDown, buttons::padDown, buttons::padLeft, buttons::padRight,
                                    buttons::cross, buttons::cross, buttons::circle, buttons::l1, buttons::r1};
    int32_t opened = 0;
    int32_t drawn = 0;
    for (int32_t i = 0; i < most; i++) {
        if (!test::shows("Made by xEsurient") && !test::shows("v1.")) {
            test::press(buttons::circle);
            test::press(test::openCombo);
            opened++;
        }
        test::press(pressed[any(10)]);
        if (any(8) == 0) {
            config.openLeft = 0;
            config.openRight = 0;
            config.theme.design = any(2);
            config.theme.banner = any(bannerCount + 1);
            config.theme.accent = any(7);
            config.theme.style = any(2);
            config.theme.showsFooter = true;
            test::frames(any(30));
        }
        if (any(40) == 0) {
            test::game.loading = 1;
            test::frames(1 + any(5));
            test::game.loading = 0;
            test::frames(45);
        }
        if (any(10) == 0) {
            drawn += shownTexts().empty() ? 0 : 1;
        }
    }
    test::frames(200);
    CHECK(opened > 0);
    CHECK(drawn > most / 40);
    std::printf("    a walk of %d steps, opened %d times, looked at %d times\n", most, opened, drawn);
}

namespace {

/* A picture of the game's map that can be seen on a row. */
struct ShownIcon {
    std::string url;
    Box box;
    double colors[3];
};

std::string urlOf(uint32_t icon) {
    return iconUrl(icon).text();
}

/* All of them, by rows, as the rows were made in that order. What is behind another one comes first. */
std::vector<ShownIcon> shownIcons() {
    static const std::string start = urlOf(0).substr(0, urlOf(0).size() - 1);
    std::vector<ShownIcon> icons;
    const std::function<void(uint64_t)> find = [&](uint64_t number) {
        const FakeObject &object = fakeGfx.objects[number];
        if (!object.isVisible) {
            return;
        }
        const auto numberOf = [&](const char *name, double usual) {
            const auto place = object.numbers.find(name);
            return place == object.numbers.end() ? usual : place->second;
        };
        if (object.url.starts_with(start)) {
            icons.push_back({.url = object.url,
                             .box = {.x = static_cast<float>(numberOf("x", -1.0)),
                                     .y = static_cast<float>(numberOf("y", -1.0)),
                                     .width = static_cast<float>(numberOf("width", 0.0)),
                                     .height = static_cast<float>(numberOf("height", 0.0))},
                             .colors = {numberOf("redMultiplier", 1.0), numberOf("greenMultiplier", 1.0), numberOf("blueMultiplier", 1.0)}});
        }
        const std::vector<uint64_t> children = object.children;
        for (const uint64_t child : children) {
            find(child);
        }
    };
    find(root);
    return icons;
}

/* What a row should have: the picture behind, and the one in front in its color. */
struct WantedIcon {
    uint32_t texture;
    uint32_t color;
    int32_t row;
    bool isMark;
};

struct IconCount {
    std::map<std::string, std::pair<int32_t, int32_t>> sizes; /* of the texts on the rows, in both designs */
    int32_t rows = 0;
    int32_t icons = 0;
    int32_t screens = 0;
    int32_t pages = 0;
};

/* One screen of a page in both designs, as it is drawn. */
void compareIcons(const Navigation &navigation, IconCount &count) {
    const Navigation::Level &level = navigation.top();
    const RowOrder order = level.order();
    std::vector<ShownIcon> before;
    for (int32_t design = 0; design < 2; design++) {
        config.theme.design = design;
        const int32_t rows = std::min(order.size() - level.scroll, navigation.visibleRows());
        std::vector<WantedIcon> wanted;
        for (int32_t i = 0; i < rows; i++) {
            const Icon icon = order.itemAt(level.scroll + i).currentIcon();
            if (icon.back != 0) {
                wanted.push_back({.texture = icon.back, .color = 0, .row = i, .isMark = false});
            }
            if (icon.texture != 0) {
                wanted.push_back({.texture = icon.texture, .color = icon.color, .row = i, .isMark = icon.isMark != 0});
            }
        }
        publishView(navigation, config.theme);
        static View view;
        CHECK(copyView(view));
        test::game.hud->render(4);
        const Panel panel(config.theme, rows, design == 0 ? RowShape{} : shapeOf(view.rows, view.rowCount, view.total));
        const std::vector<ShownIcon> icons = shownIcons();
        const std::string where = std::string(design == 0 ? "Present, " : "Precise, ") + level.page->title;
        CHECK_EQUAL(where + ": " + std::to_string(icons.size()), where + ": " + std::to_string(wanted.size()));
        if (icons.size() != wanted.size()) {
            return;
        }
        for (size_t i = 0; i < icons.size(); i++) {
            const ShownIcon &icon = icons[i];
            const Box row = panel.row(wanted[i].row);
            const std::string name = where + ", " + view.rows[wanted[i].row].label;
            CHECK_EQUAL(name + ": " + icon.url, name + ": " + urlOf(wanted[i].texture));
            for (int32_t part = 0; part < 3; part++) {
                const uint32_t color = wanted[i].color != 0 ? wanted[i].color : 0xFFFFFFU;
                CHECK(std::abs((icon.colors[part] * 255.0) - ((color >> static_cast<uint32_t>(16 - (part * 8))) & 0xFFU)) < 0.01);
            }
            if (icon.box.y < row.y || icon.box.bottom() > row.bottom() || icon.box.x < row.x) {
                CHECK_EQUAL(name, "inside of its row");
            }
            for (const Shown &text : shownTexts()) {
                if (text.box.y > row.y && text.box.bottom() < row.bottom() && cover(text.box, icon.box)) {
                    CHECK_EQUAL(name + " on " + text.text, "beside its icon");
                }
            }
        }
        for (const Shown &text : shownTexts()) {
            const bool isRow = text.box.y > panel.firstRow.y && text.box.bottom() < panel.row(rows - 1).bottom();
            if (isRow && !text.text.empty()) {
                (design == 0 ? count.sizes[text.text].first : count.sizes[text.text].second) = text.size;
            }
        }
        if (design == 0) {
            before = icons;
            count.rows += rows;
            count.icons += static_cast<int32_t>(icons.size());
        } else {
            for (size_t i = 0; i < icons.size(); i++) {
                CHECK(icons[i].box.width >= before[i].box.width * 0.8F);
            }
        }
    }
    count.screens++;
}

/* Every screen of a page, and of those below it. */
// NOLINTNEXTLINE(misc-no-recursion): not into a page that is on the way already
void compareIconsBelow(const Page &page, std::vector<const Page *> way, IconCount &count) {
    way.push_back(&page);
    Navigation navigation(page, mostRows, test::openCombo);
    navigation.update(nextInput({}, test::openCombo, test::openCombo, {}, {}));
    if (page.items.size() > 0) {
        count.pages++;
        compareIcons(navigation, count);
        const int32_t last = navigation.top().order().size() - mostRows;
        for (int32_t seen = 0, step = 0; seen < last && step < 2 * page.items.size(); step++) {
            navigation.update(nextInput({}, buttons::padDown, buttons::padDown, {}, {}));
            navigation.update(nextInput({}, 0, 0, {}, {}));
            const int32_t scroll = navigation.top().scroll;
            if (scroll >= seen + mostRows || (scroll == last && scroll > seen)) {
                compareIcons(navigation, count);
                seen = scroll;
            }
        }
    }
    std::string without;
    int32_t with = 0;
    for (const Item &item : page.items) {
        if (item.kind() != ItemKind::Section) {
            const bool hasIcon = item.currentIcon().texture != 0;
            with += hasIcon ? 1 : 0;
            without += hasIcon ? "" : std::string(" | ") + item.label();
        }
    }
    if (std::getenv("MENU_ICONS") && !without.empty() && hasSameRows(page)) {
        std::printf("    %s: %d with an icon, without%s\n", page.title, with, without.c_str());
    }
    if (way.size() > 6) {
        return;
    }
    for (int32_t i = 0; i < page.items.size(); i++) {
        openUnseen(page);
        if (i >= page.items.size() || page.items[i].kind() != ItemKind::Submenu) {
            continue;
        }
        const Page &below = page.items[i].page();
        if (std::ranges::find(way, &below) == way.end()) {
            compareIconsBelow(below, way, count);
        }
    }
}

} // namespace

/* Precise used to leave icons out on every page where one row had none, such as Phone scans and Check marks. */
TEST(bothDesignsShowTheIconOfEveryRow) {
    const test::RealTexts texts(true);
    test::start("");
    test::frames(80);
    IconCount count;
    compareIconsBelow(menuDefinition.firstPage, {}, count);
    config.theme.design = 0;
    std::printf("    %d icons on %d rows of %d pages, on %d screens, the same in both designs\n", count.icons, count.rows, count.pages, count.screens);
    CHECK(count.icons > 1000);
    int32_t smaller = 0;
    int32_t both = 0;
    for (const auto &[text, size] : count.sizes) {
        both += size.first > 0 && size.second > 0 ? 1 : 0;
        if ((size.second > 0 && size.second * 10 < size.first * 9) || (size.first == 0 && text.ends_with("..."))) {
            smaller++;
            if (std::getenv("MENU_ICONS")) {
                std::printf("    smaller or cut: %s, %d and %d\n", text.c_str(), size.first, size.second);
            }
        }
    }
    std::printf("    %d texts in both designs, %d of them clearly smaller in Precise or cut only there\n", both, smaller);
    CHECK(smaller * 50 < both);
}

/* So that no name on the pages of the main menu stands further left than its neighbours. About is a list of facts. */
TEST(theMainPagesHaveAnIconOnEveryRow) {
    test::start("");
    const auto check = [](const Page &page) {
        for (const Item &item : page.items) {
            if (item.kind() != ItemKind::Section && item.currentIcon().texture == 0) {
                CHECK_EQUAL(std::string(page.title) + ", " + item.label(), "has an icon");
            }
        }
    };
    check(menuDefinition.firstPage);
    for (const Item &item : menuDefinition.firstPage.items) {
        if (item.kind() == ItemKind::Submenu && hasSameRows(item.page()) && std::string(item.label()) != "About") {
            check(item.page());
        }
    }
}

/* Of the names on the rows, the title and the hints, at the smallest, the normal and the largest scale. */
TEST(theTextsAreAsLargeAsInThePresentDesign) {
    const test::RealTexts texts(true);
    for (const char *const scale : {"80", "115", "150"}) {
        std::map<std::string, int32_t> before;
        for (const char *const design : {"", "menu_design=1\n"}) {
            test::start((std::string(design) + "menu_scale=" + scale + "\n").c_str());
            test::openMenu();
            go({"Player"});
            frameWithNatives();
            int32_t compared = 0;
            std::map<std::string, int32_t> now;
            for (const Shown &shown : shownTexts()) {
                now[shown.text] = shown.size;
            }
            for (const char *const text : {"Player", "God mode", "Never wanted", "Health", "Back (hold: close)"}) {
                CHECK(now.contains(text));
                if (!before.empty()) {
                    compared++;
                    CHECK(now[text] * 100 >= before[text] * 92);
                    CHECK(now[text] * 100 <= before[text] * 105);
                    std::printf("    %s at %s: %d and %d\n", text, scale, before[text], now[text]);
                }
            }
            CHECK(before.empty() || compared == 5);
            before = now;
        }
    }
}
