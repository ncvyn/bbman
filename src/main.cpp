#include "eoutln.h"
#include "feed.h"
#include "terminal_ui.h"

#include <cstdlib>
#include <httplib.h>
#include <iostream>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace {

std::string trim(const std::string& value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end &&
           (value[begin] == ' ' || value[begin] == '\t' ||
            value[begin] == '\n' || value[begin] == '\r')) {
        ++begin;
    }
    while (end > begin &&
           (value[end - 1] == ' ' || value[end - 1] == '\t' ||
            value[end - 1] == '\n' || value[end - 1] == '\r')) {
        --end;
    }
    return value.substr(begin, end - begin);
}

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
    return reinterpret_cast<intptr_t>(result) > 32;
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

}  // namespace

int main() {
    std::string feed_id = prompt_feed_id();
    if (feed_id.empty()) {
        return eoutln("no feed ID given");
    }

    httplib::Client cli("https://kill-the-newsletter.com");
    auto res = cli.Get("/feeds/" + feed_id + ".xml");
    if (!res) {
        return eoutln(httplib::to_string(res.error()));
    }
    if (res->status != 200) {
        return eoutln("status code " + std::to_string(res->status));
    }

    FeedResult result = process_feed(res->body);
    if (!result.error.empty()) {
        return eoutln(result.error);
    }

    run_terminal_ui(result.activities, std::cin, std::cout, open_in_browser);
    return 0;
}
