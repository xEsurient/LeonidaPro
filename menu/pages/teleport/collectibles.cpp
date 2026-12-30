#include "teleport/collectibles.hpp"

#include "teleport/check_marks.hpp"
#include "teleport/nearest_left.hpp"
#include "teleport/places_page.hpp"
#include "teleport/scanning.hpp"
#include "teleport/tour.hpp"
#include "teleport/unlock.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Submenu("Places and collectibles", places::placesPage)
        .icon(icons::raceFlag)
        .about("The lists with every place, also under Teleport. Choose one to go there."),
    Submenu("Go through a list", places::tourPage)
        .icon(icons::arrowDown)
        .about("One place after the other, in the list that you last chose a place in. Also by itself."),
    Submenu("Phone scans (WAiNK)", places::scanPage)
        .icon(icons::cctv)
        .about("Landmarks, curiosities, sculptures, tags, billboards and street art."),
    Submenu("Check marks", places::marksPage)
        .icon(icons::check)
        .about("What you have found, and what the marks in the lists mean."),
    Section("The nearest one left"),
    Toggle("Mark the nearest one left", places::NearestLeft::isOn)
        .icon(icons::pin)
        .about("A dot on the map at the nearest place without a check mark. When you find it, the dot goes to the next one.")
        .needs(needs<places::nearestNeeds>),
    Choice("Nearest of", places::NearestLeft::which, places::nearestNames)
        .icon(icons::cards)
        .about("Your last list is the one you chose a place in. All that the game records leaves out what the menu cannot check, such as most Cocaine Flamingos.")
        .needs(needs<places::nearestNeeds>),
    Info("Nearest one left", [](TextWriter &out) { places::nearest.write(out); }).icon(icons::pin).needs(needs<places::nearestNeeds>),
    Section("Without looking for them"),
    Submenu("Unlock collectibles", unlockPage)
        .icon(icons::lock)
        .about("The game marks them as found, and you stay where you are. Cannot be undone."),
};

} // namespace

const Page collectiblesPage = {.title = "Collectibles", .items = items};
