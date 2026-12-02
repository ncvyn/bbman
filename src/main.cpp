#include "feed.h"
#include "terminal_ui.h"
#include "text.h"

#include <cstdlib>
#include <httplib.h>
#include <iostream>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <windows.h>

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace {

#ifdef _WIN32
// Switches the console to UTF-8 so non-ASCII titles and text render, and
// enables ANSI escape handling for clear_terminal. Restores both on
// destruction so the console is left as found. Calls fail harmlessly when
// stdout is redirected or the console cannot comply.
class ConsoleSetup {
  public:
    ConsoleSetup()
        : output_cp_(GetConsoleOutputCP()), input_cp_(GetConsoleCP()) {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (out != INVALID_HANDLE_VALUE && GetConsoleMode(out, &mode_)) {
            has_mode_ = true;
            SetConsoleMode(out, mode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }

    ~ConsoleSetup() {
        std::cout.flush();
        std::cerr.flush();
        if (has_mode_) {
            HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
            if (out != INVALID_HANDLE_VALUE) {
                SetConsoleMode(out, mode_);
            }
        }
        if (output_cp_ != 0) {
            SetConsoleOutputCP(output_cp_);
        }
        if (input_cp_ != 0) {
            SetConsoleCP(input_cp_);
        }
    }

  private:
    UINT output_cp_;
    UINT input_cp_;
    DWORD mode_ = 0;
    bool has_mode_ = false;
};
#endif

// Prompts for the feed ID on every run, offering a nonempty KTN_FEED_ID
// environment value as the default. An empty line accepts the default.
std::string prompt_feed_id() {
    const char* env_id = std::getenv("KTN_FEED_ID");
    std::string default_id = env_id ? trim(env_id) : "";

    clear_terminal(std::cout);

    if (default_id.empty()) {
        std::cout << "KTN feed ID (from kill-the-newsletter.com): "
                  << std::flush;
    } else {
        std::cout << "KTN feed ID [" << default_id << "]: " << std::flush;
    }

    std::string line;
    std::getline(std::cin, line);
    std::string entered = trim(line);
    if (entered.empty()) {
        return default_id;
    }
    return entered;
}

bool open_in_browser(std::string_view url) {
#ifdef _WIN32
    // ShellExecuteW returns a value > 32 on success (Win32 documentation).
    constexpr intptr_t kShellExecuteOkMin = 32;
    int wide_length = MultiByteToWideChar(CP_UTF8, 0, url.data(),
                                          static_cast<int>(url.size()),
                                          nullptr, 0);
    if (wide_length <= 0) {
        return false;
    }
    std::wstring wide(static_cast<size_t>(wide_length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, url.data(), static_cast<int>(url.size()),
                        wide.data(), wide_length);
    HINSTANCE result = ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr,
                                     nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(result) > kShellExecuteOkMin;
#else
    std::string url_copy(url);
    pid_t pid = 0;
    char* argv[] = {const_cast<char*>("xdg-open"), url_copy.data(), nullptr};
    int error = posix_spawnp(&pid, "xdg-open", nullptr, nullptr, argv,
                            environ);
    if (error != 0) {
        return false;
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

int eoutln(std::string_view msg) {
    std::cerr << "error! " << msg << std::endl;
    return 1;
}

}  // namespace

int main() {
#ifdef _WIN32
    ConsoleSetup console;
#endif
    std::string feed_id = prompt_feed_id();
    if (feed_id.empty()) {
        return eoutln("no feed ID given");
    }

    httplib::Client cli("https://kill-the-newsletter.com");
    auto res = cli.Get("/feeds/" + feed_id + ".xml");
    if (!res) {
        return eoutln(httplib::to_string(res.error()));
    }
    if (res->status != httplib::StatusCode::OK_200) {
        return eoutln("status code " + std::to_string(res->status));
    }

    FeedResult result = process_feed(res->body);
    if (!result.error.empty()) {
        return eoutln(result.error);
    }

    run_terminal_ui(result.activities, std::cin, std::cout, open_in_browser);
    return 0;
}
