#include "feed.h"

#include <cstdio>
#include <string>

static int failures = 0;

static void fail(const char* name, const std::string& detail) {
    failures++;
    std::printf("FAIL %s: %s\n", name, detail.c_str());
}

static std::string quote(const std::string& s) { return "'" + s + "'"; }

static void expect_ok(const char* name, const std::string& body,
                      size_t wantCount) {
    FeedResult r = process_feed(body);
    if (!r.error.empty() || r.activities.size() != wantCount) {
        fail(name, "error=" + quote(r.error) + " count=" +
                       std::to_string(r.activities.size()) + " want=" +
                       std::to_string(wantCount));
    } else {
        std::printf("ok %s\n", name);
    }
}

static void expect_activity(const char* name, const std::string& body,
                            const Activity& want) {
    FeedResult r = process_feed(body);
    if (!r.error.empty()) {
        fail(name, "unexpected error=" + quote(r.error));
        return;
    }
    if (r.activities.size() != 1) {
        fail(name, "count=" + std::to_string(r.activities.size()) + " want=1");
        return;
    }
    const Activity& got = r.activities[0];
    if (got.title != want.title) {
        fail(name, "title=" + quote(got.title) + " want=" + quote(want.title));
    } else if (got.text != want.text) {
        fail(name, "text=" + quote(got.text) + " want=" + quote(want.text));
    } else if (got.browser_url != want.browser_url) {
        fail(name, "url=" + quote(got.browser_url) + " want=" +
                       quote(want.browser_url));
    } else {
        std::printf("ok %s\n", name);
    }
}

static void expect_err(const char* name, const std::string& body) {
    FeedResult r = process_feed(body);
    if (r.error.empty() || !r.activities.empty()) {
        fail(name, "expected error, got " +
                       std::to_string(r.activities.size()) + " activities");
    } else {
        std::printf("ok %s (error: %s)\n", name, r.error.c_str());
    }
}

