#pragma once

#include <string>

struct FeedResult {
    int count = 0;
    std::string error;
};

// Parses an Atom feed body and counts entries whose title mentions
// "due soon" or "New Assignment". On error, count is 0 and error is set.
FeedResult process_feed(const std::string& body);
