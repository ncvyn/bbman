#pragma once

#include "feed.h"

#include <iosfwd>
#include <string_view>

// Clears the terminal (ANSI erase-display + cursor home) and flushes `out`.
void clear_terminal(std::ostream& out);

// Opens a URL in the user's default browser; returns true on success.
using UrlOpener = bool (*)(std::string_view);

// Interactive menu over the given activities, reading commands from `in`
// and writing all output to `out`. EOF on `in` exits cleanly. `opener` is
// called for [o] and [g] actions.
void run_terminal_ui(const std::vector<Activity>& activities, std::istream& in,
                     std::ostream& out, UrlOpener opener);
