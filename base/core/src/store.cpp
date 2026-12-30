#include "core/store.hpp"

#include "core/controls.hpp"
#include "core/shared.hpp"
#include "ol/feature.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

/* A part of the file. */
struct Span {
    const char *text;
    size_t length;

    static constexpr bool isBlank(char character) { return character == ' ' || character == '\t' || character == '\r'; }

    [[nodiscard]] Span trimmed() const {
        Span span = *this;
        while (span.length > 0 && isBlank(span.text[0])) {
            span.text++;
            span.length--;
        }
        while (span.length > 0 && isBlank(span.text[span.length - 1])) {
            span.length--;
        }
        return span;
    }

    /* The part up to a character, or all of it. */
    [[nodiscard]] Span until(char character) const {
        size_t end = 0;
        while (end < length && text[end] != character) {
            end++;
        }
        return {.text = text, .length = end};
    }

    /* What is left after a part and the character behind it. */
    [[nodiscard]] Span after(const Span &part) const {
        const size_t start = part.length + 1;
        return start < length ? Span{.text = text + start, .length = length - start} : Span{.text = text, .length = 0};
    }
};

constexpr int32_t mostInLine = 8192;

uint64_t savedHash; /* of the settings as last loaded or saved */

/* FNV-1a, which goes on from the hash of the text before. */
uint64_t hashOfText(const char *text, size_t length, uint64_t hash) {
    for (size_t i = 0; i < length; i++) {
        hash = (hash ^ static_cast<uint8_t>(text[i])) * 0x100000001b3;
    }
    return hash;
}

/* Calls `visit` for the settings of the base and all features, until it returns false. */
template <typename Visit> void eachSetting(Visit visit) {
    for (const Setting &setting : baseSettings) {
        if (!visit(setting)) {
            return;
        }
    }
    for (const Feature *feature : menuDefinition.features) {
        for (const Setting &setting : feature->settings) {
            if (!visit(setting)) {
                return;
            }
        }
    }
}

const Setting *findSetting(const Span &key) {
    const Setting *found = nullptr;
    eachSetting([&](const Setting &setting) {
        if (textLength(setting.key()) == key.length && sameBytes(setting.key(), key.text, key.length)) {
            found = &setting;
        }
        return !found;
    });
    return found;
}

void writeLine(const Setting &setting, TextWriter &out) {
    out.append(setting.key(), '=');
    setting.write(out);
    out.append('\n');
}

char lineRoom[mostInLine];

/* Calls `visit` with the line of each setting and its length. One at a time, as there is no room for a second copy of the
 * file. */
template <typename Visit> void eachLine(Visit visit) {
    eachSetting([&visit](const Setting &setting) {
        TextWriter writer(lineRoom);
        writeLine(setting, writer);
        visit(lineRoom, writer.length());
        return true;
    });
}

uint64_t hashOfSettings() {
    uint64_t hash = 0xcbf29ce484222325;
    eachLine([&hash](const char *line, size_t length) { hash = hashOfText(line, length, hash); });
    return hash;
}

void readLine(const Span &line) {
    const Span key = line.until('=');
    if (line.length == 0 || line.text[0] == '#' || key.length == line.length) {
        return;
    }
    const Span value = line.after(key).trimmed();
    if (const Setting *setting = findSetting(key.trimmed())) {
        setting->read(value.text, value.length);
    }
}

void readAll(Span text) {
    while (text.length > 0) {
        const Span line = text.until('\n');
        readLine(line.trimmed());
        text = text.after(line);
    }
}

void checkKeys() {
    eachSetting([](const Setting &setting) {
        if (findSetting({.text = setting.key(), .length = textLength(setting.key())}) != &setting) {
            char line[96];
            TextWriter(line).append("[ol] two settings are called ", setting.key());
            log(line);
        }
        return true;
    });
}

constexpr char noColorText[] = "none";

/* Only #RRGGBB and the text for no color. */
bool readColor(const Span &text, uint32_t &out) {
    constexpr size_t length = 7;
    if (text.length + 1 == sizeof noColorText && sameBytes(text.text, noColorText, text.length)) {
        out = noColor;
        return true;
    }
    if (text.length != length || text.text[0] != '#') {
        return false;
    }
    uint32_t color = 0;
    for (size_t i = 1; i < length; i++) {
        const char digit = text.text[i];
        const bool isLetter = (digit >= 'A' && digit <= 'F') || (digit >= 'a' && digit <= 'f');
        if (!isLetter && (digit < '0' || digit > '9')) {
            return false;
        }
        const uint32_t value = static_cast<uint8_t>(digit) & 0xFU; /* a letter has 1 to 6 there */
        color = (color << 4U) | (isLetter ? value + 9 : value);
    }
    out = color;
    return true;
}

