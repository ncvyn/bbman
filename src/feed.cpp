#include "feed.h"
#include "text.h"

#include <cstring>
#include <string_view>

#include <lexbor/dom/interfaces/element.h>
#include <lexbor/dom/interfaces/text.h>
#include <lexbor/html/html.h>
#include <lexbor/tag/tag.h>
#include <tinyxml2.h>

namespace {

bool title_matches(const std::string& title) {
    return title.find("due soon") != std::string::npos ||
           title.find("New Assignment") != std::string::npos;
}

bool is_block_tag(lxb_tag_id_t tag) {
    switch (tag) {
        case LXB_TAG_ADDRESS:
        case LXB_TAG_ARTICLE:
        case LXB_TAG_ASIDE:
        case LXB_TAG_BLOCKQUOTE:
        case LXB_TAG_BR:
        case LXB_TAG_CAPTION:
        case LXB_TAG_DD:
        case LXB_TAG_DETAILS:
        case LXB_TAG_DIV:
        case LXB_TAG_DL:
        case LXB_TAG_DT:
        case LXB_TAG_FIELDSET:
        case LXB_TAG_FIGCAPTION:
        case LXB_TAG_FIGURE:
        case LXB_TAG_FOOTER:
        case LXB_TAG_H1:
        case LXB_TAG_H2:
        case LXB_TAG_H3:
        case LXB_TAG_H4:
        case LXB_TAG_H5:
        case LXB_TAG_H6:
        case LXB_TAG_HEADER:
        case LXB_TAG_HR:
        case LXB_TAG_LI:
        case LXB_TAG_MAIN:
        case LXB_TAG_NAV:
        case LXB_TAG_OL:
        case LXB_TAG_P:
        case LXB_TAG_PRE:
        case LXB_TAG_SECTION:
        case LXB_TAG_TABLE:
        case LXB_TAG_TBODY:
        case LXB_TAG_TD:
        case LXB_TAG_TR:
        case LXB_TAG_UL:
            return true;
        default:
            return false;
    }
}

bool is_http_url(const std::string& value) {
    return value.starts_with("http://") || value.starts_with("https://");
}

// Removes `line` when it is the final line of `text`; the separating newline
// goes with it. Returns true when the line was removed.
bool remove_trailing_line(std::string& text, std::string_view line) {
    if (text.size() < line.size()) {
        return false;
    }
    size_t start = text.size() - line.size();
    if (text.compare(start, line.size(), line) != 0) {
        return false;
    }
    if (start != 0 && text[start - 1] != '\n') {
        return false;
    }
    text.resize(start);
    if (!text.empty() && text.back() == '\n') {
        text.pop_back();
    }
    return true;
}

// Drops the boilerplate Blackboard appends to notification emails and the
// footer Kill the Newsletter appends to feed entries. Only trailing lines are
// removed so matching words in the message body survive.
void strip_mail_footer(std::string& text) {
    remove_trailing_line(text, "Kill the Newsletter! feed settings");

    bool blackboard_footer = false;
    for (std::string_view line :
         {"Manage your notification settings",
          "Want to change how you receive these emails?",
          "Email brought to you by"}) {
        blackboard_footer |= remove_trailing_line(text, line);
    }
    if (blackboard_footer) {
        remove_trailing_line(text, "View");
    }
}

// Accumulates rendered text: runs of whitespace collapse to one space,
// block-level element boundaries become single newlines.
struct TextCollector {
    std::string out;
    bool pending_space = false;

    void append_text(const lxb_char_t* data, size_t length) {
        for (size_t i = 0; i < length; ++i) {
            unsigned char c = data[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
                c == '\f' || c == '\v') {
                pending_space = true;
            } else {
                flush_space();
                out.push_back(static_cast<char>(c));
            }
        }
    }

    void newline() {
        pending_space = false;
        if (!out.empty() && out.back() != '\n') {
            out.push_back('\n');
        }
    }

