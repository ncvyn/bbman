#include "feed.h"

#include <cstdio>
#include <string>

static int failures = 0;

static void expect_ok(const char* name, const std::string& body, int wantCount) {
    FeedResult r = process_feed(body);
    if (!r.error.empty() || r.count != wantCount) {
        failures++;
        std::printf("FAIL %s: error='%s' count=%d want=%d\n", name,
                   r.error.c_str(), r.count, wantCount);
    } else {
        std::printf("ok %s\n", name);
    }
}

static void expect_err(const char* name, const std::string& body) {
    FeedResult r = process_feed(body);
    if (r.error.empty() || r.count != 0) {
        failures++;
        std::printf("FAIL %s: expected error, got count=%d\n", name, r.count);
    } else {
        std::printf("ok %s (error: %s)\n", name, r.error.c_str());
    }
}

int main() {
    const std::string entry =
        "<entry><title>New Assignment (COSC 111) is due soon</title>"
        "<content type=\"html\">&lt;p&gt;Submit by Friday&lt;/p&gt;</content>"
        "</entry>";

    expect_ok("counts only matching entries",
              "<feed><entry><title>Welcome</title>"
              "<content type=\"html\">&lt;p&gt;hi&lt;/p&gt;</content></entry>" +
                  entry + "<entry><title>Lecture 3</title>"
              "<content type=\"html\">&lt;p&gt;notes&lt;/p&gt;</content></entry></feed>",
              1);
    expect_ok("counts multiple matching entries",
              "<feed>" + entry + entry + "</feed>", 2);
    expect_ok("feed with no matching entries",
              "<feed><entry><title>Welcome</title>"
              "<content type=\"html\">&lt;p&gt;hi&lt;/p&gt;</content></entry></feed>",
              0);
    expect_ok("malformed HTML content still counted",
              "<feed><entry><title>Quiz due soon</title>"
              "<content type=\"html\">&lt;p&gt;unclosed</content></entry></feed>",
              1);
    expect_err("feed with no entries", "<feed></feed>");
    expect_err("XML root is not a feed", "<html><body>x</body></html>");
    expect_err("invalid XML", "this is not xml <");
    expect_err("entry with no title",
               "<feed><entry><content>x</content></entry></feed>");
    expect_err("entry with empty title",
               "<feed><entry><title></title><content>x</content></entry></feed>");
    expect_err("matching entry with no content",
               "<feed><entry><title>New Assignment</title></entry></feed>");
    expect_err("matching entry with empty content",
               "<feed><entry><title>due soon</title><content></content></entry></feed>");

    if (failures) {
        std::printf("%d test(s) failed\n", failures);
        return 1;
    }
    std::printf("all tests passed\n");
    return 0;
}
