#include "ol_loader/json.hpp"

#include <algorithm>

namespace ol::loader {

void JsonReader::skipBlanks() {
    while (at_ < text_.size() && std::string_view(" \t\r\n").find(text_[at_]) != std::string_view::npos) {
        at_++;
    }
}

bool JsonReader::isNext(char letter) {
    skipBlanks();
    return !hasFailed_ && at_ < text_.size() && text_[at_] == letter;
}

bool JsonReader::take(char letter) {
    if (!isNext(letter)) {
        return fail();
    }
    at_++;
    return true;
}

bool JsonReader::word(std::string_view text) {
    skipBlanks();
    if (hasFailed_ || !text_.substr(at_).starts_with(text)) {
        return false;
    }
    at_ += text.size();
    return true;
}

std::optional<std::string> JsonReader::string() {
    constexpr std::string_view names = "\"\\/bfnrt";
    constexpr std::string_view meant = "\"\\/\b\f\n\r\t";
    const auto isHex = [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    };
    if (!take('"')) {
        return std::nullopt;
    }
    std::string out;
    while (at_ < text_.size()) {
        const char letter = text_[at_++];
        if (letter == '"') {
            return out;
        }
        if (static_cast<uint8_t>(letter) < ' ') {
            break;
        }
        if (letter != '\\') {
            out += letter;
            continue;
        }
        const std::string_view rest = text_.substr(at_);
        if (rest.size() >= 5 && rest[0] == 'u' && std::ranges::all_of(rest.substr(1, 4), isHex)) {
            out += '?';
            at_ += 5;
            continue;
        }
        const size_t name = rest.empty() ? std::string_view::npos : names.find(rest[0]);
        if (name == std::string_view::npos) {
            break;
        }
        out += meant[name];
        at_++;
    }
    fail();
    return std::nullopt;
}

std::optional<bool> JsonReader::boolean() {
    if (word("true")) {
        return true;
    }
    if (word("false")) {
        return false;
    }
    fail();
    return std::nullopt;
}

std::optional<int32_t> JsonReader::integer() {
    constexpr int32_t mostDigits = 9;
    skipBlanks();
    int32_t number = 0;
    int32_t digits = 0;
    for (; !hasFailed_ && at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9' && digits < mostDigits;
         at_++, digits++) {
        number = (number * 10) + (text_[at_] - '0');
    }
    const bool isMore =
        at_ < text_.size() && std::string_view("0123456789.eE").find(text_[at_]) != std::string_view::npos;
    if (digits == 0 || isMore) {
        fail();
        return std::nullopt;
    }
    return number;
}

bool JsonReader::skip() {
    skipBlanks();
    if (hasFailed_ || at_ >= text_.size()) {
        return fail();
    }
    switch (text_[at_]) {
    case '{':
        return object([this](std::string_view /*key*/) { skip(); });
    case '[':
        return array([this] { skip(); });
    case '"':
        return string().has_value();
    default:
        break;
    }
    if (word("true") || word("false") || word("null")) {
        return true;
    }
    const size_t start = at_;
    while (at_ < text_.size() && std::string_view("0123456789+-.eE").find(text_[at_]) != std::string_view::npos) {
        at_++;
    }
    return at_ > start || fail();
}

bool JsonReader::isDone() {
    skipBlanks();
    return !hasFailed_ && at_ == text_.size();
}

} // namespace ol::loader