  private:
    void flush_space() {
        if (pending_space && !out.empty() && out.back() != '\n') {
            out.push_back(' ');
        }
        pending_space = false;
    }
};

void collect_node(lxb_dom_node_t* node, TextCollector& collector,
                  std::string& browser_url) {
    for (lxb_dom_node_t* child = node->first_child; child;
         child = child->next) {
        if (child->type == LXB_DOM_NODE_TYPE_TEXT) {
            lxb_dom_text_t* text = lxb_dom_interface_text(child);
            collector.append_text(text->char_data.data.data,
                                  text->char_data.data.length);
        } else if (child->type == LXB_DOM_NODE_TYPE_ELEMENT) {
            lxb_tag_id_t tag = static_cast<lxb_tag_id_t>(child->local_name);
            // Text and links inside these elements are not visible content.
            if (tag == LXB_TAG_HEAD || tag == LXB_TAG_STYLE ||
                tag == LXB_TAG_SCRIPT || tag == LXB_TAG_TEMPLATE ||
                tag == LXB_TAG_TITLE) {
                continue;
            }
            bool block = is_block_tag(tag);
            if (block) {
                collector.newline();
            }
            if (tag == LXB_TAG_LI) {
                collector.out += "- ";
            }
            if (tag == LXB_TAG_A && browser_url.empty()) {
                size_t href_len = 0;
                const lxb_char_t* href = lxb_dom_element_get_attribute(
                    lxb_dom_interface_element(child),
                    reinterpret_cast<const lxb_char_t*>("href"),
                    sizeof("href") - 1, &href_len);
                if (href) {
                    std::string value(reinterpret_cast<const char*>(href),
                                      href_len);
                    if (is_http_url(value)) {
                        browser_url = std::move(value);
                    }
                }
            }
            collect_node(child, collector, browser_url);
            if (block) {
                collector.newline();
            }
        }
    }
}

}  // namespace

FeedResult process_feed(const std::string& body) {
    FeedResult result;

    tinyxml2::XMLDocument doc;
    tinyxml2::XMLError xml_error = doc.Parse(body.c_str());
    if (xml_error != tinyxml2::XML_SUCCESS) {
        result.error = tinyxml2::XMLDocument::ErrorIDToName(xml_error);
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
        const tinyxml2::XMLElement* title_element =
            entry->FirstChildElement("title");
        const tinyxml2::XMLText* title_text =
            title_element && title_element->FirstChild()
                ? title_element->FirstChild()->ToText()
                : nullptr;
        if (!title_text) {
            result.error = "weirdly enough, no title in entry";
            return result;
        }

        if (!title_matches(title_text->Value())) {
            entry = entry->NextSiblingElement("entry");
            continue;
        }

        const tinyxml2::XMLElement* content_element =
            entry->FirstChildElement("content");
        const tinyxml2::XMLText* content_text =
            content_element && content_element->FirstChild()
                ? content_element->FirstChild()->ToText()
                : nullptr;
        if (!content_text) {
            result.error = "weirdly enough, no content in entry";
            return result;
        }

        Activity activity;
        activity.title = title_text->Value();

        lxb_html_document_t* document = lxb_html_document_create();
        if (!document) {
            result.error = "failed to parse HTML content";
            return result;
        }

        lxb_status_t status = lxb_html_document_parse(
            document,
            reinterpret_cast<const lxb_char_t*>(content_text->Value()),
            std::strlen(content_text->Value()));
        if (status != LXB_STATUS_OK) {
            lxb_html_document_destroy(document);
            result.error = "failed to parse HTML content";
            return result;
        }

        TextCollector collector;
        collect_node(lxb_dom_interface_node(document), collector,
                    activity.browser_url);
        lxb_html_document_destroy(document);

        activity.text = trim(collector.out);
        strip_mail_footer(activity.text);
        result.activities.push_back(std::move(activity));
        entry = entry->NextSiblingElement("entry");
    }

    return result;
}
