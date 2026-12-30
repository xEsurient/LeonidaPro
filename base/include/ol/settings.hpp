#pragma once

#include "ol/types.hpp"

/*
 * Values that are kept in settings.ini. List them in a table and give it to the feature:
 *
 *     const Setting settings[] = {
 *         {"god_mode", godMode, false},
 *         {"run_speed", runSpeed, runSpeedRange},
 *         {"weather", weather, weatherNames, 0},
 *         {"paint", paintColor},
 *         {"favourites", favourites},
 *         {"name", name},
 *     };
 *
 * They get their initial value, then the saved one, before the feature's `init` runs. A saved value
 * out of range is brought back into it. Changes are saved when the menu closes.
 *
 * All features share one file, so keys must be unique.
 */

namespace ol {

class TextWriter;

/* Many lists of numbers that share one room. Each takes as much of it as it has numbers, without the zeros at its end, so
 * a few long ones or many short ones fit. All of them always fit in settings.ini at the same time when the room has
 * `mostKept` numbers. */
class NumberLists {
  public:
    static constexpr int32_t mostKept = 27'306; /* the file has no room for more */

    /* `sizes` has one element for each list, all 0 at first. */
    constexpr NumberLists(List<uint32_t> room, List<uint16_t> sizes, int32_t longest)
        : room_(room), sizes_(sizes), longest_(longest) {}

    /* Do not keep it: the numbers move when another list changes. */
    [[nodiscard]] List<const uint32_t> at(int32_t list) const;

    /* Makes room for a list with this many numbers in place of the one there. They are 0 at first. Nothing changes when
     * there is no room, and the result is empty then. */
    [[nodiscard]] List<uint32_t> replace(int32_t list, int32_t size) const;

    /* Returns false when there is no room. All stays as it was then. The numbers may not be from one of these lists. */
    [[nodiscard]] bool set(int32_t list, List<const uint32_t> numbers) const;

    void clear(int32_t list) const { static_cast<void>(replace(list, 0)); }

    [[nodiscard]] constexpr int32_t longest() const { return longest_; }

  private:
    [[nodiscard]] int32_t startOf(int32_t list) const;

    List<uint32_t> room_;
    List<uint16_t> sizes_;
    int32_t longest_;
};

class Setting {
  public:
    constexpr Setting(const char *key, bool &value, bool initial)
        : key_(key), kind_(Kind::Toggle), initial_(initial ? 1 : 0), toggle_(&value) {}

    constexpr Setting(const char *key, int32_t &value, const IntRange &range)
        : key_(key), kind_(Kind::Number), number_{.value = &value, .range = &range} {}

    constexpr Setting(const char *key, float &value, const FloatRange &range)
        : key_(key), kind_(Kind::Decimal), decimal_{.value = &value, .range = &range} {}

    constexpr Setting(const char *key, int32_t &index, Names names, int32_t initial)
        : key_(key), kind_(Kind::Choice), initial_(initial), choice_{.index = &index, .names = names} {}

    /* A color, which is noColor at first. */
    constexpr Setting(const char *key, uint32_t &color) : key_(key), kind_(Kind::Color), color_(&color) {}

    /* An array of ids or other numbers, all 0 at first. The zeros at its end are not written to the file. */
    constexpr Setting(const char *key, List<uint32_t> numbers)
        : key_(key), kind_(Kind::Numbers), numbers_{.first = numbers.begin(), .size = numbers.size()} {}

    /* One of several lists of numbers. In the file it looks the same as an array. */
    constexpr Setting(const char *key, const NumberLists &lists, int32_t list)
        : key_(key), kind_(Kind::NumberList), numberList_{.lists = &lists, .index = list} {}

    /* A text in an array, which is empty at first. Spaces at its ends are not kept. */
    template <size_t size>
    constexpr Setting(const char *key, char (&text)[size])
        : key_(key), kind_(Kind::Text), text_{.first = text, .size = size} {}

    [[nodiscard]] constexpr const char *key() const { return key_; }

    /* What a toggle turns on and off, or nullptr for the other kinds. */
    [[nodiscard]] constexpr bool *toggle() const { return kind_ == Kind::Toggle ? toggle_ : nullptr; }

    /* Whether it is a toggle that is on until the user changes it. */
    [[nodiscard]] constexpr bool isOnAtFirst() const { return kind_ == Kind::Toggle && initial_ != 0; }

    /* Whether it keeps this variable. */
    [[nodiscard]] bool isFor(const void *value) const;

    /* Whether it has the value that `reset` gives it. */
    [[nodiscard]] bool isNormal() const;

    void reset() const;

    /* As text in the file. A text that is not a value changes nothing. */
    void write(TextWriter &out) const;
    void read(const char *text, size_t length) const;

  private:
    enum class Kind : uint8_t { Toggle, Number, Decimal, Choice, Color, Numbers, NumberList, Text };

    const char *key_;
    Kind kind_;
    int32_t initial_ = 0; /* of a toggle or choice; the others have it in their range */
    union {
        bool *toggle_ = nullptr;
        struct {
            int32_t *value;
            const IntRange *range;
        } number_;
        struct {
            float *value;
            const FloatRange *range;
        } decimal_;
        struct {
            int32_t *index;
            Names names;
        } choice_;
        uint32_t *color_;
        struct {
            uint32_t *first;
            int32_t size;
        } numbers_;
        struct {
            const NumberLists *lists;
            int32_t index;
        } numberList_;
        struct {
            char *first;
            size_t size;
        } text_;
    };
};

/* Whether the file has room for all settings as they are now. Ask after keeping something large, and undo it if not:
 * what does not fit is lost at the next start. */
bool doSettingsFit();

} // namespace ol
