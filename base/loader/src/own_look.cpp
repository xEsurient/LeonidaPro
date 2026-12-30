#include "ol_loader/own_look.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <optional>
#include <string_view>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ol_loader/log.hpp"
#include "ol_loader/pack.hpp"

namespace ol::loader {

namespace {

constexpr int32_t width = OwnLook::headerWidth;
constexpr int32_t height = OwnLook::headerHeight;
constexpr size_t pixelCount = size_t{width} * height;

using Color = std::array<uint8_t, 3>; /* red, green, blue */

/* The whole of a file. Without a value there is none, or a `problem` with it. */
std::optional<std::string> readSmallFile(const std::string &path, size_t most, std::string &problem) {
    const int file = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (file < 0) {
        problem = errno == ENOENT ? "" : "cannot be opened";
        return std::nullopt;
    }
    struct stat about = {};
    std::string text;
    if (fstat(file, &about) != 0 || !S_ISREG(about.st_mode)) {
        problem = "is not a file";
    } else if (about.st_size < 0 || static_cast<uint64_t>(about.st_size) > most) {
        problem = "is too large";
    } else {
        text.resize(static_cast<size_t>(about.st_size));
        size_t done = 0;
        while (done < text.size()) {
            const ssize_t size = read(file, text.data() + done, text.size() - done);
            if (size <= 0) {
                problem = "cannot be read";
                break;
            }
            done += static_cast<size_t>(size);
        }
    }
    close(file);
    return problem.empty() ? std::optional(text) : std::nullopt;
}

/* --- Themes ---------------------------------------------------------------------------------- */

std::string_view trimmed(std::string_view text) {
    constexpr std::string_view spaces = " \t\r";
    const size_t start = text.find_first_not_of(spaces);
    return start == std::string_view::npos ? "" : text.substr(start, text.find_last_not_of(spaces) - start + 1);
}

/* Nothing that means something in the game's texts. */
bool isNameGood(std::string_view name) {
    constexpr std::string_view signs = " -_.'!+";
    return !name.empty() && name.size() < sizeof OwnTheme::name && std::ranges::all_of(name, [&](char letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') ||
               signs.find(letter) != std::string_view::npos;
    });
}

/* From #RRGGBB. */
std::optional<uint32_t> colorFrom(std::string_view text) {
    constexpr size_t length = 7;
    if (text.size() != length || text[0] != '#') {
        return std::nullopt;
    }
    uint32_t color = 0;
    for (const char digit : text.substr(1)) {
        const bool isNumber = digit >= '0' && digit <= '9';
        const char small = static_cast<char>(digit | 0x20);
        if (!isNumber && (small < 'a' || small > 'f')) {
            return std::nullopt;
        }
        color = (color << 4U) | static_cast<uint32_t>(isNumber ? digit - '0' : small - 'a' + 10);
    }
    return color;
}

class ThemeReader {
  public:
    /* Returns what is wrong, or nullptr. */
    const char *readLine(std::string_view line) {
        line = trimmed(line);
        if (line.empty() || line[0] == ';') {
            return nullptr;
        }
        if (line[0] == '[') {
            return line.back() == ']' ? start(trimmed(line.substr(1, line.size() - 2))) : "] is missing";
        }
        const size_t sign = line.find('=');
        if (sign == std::string_view::npos || themes.empty()) {
            return themes.empty() ? "a [name] has to come first" : "= is missing";
        }
        const std::string_view key = trimmed(line.substr(0, sign));
        const auto place = std::ranges::find(keys, key);
        const std::optional<uint32_t> color = colorFrom(trimmed(line.substr(sign + 1)));
        if (place == keys.end()) {
            return "only left, right, background and text are known";
        }
        if (!color) {
            return "a color looks like #1E5BFF";
        }
        const auto index = static_cast<size_t>(place - keys.begin());
        OwnTheme &theme = themes.back();
        *std::array{&theme.left, &theme.right, &theme.background, &theme.text}[index] = *color;
        seen_ |= 1U << index;
        return nullptr;
    }

