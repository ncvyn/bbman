#include "feed.h"

#include <cstring>

#include <lexbor/html/html.h>
#include <tinyxml2.h>

namespace {

bool title_matches(const std::string& title) {
    return title.find("due soon") != std::string::npos ||
           title.find("New Assignment") != std::string::npos;
}

}  // namespace

FeedResult process_feed(const std::string& body) {
    FeedResult result;

    tinyxml2::XMLDocument doc;
    tinyxml2::XMLError xmlError = doc.Parse(body.c_str());
    if (xmlError != tinyxml2::XML_SUCCESS) {
        result.error = tinyxml2::XMLDocument::ErrorIDToName(xmlError);
        return result;
    }

    const tinyxml2::XMLElement* feed = doc.FirstChildElement("feed");
    if (!feed) {
        result.error = "no feed element";
        return result;
    }

    const tinyxml2::XMLElement* entry = feed->FirstChildElement("entry");
    if (!entry) {
        result.error = "no entries found";
        return result;
    }

    while (entry) {
        const tinyxml2::XMLElement* titleElement = entry->FirstChildElement("title");
        const tinyxml2::XMLText* titleText =
            titleElement && titleElement->FirstChild()
                ? titleElement->FirstChild()->ToText()
                : nullptr;
        if (!titleText) {
            result.error = "weirdly enough, no title in entry";
            return result;
        }

        if (!title_matches(titleText->Value())) {
            entry = entry->NextSiblingElement("entry");
            continue;
        }

        const tinyxml2::XMLElement* contentElement =
            entry->FirstChildElement("content");
        const tinyxml2::XMLText* contentText =
            contentElement && contentElement->FirstChild()
                ? contentElement->FirstChild()->ToText()
                : nullptr;
        if (!contentText) {
            result.error = "weirdly enough, no content in entry";
            return result;
        }

        lxb_html_document_t* document = lxb_html_document_create();
        lxb_status_t status = lxb_html_document_parse(
            document, reinterpret_cast<const lxb_char_t*>(contentText->Value()),
            std::strlen(contentText->Value()));
        lxb_html_document_destroy(document);
        if (status != LXB_STATUS_OK) {
            result.error = "failed to parse HTML content";
            return result;
        }

        result.count++;
        entry = entry->NextSiblingElement("entry");
    }

    return result;
}
