#pragma once

#include "ol/types.hpp"

/* The images the menu shows. GFx movies ask for them by URL, and the game passes every such request
 * through the ImageCreator hook, where createImage answers the menu's own ones. */

namespace ol {

namespace urls {

inline constexpr char blur[] = "img://0/1869375491"; /* the blurred scene */

} // namespace urls

/* A URL that ends with a number. */
class NumberedUrl {
  public:
    NumberedUrl(const char *start, int32_t number);

    [[nodiscard]] const char *text() const { return text_; }

  private:
    char text_[48];
};

/* A texture from the game's own icons. */
NumberedUrl iconUrl(uint32_t icon);

/* The header and the footer of a look, by its number from lookOf. */
NumberedUrl headerUrl(int32_t look);
NumberedUrl footerUrl(int32_t look);

/* Has the loader bring the pictures of a look, unless they are there. Returns whether they are. */
bool bringPictures(int32_t look);

/* A GFx image for one of the menu's own URLs, or nullptr. */
void *createImage(const void *creator, const void *args, const void *url);

/* Asks the game to keep a blurred copy of the scene, or stops asking. */
void resetSceneBlur();
void setSceneBlur(bool wanted);

} // namespace ol
