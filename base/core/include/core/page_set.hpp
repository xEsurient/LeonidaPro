#pragma once

#include "ol/menu.hpp"

namespace ol {

/* The pages that a search was on. */
template <int32_t most> class PageSet {
  public:
    /* Returns false when it has the page already, or no room for it. */
    bool add(const Page &page) {
        for (int32_t i = 0; i < size_; i++) {
            if (pages_[i] == &page) {
                return false;
            }
        }
        if (size_ == most) {
            return false;
        }
        pages_[size_++] = &page;
        return true;
    }

    void clear() { size_ = 0; }

    /* Forgets those with an `opened` function, which can have other rows the next time. */
    void forgetOpened() {
        int32_t kept = 0;
        for (int32_t i = 0; i < size_; i++) {
            if (!pages_[i]->opened) {
                pages_[kept++] = pages_[i];
            }
        }
        size_ = kept;
    }

  private:
    const Page *pages_[most] = {};
    int32_t size_ = 0;
};

} // namespace ol
