#pragma once

#include <string>
#include <vector>

struct Activity {
    std::string title;
    std::string text;        // readable text extracted from the HTML content
    std::string browser_url; // first absolute http(s) anchor URL; empty if none
};

struct FeedResult {
    std::vector<Activity> activities;
    std::string error;
};

// Parses an Atom feed body and collects entries whose title mentions
// "due soon" or "New Assignment". On error, activities is empty and error is set.
FeedResult process_feed(const std::string& body);
