#include "eoutln.h"
#include "feed.h"

#include <cstdlib>

#include <httplib.h>
#include <iostream>
#include <string>

int main() {
    // The feed identifier, obtained from https://kill-the-newsletter.com.
    const char* KTN_FEED_ID = std::getenv("KTN_FEED_ID");
    if (!KTN_FEED_ID) {
        return eoutln("KTN_FEED_ID not set");
    }

    httplib::Client cli("https://kill-the-newsletter.com");
    auto res = cli.Get("/feeds/" + std::string(KTN_FEED_ID) + ".xml");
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

    std::cout << "Found " << result.count
              << (result.count == 1 ? " entry" : " entries") << std::endl;

    return 0;
}
