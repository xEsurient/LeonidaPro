#include "common/common.hpp"
#include "misc/misc.hpp"

using namespace ol;

/* From OpenLeonidaMenu (MIT). */

namespace {

constexpr IntRange fromMiddle = {.min = -100, .max = 100, .step = 2, .initial = 0};
constexpr IntRange fromHalf = {.min = 0, .max = 100, .step = 1, .initial = 50};
constexpr IntRange fromZero = {.min = 0, .max = 100, .step = 1, .initial = 0};

/* One slider of the game's photo editor, for the picture of the game itself. */
class PictureEffect {
  public:
    /* `isTaken` tells when Clean picture takes the same away. */
    constexpr PictureEffect(uint32_t name, const IntRange &range, bool (*isTaken)() = nullptr)
        : range_(range), isTaken_(isTaken), name_(name), shown_(range.initial), wanted_(range.initial) {}

    /* For its slider on the page. */
    constexpr int32_t &wanted() { return wanted_; }

    void reset() { wanted_ = range_.initial; }

    void update() {
        constexpr uint32_t checkFrames = 30;
        const int32_t normal = range_.initial;
        /* A load or the photo editor may have ended it. */
        if (shown_ != normal && isEvery(checkFrames) && !isOn()) {
            shown_ = normal;
        }
        const int32_t wanted = isTaken_ && isTaken_() ? normal : wanted_;
        if (wanted == shown_) {
            return;
        }
        if (wanted == normal) {
            menu::natives::pictureEffectStop.call(name_);
        } else {
            if (shown_ == normal) {
                menu::natives::pictureEffectStart.call(name_);
            }
            setStrength(wanted);
        }
        shown_ = wanted;
    }

    void forgetShown() { shown_ = range_.initial; }

  private:
    [[nodiscard]] bool isOn() const { return menu::natives::pictureEffectOn.call<bool>(name_); }

    /* An effect with two directions has one strength for each of them. */
    void setStrength(int32_t value) const {
        if (range_.initial == range_.min) {
            menu::natives::pictureEffectStrength.call(name_, static_cast<float>(value) / 100.0F);
        } else {
            setSide(0, range_.initial - value, range_.initial - range_.min);
            setSide(1, value - range_.initial, range_.max - range_.initial);
        }
    }

    void setSide(int32_t side, int32_t amount, int32_t most) const {
        const float strength = amount > 0 ? static_cast<float>(amount) / static_cast<float>(most) : 0.0F;
        menu::natives::pictureEffectSide.call(name_, side, strength);
    }

    const IntRange &range_;
    bool (*isTaken_)();
    uint32_t name_;
    int32_t shown_;
    int32_t wanted_;
};

PictureEffect exposure(0x21503bc7, fromMiddle);
PictureEffect contrast(0x71e83fea, fromMiddle);
PictureEffect highlights(0x344e6782, fromMiddle);
PictureEffect shadows(0xd5765b94, fromHalf);
PictureEffect saturation(0x2ba93730, fromHalf);
PictureEffect sharpness(0x0970d4e7, fromZero);
PictureEffect grain(0xd1f4b132, fromZero);
PictureEffect temperature(0xcc6151cd, fromMiddle);
PictureEffect tint(0xf7945daf, fromMiddle);
PictureEffect gamma(0x6fbf7afc, fromHalf);
PictureEffect lensFlare(0x70daf639, fromHalf, isLensFlareGone);
PictureEffect bloom(0x266e317b, fromHalf, isBloomGone);
PictureEffect aberration(0x82ae3e2f, fromZero);

constexpr PictureEffect *effects[] = {
    &exposure,    &contrast, &highlights, &shadows,   &saturation, &sharpness,  &grain,
    &temperature, &tint,     &gamma,      &lensFlare, &bloom,      &aberration,
};

constexpr const OffsetId *pictureNeeds =
    needs<menu::natives::pictureEffectOn, menu::natives::pictureEffectStart, menu::natives::pictureEffectStop,
          menu::natives::pictureEffectSide, menu::natives::pictureEffectStrength>;

void frame() {
    if (!areKnown(pictureNeeds)) {
        return;
    }
    for (PictureEffect *effect : effects) {
        effect->update();
    }
}

void init() {
    for (PictureEffect *effect : effects) {
        effect->forgetShown();
    }
}

constexpr Setting saved(const char *key, PictureEffect &effect, const IntRange &range) {
    return {key, effect.wanted(), range};
}

constexpr Setting settings[] = {
    saved("picture_exposure", exposure, fromMiddle),
    saved("picture_contrast", contrast, fromMiddle),
    saved("picture_highlights", highlights, fromMiddle),
    saved("picture_shadows", shadows, fromHalf),
    saved("picture_saturation", saturation, fromHalf),
    saved("picture_sharpness", sharpness, fromZero),
    saved("picture_grain", grain, fromZero),
    saved("picture_temperature", temperature, fromMiddle),
    saved("picture_tint", tint, fromMiddle),
    saved("picture_gamma", gamma, fromHalf),
    saved("picture_lens_flare", lensFlare, fromHalf),
    saved("picture_bloom", bloom, fromHalf),
    saved("picture_aberration", aberration, fromZero),
};

constexpr Item slider(const char *label, PictureEffect &effect, const IntRange &range) {
    return Number(label, effect.wanted(), range).needs(pictureNeeds);
}

constexpr Pause flarePause = {.isOn = isLensFlareGone, .reason = "Off as long as Clean picture has No lens flare on."};
constexpr Pause bloomPause = {.isOn = isBloomGone, .reason = "Off as long as Clean picture has No bloom on."};

constexpr Item items[] = {
    Action("Reset the sliders", resetPicture)
        .icon(icons::cross)
        .needs(pictureNeeds)
        .about("As the game has them. The page Colours has a reset of its own."),
    slider("Exposure", exposure, fromMiddle).about("How bright the whole picture is."),
    slider("Contrast", contrast, fromMiddle).about("How far bright and dark are apart."),
    slider("Highlights", highlights, fromMiddle).about("The bright parts of the picture."),
    slider("Shadows", shadows, fromHalf).about("The dark parts of the picture."),
    slider("Saturation", saturation, fromHalf).about("How strong the colours are."),
    slider("Sharpness", sharpness, fromZero).about("Makes edges clearer."),
    slider("Grain", grain, fromZero).about("Small dots, as in an old film."),
    slider("Temperature", temperature, fromMiddle).about("From cold and blue to warm and orange."),
    slider("Tint", tint, fromMiddle).about("From green to pink."),
    slider("Gamma", gamma, fromHalf).about("How bright what is between dark and bright is."),
    slider("Lens flare", lensFlare, fromHalf)
        .about("The spots of light when you look at the sun or a lamp.")
        .pausedWhile(flarePause),
    slider("Bloom", bloom, fromHalf).about("How much bright things glow.")
        .pausedWhile(bloomPause),
    slider("Chromatic aberration", aberration, fromZero).about("Coloured edges, as in a cheap camera."),
};

} // namespace

void resetPicture() {
    for (PictureEffect *effect : effects) {
        effect->reset();
    }
}

const Feature pictureFeature = {.settings = settings, .init = init, .frame = frame, .stop = resetPicture};

const Page picturePage = {.title = "Picture sliders", .items = items};