/* Numbers are written as 6 of these characters each, without anything in between. */
constexpr char digits[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_";
constexpr int32_t digitsOfNumber = 6;
constexpr uint32_t bitsOfDigit = 6;

void writeNumber(TextWriter &out, uint32_t number) {
    for (int32_t digit = digitsOfNumber - 1; digit >= 0; digit--) {
        out.append(digits[(number >> (static_cast<uint32_t>(digit) * bitsOfDigit)) & 0x3fU]);
    }
}

/* False when they are not all digits. */
bool readNumber(const char *text, uint32_t &out) {
    out = 0;
    for (int32_t i = 0; i < digitsOfNumber; i++) {
        uint32_t digit = 0;
        while (digits[digit] != text[i]) {
            if (digits[digit++] == '\0') {
                return false;
            }
        }
        out = (out << bitsOfDigit) | digit;
    }
    return true;
}

/* Up to the first that is not a number. The rest becomes 0. */
void readNumbers(Span text, List<uint32_t> out) {
    for (uint32_t &number : out) {
        if (text.length < digitsOfNumber || !readNumber(text.text, number)) {
            number = 0;
            text.length = 0;
        } else {
            text = {.text = text.text + digitsOfNumber, .length = text.length - digitsOfNumber};
        }
    }
}

List<const uint32_t> withoutZerosAtEnd(List<const uint32_t> numbers) {
    while (numbers.size() > 0 && numbers[numbers.size() - 1] == 0) {
        numbers = {numbers.begin(), numbers.size() - 1};
    }
    return numbers;
}

void writeNumbers(TextWriter &out, List<const uint32_t> numbers) {
    for (const uint32_t number : withoutZerosAtEnd(numbers)) {
        writeNumber(out, number);
    }
}

/* How many numbers a text starts with, up to `most`. Those that are 0 at the end do not count. */
int32_t countNumbers(const Span &text, int32_t most) {
    int32_t size = 0;
    uint32_t number = 0;
    for (int32_t i = 0; i < most && text.length >= (static_cast<size_t>(i) + 1) * digitsOfNumber; i++) {
        if (!readNumber(text.text + (static_cast<size_t>(i) * digitsOfNumber), number)) {
            break;
        }
        size = number != 0 ? i + 1 : size;
    }
    return size;
}

} // namespace

static_assert(NumberLists::mostKept >= SharedBlock::settingsCapacity / digitsOfNumber);

int32_t NumberLists::startOf(int32_t list) const {
    int32_t start = 0;
    for (int32_t i = 0; i < list; i++) {
        start += sizes_[i];
    }
    return start;
}

List<const uint32_t> NumberLists::at(int32_t list) const {
    return {&room_[startOf(list)], sizes_[list]};
}

List<uint32_t> NumberLists::replace(int32_t list, int32_t size) const {
    const int32_t start = startOf(list);
    const int32_t rest = start + sizes_[list]; /* of the lists behind it */
    const int32_t used = startOf(sizes_.size());
    if (size < 0 || size > longest_ || used - sizes_[list] + size > room_.size()) {
        return {};
    }
    __builtin_memmove(room_.begin() + start + size, room_.begin() + rest, static_cast<size_t>(used - rest) * sizeof(uint32_t));
    sizes_[list] = static_cast<uint16_t>(size);
    const List<uint32_t> numbers(room_.begin() + start, size);
    for (uint32_t &number : numbers) {
        number = 0;
    }
    return numbers;
}

bool NumberLists::set(int32_t list, List<const uint32_t> numbers) const {
    const List<const uint32_t> used = withoutZerosAtEnd(numbers);
    const List<uint32_t> room = replace(list, used.size());
    for (int32_t i = 0; i < room.size(); i++) {
        room[i] = used[i];
    }
    return room.size() == used.size();
}

bool Setting::isFor(const void *value) const {
    switch (kind_) {
    case Kind::Toggle:
        return toggle_ == value;
    case Kind::Number:
        return number_.value == value;
    case Kind::Decimal:
        return decimal_.value == value;
    case Kind::Choice:
        return choice_.index == value;
    case Kind::Color:
        return color_ == value;
    case Kind::Numbers:
        return numbers_.first == value;
    case Kind::NumberList:
        return false; /* they move */
    case Kind::Text:
        return text_.first == value;
    }
    return false;
}

bool Setting::isNormal() const {
    switch (kind_) {
    case Kind::Toggle:
        return *toggle_ == (initial_ != 0);
    case Kind::Number:
        return *number_.value == number_.range->initial;
    case Kind::Decimal: {
        const float nearby = decimal_.range->step * 0.5F; /* steps add up to almost the same */
        const float away = *decimal_.value - decimal_.range->initial;
        return -nearby < away && away < nearby;
    }
    case Kind::Choice:
        return *choice_.index == initial_;
    case Kind::Color:
        return *color_ == noColor;
    case Kind::Numbers:
        for (int32_t i = 0; i < numbers_.size; i++) {
            if (numbers_.first[i] != 0) {
                return false;
            }
        }
        return true;
    case Kind::NumberList:
        return numberList_.lists->at(numberList_.index).size() == 0;
    case Kind::Text:
        return text_.first[0] == '\0';
    }
    return true;
}

