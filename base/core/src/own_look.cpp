#include "core/own_look.hpp"

#include "core/host.hpp"
#include "ol/made_theme.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

Accent ownAccents[mostOwnThemes];
int32_t ownCount;

/* The numbers of looks: first those with a fixed theme, by banner, and all again with the header of the player. */
constexpr int32_t bannerLooks = 100; /* our themes, and then those of the player's file */
constexpr int32_t ownHeaderLooks = 5000;
static_assert(bannerCount * bannerLooks <= ownHeaderLooks);

/* Then those with a theme that the player makes. Its number is made from its colors, so any change of them is another look. */
constexpr int32_t madeLooks = 2 * ownHeaderLooks;
constexpr int32_t variants = bannerCount * 2; /* of one theme: each banner, without and with the header of the player */
constexpr int32_t mostMadeNumbers = (mostLooks - madeLooks) / variants;

/* The colors of the last ones. The game asks for a picture a little after the menu does, from a thread of its own, and the
 * player may have changed a color by then. */
struct MadeLook {
    int32_t number = 0; /* for none */
    Accent accent;
};
MadeLook lastMade[16];
int32_t nextMade;

int32_t numberOf(const Accent &accent) {
    uint64_t hash = 0xcbf29ce484222325;
    const uint32_t colors[] = {accent.left, accent.right, accent.background, accent.text, accent.light};
    for (const uint32_t color : colors) {
        hash = (hash ^ color) * 0x100000001b3;
    }
    return 1 + static_cast<int32_t>((hash ^ (hash >> 32U)) % static_cast<uint64_t>(mostMadeNumbers - 1));
}

const Accent *madeAccent(int32_t number) {
    for (const MadeLook &look : lastMade) {
        if (number != 0 && __atomic_load_n(&look.number, __ATOMIC_ACQUIRE) == number) {
            return &look.accent;
        }
    }
    return nullptr;
}

int32_t keepMade(const Accent &accent) {
    const int32_t number = numberOf(accent);
    if (!madeAccent(number)) {
        MadeLook &look = lastMade[nextMade];
        nextMade = (nextMade + 1) % count(lastMade);
        __atomic_store_n(&look.number, 0, __ATOMIC_RELEASE);
        look.accent = accent;
        __atomic_store_n(&look.number, number, __ATOMIC_RELEASE);
    }
    return number;
}

bool isFromFile(const Theme &theme) {
    return theme.own > 0 && theme.own <= ownCount;
}

bool hasOwnHeader() {
    return host() && host()->ownHeader.data && __atomic_load_n(&host()->shared->banner.isOwnGone, __ATOMIC_SEQ_CST) == 0;
}

} // namespace

const char *ownThemeNames[mostOwnThemes + 2] = {"None", nullptr};

void startOwnLook() {
    ownCount = clamp(host()->ownThemeCount, 0, mostOwnThemes);
    for (int32_t i = 0; i < ownCount; i++) {
        const OwnTheme &theme = host()->ownThemes[i];
        ownThemeNames[i + 1] = theme.name;
        ownAccents[i] = {.left = theme.left, .right = theme.right, .background = theme.background, .text = theme.text,
                         .light = theme.text | 1U}; /* the banner is mixed for each number but 0 */
    }
    ownThemeNames[ownCount + 1] = nullptr;
}

bool isOwnAccent(const Theme &theme) {
    return isFromFile(theme) || madePlaceOf(theme.accent) >= 0;
}

const Accent &accentOf(const Theme &theme) {
    if (isFromFile(theme)) {
        return ownAccents[theme.own - 1];
    }
    return madePlaceOf(theme.accent) >= 0 ? theme.made : accents[theme.accent];
}

int32_t lookOf(const Theme &theme) {
    const int32_t banner = theme.banner >= 0 && theme.banner < bannerCount ? theme.banner : 0;
    const bool showsOwnHeader = theme.showsOwnHeader && hasOwnHeader();
    if (!isFromFile(theme) && madePlaceOf(theme.accent) >= 0) {
        return madeLooks + (keepMade(theme.made) * variants) + (banner * 2) + (showsOwnHeader ? 1 : 0);
    }
    const int32_t place = isFromFile(theme) ? Names(accentNames).size() + theme.own - 1 : theme.accent;
    return place + (banner * bannerLooks) + (showsOwnHeader ? ownHeaderLooks : 0);
}

bool isMadeLook(int32_t look) {
    return look >= madeLooks && look < mostLooks;
}

LookParts partsOf(int32_t look) {
    if (isMadeLook(look)) {
        const int32_t variant = (look - madeLooks) % variants;
        const bool isOwnHeader = variant % 2 != 0;
        const Accent *const accent = madeAccent((look - madeLooks) / variants);
        if (!accent || (isOwnHeader && !hasOwnHeader())) {
            return {};
        }
        return {.accent = accent, .banner = static_cast<Banner>(variant / 2), .hasOwnHeader = isOwnHeader};
    }
    const bool isOwnHeader = look >= ownHeaderLooks;
    const int32_t rest = look - (isOwnHeader ? ownHeaderLooks : 0);
    if (rest < 0 || rest >= bannerCount * bannerLooks || (isOwnHeader && !hasOwnHeader())) {
        return {};
    }
    const int32_t place = rest % bannerLooks;
    const int32_t own = place - Names(accentNames).size();
    if (own >= ownCount || (own < 0 && madePlaceOf(place) >= 0)) {
        return {};
    }
    return {.accent = own < 0 ? &accents[place] : &ownAccents[own],
            .banner = static_cast<Banner>(rest / bannerLooks),
            .hasOwnHeader = isOwnHeader};
}

void writeOwnLook(TextWriter &out) {
    if (host()->ownLookProblem[0] != '\0') {
        out.append(static_cast<const char *>(host()->ownLookProblem));
    } else if (ownCount == 0 && !hasOwnHeader()) {
        out.append("None found");
    } else {
        out.append(ownCount, ownCount == 1 ? " theme" : " themes", hasOwnHeader() ? ", a header" : "");
    }
}

} // namespace ol
