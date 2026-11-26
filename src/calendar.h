#pragma once

#include "feed.h"

#include <string>

// Google Calendar event template URL for the activity. Percent-encodes the
// title and readable text; appends `dates` only when the text contains an
// explicit, valid date.
std::string make_google_calendar_url(const Activity& activity);
