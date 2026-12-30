#include "check.hpp"

#include "core/unpack.hpp"
#include "ol_loader/own_look.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

using namespace ol;
using namespace ol::loader;
namespace fs = std::filesystem;

namespace {

constexpr int32_t width = OwnLook::headerWidth;
constexpr int32_t height = OwnLook::headerHeight;

struct Folder {
    std::string path = fs::temp_directory_path() / ("own-look-" + std::to_string(getpid()));

    Folder() {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~Folder() { fs::remove_all(path); }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    void put(const std::string &name, const std::string &text) const { std::ofstream(path + "/" + name, std::ios::binary) << text; }
    [[nodiscard]] OwnLook read(size_t mostInHeader = 180'000) const { return readOwnLook(path, mostInHeader); }
};

template <typename T> void set(std::string &file, size_t place, T value) {
    std::memcpy(&file[place], &value, sizeof value);
}

/* The colour of each pixel is what the function says, as 0xRRGGBB, or the number of a colour. */
using Paint = std::function<uint32_t(int32_t x, int32_t y)>;

std::string bmp(uint16_t bits, const Paint &paint, bool isTopFirst = false) {
    const size_t start = 54 + (bits == 8 ? 1024 : 0);
    const size_t line = ((static_cast<size_t>(width) * bits / 8) + 3) / 4 * 4;
    std::string file(start + (line * height), '\0');
    file[0] = 'B';
    file[1] = 'M';
    set(file, 10, static_cast<uint32_t>(start));
    set(file, 14, uint32_t{40});
    set(file, 18, width);
    set(file, 22, isTopFirst ? -height : height);
    set(file, 26, uint16_t{1});
    set(file, 28, bits);
    for (uint32_t i = 0; bits == 8 && i < 256; i++) {
        set(file, 54 + (i * 4), i * 0x010101U);
    }
    for (int32_t y = 0; y < height; y++) {
        for (int32_t x = 0; x < width; x++) {
            const uint32_t color = paint(x, y);
            const size_t place = start + (line * static_cast<size_t>(isTopFirst ? y : height - 1 - y)) + (static_cast<size_t>(x) * bits / 8);
            std::memcpy(&file[place], &color, bits / 8);
        }
    }
    return file;
}

/* As the core gets it. */
std::vector<uint32_t> pixelsOf(const OwnLook &look) {
    std::vector<uint8_t> numbers;
    CHECK(look.header.size() > Picture::colors * 3);
    CHECK(unpack(look.header.data() + 768, look.header.size() - 768,
                 [](void *context, uint8_t number) {
                     static_cast<std::vector<uint8_t> *>(context)->push_back(number);
                     return true;
                 },
                 &numbers));
    CHECK_EQUAL(numbers.size(), static_cast<size_t>(width) * height);
    std::vector<uint32_t> pixels;
    for (const uint8_t number : numbers) {
        const uint8_t *const color = &look.header[static_cast<size_t>(number) * 3];
        pixels.push_back((uint32_t{color[0]} << 16U) | (uint32_t{color[1]} << 8U) | color[2]);
    }
    return pixels;
}

std::string problemOf(const Folder &folder, const std::string &themes) {
    folder.put("themes.txt", themes);
    const OwnLook look = folder.read();
    CHECK(look.themes.empty() == !look.problem.empty());
    return look.problem;
}

} // namespace

TEST(withoutFilesThereIsNoOwnLook) {
    const Folder folder;
    const OwnLook look = folder.read();
    CHECK(look.themes.empty() && look.header.empty() && look.problem.empty());
}

TEST(readsThemes) {
    const Folder folder;
    folder.put("themes.txt", "\xEF\xBB\xBF; mine\r\n[Night drive]\r\nleft = #102030\r\nright=#a0B0c0\r\n\r\n[ Two ]\n text = #000001\nright = #000002\n"
                             "background = #000003\nleft = #000004");
    const OwnLook look = folder.read();
    CHECK_EQUAL(look.problem, "");
    CHECK_EQUAL(look.themes.size(), 2U);
    CHECK_EQUAL(std::string(look.themes[0].name), "Night drive");
    CHECK_EQUAL(look.themes[0].left, 0x102030U);
    CHECK_EQUAL(look.themes[0].right, 0xA0B0C0U);
    CHECK_EQUAL(look.themes[0].background, Accent{}.background);
    CHECK_EQUAL(look.themes[0].text, 0xFFFFFFU);
    CHECK_EQUAL(std::string(look.themes[1].name), "Two");
    CHECK_EQUAL(look.themes[1].left, 4U);
    CHECK_EQUAL(look.themes[1].right, 2U);
    CHECK_EQUAL(look.themes[1].background, 3U);
    CHECK_EQUAL(look.themes[1].text, 1U);
}

TEST(aWrongFileWithThemesIsLeftOut) {
    const Folder folder;
    const std::string good = "[A]\nleft=#000000\nright=#000000\n";
    CHECK_EQUAL(problemOf(folder, good), "");
    CHECK_EQUAL(problemOf(folder, "left=#000000\n"), "themes.txt line 1: a [name] has to come first");
    CHECK_EQUAL(problemOf(folder, good + "up=#000000\n"), "themes.txt line 4: only left, right, background and text are known");
    CHECK_EQUAL(problemOf(folder, good + "text=#00000\n"), "themes.txt line 4: a color looks like #1E5BFF");
    CHECK_EQUAL(problemOf(folder, good + "text=#00000G\n"), "themes.txt line 4: a color looks like #1E5BFF");
    CHECK_EQUAL(problemOf(folder, good + "text\n"), "themes.txt line 4: = is missing");
    CHECK_EQUAL(problemOf(folder, good + "[B\n"), "themes.txt line 4: ] is missing");
    CHECK_EQUAL(problemOf(folder, "[A]\nleft=#000000\n[B]\n"), "themes.txt line 3: the theme before it needs left and right");
    CHECK_EQUAL(problemOf(folder, "[A]\nleft=#000000"), "themes.txt line 2: the theme before it needs left and right");
    CHECK(problemOf(folder, "[<b>A]\n").find("line 1: the name") != std::string::npos);
    CHECK(problemOf(folder, "[]\n").find("line 1: the name") != std::string::npos);
    CHECK(problemOf(folder, "[" + std::string(24, 'a') + "]\n").find("line 1: the name") != std::string::npos);
    CHECK_EQUAL(problemOf(folder, good + good + good + good), "");
    CHECK_EQUAL(problemOf(folder, good + good + good + good + good), "themes.txt line 13: there are too many themes");
    CHECK_EQUAL(problemOf(folder, good + std::string(5000, '\n')), "themes.txt is too large");
}

TEST(readsAHeaderWith256Colors) {
    const Folder folder;
    const Paint paint = [](int32_t x, int32_t y) { return static_cast<uint32_t>((x + (y * 3)) & 255); };
    for (const bool isTopFirst : {false, true}) {
        folder.put("header.bmp", bmp(8, paint, isTopFirst));
        const OwnLook look = folder.read();
        CHECK_EQUAL(look.problem, "");
        const std::vector<uint32_t> pixels = pixelsOf(look);
        for (int32_t i = 0; i < width * height; i++) {
            CHECK_EQUAL(pixels[static_cast<size_t>(i)], paint(i % width, i / width) * 0x010101U);
        }
    }
}

TEST(readsAHeaderWith24Bits) {
    const Folder folder;
    folder.put("header.bmp", bmp(24, [](int32_t x, int32_t y) { return x < 400 ? 0xFF8001U : y < 100 ? 0x000000U : 0x1234FFU; }));
    std::vector<uint32_t> pixels = pixelsOf(folder.read());
    CHECK_EQUAL(pixels.front(), 0xFF8001U); /* few colors stay as they are */
    CHECK_EQUAL(pixels[400], 0U);
    CHECK_EQUAL(pixels.back(), 0x1234FFU);

    const Paint sky = [](int32_t x, int32_t y) { return (static_cast<uint32_t>(x * 255 / width) << 16U) | (static_cast<uint32_t>(y) << 8U) | 0x40U; };
    folder.put("header.bmp", bmp(24, sky));
    const OwnLook look = folder.read();
    CHECK(look.header.size() < 180'000U); /* it goes into the game */
    pixels = pixelsOf(look);
    double sum = 0.0;
    for (int32_t i = 0; i < width * height; i++) {
        const uint32_t wanted = sky(i % width, i / width);
        for (const uint32_t part : {0U, 8U, 16U}) {
            const double away = static_cast<double>((wanted >> part) & 255U) - static_cast<double>((pixels[static_cast<size_t>(i)] >> part) & 255U);
            sum += away * away;
        }
    }
    CHECK(sum / (width * height * 3) < 30.0); /* near enough, although it has 47,000 colors */
}

TEST(aWrongHeaderIsLeftOut) {
    const Folder folder;
    const std::string good = bmp(24, [](int32_t, int32_t) { return 0U; });
    const auto problem = [&folder](std::string file, const std::function<void(std::string &)> &change) {
        change(file);
        folder.put("header.bmp", file);
        const OwnLook look = folder.read();
        CHECK_EQUAL(look.header.empty(), !look.problem.empty());
        return look.problem;
    };
    CHECK_EQUAL(problem(good, [](std::string &) {}), "");
    CHECK_EQUAL(problem(good, [](std::string &file) { file = ""; }), "header.bmp is not a BMP picture");
    CHECK_EQUAL(problem(good, [](std::string &file) { file[0] = 'P'; }), "header.bmp is not a BMP picture");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 18, int32_t{800}); }), "header.bmp has to be 806 by 218 pixels, not 800 by 218");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 22, INT32_MIN); }), "header.bmp has to be 806 by 218 pixels, not 806 by 2147483648");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 28, uint16_t{32}); }), "header.bmp has to be saved with 24 bits or 256 colors, not compressed");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 30, uint32_t{1}); }), "header.bmp has to be saved with 24 bits or 256 colors, not compressed");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 14, uint32_t{12}); }), "header.bmp is a kind of BMP that is not known here");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 14, UINT32_MAX); }), "header.bmp is a kind of BMP that is not known here");
    CHECK_EQUAL(problem(good, [](std::string &file) { file.pop_back(); }), "header.bmp is damaged");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 10, uint32_t{10}); }), "header.bmp is damaged");
    CHECK_EQUAL(problem(good, [](std::string &file) { set(file, 10, UINT32_MAX); }), "header.bmp is damaged");
    CHECK_EQUAL(problem(good, [](std::string &file) { file.resize(0x100001); }), "header.bmp is too large");
    const std::string numbered = bmp(8, [](int32_t x, int32_t) { return static_cast<uint32_t>(x & 15); });
    CHECK_EQUAL(problem(numbered, [](std::string &file) { set(file, 46, uint32_t{16}); }), "");
    CHECK_EQUAL(problem(numbered, [](std::string &file) { set(file, 46, uint32_t{15}); }), "header.bmp is damaged");
    CHECK_EQUAL(problem(numbered, [](std::string &file) { set(file, 46, uint32_t{257}); }), "header.bmp is damaged");
}