    /* The theme that ends here. */
    [[nodiscard]] const char *finish() const {
        constexpr uint32_t needed = 0b11;
        return themes.empty() || (seen_ & needed) == needed ? nullptr : "the theme before it needs left and right";
    }

    std::vector<OwnTheme> themes;

  private:
    static constexpr std::array<std::string_view, 4> keys = {"left", "right", "background", "text"};

    const char *start(std::string_view name) {
        if (const char *problem = finish()) {
            return problem;
        }
        if (themes.size() == size_t{mostOwnThemes}) {
            return "there are too many themes";
        }
        if (!isNameGood(name)) {
            return "the name is too long or has other signs than letters and digits";
        }
        const Accent usual;
        OwnTheme theme = {.name = {}, .left = 0, .right = 0, .background = usual.background, .text = usual.text};
        std::ranges::copy(name, theme.name);
        themes.push_back(theme);
        seen_ = 0;
        return nullptr;
    }

    uint32_t seen_ = 0;
};

std::vector<OwnTheme> themesFrom(std::string_view text, std::string &problem) {
    constexpr std::string_view mark = "\xEF\xBB\xBF"; /* that some editors put first */
    text.remove_prefix(text.starts_with(mark) ? mark.size() : 0);
    ThemeReader reader;
    for (int32_t line = 1; problem.empty(); line++) {
        const size_t end = text.find('\n');
        const char *wrong = reader.readLine(text.substr(0, end));
        const bool isLast = end == std::string_view::npos;
        if (!wrong && isLast) {
            wrong = reader.finish();
        }
        if (wrong) {
            problem = "line " + std::to_string(line) + ": " + wrong;
        } else if (isLast) {
            return reader.themes;
        }
        text.remove_prefix(isLast ? text.size() : end + 1);
    }
    return {};
}

/* --- Header ---------------------------------------------------------------------------------- */

/* A picture with 256 colors. */
struct Colored {
    std::array<Color, Picture::colors> colors = {};
    std::vector<uint8_t> numbers = std::vector<uint8_t>(pixelCount);
};

/* Colors that are almost the same, together. */
struct Shade {
    std::array<uint64_t, 3> sum = {};
    uint64_t count = 0;

    [[nodiscard]] double part(size_t i) const { return static_cast<double>(sum[i]) / static_cast<double>(count); }
};

/* Some shades next to each other in a list, and how much they differ. */
struct Group {
    size_t start;
    size_t end;
    std::array<double, 3> middle = {};
    double spread = 0.0;
    size_t axis = 0;

