#include "common/named_slots.hpp"

using namespace ol;

bool NamedSlots::keep(int32_t slot, List<const uint32_t> numbers, int32_t number) {
    const List<uint32_t> kept(numbers_ + (slot * size_), size_);
    static uint32_t before[1024];
    if (numbers.size() > size_ || size_ > count(before)) {
        return false;
    }
    const bool isNew = isEmpty(slot);
    for (int32_t i = 0; i < size_; i++) {
        before[i] = kept[i];
        kept[i] = i < numbers.size() ? numbers[i] : 0;
    }
    if (!doSettingsFit()) {
        for (int32_t i = 0; i < size_; i++) {
            kept[i] = before[i];
        }
        showHelp(settingsAreFull);
        return false;
    }
    if (isNew) {
        TextWriter name(names_[slot], nameSize);
        char *const first = names_[slot];
        name.append(noun_, ' ', number);
        first[0] = static_cast<char>(first[0] - 'a' + 'A');
    }
    changed_();
    return true;
}

void NamedSlots::takeName(const char *text) {
    while (*text == ' ') {
        text++; /* the settings do not keep spaces at the ends */
    }
    if (typing_ != nullptr && !typing_->isEmpty(typedSlot_) && *text != '\0') {
        copyText(typing_->names_[typedSlot_], text);
        typing_->changed_();
    }
}

void NamedSlots::askName(int32_t slot) {
    typing_ = this;
    typedSlot_ = slot;
    char title[48];
    TextWriter(title).append("Name of the ", noun_);
    if (!typeText(title, names_[slot], takeName)) {
        showHelp("The keyboard cannot open now.");
    }
}

bool NamedSlots::confirms(int32_t slot, const char *what) {
    if (asked_ != slot || askedWhat_ != what) {
        asked_ = slot;
        askedWhat_ = what;
        press_ = {};
    }
    char text[160];
    TextWriter(text).append("Press again to ", what, " ", names_[slot], ".");
    return press_.confirms(text);
}

void NamedSlots::clear(int32_t slot) {
    for (int32_t i = 0; i < size_; i++) {
        numbers_[(slot * size_) + i] = 0;
    }
    names_[slot][0] = '\0';
    changed_();
}
