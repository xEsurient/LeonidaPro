#include "misc/misc.hpp"

#include "misc/frame_rate.hpp"
#include "misc/resolution.hpp"
#include "misc/screen_effects.hpp"
#include "radio/radio_page.hpp"

using namespace ol;

namespace {

void writeLimit(TextWriter &out) {
    out.append(frameRateLimit(), " FPS");
}

constexpr Item items[] = {
    Section("Picture"),
    Toggle("60 FPS", sixtyFps)
        .icon(icons::bolt)
        .about("Takes away the limit of 30. Busy places still drop below 60.")
        .needs(needs<frameRateNeeds>),
    Info("Limit of the game now", writeLimit).icon(icons::clock).needs(needs<frameRateNeeds>),
    Choice("Resolution", chosenResolution, resolutionNames)
        .icon(icons::screen)
        .about("PS5 Pro: a smaller picture, which PSSR makes 4K. Works when the menu is sent BEFORE the game starts.")
        .onChange(explainResolution)
        .needs(needs<resolutionNeeds>),
    Info("Drawn at", writeResolution).icon(icons::screen).needs(needs<resolutionNeeds>),
    Section("How it looks"),
    Submenu("Clean picture", cleanPicturePage)
        .icon(icons::eye)
        .about("No blur, glow, lens flare or dark corners."),
    Submenu("Colours", coloursPage).icon(icons::brush).about("Ready looks, and more or less red, green and blue."),
    Submenu("Picture sliders", picturePage)
        .icon(icons::starWrench)
        .about("Exposure, contrast, saturation, sharpness, grain and more."),
    Submenu("Screen effects", screenEffectsPage).icon(icons::mask).about("Dreams, lenses, cheats and more over the whole picture."),
    Section("On the screen"),
    Submenu("HUD and map", hudPage)
        .icon(icons::pin)
        .about("Keeps the HUD on the screen, and changes the minimap."),
    Submenu("Overlay", overlayPage).icon(icons::screen).about("The frame rate and more beside the minimap."),
};

} // namespace

const Page miscPage = {.title = "Display", .items = items};
