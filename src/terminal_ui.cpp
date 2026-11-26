#include "terminal_ui.h"

#include "calendar.h"
#include "text.h"

#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace {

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
    index = value - 1; // menu numbers are 1-based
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
        if (!run_activity_submenu(activities[index], in, out, opener)) {
            return; // EOF in the submenu
        }
        // [x]: the loop top clears and redisplays the main list
    }
}
