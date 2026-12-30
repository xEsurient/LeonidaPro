#pragma once

#include "core/nav.hpp"
#include "ol/drawing.hpp"
#include "ol/theme.hpp"

/* The picture of the selected item, on a card beside the menu. The card belongs to the view; the
 * picture is a texture the game loads on request, drawn on top by the tick. */

namespace ol {

void resetPreview();

/* Call once per game frame, after the menu has moved. */
void updatePreview(const Navigation &navigation, const Theme &theme);

/* Whether the selected item has a picture, which may still be loading. */
bool isPreviewVisible();

/* Whether it only shows the usual thing of its kind, while the selected one looks special. */
bool isPreviewOfUsual();

/* The picture as it was drawn last. Returns false when there is none. */
bool lastPreviewDrawing(Drawing &out);

/* Render side: puts the picture in the frame that is being drawn, unless it is already there. */
void restorePreview(const Drawing &drawing);

} // namespace ol