    Group(const std::vector<uint32_t> &order, const std::vector<Shade> &shades, size_t first, size_t last) : start(first), end(last) {
        double weight = 0.0;
        for (size_t i = start; i < end; i++) {
            const Shade &shade = shades[order[i]];
            weight += static_cast<double>(shade.count);
            for (size_t part = 0; part < 3; part++) {
                middle[part] += static_cast<double>(shade.sum[part]);
            }
        }
        for (double &part : middle) {
            part /= weight;
        }
        for (size_t part = 0; part < 3; part++) {
            double sum = 0.0;
            for (size_t i = start; i < end; i++) {
                const Shade &shade = shades[order[i]];
                const double away = shade.part(part) - middle[part];
                sum += away * away * static_cast<double>(shade.count);
            }
            if (sum > spread) {
                spread = sum;
                axis = part;
            }
        }
    }
};

/* Chooses the colors: always splits the group that differs most, at its middle, as embed_images.py does. */
Colored reduced(const std::vector<Color> &pixels, size_t colorCount) {
    constexpr size_t shadeCount = 1U << 18U; /* 6 bits of each part */
    const auto shadeOf = [](const Color &color) {
        return (uint32_t{color[0]} >> 2U << 12U) | (uint32_t{color[1]} >> 2U << 6U) | (uint32_t{color[2]} >> 2U);
    };
    std::vector<Shade> shades(shadeCount);
    for (const Color &color : pixels) {
        Shade &shade = shades[shadeOf(color)];
        shade.count++;
        for (size_t i = 0; i < color.size(); i++) {
            shade.sum[i] += color[i];
        }
    }
    std::vector<uint32_t> order;
    for (uint32_t i = 0; i < shadeCount; i++) {
        if (shades[i].count != 0) {
            order.push_back(i);
        }
    }
    std::vector<Group> groups = {Group(order, shades, 0, order.size())};
    while (groups.size() < colorCount) {
        const auto widest = std::ranges::max_element(groups, {}, &Group::spread);
        const Group group = *widest;
        const auto begin = order.begin() + static_cast<ptrdiff_t>(group.start);
        const auto end = order.begin() + static_cast<ptrdiff_t>(group.end);
        const auto split = std::partition(begin, end, [&](uint32_t i) { return shades[i].part(group.axis) <= group.middle[group.axis]; });
        if (group.spread == 0.0 || split == begin || split == end) {
            break;
        }
        const auto middle = static_cast<size_t>(split - order.begin());
        *widest = Group(order, shades, group.start, middle);
        groups.push_back(Group(order, shades, middle, group.end));
    }
    Colored picture;
    std::vector<uint8_t> numberOf(shadeCount);
    for (size_t number = 0; number < groups.size(); number++) {
        std::ranges::transform(groups[number].middle, picture.colors[number].begin(), [](double part) { return static_cast<uint8_t>(part + 0.5); });
        for (size_t i = groups[number].start; i < groups[number].end; i++) {
            numberOf[order[i]] = static_cast<uint8_t>(number);
        }
    }
    std::ranges::transform(pixels, picture.numbers.begin(), [&](const Color &color) { return numberOf[shadeOf(color)]; });
    return picture;
}

template <typename T> T numberAt(std::string_view file, size_t place) {
    T number;
    std::memcpy(&number, file.data() + place, sizeof number);
    return number;
}

/* From a BMP file with 256 colors or 24 bits, not compressed. */
std::optional<Colored> pictureFrom(std::string_view file, size_t mostColors, std::string &problem) {
    constexpr size_t fileHeader = 14;
    constexpr uint32_t smallestHeader = 40;
    constexpr uint32_t largestHeader = 124;
    if (file.size() < fileHeader + smallestHeader || !file.starts_with("BM")) {
        problem = "is not a BMP picture";
        return std::nullopt;
    }
    const auto start = numberAt<uint32_t>(file, 10);
    const auto header = numberAt<uint32_t>(file, 14);
    const auto columns = numberAt<int32_t>(file, 18);
    const auto rows = numberAt<int32_t>(file, 22); /* less than 0 when the top one is first */
    const auto bits = numberAt<uint16_t>(file, 28);
    if (header < smallestHeader || header > largestHeader || numberAt<uint16_t>(file, 26) != 1) {
        problem = "is a kind of BMP that is not known here";
        return std::nullopt;
    }
    if (columns != width || (rows != height && rows != -height)) {
        problem = "has to be " + std::to_string(width) + " by " + std::to_string(height) + " pixels, not " + std::to_string(columns) + " by " +
                  std::to_string(rows < 0 ? -int64_t{rows} : int64_t{rows});
        return std::nullopt;
    }
    constexpr uint16_t numbered = 8;
    constexpr uint16_t full = 24;
    if ((bits != numbered && bits != full) || numberAt<uint32_t>(file, 30) != 0) {
        problem = "has to be saved with 24 bits or 256 colors, not compressed";
        return std::nullopt;
    }
    constexpr uint32_t colorSize = 4;
    const auto told = numberAt<uint32_t>(file, 46);
    const uint32_t colorCount = bits == numbered ? (told == 0 ? uint32_t{Picture::colors} : told) : 0;
    const size_t line = ((size_t{width} * bits / 8) + 3) / 4 * 4;
    if (colorCount > Picture::colors || start < fileHeader + header + (size_t{colorCount} * colorSize) || start > file.size() ||
        file.size() - start < line * height) {
        problem = "is damaged";
        return std::nullopt;
    }
    const auto colorAt = [file](size_t place) { /* blue comes first */
        const auto part = [&](size_t i) { return static_cast<uint8_t>(file[place + i]); };
        return Color{part(2), part(1), part(0)};
    };
    const auto lineOf = [&](size_t y) { return start + (line * (rows < 0 ? y : height - 1 - y)); };
    if (bits == full) {
        std::vector<Color> pixels;
        pixels.reserve(pixelCount);
        for (size_t y = 0; y < size_t{height}; y++) {
            for (size_t x = 0; x < size_t{width}; x++) {
                pixels.push_back(colorAt(lineOf(y) + (x * 3)));
            }
        }
        return reduced(pixels, mostColors);
    }
    Colored picture;
    for (uint32_t i = 0; i < colorCount; i++) {
        picture.colors[i] = colorAt(fileHeader + header + (size_t{i} * colorSize));
    }
    for (size_t y = 0; y < size_t{height}; y++) {
        std::memcpy(&picture.numbers[y * width], file.data() + lineOf(y), width);
    }
    if (std::ranges::any_of(picture.numbers, [&](uint8_t number) { return number >= colorCount; })) {
        problem = "is damaged";
        return std::nullopt;
    }
    if (mostColors < colorCount) {
        std::vector<Color> pixels(pixelCount);
        std::ranges::transform(picture.numbers, pixels.begin(), [&](uint8_t number) { return picture.colors[number]; });
        return reduced(pixels, mostColors);
    }
    return picture;
}

/* As the core reads it. */
std::vector<uint8_t> dataOf(const Colored &picture) {
    std::vector<uint8_t> data;
    for (const Color &color : picture.colors) {
        data.insert(data.end(), color.begin(), color.end());
    }
    const std::vector<uint8_t> numbers = packed(picture.numbers);
    data.insert(data.end(), numbers.begin(), numbers.end());
    return data;
}

} // namespace

OwnLook readOwnLook(const std::string &folder, size_t mostInHeader) {
    constexpr size_t mostText = 4096;
    constexpr size_t mostPicture = 0x100000;
    OwnLook look;
    const auto leaveOut = [&look](const char *name, const std::string &problem) {
        if (!problem.empty()) {
            look.problem = std::string(name) + " " + problem;
            log("own look: ", look.problem, "; it is left out");
        }
    };
    std::string problem;
    if (const std::optional<std::string> text = readSmallFile(folder + "/themes.txt", mostText, problem)) {
        look.themes = themesFrom(*text, problem);
    }
    leaveOut("themes.txt", problem);
    problem.clear();
    if (const std::optional<std::string> file = readSmallFile(folder + "/header.bmp", mostPicture, problem)) {
        constexpr size_t fewestColors = 16;
        size_t colors = Picture::colors;
        std::optional<Colored> picture = pictureFrom(*file, colors, problem);
        while (picture) { /* with fewer colors it gets smaller */
            look.header = dataOf(*picture);
            if (look.header.size() <= mostInHeader) {
                break;
            }
            if (colors == fewestColors) {
                look.header.clear();
                problem = "has no room in the game";
                break;
            }
            colors /= 2;
            log("own look: the header takes ", static_cast<int32_t>(look.header.size()), " bytes, so it gets at most ",
                static_cast<int32_t>(colors), " colors");
            picture = pictureFrom(*file, colors, problem);
        }
    }
    leaveOut("header.bmp", problem);
    if (!look.themes.empty() || !look.header.empty()) {
        log("own look: ", static_cast<int32_t>(look.themes.size()), " themes, header ", look.header.empty() ? std::string("no") : std::to_string(look.header.size()) + " bytes");
    }
    return look;
}

} // namespace ol::loader
