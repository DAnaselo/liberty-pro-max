#include "seasonal_events.h"

using recomp::gen::SeasonalEvent;
using recomp::gen::SeasonalEventForDate;

static_assert(SeasonalEventForDate(10, 29) == SeasonalEvent::None);
static_assert(SeasonalEventForDate(10, 30) == SeasonalEvent::Halloween);
static_assert(SeasonalEventForDate(10, 31) == SeasonalEvent::Halloween);
static_assert(SeasonalEventForDate(11, 1) == SeasonalEvent::Halloween);
static_assert(SeasonalEventForDate(11, 2) == SeasonalEvent::None);
static_assert(SeasonalEventForDate(12, 29) == SeasonalEvent::None);
static_assert(SeasonalEventForDate(12, 30) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(12, 31) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(1, 1) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(1, 2) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(1, 3) == SeasonalEvent::None);

int main() {}
