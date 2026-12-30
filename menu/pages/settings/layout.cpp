#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Section("Size"),
    Number("Menu scale", config.theme.scale, layout::scale, "%"),
    Number("Menu width", config.theme.width, layout::width),
    Number("Most rows at once", config.theme.rows, layout::rows).id("max_visible_options").about("Fewer when there is no room for them on the screen."),
    Number("Header height", config.theme.header, layout::header),
    Number("Row height", config.theme.row, layout::row),
    Number("Corner radius", config.theme.radius, layout::radius),
    Section("Position"),
    Choice("Side of the screen", config.theme.anchor, anchorNames).id("anchor"),
    Number("Move left or right", config.theme.offsetX, layout::offsetX).id("horizontal_offset"),
    Number("Move up or down", config.theme.offsetY, layout::offsetY).id("vertical_offset"),
    Section("Show"),
    Choice("Button hints", config.theme.hints, hintPlaceNames),
    Toggle("Header picture", config.theme.showsHeader),
    Toggle("Footer", config.theme.showsFooter),
    Toggle("Scroll bar", config.theme.showsScrollbar),
    Toggle("Icons on the rows", config.theme.showsIcons),
    Toggle("Pictures beside the menu", config.theme.showsPictures),
    Toggle("Explain the rows", config.theme.showsExplanations).about("Shows texts like this one."),
    Action("Reset layout", resetLayout).about("All rows of this page, and also Design and Menu style."),
};

} // namespace

const Page layoutPage = {.title = "Layout", .items = items};
