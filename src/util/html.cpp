#include "util/html.h"

#include "util/strings.h"

#include <cctype>

namespace jobscraper {

namespace {

bool is_name_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ':';
}

// Finds the element whose opening tag contains the marker at or after `from`.
// On success sets inner to the element's content and returns the position just
// past it; returns npos when there is no (well-formed) match.
size_t find_element(std::string_view html, std::string_view marker, size_t from, std::string_view& inner) {
    const size_t at = html.find(marker, from);
    if (at == std::string_view::npos) return std::string_view::npos;

    const size_t open = html.rfind('<', at);
    if (open == std::string_view::npos) return std::string_view::npos;
    size_t name_end = open + 1;
    while (name_end < html.size() && is_name_char(html[name_end])) ++name_end;
    const std::string_view tag = html.substr(open + 1, name_end - open - 1);
    if (tag.empty()) return std::string_view::npos;

    const size_t content = html.find('>', at);
    if (content == std::string_view::npos) return std::string_view::npos;
    const std::string closing = "</" + std::string(tag);
    size_t close = html.find(closing, content + 1);
    if (close == std::string_view::npos) close = html.size();
    inner = html.substr(content + 1, close - content - 1);
    return close;
}

}  // namespace

std::vector<std::string_view> html_blocks(std::string_view html, std::string_view marker,
                                          std::string_view end_marker) {
    std::vector<std::string_view> blocks;
    if (marker.empty()) return blocks;
    size_t pos = html.find(marker);
    while (pos != std::string_view::npos) {
        size_t next = html.find(marker, pos + marker.size());
        size_t end = next;
        if (next == std::string_view::npos) {
            end = end_marker.empty() ? std::string_view::npos : html.find(end_marker, pos + marker.size());
            if (end == std::string_view::npos) end = html.size();
        }
        blocks.push_back(html.substr(pos, end - pos));
        pos = next;
    }
    return blocks;
}

std::string html_attr(std::string_view html, std::string_view name) {
    const std::string needle = std::string(name) + "=\"";
    size_t pos = html.find(needle);
    while (pos != std::string_view::npos) {
        if (pos == 0 || !is_name_char(html[pos - 1])) {
            const size_t start = pos + needle.size();
            const size_t end = html.find('"', start);
            if (end == std::string_view::npos) return {};
            return decode_html_entities(html.substr(start, end - start));
        }
        pos = html.find(needle, pos + 1);
    }
    return {};
}

std::string html_text(std::string_view html, std::string_view marker) {
    std::string_view inner;
    if (find_element(html, marker, 0, inner) == std::string_view::npos) return {};
    return strip_html(inner);
}

std::vector<std::string> html_texts(std::string_view html, std::string_view marker) {
    std::vector<std::string> out;
    std::string_view inner;
    size_t pos = 0;
    while ((pos = find_element(html, marker, pos, inner)) != std::string_view::npos) {
        out.push_back(strip_html(inner));
    }
    return out;
}

size_t parse_count(std::string_view text) {
    size_t i = 0;
    while (i < text.size() && !std::isdigit(static_cast<unsigned char>(text[i]))) ++i;
    size_t n = 0;
    bool any = false;
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (std::isdigit(static_cast<unsigned char>(c))) {
            n = n * 10 + static_cast<size_t>(c - '0');
            any = true;
        } else if (c != ',' || !any) {
            break;
        }
    }
    return n;
}

}  // namespace jobscraper
