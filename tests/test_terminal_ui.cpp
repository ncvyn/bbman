#include "calendar.h"
#include "terminal_ui.h"

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

static int failures = 0;

// Scripted opener: records every URL and returns a configurable result.
static std::vector<std::string> g_opened;
static bool g_opener_succeeds = true;

static bool test_opener(std::string_view url) {
    g_opened.emplace_back(url);
    return g_opener_succeeds;
}

static void check(bool condition, const char* name, const std::string& detail) {
    if (condition) {
        std::printf("ok %s\n", name);
    } else {
        failures++;
        std::printf("FAIL %s: %s\n", name, detail.c_str());
    }
}

static bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

static size_t count_of(const std::string& haystack, const std::string& needle) {
    size_t count = 0;
    for (size_t pos = haystack.find(needle); pos != std::string::npos;
         pos = haystack.find(needle, pos + needle.size())) {
        ++count;
    }
    return count;
}

// ANSI erase-display + cursor-home sequence emitted by clear_terminal.
static const std::string kClear = "\x1b[2J\x1b[H";

static std::string run(const std::vector<Activity>& activities,
                       const std::string& script) {
    g_opened.clear();
    g_opener_succeeds = true;
    std::istringstream in(script);
    std::ostringstream out;
    run_terminal_ui(activities, in, out, test_opener);
    return out.str();
}

static Activity make_activity(const std::string& title,
                              const std::string& text,
                              const std::string& url = "") {
    Activity activity;
    activity.title = title;
    activity.text = text;
    activity.browser_url = url;
    return activity;
}

static std::string calendar_url(const std::string& title,
                                const std::string& text) {
    return make_google_calendar_url(make_activity(title, text));
}

