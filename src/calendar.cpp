#include "calendar.h"

#include <cctype>
#include <cstdlib>
#include <optional>
#include <regex>
#include <string>
#include <utility>

namespace {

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
    // Days per month, 1-based; index 0 is a placeholder.
    static constexpr int kDaysByMonth[13] = {0, 31, 28, 31, 30, 31,
                                             30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return kDaysByMonth[month];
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

// Longest common zone abbreviation (e.g. "CEST").
constexpr size_t kMaxZoneNameLength = 5;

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
    if (word_end == word_begin ||
        word_end - word_begin > kMaxZoneNameLength) {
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

// Capture groups in numeric_date_regex's pattern; group 1 is the leading
// boundary and the date fields start at group 2.
enum : size_t { kNumYear = 2, kNumMonth, kNumDay, kNumHour, kNumMinute };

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

// Capture groups in month_name_date_regex's pattern; group 1 is the leading
// boundary and the date fields start at group 2.
enum : size_t { kNameMonth = 2, kNameDay, kNameYear,
                kNameHour, kNameMinute, kNameAmPm };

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
    auto consider = [&](size_t position, EventDate date, Suffix suffix) {
        if (suffix == Suffix::Skip) {
            return;
        }
        if (suffix == Suffix::DateOnly) {
            date.has_time = false;
        }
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
        date.year = to_int(m[kNumYear]);
        date.month = to_int(m[kNumMonth]);
        date.day = to_int(m[kNumDay]);
        size_t end =
            static_cast<size_t>(m.position()) + static_cast<size_t>(m.length());
        Suffix suffix;
        if (m[kNumHour].matched && m[kNumMinute].matched) {
            date.has_time = true;
            date.hour = to_int(m[kNumHour]);
            date.minute = to_int(m[kNumMinute]);
            suffix = check_time_suffix(text, end);
        } else {
            suffix = check_date_suffix(text, end);
        }
        consider(static_cast<size_t>(m.position(kNumYear)), date, suffix);
    }

    for (std::sregex_iterator it(text.begin(), text.end(),
                                 month_name_date_regex());
         it != std::sregex_iterator(); ++it) {
        const std::smatch& m = *it;
        EventDate date;
        std::string month_name(m[kNameMonth].first, m[kNameMonth].second);
        date.month = month_from_name(month_name);
        date.day = to_int(m[kNameDay]);
        date.year = to_int(m[kNameYear]);
        size_t end =
            static_cast<size_t>(m.position()) + static_cast<size_t>(m.length());
        Suffix suffix;
        if (m[kNameHour].matched && m[kNameMinute].matched &&
            m[kNameAmPm].matched) {
            int hour = to_int(m[kNameHour]);
            int minute = to_int(m[kNameMinute]);
            bool pm = *m[kNameAmPm].first == 'P' || *m[kNameAmPm].first == 'p';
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
        consider(static_cast<size_t>(m.position(kNameMonth)), date, suffix);
    }

    if (found) {
        return found->second;
    }
    return std::nullopt;
}

std::string percent_encode(std::string_view value) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3); // worst case: every byte expands to %XX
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

// `value` as decimal, zero-padded to `width` digits.
std::string pad(int value, int width) {
    std::string digits = std::to_string(value);
    if (digits.size() < static_cast<size_t>(width)) {
        digits.insert(0, static_cast<size_t>(width) - digits.size(), '0');
    }
    return digits;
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
    std::string start = pad(date.year, 4) + pad(date.month, 2) + pad(date.day, 2);
    if (!date.has_time) {
        int year = date.year, month = date.month, day = date.day;
        advance_day(year, month, day);
        return start + "/" + pad(year, 4) + pad(month, 2) + pad(day, 2);
    }
    start += "T" + pad(date.hour, 2) + pad(date.minute, 2) + "00";
    int year = date.year, month = date.month, day = date.day;
    int hour = date.hour + 1; // one-hour event in the local timezone
    if (hour >= 24) {
        hour -= 24;
        advance_day(year, month, day);
    }
    return start + "/" + pad(year, 4) + pad(month, 2) + pad(day, 2) + "T" +
           pad(hour, 2) + pad(date.minute, 2) + "00";
}

} // namespace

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
