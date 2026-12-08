#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace jobscraper {

// Ordered list of query parameters; keys may repeat (e.g. ?loc=a&loc=b).
using QueryParams = std::vector<std::pair<std::string, std::string>>;

struct Url {
    std::string scheme;  // "https"
    std::string host;    // "careers.cisco.com"
    int port = 0;        // 0 = scheme default
    std::string path;    // "/global/en/search-results" (always starts with '/')
    QueryParams query;   // decoded key/value pairs
    std::string fragment;

    // "https://careers.cisco.com" (port included only when non-default)
    std::string origin() const;
    // Path split on '/', empty segments removed, percent-decoded.
    std::vector<std::string> path_segments() const;
    // First value for key, or empty string.
    std::string query_value(std::string_view key) const;
    // All values for key, in order.
    std::vector<std::string> query_values(std::string_view key) const;
    bool has_query(std::string_view key) const;

    // origin + path + encoded query, with each key in `overrides` set to the
    // given value (replacing every existing value of that key). Drops the fragment.
    std::string with_query(const QueryParams& overrides) const;
};

// Parses absolute http(s) URLs. Returns false if the URL is not usable.
bool parse_url(std::string_view text, Url& out);

std::string percent_decode(std::string_view s, bool plus_as_space = true);
std::string percent_encode(std::string_view s);
QueryParams parse_query(std::string_view query);

// Last non-empty path segment of a URL or path, ignoring any query string:
// "/ey/job/Seattle-Architect/1436384733/" -> "1436384733"
std::string last_path_segment(std::string_view url_or_path);

}  // namespace jobscraper
