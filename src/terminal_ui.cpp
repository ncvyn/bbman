#include "terminal_ui.h"

#include <cctype>
#include <cstdio>
#include <istream>
#include <optional>
#include <ostream>
#include <regex>
#include <string>
#include <utility>
#include <vector>

namespace {

std::string trim(const std::string& value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && (value[begin] == ' ' || value[begin] == '\t' ||
                           value[begin] == '\n' || value[begin] == '\r')) {
        ++begin;
    }
    while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\t' ||
                           value[end - 1] == '\n' || value[end - 1] == '\r')) {
        --end;
    }
    return value.substr(begin, end - begin);
}

// A date (and optionally a local time) parsed from activity text.
struct EventDate {
    int year = 0;
    int month = 0;
    int day = 0;
    bool has_time = false;
    int hour = 0; // 24-hour local time
    int minute = 0;
};

bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int days_in_month(int year, int month) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return kDays[month - 1];
}

bool valid_date(int year, int month, int day) {
    return year >= 1 && month >= 1 && month <= 12 && day >= 1 &&
           day <= days_in_month(year, month);
}

// What the characters after a match mean for that occurrence.
enum class Suffix {
    Ok,       // occurrence is fine as matched
    DateOnly, // a time followed but carries a timezone: keep the date only
    Skip,     // the match is part of an unrecognized token: ignore it
};

bool is_alpha(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
}

// True when the next whitespace-separated word is an all-caps zone name
// such as UTC, EST, PST, GMT, or CEST.
bool next_word_is_zone(const std::string& text, size_t pos) {
    size_t i = pos;
    while (i < text.size() &&
           (text[i] == ' ' || text[i] == '\t' || text[i] == '\n')) {
        ++i;
    }
    size_t word_begin = i;
    while (i < text.size() && is_alpha(text[i])) {
        ++i;
    }
    size_t word_end = i;
    if (word_end == word_begin || word_end - word_begin > 5) {
        return false;
    }
    for (size_t j = word_begin; j < word_end; ++j) {
        if (!std::isupper(static_cast<unsigned char>(text[j]))) {
            return false;
        }
    }
    return true;
}

// Checks what follows a date that matched without a time. A date glued to
// more alphanumerics is part of a larger token and is skipped; a `T`
// introduces an ISO date-time we do not recognize as a local time, so only
// the date is kept.
Suffix check_date_suffix(const std::string& text, size_t pos) {
    if (pos >= text.size()) {
        return Suffix::Ok;
    }
    char c = text[pos];
    if (is_alpha(c) || std::isdigit(static_cast<unsigned char>(c))) {
        if ((c == 'T' || c == 't') && pos + 1 < text.size() &&
            std::isdigit(static_cast<unsigned char>(text[pos + 1]))) {
            return Suffix::DateOnly;
        }
        return Suffix::Skip;
    }
    return Suffix::Ok;
}

// Checks what follows a matched HH:MM local time. Letters or digits glued
// on mean the match was part of something else; a zone name or numeric UTC
// offset makes the time ambiguous, so only the date is kept.
Suffix check_time_suffix(const std::string& text, size_t pos) {
    if (pos >= text.size()) {
        return Suffix::Ok;
    }
    char c = text[pos];
    if (is_alpha(c) || std::isdigit(static_cast<unsigned char>(c))) {
        return Suffix::Skip;
    }
    if (c == '+' || c == '-') {
        return Suffix::DateOnly;
    }
    if (c == ':') {
        // Seconds follow; the hour/minute pair is still an explicit local time.
        if (pos + 1 < text.size() &&
            std::isdigit(static_cast<unsigned char>(text[pos + 1]))) {
            return Suffix::Ok;
        }
        return Suffix::Skip;
    }
    if (c == ' ' || c == '\t' || c == '\n') {
        return next_word_is_zone(text, pos) ? Suffix::DateOnly : Suffix::Ok;
    }
    return Suffix::Ok;
}

// Explicit YYYY-MM-DD with optional space-separated local HH:MM.
const std::regex& numeric_date_regex() {
    static const std::regex kPattern(
        "(^|[^0-9A-Za-z])([0-9]{4})-([0-9]{2})-([0-9]{2})"
        "(?:[ \\t]+([0-9]{2}):([0-9]{2}))?");
    return kPattern;
}

// Explicit English month-name date such as "November 26, 2026" (year
// required) with optional "at H:MM AM/PM".
const std::regex& month_name_date_regex() {
    static const std::regex kPattern(
        "(^|[^A-Za-z])"
        "(January|February|March|April|May|June|July|August|September|"
        "October|November|December|Jan|Feb|Mar|Apr|Jun|Jul|Aug|Sept|Sep|"
        "Oct|Nov|Dec)"
        "[ \\t]+([0-9]{1,2}),?[ \\t]+([0-9]{4})"
        "(?:[ \\t]*,?[ \\t]+at[ \\t]+([0-9]{1,2}):([0-9]{2})"
        "[ \\t]*([AaPp])\\.?[Mm]\\.?)?",
        std::regex::icase);
    return kPattern;
}