int main() {
    // --- Menu flow -------------------------------------------------------

    {
        std::vector<Activity> activities = {
            make_activity("New Assignment (COSC 111) is due soon",
                          "Submit by Friday."),
        };
        std::string out = run(activities, "1\nv\nx\nq\n");
        check(contains(out, "Matching activities:"), "main list header", out);
        check(contains(out, "1) New Assignment (COSC 111) is due soon"),
              "activity listed with number", out);
        check(contains(out, "Submit by Friday."), "[v] prints readable text",
              out);
        check(count_of(out, "Matching activities:") == 2,
              "[x] returns to the main list", out);
        check(g_opened.empty(), "no URL opened for v/x/q",
              std::to_string(g_opened.size()));
    }

    {
        std::vector<Activity> activities = {
            make_activity("due soon", "See the site.",
                          "https://example.com/hw1"),
        };
        std::string out = run(activities, "1\no\nx\nq\n");
        check(g_opened.size() == 1 && g_opened[0] == "https://example.com/hw1",
              "[o] opens the activity link",
              std::to_string(g_opened.size()) + " urls");
        check(contains(out, "Opened the content link in your browser"),
              "[o] reports success", out);
    }

    {
        std::vector<Activity> activities = {
            make_activity("HW", "Due 2026-11-26"),
        };
        std::string out = run(activities, "1\ng\nx\nq\n");
        check(g_opened.size() == 1, "[g] opens exactly one URL", out);
        check(g_opened.size() == 1 &&
                  g_opened[0] ==
                      "https://calendar.google.com/calendar/render"
                      "?action=TEMPLATE&text=HW&details=Due%202026-11-26"
                      "&dates=20261126/20261127",
              "[g] opens calendar template URL", out);
        check(contains(out, "Review and save the event"),
              "[g] tells the user to save in Calendar", out);
    }

    {
        // q is invalid inside the submenu; only main-view q exits. The
        // reprompt clears and redraws silently.
        std::vector<Activity> activities = {make_activity("due soon", "text")};
        std::string out = run(activities, "1\nq\nx\nq\n");
        check(!contains(out, "Invalid input:"), "submenu q silently ignored",
              out);
        check(count_of(out, "Enter v, o, g, or x: ") == 2,
              "submenu reprompts after invalid choice",
              std::to_string(count_of(out, "Enter v, o, g, or x: ")));
        check(count_of(out, kClear) == 4, "submenu clears before each prompt",
              std::to_string(count_of(out, kClear)));
        check(count_of(out, "Matching activities:") == 2,
              "submenu q does not exit", out);
    }

    {
        // 30 with three activities is rejected and re-prompted.
        std::vector<Activity> activities = {
            make_activity("due soon 1", "a"),
            make_activity("due soon 2", "Second activity text"),
            make_activity("New Assignment 3", "c"),
        };
        std::string out = run(activities, "30\n2\nv\nx\nq\n");
        check(!contains(out, "Invalid input:"), "out-of-range 30 silently ignored",
              out);
        check(out.compare(0, kClear.size(), kClear) == 0,
              "first screen begins with a clear", out);
        check(count_of(out, kClear) == 5, "main list clears before each prompt",
              std::to_string(count_of(out, kClear)));
        check(contains(out, "Second activity text"),
              "valid selection works after rejection", out);
    }

    {
        std::vector<Activity> activities = {
            make_activity("due soon 1", "a"), make_activity("due soon 2", "b"),
        };
        std::string out = run(
            activities, "abc\n1x\n0\n-1\nQ\n \n999999999999999999999\n1\nx\nq\n");
        check(!contains(out, "Invalid input:"), "invalid main choices silent",
              out);
        check(count_of(out, "Enter an activity number, or q to quit: ") == 9,
              "nine prompts for seven invalid and two valid inputs",
              std::to_string(
                  count_of(out, "Enter an activity number, or q to quit: ")));
        check(count_of(out, kClear) == 10, "main list redrawn for every prompt",
              std::to_string(count_of(out, kClear)));
        check(contains(out, "due soon 1\n[v] view text"),
              "valid selection works after rejections", out);
    }

    {
        std::vector<Activity> activities;
        std::string out = run(activities, "1\nzz\nq\n");
        check(contains(out, "  (none)"), "empty list shows none matched", out);
        check(!contains(out, "Invalid input:"), "empty-list invalid silent",
              out);
        check(count_of(out, "  (none)") == 3,
              "empty list redrawn before each reprompt",
              std::to_string(count_of(out, "  (none)")));
        check(count_of(out, kClear) == 3, "empty list clears before each prompt",
              std::to_string(count_of(out, kClear)));
        check(!contains(out, "Enter an activity number"),
              "empty list has no number prompt", out);
    }

    {
        // EOF exits cleanly from the main view and from the submenu.
        std::vector<Activity> activities = {make_activity("due soon", "a")};
        run(activities, "");
        run(activities, "1\n");
        check(true, "EOF exits cleanly", "");
    }

    {
        std::vector<Activity> activities = {make_activity("due soon", "a")};
        std::string out = run(activities, "1\nv\n");
        check(contains(out, "a"), "EOF in submenu after [v]", out);
    }

    {
        // Opener failure reports the failure and prints the URL to copy.
        g_opened.clear();
        g_opener_succeeds = false;
        std::vector<Activity> activities = {
            make_activity("due soon", "Due 2026-11-26",
                          "https://example.com/hw1"),
        };
        std::istringstream in("1\no\nx\nq\n");
        std::ostringstream out;
        run_terminal_ui(activities, in, out, test_opener);
        std::string text = out.str();
        check(contains(text, "Could not open your browser"),
              "opener failure reported", text);
        check(contains(text, "https://example.com/hw1"),
              "failed open prints the URL", text);
    }

    {
        // No HTTP(S) link: explained, stays in the submenu.
        std::vector<Activity> activities = {make_activity("due soon", "a")};
        std::string out = run(activities, "1\no\nx\nq\n");
        check(contains(out, "This activity has no HTTP(S) content link."),
              "missing link explained", out);
        check(g_opened.empty(), "no URL opened when link missing", out);
    }

    // --- Calendar URL construction ---------------------------------------

    check(calendar_url("HW", "Due 2026-11-26") ==
              "https://calendar.google.com/calendar/render?action=TEMPLATE"
              "&text=HW&details=Due%202026-11-26&dates=20261126/20261127",
          "date-only becomes all-day range",
          calendar_url("HW", "Due 2026-11-26"));

    check(calendar_url("HW", "Due 2026-11-26 14:30") ==
              "https://calendar.google.com/calendar/render?action=TEMPLATE"
              "&text=HW&details=Due%202026-11-26%2014%3A30"
              "&dates=20261126T143000/20261126T153000",
          "date-time becomes one-hour local event",
          calendar_url("HW", "Due 2026-11-26 14:30"));

    {
        std::string url = calendar_url("HW", "Bring your student card");
        check(contains(url, "&text=HW&details=Bring%20your%20student%20card") &&
                  !contains(url, "&dates="),
              "no recognized date omits dates", url);
    }

    check(contains(calendar_url("HW", "Due November 26, 2026 at 9:00 AM"),
                   "&dates=20261126T090000/20261126T100000"),
          "month-name date with AM time",
          calendar_url("HW", "Due November 26, 2026 at 9:00 AM"));

    check(contains(calendar_url("HW", "Nov 26, 2026, at 12:15 PM"),
                   "&dates=20261126T121500/20261126T131500"),
          "abbreviated month with PM time",
          calendar_url("HW", "Nov 26, 2026, at 12:15 PM"));

    check(contains(calendar_url("HW", "Due 2026-12-31 23:30"),
                   "&dates=20261231T233000/20270101T003000"),
          "one-hour event crosses the year boundary",
          calendar_url("HW", "Due 2026-12-31 23:30"));

    check(contains(calendar_url("HW", "Due 2026-01-31"),
                   "&dates=20260131/20260201"),
          "all-day range crosses into February",
          calendar_url("HW", "Due 2026-01-31"));

    // Invalid occurrence skipped; the first valid one is used.
    check(contains(calendar_url("HW", "Due Feb 30, 2026, then March 5, 2026"),
                   "&dates=20260305/20260306"),
          "invalid date skipped for first valid",
          calendar_url("HW", "Due Feb 30, 2026, then March 5, 2026"));

    // Timezone-suffixed time ignored; the explicit date stays.
    check(contains(calendar_url("HW", "Due 2026-11-26 14:30 UTC"),
                   "&dates=20261126/20261127"),
          "UTC-suffixed time falls back to date-only",
          calendar_url("HW", "Due 2026-11-26 14:30 UTC"));
    check(contains(calendar_url("HW", "Due November 26, 2026 at 9:00 AM EST"),
                   "&dates=20261126/20261127"),
          "EST-suffixed time falls back to date-only",
          calendar_url("HW", "Due November 26, 2026 at 9:00 AM EST"));
    check(contains(calendar_url("HW", "Due 2026-11-26T14:30:00Z"),
                   "&dates=20261126/20261127"),
          "ISO Z datetime falls back to date-only",
          calendar_url("HW", "Due 2026-11-26T14:30:00Z"));
    check(contains(calendar_url("HW", "Due 2026-11-26 14:30+02:00"),
                   "&dates=20261126/20261127"),
          "numeric UTC offset falls back to date-only",
          calendar_url("HW", "Due 2026-11-26 14:30+02:00"));
    // A lowercase word after the time is not a zone: the time is kept.
    check(contains(calendar_url("HW", "Due 2026-11-26 14:30 in the lab"),
                   "&dates=20261126T143000/20261126T153000"),
          "plain words after time keep the time",
          calendar_url("HW", "Due 2026-11-26 14:30 in the lab"));

    // Not recognized: no dates invented.
    check(!contains(calendar_url("HW", "Due 11/26/2026"), "&dates="),
          "ambiguous slash date ignored",
          calendar_url("HW", "Due 11/26/2026"));
    check(!contains(calendar_url("HW", "Due November 26"), "&dates="),
          "missing year ignored", calendar_url("HW", "Due November 26"));
    check(!contains(calendar_url("HW", "Due tomorrow"), "&dates="),
          "relative date ignored", calendar_url("HW", "Due tomorrow"));
    check(!contains(calendar_url("HW", "Due next Friday at 9 AM"), "&dates="),
          "relative weekday ignored",
          calendar_url("HW", "Due next Friday at 9 AM"));
    check(!contains(calendar_url("HW", "Due 2026-02-29"), "&dates="),
          "non-leap February 29 ignored",
          calendar_url("HW", "Due 2026-02-29"));
    check(contains(calendar_url("HW", "Due 2024-02-29"),
                   "&dates=20240229/20240301"),
          "leap-year February 29 accepted",
          calendar_url("HW", "Due 2024-02-29"));

    // Title and details are percent-encoded; text without a date still
    // encodes newlines.
    {
        std::string url = calendar_url("A & B <HW>", "Line one\nLine two");
        check(contains(url, "&text=A%20%26%20B%20%3CHW%3E"
                            "&details=Line%20one%0ALine%20two"),
              "query values percent-encoded", url);
        check(!contains(url, "&dates="), "no dates for plain text", url);
    }

    // First occurrence in document order wins across both formats.
    check(contains(calendar_url("HW", "Due November 1, 2026; again 2026-11-26"),
                   "&dates=20261101/20261102"),
          "earliest occurrence wins",
          calendar_url("HW", "Due November 1, 2026; again 2026-11-26"));

    if (failures) {
        std::printf("%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("all tests passed\n");
    return 0;
}
