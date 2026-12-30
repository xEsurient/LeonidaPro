#pragma once

#include "common/numbered_keys.hpp"
#include "common/second_press.hpp"

#include "ol/ol.hpp"

/* Places that keep something as numbers under a name, such as outfits. A place is empty when its first number is 0. The
 * numbers and names are arrays of the page, which also has them in its settings. */
class NamedSlots {
  public:
    static constexpr int32_t nameSize = 64;

    using Name = char[nameSize];

    /* `noun` is what one is called, such as "outfit". `changed` writes the rows of the page again. */
    template <int32_t most, int32_t size>
    constexpr NamedSlots(const char *noun, uint32_t (&numbers)[most][size], Name (&names)[most], void (*changed)())
        : noun_(noun), numbers_(numbers[0]), size_(size), names_(names), changed_(changed) {}

    [[nodiscard]] bool isEmpty(int32_t slot) const { return numbers_[slot * size_] == 0; }

    /* As they are, for reading. */
    [[nodiscard]] ol::List<const uint32_t> at(int32_t slot) const { return {numbers_ + (slot * size_), size_}; }

    [[nodiscard]] const char *nameOf(int32_t slot) const {
        return names_[slot][0] != '\0' ? names_[slot] : "Without a name";
    }

    /* Puts these numbers there. When the settings have no room for them, it says so, leaves the old ones and returns
     * false. An empty place gets a name with this number. */
    bool keep(int32_t slot, ol::List<const uint32_t> numbers, int32_t number);

    /* Opens the keyboard, or says that it cannot open. */
    void askName(int32_t slot);

    /* The first press asks, by name. One for another place, or for something else, is a first one again. */
    bool confirms(int32_t slot, const char *what);

    void clear(int32_t slot);

  private:
    static void takeName(const char *text);
    static inline const NamedSlots *typing_; /* whose name the keyboard is open for */
    static inline int32_t typedSlot_;

    const char *noun_;
    uint32_t *numbers_;
    int32_t size_;
    Name *names_;
    void (*changed_)();

    SecondPress press_;
    int32_t asked_ = -1;
    const char *askedWhat_ = nullptr;
};