int month_from_name(const std::string& name) {
    static const std::pair<const char*, int> kMonths[] = {
        {"january", 1},   {"jan", 1},    {"february", 2},  {"feb", 2},
        {"march", 3},     {"mar", 3},    {"april", 4},     {"apr", 4},
        {"may", 5},       {"june", 6},   {"jun", 6},       {"july", 7},
        {"jul", 7},       {"august", 8}, {"aug", 8},       {"september", 9},
        {"sept", 9},      {"sep", 9},    {"october", 10},  {"oct", 10},
        {"november", 11}, {"nov", 11},   {"december", 12}, {"dec", 12},
    };
    std::string lower = name;
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    for (const auto& [label, number] : kMonths) {
        if (lower == label) {
            return number;
        }
    }
    return 0;
}

int to_int(const std::sub_match<std::string::const_iterator>& m) {
    return std::atoi(std::string(m.first, m.second).c_str());
}

// Scans activity text for the first explicit, valid date. Relative dates,
// slash dates, missing years, and timezone-suffixed times are not
// recognized; an ambiguous time falls back to the date alone.
std::optional<EventDate> find_event_date(const std::string& text) {
    using Best = std::pair<size_t, EventDate>;

    std::optional<Best> found;
    auto consider2 = [&](size_t position, EventDate date) {
        if (date.has_time && (date.hour > 23 || date.minute > 59)) {
            return;
        }
        if (!valid_date(date.year, date.month, date.day)) {
            return;
        }
        if (!found || position < found->first) {
            found = std::make_pair(position, date);
        }
    };

    for (std::sregex_iterator it(text.begin(), text.end(),
                                 numeric_date_regex());
         it != std::sregex_iterator(); ++it) {
        const std::smatch& m = *it;
        EventDate date;
        date.year = to_int(m[2]);
        date.month = to_int(m[3]);
        date.day = to_int(m[4]);
        size_t end =
            static_cast<size_t>(m.position()) + static_cast<size_t>(m.length());
        Suffix suffix;
        if (m[5].matched && m[6].matched) {
            date.has_time = true;
            date.hour = to_int(m[5]);
            date.minute = to_int(m[6]);
            suffix = check_time_suffix(text, end);
        } else {
            suffix = check_date_suffix(text, end);
        }
        if (suffix == Suffix::Skip) {
            continue;
        }
        if (suffix == Suffix::DateOnly) {
            date.has_time = false;
        }
        consider2(static_cast<size_t>(m.position(2)), date);
    }

    for (std::sregex_iterator it(text.begin(), text.end(),
                                 month_name_date_regex());
         it != std::sregex_iterator(); ++it) {
        const std::smatch& m = *it;
        EventDate date;
        date.month = month_from_name(std::string(m[2].first, m[2].second));
        date.day = to_int(m[3]);
        date.year = to_int(m[4]);
        size_t end =
            static_cast<size_t>(m.position()) + static_cast<size_t>(m.length());
        Suffix suffix;
        if (m[5].matched && m[6].matched && m[7].matched) {
            int hour = to_int(m[5]);
            int minute = to_int(m[6]);
            bool pm = *m[7].first == 'P' || *m[7].first == 'p';
            if (hour < 1 || hour > 12) {
                continue;
            }
            if (hour == 12) {
                hour = pm ? 12 : 0;
            } else if (pm) {
                hour += 12;
            }
            date.has_time = true;
            date.hour = hour;
            date.minute = minute;
            suffix = check_time_suffix(text, end);
        } else {
            suffix = check_date_suffix(text, end);
        }
        if (suffix == Suffix::Skip) {
            continue;
        }
        if (suffix == Suffix::DateOnly) {
            date.has_time = false;
        }
        consider2(static_cast<size_t>(m.position(2)), date);
    }

    if (found) {
        return found->second;
    }
    return std::nullopt;
}

std::string percent_encode(std::string_view value) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3 / 2 + 8);
    for (unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

std::string pad2(int value) {
    char buffer[4];
    std::snprintf(buffer, sizeof(buffer), "%02d", value);
    return buffer;
}

std::string pad4(int value) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "%04d", value);
    return buffer;
}

void advance_day(int& year, int& month, int& day) {
    if (++day > days_in_month(year, month)) {
        day = 1;
        if (++month > 12) {
            month = 1;
            ++year;
        }
    }
}

