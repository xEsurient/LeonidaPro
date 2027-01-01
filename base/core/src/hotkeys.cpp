#include "core/moved_rows.hpp"
#include "core/notice.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel_view.hpp"
#include "ol/game.hpp"
#include "ol/quick_wheel.hpp"

namespace ol {

namespace {

constexpr int32_t none = -1;

/* The right thumb holds R3, so the first ones are for the left hand. */
constexpr HotkeyButton allButtons[] = {
    {.button = buttons::padUp, .label = "D-pad Up"},
    {.button = buttons::padDown, .label = "D-pad Down"},
    {.button = buttons::padLeft, .label = "D-pad Left"},
    {.button = buttons::padRight, .label = "D-pad Right"},
    {.button = buttons::l1, .label = "L1"},
    {.button = buttons::l2, .label = "L2"},
    {.button = buttons::cross, .label = "Cross"},
    {.button = buttons::circle, .label = "Circle"},
    {.button = buttons::square, .label = "Square"},
    {.button = buttons::triangle, .label = "Triangle"},
};
constexpr int32_t buttonCount = count(allButtons);

char saved[buttonCount][RowPath::capacity];

constexpr Setting settings[] = {
    {"hotkey_r1_up", saved[0]},       {"hotkey_r1_down", saved[1]},   {"hotkey_r1_left", saved[2]},
    {"hotkey_r1_right", saved[3]},    {"hotkey_r1_l1", saved[4]},     {"hotkey_r1_l2", saved[5]},
    {"hotkey_r1_cross", saved[6]},    {"hotkey_r1_circle", saved[7]}, {"hotkey_r1_square", saved[8]},
    {"hotkey_r1_triangle", saved[9]},
};
static_assert(count(settings) == buttonCount, "every button is saved");

/* --- The pages ------------------------------------------------------------------------------- */

RowPath picked;       /* the row that gets a button, or empty when the player only looks at them */
int32_t asked = none; /* the button that already has a row, which another press replaces */
RowCopy copies[buttonCount];

template <int32_t index> void showsRow(TextWriter &out) {
    if (!RowPath(saved[index])) {
        out.append("Free");
    } else if (asked == index) {
        out.append(picked ? "Replace " : "Take off ", copies[index].label, "?");
    } else {
        out.append(copies[index].label);
    }
}

void choose(const Item &item);

constexpr const char *explanation = "Hold R3 and R1, in any order, and press the button";

template <int32_t index> constexpr Item rowFor() {
    return Info(allButtons[index].label, showsRow<index>).onConfirm(choose).about(explanation);
}

constexpr Item items[] = {
    Section("Hold R3 and R1, and press"),
    rowFor<0>(),
    rowFor<1>(),
    rowFor<2>(),
    rowFor<3>(),
    rowFor<4>(),
    rowFor<5>(),
    rowFor<6>(),
    rowFor<7>(),
    rowFor<8>(),
    rowFor<9>(),
};
static_assert(count(items) == buttonCount + 1, "every button has a row");

void lookUpRows() {
    asked = none;
    for (int32_t i = 0; i < buttonCount; i++) {
        if (const RowPath path = hotkeyPath(i)) {
            copies[i].update(path);
        }
    }
}

void say(const char *start, const char *label, const char *end) {
    char text[160];
    showNotice(TextWriter(text).append(start, label, end).text());
}

/* `item` is one of `items`, below the heading. */
void choose(const Item &item) {
    const auto index = static_cast<int32_t>(&item - items) - 1;
    const RowPath now = hotkeyPath(index);
    const char *const label = hotkeyButtons[index].label;
    if (!picked && !now) {
        showNotice("Triangle on any row of the menu gives it a hotkey");
    } else if (now && now != picked && asked != index) {
        asked = index;
        say("Press Cross again to ", picked ? "replace" : "take off", " what is there");
    } else if (!picked || now == picked) {
        setHotkey(index, {});
        asked = none;
        say("R3 + R1 + ", label, " is free now");
    } else {
        setHotkey(index, picked);
        say("Now on R3 + R1 + ", label, "");
        requestBack();
    }
}

} // namespace

const List<const HotkeyButton> hotkeyButtons = allButtons;

const Feature hotkeysFeature = {.settings = settings};

Page hotkeysPage = {
    .title = "Hotkeys",
    .items = items,
    .opened =
        [](const Page & /*page*/) {
            picked = {};
            lookUpRows();
        },
    .hasFixedRows = true,
};

Page hotkeyPickPage = {
    .title = "Choose a hotkey",
    .items = items,
    .opened = [](const Page & /*page*/) { lookUpRows(); },
};

void pickHotkeyFor(const RowPath &path) {
    picked = path;
    requestPage(hotkeyPickPage);
}

RowPath hotkeyPath(int32_t index) {
    return RowPath(saved[index]);
}

int32_t findHotkey(const RowPath &path) {
    for (int32_t i = 0; path && i < buttonCount; i++) {
        if (hotkeyPath(i) == path) {
            return i;
        }
    }
    return none;
}

void setHotkey(int32_t index, const RowPath &path) {
    if (const int32_t before = findHotkey(path); before != none) {
        saved[before][0] = '\0';
    }
    TextWriter(saved[index]).append(path.text);
}

void offerHotkey(uint32_t button, const char *path) {
    for (int32_t i = 0; i < buttonCount; i++) {
        if (allButtons[i].button == button && !hotkeyPath(i)) {
            setHotkey(i, RowPath(path));
        }
    }
}

HotkeyRule hotkeyRule() {
    HotkeyRule rule;
    for (int32_t i = 0; i < buttonCount && isInMenu(hotkeysFeature); i++) {
        rule.used |= saved[i][0] != '\0' ? allButtons[i].button : 0;
    }
    rule.hold = rule.used != 0 ? buttons::r3 | buttons::r1 : 0;
    return rule;
}

/* Another button that went down before is not enough. */
RowPath pressedHotkey(const Input &input) {
    const HotkeyRule rule = hotkeyRule();
    for (int32_t i = 0; i < buttonCount; i++) {
        const uint32_t button = allButtons[i].button;
        if ((rule.used & button) != 0 && (input.held & rule.hold) == rule.hold && input.isPressed(button)) {
            return hotkeyPath(i);
        }
    }
    return {};
}

void followMovedHotkeys() {
    for (auto &text : saved) {
        const RowPath path = currentPathOf(RowPath(text));
        if (findHotkey(path) == none) {
            TextWriter(text).append(path.text);
        }
    }
}

RowUse useHotkey(const RowPath &path) {
    const RowUse use = useRowAt(path);
    if (use.result == UsedRow::Gone) {
        showHelp("The menu no longer has the row of this hotkey.");
    } else if (use.result == UsedRow::Unavailable) {
        showHelp(use.item->isSupported() ? "This is paused right now."
                                         : "This does not work in this version of the game.");
    } else if (use.result == UsedRow::Changed && isInMenu(quickWheelFeature)) {
        showChange(*use.item);
    } else if (use.result == UsedRow::Changed) {
        char text[160];
        TextWriter out(text);
        out.append(use.item->label(), ": ");
        if (use.item->kind() == ItemKind::Toggle) {
            out.append(use.item->toggle() ? "On" : "Off");
        } else {
            writeItemValue(*use.item, out);
        }
        showHelp(text);
    }
    return use;
}

} // namespace ol