/* Nothing in it repeats, which is the worst that can come. */
TEST(aHeaderWithoutRoomGetsFewerColors) {
    const Folder folder;
    for (const int bits : {24, 8}) {
        folder.put("header.bmp", bmp(bits, [bits](int32_t x, int32_t y) {
                       const uint32_t mixed = (static_cast<uint32_t>((y * 806) + x) * 2654435761U) ^ (static_cast<uint32_t>(x * y) * 40503U);
                       return bits == 8 ? mixed >> 24U : mixed >> 8U;
                   }));
        const size_t whole = folder.read().header.size();
        const OwnLook smaller = folder.read(whole * 7 / 10);
        CHECK(!smaller.header.empty() && smaller.header.size() <= whole * 7 / 10);
        CHECK(smaller.problem.empty());
        const OwnLook none = folder.read(900);
        CHECK(none.header.empty());
        CHECK_EQUAL(none.problem, "header.bmp has no room in the game");
    }
}

TEST(aWrongFileDoesNotTakeTheOtherWithIt) {
    const Folder folder;
    folder.put("themes.txt", "[A]\nleft=#000000\nright=#000000\n");
    folder.put("header.bmp", "a picture");
    CHECK_EQUAL(folder.read().themes.size(), 1U);
    folder.put("themes.txt", "?");
    folder.put("header.bmp", bmp(8, [](int32_t, int32_t) { return 0U; }));
    CHECK(!folder.read().header.empty());
}

TEST(onlyReadsFiles) {
    const Folder folder;
    fs::create_directories(folder.path + "/themes.txt");
    CHECK_EQUAL(folder.read().problem, "themes.txt is not a file");
    fs::remove(folder.path + "/themes.txt");
    CHECK_EQUAL(mkfifo((folder.path + "/themes.txt").c_str(), 0600), 0); /* would never answer */
    CHECK_EQUAL(folder.read().problem, "themes.txt is not a file");
    fs::remove(folder.path + "/themes.txt");
    folder.put("other", "[A]\nleft=#000000\nright=#000000\n");
    fs::create_symlink(folder.path + "/other", folder.path + "/themes.txt");
    CHECK_EQUAL(folder.read().problem, "themes.txt cannot be opened");
}
