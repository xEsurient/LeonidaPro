#pragma once

#include "fake_gfx.hpp"

/* Widths of texts as in the menu font of the game. While it records, a test can write down what was drawn: see
 * menu/tests/test_design.cpp. */

namespace ol::test {

/* For the letters from the space on, at a size of 1. Measured in Barlow Condensed SemiBold, which is close to that font. */
inline constexpr double letterWidths[] = {
    0.1881, 0.2530, 0.2878, 0.5700, 0.4083, 0.7262, 0.5465, 0.1430, 0.2624, 0.2624, 0.3396, 0.4130, 0.1872,
    0.3057, 0.1985, 0.3631, 0.4233, 0.2577, 0.3998, 0.4007, 0.4318, 0.4026, 0.4035, 0.3687, 0.4083, 0.3979,
    0.2371, 0.2051, 0.4130, 0.4130, 0.4130, 0.3885, 0.7140, 0.4289, 0.4346, 0.4299, 0.4440, 0.4092, 0.3904,
    0.4346, 0.4487, 0.2107, 0.4167, 0.4487, 0.3904, 0.5061, 0.4769, 0.4393, 0.4299, 0.4280, 0.4337, 0.4083,
    0.4252, 0.4496, 0.4431, 0.6255, 0.4327, 0.4289, 0.3819, 0.3104, 0.3631, 0.3104, 0.3885, 0.3810, 0.1938,
    0.4083, 0.4111, 0.3970, 0.4111, 0.4007, 0.2737, 0.4054, 0.4130, 0.2022, 0.1985, 0.4073, 0.1872, 0.6255,
    0.4130, 0.4064, 0.4148, 0.4148, 0.2944, 0.3744, 0.2653, 0.4120, 0.3904, 0.5569, 0.3923, 0.3791, 0.3462,
    0.3001, 0.1609, 0.3001, 0.4515
};

inline double realWidth(const std::string &text, int32_t size) {
    double width = 0.0;
    for (const char letter : text) {
        const int32_t place = letter - ' ';
        width += place >= 0 && place < static_cast<int32_t>(std::size(letterWidths)) ? letterWidths[place] : 0.5;
    }
    return width * size;
}

/* Records and measures while it exists. Make one before test::start. */
class RealTexts {
  public:
    explicit RealTexts(bool isRecording = false) {
        fakeGfx.isRecording = isRecording;
        fakeGfx.widthOf = realWidth;
    }
    ~RealTexts() {
        fakeGfx.isRecording = false;
        fakeGfx.widthOf = nullptr;
    }
    RealTexts(const RealTexts &) = delete;
    RealTexts &operator=(const RealTexts &) = delete;
};

} // namespace ol::test
