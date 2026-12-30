#include "check.hpp"
#include "payloads.hpp"

#include "ol/update.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace ol::loader;

namespace {

int32_t versionIn(const std::string &file, const char *id = "leonidapro") {
    return versionOf(bytesOfPayload(file), id).value_or(0);
}

} // namespace

TEST(aPayloadIsKnownByItsMark) {
    CHECK_EQUAL(versionIn(markedPayload("1.52.0")), 1'052'000);
    CHECK_EQUAL(versionIn(markedPayload("12.0.7")), 12'000'007);
    CHECK_EQUAL(versionIn(markedPayload("1.52.0"), "leonida"), 0); /* another menu, whose name begins the same */
    CHECK_EQUAL(versionIn(markedPayload("1.52.0", "leonida")), 0);
    CHECK_EQUAL(versionIn(markedPayload("1.52")), 0);
    CHECK_EQUAL(versionIn(""), 0);
    CHECK_EQUAL(versionIn("LeonidaPro 1.52.0"), 0);
}

TEST(aPayloadSaysItsBuild) {
    const auto buildIn = [](const std::string &file) { return buildOf(bytesOfPayload(file), "leonidapro"); };
    const std::string file = markedPayload("1.52.0", "leonidapro", 'x', 100'000, "1a2b3c4");
    CHECK_EQUAL(versionIn(file), 1'052'000);
    CHECK_EQUAL(buildIn(file), "1a2b3c4");
    CHECK_EQUAL(buildIn(markedPayload("1.52.0")), ""); /* the first test builds with a mark */
    CHECK_EQUAL(buildIn(markedPayload("1.52.0", "other", 'x', 100'000, "1a2b3c4")), "");
    CHECK_EQUAL(buildIn("x"), "");
    CHECK(ol::isReleaseBuild("1a2b3c4") && ol::isReleaseBuild("0123456789abcdef0123456789abcdef01234567"));
    for (const char *const other : {"", "local", "unknown", "1a2b3c", "1a2b3c4-changed", "1A2B3C4"}) {
        CHECK(!ol::isReleaseBuild(other));
    }
}

TEST(aFileThatOnlyHasOurNamesInItIsNotOurs) {
    std::string named = markedPayload("1.52.0");
    named[40'000] = 'x'; /* no mark, but everything else */
    CHECK_EQUAL(versionIn(named), 0);
    named.replace(70'000, 11, std::string("LeonidaPro\0", 11));
    CHECK_EQUAL(versionIn(named), 0);

    std::string text = markedPayload("1.52.0");
    text[1] = 'e'; /* no ELF */
    CHECK_EQUAL(versionIn(text), 0);
    CHECK_EQUAL(versionIn(markedPayload("1.52.0").substr(0, 90'000)), 0); /* cut off */
}

/* Such as a program that installs payloads. */
TEST(aFileThatCarriesOurPayloadIsNotOurs) {
    std::string carrier = markedPayload("9.9.9", "other", 'c', 300'000);
    carrier.replace(120'000, 100'000, markedPayload("1.52.0"));
    CHECK_EQUAL(versionIn(carrier), 0);
    CHECK_EQUAL(versionIn(carrier, "other"), 9'009'009);
}

TEST(aBrokenMarkIsNotFollowed) {
    for (size_t at = 40'016; at < 40'024; at++) {
        for (const int value : {0x00, 0x7f, 0x80, 0xff}) {
            std::string broken = markedPayload("1.52.0");
            if (broken[at] == static_cast<char>(value)) {
                continue;
            }
            broken[at] = static_cast<char>(value);
            CHECK_EQUAL(versionIn(broken), 0);
        }
    }
    std::string last = markedPayload("1.52.0");
    last[40'000] = 'x';
    last.replace(last.size() - markSize, markSize, markStart()); /* the end of the file comes right after it */
    CHECK_EQUAL(versionIn(last), 0);
}

/* With RELEASES as a folder with releases that were downloaded, named LeonidaPro-v1.2.3.elf. */
TEST(releasesWithoutAMarkAreKnown) {
    const char *const folder = std::getenv("RELEASES");
    if (!folder) {
        return;
    }
    int32_t count = 0;
    for (const auto &entry : std::filesystem::recursive_directory_iterator(folder)) {
        const std::string name = entry.path().filename();
        if (!name.starts_with("LeonidaPro-v") || !name.ends_with(".elf")) {
            continue;
        }
        std::ostringstream text;
        text << std::ifstream(entry.path(), std::ios::binary).rdbuf();
        const std::string version = name.substr(12, name.size() - 16);
        CHECK_EQUAL(versionIn(text.str()), ol::versionNumber(version.data(), version.size()));
        std::string changed = text.str();
        changed[changed.size() / 2] ^= 1;
        CHECK(entry.path().string().find("/new/") != std::string::npos || versionIn(changed) == 0);
        count++;
    }
    CHECK(count > 0);
    printf("    %d releases\n", count);
}