int main() {
    const std::string entry =
        "<entry><title>New Assignment (COSC 111) is due soon</title>"
        "<content type=\"html\">&lt;p&gt;Submit by Friday&lt;/p&gt;</content>"
        "</entry>";

    expect_ok("collects only matching entries",
              "<feed><entry><title>Welcome</title>"
              "<content type=\"html\">&lt;p&gt;hi&lt;/p&gt;</content></entry>" +
                  entry + "<entry><title>Lecture 3</title>"
              "<content type=\"html\">&lt;p&gt;notes&lt;/p&gt;</content></entry></feed>",
              1);
    expect_ok("collects multiple matching entries",
              "<feed>" + entry + entry + "</feed>", 2);
    expect_ok("feed with no matching entries",
              "<feed><entry><title>Welcome</title>"
              "<content type=\"html\">&lt;p&gt;hi&lt;/p&gt;</content></entry></feed>",
              0);

    {
        Activity want;
        want.title = "New Assignment (COSC 111) is due soon";
        want.text = "Submit by Friday";
        expect_activity("extracts plain readable text",
                        "<feed>" + entry + "</feed>", want);
    }

    {
        // Paragraphs, a list, an anchor's visible text, and decoded entities.
        Activity want;
        want.title = "due soon";
        want.text =
            "Read Chapter 4 & take notes:\n"
            "- bring your student card\n"
            "- submit A < B online\n"
            "See the course site.";
        want.browser_url = "https://example.com/course";
        expect_activity(
            "renders paragraphs, lists, entities, and first link",
            "<feed><entry><title>due soon</title><content type=\"html\">"
            "&lt;p&gt;Read Chapter 4 &amp;amp; take notes:&lt;/p&gt;"
            "&lt;ul&gt;&lt;li&gt;bring your student card&lt;/li&gt;"
            "&lt;li&gt;submit A &amp;lt; B online&lt;/li&gt;&lt;/ul&gt;"
            "&lt;p&gt;See the "
            "&lt;a href=\"https://example.com/course\"&gt;course site&lt;/a&gt;."
            "&lt;/p&gt;"
            "</content></entry></feed>",
            want);
    }

    {
        // The first HTTP(S) anchor wins; mailto and relative links are skipped.
        Activity want;
        want.title = "New Assignment";
        want.text = "Email us or visit the portal or the syllabus.";
        want.browser_url = "http://portal.example.org/hw1";
        expect_activity(
            "keeps first http link, skips non-http and relative",
            "<feed><entry><title>New Assignment</title><content type=\"html\">"
            "&lt;p&gt;&lt;a href=\"mailto:prof@example.edu\"&gt;Email&lt;/a&gt; "
            "us or visit the "
            "&lt;a href=\"http://portal.example.org/hw1\"&gt;portal&lt;/a&gt; "
            "or the &lt;a href=\"/syllabus\"&gt;syllabus&lt;/a&gt;."
            "&lt;/p&gt;"
            "</content></entry></feed>",
            want);
    }

    {
        // Email-style content: head/style text and their links are not
        // visible; only the body renders.
        Activity want;
        want.title = "due soon";
        want.text = "Submit via the portal.";
        want.browser_url = "http://portal.example.org/hw1";
        expect_activity(
            "skips head/style text and links",
            "<feed><entry><title>due soon</title><content type=\"html\">"
            "&lt;html&gt;&lt;head&gt;&lt;title&gt;spam&lt;/title&gt;"
            "&lt;style&gt;a { background: url.(http://fonts.example.com/x) }"
            "&lt;/style&gt;&lt;/head&gt;"
            "&lt;body&gt;&lt;p&gt;Submit via the "
            "&lt;a href=\"http://portal.example.org/hw1\"&gt;portal&lt;/a&gt;."
            "&lt;/p&gt;&lt;/body&gt;&lt;/html&gt;"
            "</content></entry></feed>",
            want);
    }

    {
        // Blackboard's notification footer and Kill the Newsletter's feed
        // footer are boilerplate, not content.
        Activity want;
        want.title = "due soon";
        want.text = "Final Assessment\nDue Friday, December 4, 2026";
        want.browser_url = "https://example.com/hw1";
        expect_activity(
            "strips email and newsletter footers",
            "<feed><entry><title>due soon</title><content type=\"html\">"
            "&lt;p&gt;Final Assessment&lt;/p&gt;"
            "&lt;p&gt;Due Friday, December 4, 2026&lt;/p&gt;"
            "&lt;div&gt;&lt;a href=\"https://example.com/hw1\"&gt;View&lt;/a&gt;"
            "&lt;/div&gt;"
            "&lt;p&gt;Email brought to you by&lt;/p&gt;"
            "&lt;p&gt;Want to change how you receive these emails?&lt;/p&gt;"
            "&lt;p&gt;Manage your notification settings&lt;/p&gt;"
            "&lt;hr /&gt;&lt;p&gt;&lt;small&gt;"
            "&lt;a href=\"https://kill-the-newsletter.com/feeds/x\"&gt;"
            "Kill the Newsletter! feed settings&lt;/a&gt;"
            "&lt;/small&gt;&lt;/p&gt;"
            "</content></entry></feed>",
            want);
    }

    {
        // A body that merely ends with "View" is not footer text.
        Activity want;
        want.title = "due soon";
        want.text = "Click View";
        expect_activity("keeps a View line without footer context",
                        "<feed><entry><title>due soon</title>"
                        "<content type=\"html\">&lt;p&gt;Click View&lt;/p&gt;"
                        "</content></entry></feed>",
                        want);
    }

    {
        // No absolute HTTP(S) link: still viewable, empty browser_url.
        Activity want;
        want.title = "Quiz due soon";
        want.text = "Closed book";
        expect_activity("no-link entry keeps empty browser_url",
                        "<feed><entry><title>Quiz due soon</title>"
                        "<content type=\"html\">&lt;p&gt;Closed book&lt;/p&gt;"
                        "</content></entry></feed>",
                        want);
    }

    expect_ok("malformed HTML content still collected",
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
