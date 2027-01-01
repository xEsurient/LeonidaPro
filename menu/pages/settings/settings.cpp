#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr Item ownFileItems[] = {
    Choice("Theme from a file", config.theme.own, ownThemeNames)
        .id("own_theme")
        .icon(icons::brush)
        .about("Colours from your file themes.txt in /data/leonidapro, instead of the theme in Settings. The README says what is in "
               "it. A change of the file shows when the game starts with the menu again."),
    Toggle("Own header picture", config.theme.showsOwnHeader)
        .about("Shows your picture header.bmp from /data/leonidapro: 806 by 218 pixels, saved as BMP with 24 bits."),
    Info("Own look files", writeOwnLook),
};
constexpr Page ownFilesPage = {.title = "My own files", .items = ownFileItems};

constexpr Item items[] = {
    Choice("Theme", config.theme.accent, accentNames).icon(icons::brush),
    Submenu("My theme", myThemePage)
        .icon(icons::brush)
        .about("Make a theme with sliders. For themes from other people, see My own files."),
    Choice("Banner", config.theme.banner, bannerNames)
        .icon(icons::brush)
        .about("The pictures above and below the rows. They take on the colours of the theme. Only with the theme Stock, City keeps its own."),
    Choice("Design", config.theme.design, menuDesignNames)
        .icon(icons::laptop)
        .about("Precise has cards with thin lines, room for more rows, and a list of what is on."),
    Choice("Menu style", config.theme.style, menuStyleNames)
        .icon(icons::laptop)
        .about("Categories shows the main menu beside each page. L1 and R1 go to the next one."),
    Choice("Notification style", config.theme.notice, noticeStyleNames)
        .icon(icons::eye)
        .about("What shows when you use a hotkey or the quick wheel. Default is the medallion with Precise, and the pill with Present."),
    Submenu("Layout", layoutPage).icon(icons::laptop).about("Size, place, buttons, and which parts of the menu show."),
    Submenu("My own files", ownFilesPage)
        .icon(icons::backpack)
        .about("A theme or a picture for the header from files that you put on the console."),
    Section("While the menu is closed"),
    Submenu("Hotkeys", hotkeysPage)
        .icon(icons::joystick)
        .about("Rows that you use with R3 and R1 held and one more button. Triangle on a row gives it one."),
    Submenu("Quick wheel", quickWheelPage).icon(icons::joystick).about("Choose what is on it, arrange it, and slow motion while it is open."),
    Section("Buttons that open the menu"),
    Choice("Open menu: left button", config.openLeft, openLeftNames).icon(icons::joystick),
    Choice("Open menu: right button", config.openRight, openRightNames).icon(icons::joystick),
    Section("More"),
    Toggle("Search with R3", config.search)
        .icon(icons::eye)
        .needs(needs<typingNeeds>)
        .about("Finds rows by their name, on this page and the pages below it."),
    Toggle("Start with everything off", startsAllOff)
        .icon(icons::cross)
        .about("Switches that change the game are off after each load of the menu. Numbers and choices stay."),
};

} // namespace

bool startsAllOff;

const Page settingsPage = {.title = "Settings", .items = items};
