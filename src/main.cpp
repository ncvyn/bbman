#include "eoutln.h"
#include <cstdlib>
#include <httplib.h>
#include <iostream>
#include <lexbor/css/css.h>
#include <lexbor/html/html.h>
#include <lexbor/selectors/selectors.h>
#include <tinyxml2.h>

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

    tinyxml2::XMLDocument doc;
    tinyxml2::XMLError xmlError = doc.Parse(res->body.c_str());
    if (xmlError != tinyxml2::XML_SUCCESS) {
        return eoutln(tinyxml2::XMLDocument::ErrorIDToName(xmlError));
    }

    tinyxml2::XMLElement* entry =
        doc.FirstChildElement("feed")->FirstChildElement("entry");
    if (!entry) {
        return eoutln("no entries found");
    }

    lxb_status_t status;
    int entryCount = 0;

    while (entry) {
        const tinyxml2::XMLText* titleElement =
            entry->FirstChildElement("title")->FirstChild()->ToText();
        if (!titleElement) {
            return eoutln("weirdly enough, no title in entry");
        }

        const std::string title = std::string(titleElement->Value());

        if (title.find("due soon") == std::string::npos &&
            title.find("New Assignment") == std::string::npos) {
            entry = entry->NextSiblingElement("entry");
            continue;
        }

        const tinyxml2::XMLText* contentElement =
            entry->FirstChildElement("content")->FirstChild()->ToText();
        if (!contentElement) {
            return eoutln("weirdly enough, no content in entry");
        }

        const lxb_char_t* content =
            reinterpret_cast<const lxb_char_t*>(contentElement->Value());

        lxb_html_document_t* document = lxb_html_document_create();
        status = lxb_html_document_parse(document, content,
                                         strlen(contentElement->Value()));
        if (status != LXB_STATUS_OK) {
            return eoutln("failed to parse HTML content");
        }

        entryCount++;
        entry = entry->NextSiblingElement("entry");
    }

    std::cout << "Found " << entryCount
              << (entryCount == 1 ? " entry" : " entries") << std::endl;

    return 0;
}
