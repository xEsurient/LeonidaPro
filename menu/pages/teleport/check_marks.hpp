#pragma once

#include "ol/ol.hpp"

/* Which places are done or visited: the check marks and eyes in the lists. */

namespace places {

inline constexpr int32_t mostPlaces = 12'288;
inline constexpr int32_t bitsEach = 32;
extern uint32_t doneBits[mostPlaces / bitsEach];    /* by the id of the entry */
extern uint32_t visitedBits[mostPlaces / bitsEach]; /* the same for where the menu took the player */
extern uint32_t markVersion[1];                     /* of the links to the game's records that made the marks */

inline constexpr const char *skipNames[] = {"Nothing", "What is found", "Found or visited", nullptr};
extern int32_t skips;

bool isDone(const ol::CatalogEntry &entry);
void setDone(const ol::CatalogEntry &entry, bool done);
bool isSkipped(const ol::CatalogEntry &entry);
int32_t countDone(const ol::CatalogGroup &group);
uint32_t doneIcon(const ol::CatalogEntry &entry);

/* Which finds the game keeps a record of, for the text about a list. */
int32_t countLinked(const ol::CatalogGroup &group);

/* The game keeps what was found, so those places are done too. Returns how many are new. */
int32_t markFinds();

/* The game just marked something as found. */
void markFound(uint32_t record);
extern uint32_t findsSeen; /* since the arrival at a scan */

/* Some places had the record of something else in older versions. */
void dropWrongMarks();

/* The menu takes the player there. They get an eye when they stay for some seconds. */
void startVisit(const ol::CatalogEntry &entry);
void updateVisit();
void forgetVisit();

extern const ol::Page marksPage;

} // namespace places