void Setting::reset() const {
    switch (kind_) {
    case Kind::Toggle:
        *toggle_ = initial_ != 0;
        break;
    case Kind::Number:
        *number_.value = number_.range->initial;
        break;
    case Kind::Decimal:
        *decimal_.value = decimal_.range->initial;
        break;
    case Kind::Choice:
        *choice_.index = initial_;
        break;
    case Kind::Color:
        *color_ = noColor;
        break;
    case Kind::Numbers:
        readNumbers({.text = "", .length = 0}, {numbers_.first, numbers_.size});
        break;
    case Kind::NumberList:
        numberList_.lists->clear(numberList_.index);
        break;
    case Kind::Text:
        copyText(text_.first, text_.size, "", 0);
        break;
    }
}

void Setting::write(TextWriter &out) const {
    switch (kind_) {
    case Kind::Toggle:
        out.append(*toggle_ ? '1' : '0');
        break;
    case Kind::Number:
        out.append(*number_.value);
        break;
    case Kind::Decimal:
        out.appendFixed(*decimal_.value, 4);
        break;
    case Kind::Choice:
        out.append(*choice_.index);
        break;
    case Kind::Color:
        if (*color_ == noColor) {
            out.append(noColorText);
        } else {
            out.append(HexColor{*color_});
        }
        break;
    case Kind::Numbers:
        writeNumbers(out, {numbers_.first, numbers_.size});
        break;
    case Kind::NumberList:
        writeNumbers(out, numberList_.lists->at(numberList_.index));
        break;
    case Kind::Text:
        out.append(text_.first);
        break;
    }
}

void Setting::read(const char *text, size_t length) const {
    if (kind_ == Kind::Numbers) {
        readNumbers({.text = text, .length = length}, {numbers_.first, numbers_.size});
        return;
    }
    if (kind_ == Kind::NumberList) {
        const Span numbers = {.text = text, .length = length};
        readNumbers(numbers, numberList_.lists->replace(numberList_.index, countNumbers(numbers, numberList_.lists->longest())));
        return;
    }
    if (kind_ == Kind::Text) {
        copyText(text_.first, text_.size, text, length);
        return;
    }
    if (kind_ == Kind::Color) {
        readColor({.text = text, .length = length}, *color_);
        return;
    }
    if (kind_ == Kind::Decimal) {
        float number = 0.0F;
        if (parseFloat(text, length, number)) {
            *decimal_.value = clamp(number, decimal_.range->min, decimal_.range->max);
        }
        return;
    }
    int64_t number = 0;
    if (!parseInteger(text, length, number)) {
        return;
    }
    if (kind_ == Kind::Toggle) {
        *toggle_ = number != 0;
    } else if (kind_ == Kind::Number) {
        const auto &[value, range] = number_;
        *value = static_cast<int32_t>(clamp<int64_t>(number, range->min, range->max));
    } else if (number >= 0 && number < choice_.names.size()) {
        *choice_.index = static_cast<int32_t>(number);
    }
}

const Setting *settingFor(const void *value) {
    const Setting *found = nullptr;
    eachSetting([&](const Setting &setting) {
        if (setting.isFor(value)) {
            found = &setting;
        }
        return !found;
    });
    return found;
}

const Setting *settingFor(const Item &item) {
    switch (item.kind()) {
    case ItemKind::Number:
        return settingFor(item.number().value);
    case ItemKind::Decimal:
        return settingFor(item.decimal().value);
    case ItemKind::Choice:
        return settingFor(item.choice().index);
    default:
        return nullptr;
    }
}

void loadSettings(const char *text, size_t length) {
    eachSetting([](const Setting &setting) {
        setting.reset();
        return true;
    });
    checkKeys();
    if (text) {
        readAll({.text = text, .length = length});
    }
    savedHash = hashOfSettings();
}

bool haveSettingsChanged() {
    const uint64_t hash = hashOfSettings();
    const bool isChanged = hash != savedHash;
    savedHash = hash;
    return isChanged;
}

bool doSettingsFit() {
    size_t all = 0;
    eachLine([&all](const char * /*line*/, size_t length) { all += length; });
    return all + 1 < SharedBlock::settingsCapacity;
}

size_t writeSettings(TextWriter &out) {
    size_t length = 0;
    eachSetting([&](const Setting &setting) {
        writeLine(setting, out);
        if (out.isFull()) {
            log("[ol] too many settings, the last ones are not saved");
            return false;
        }
        length = out.length();
        return true;
    });
    return length;
}

} // namespace ol