// Google Calendar `dates` value. A date-only event spans one full day with
// an exclusive next-day end; a recognized local time becomes a one-hour
// floating (local timezone) event.
std::string encode_dates(const EventDate& date) {
    std::string start = pad4(date.year) + pad2(date.month) + pad2(date.day);
    if (!date.has_time) {
        int year = date.year, month = date.month, day = date.day;
        advance_day(year, month, day);
        return start + "/" + pad4(year) + pad2(month) + pad2(day);
    }
    start += "T" + pad2(date.hour) + pad2(date.minute) + "00";
    int year = date.year, month = date.month, day = date.day;
    int hour = date.hour + 1; // one-hour event in the local timezone
    if (hour >= 24) {
        hour -= 24;
        advance_day(year, month, day);
    }
    return start + "/" + pad4(year) + pad2(month) + pad2(day) + "T" +
           pad2(hour) + pad2(date.minute) + "00";
}

bool parse_index(const std::string& line, size_t count, size_t& index) {
    if (count == 0 || line.empty()) {
        return false;
    }
    size_t value = 0;
    for (char c : line) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10 + static_cast<size_t>(c - '0');
        if (value > count) { // also rejects numeric overflow
            return false;
        }
    }
    if (value < 1) {
        return false;
    }
    index = value;
    return true;
}

// Message describing the outcome of opening `url`; the caller displays it
// above the next submenu prompt.
std::string open_url_message(UrlOpener opener, const std::string& url,
                            const char* what) {
    if (opener != nullptr && opener(url)) {
        return "Opened " + std::string(what) + " in your browser: " + url;
    }
    return "Could not open your browser. Copy this URL (" +
           std::string(what) + "): " + url;
}

// Returns true when the user picked [x] (back to the main list), false on
// EOF. Each prompt iteration clears the screen and redraws the activity
// title and options; the last action's output stays on the redrawn screen.
// Invalid input is silently ignored.
bool run_activity_submenu(const Activity& activity, std::istream& in,
                          std::ostream& out, UrlOpener opener) {
    std::string result; // output of the last action, redisplayed once
    while (true) {
        clear_terminal(out);
        if (!result.empty()) {
            out << result << "\n\n";
            result.clear();
        }
        out << activity.title << "\n"
            << "[v] view text  [o] open content link  [g] add to Google Calendar"
            << "  [x] back\n";
        out << "Enter v, o, g, or x: " << std::flush;
        std::string line;
        if (!std::getline(in, line)) {
            return false;
        }
        std::string command = trim(line);
        if (command == "v") {
            result = activity.text;
        } else if (command == "o") {
            if (activity.browser_url.empty()) {
                result = "This activity has no HTTP(S) content link.";
            } else {
                result = open_url_message(opener, activity.browser_url,
                                          "the content link");
            }
        } else if (command == "g") {
            result =
                open_url_message(opener, make_google_calendar_url(activity),
                                 "the Google Calendar template") +
                "\nReview and save the event in Google Calendar.";
        } else if (command == "x") {
            return true;
        }
        // Anything else: no message; the next iteration redraws and prompts.
    }
}

} // namespace

void clear_terminal(std::ostream& out) {
    out << "\x1b[2J\x1b[H" << std::flush;
}

std::string make_google_calendar_url(const Activity& activity) {
    std::string url =
        "https://calendar.google.com/calendar/render?action=TEMPLATE"
        "&text=" +
        percent_encode(activity.title) +
        "&details=" + percent_encode(activity.text);
    std::optional<EventDate> date = find_event_date(activity.text);
    if (date) {
        url += "&dates=" + encode_dates(*date);
    }
    return url;
}

void run_terminal_ui(const std::vector<Activity>& activities, std::istream& in,
                     std::ostream& out, UrlOpener opener) {
    while (true) {
        clear_terminal(out);
        out << "Matching activities:\n";
        if (activities.empty()) {
            out << "  (none)\n";
        } else {
            for (size_t i = 0; i < activities.size(); ++i) {
                out << "  " << (i + 1) << ") " << activities[i].title << "\n";
            }
        }
        if (activities.empty()) {
            out << "Enter q to quit: " << std::flush;
        } else {
            out << "Enter an activity number, or q to quit: " << std::flush;
        }
        std::string line;
        if (!std::getline(in, line)) {
            return; // EOF exits cleanly
        }
        std::string command = trim(line);
        if (command == "q") {
            return;
        }
        size_t index = 0;
        if (!parse_index(command, activities.size(), index)) {
            continue; // invalid: clear, redraw, and prompt again silently
        }
        if (!run_activity_submenu(activities[index - 1], in, out, opener)) {
            return; // EOF in the submenu
        }
        // [x]: the loop top clears and redisplays the main list
    }
}
