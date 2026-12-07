#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace jobscraper {

std::vector<std::string_view> split(std::string_view s, char delim);
std::string_view trim(std::string_view s);
std::string to_lower(std::string_view s);
bool contains_icase(std::string_view haystack, std::string_view needle);
std::string replace_all(std::string s, std::string_view from, std::string_view to);
std::string join(const std::vector<std::string>& parts, std::string_view sep);

// "Senior Engineer (Hybrid)" -> "Senior-Engineer-Hybrid"
std::string slugify(std::string_view s);

// Removes tags, decodes common entities and collapses whitespace.
std::string strip_html(std::string_view html);
std::string decode_html_entities(std::string_view s);

// Truncates to at most max_bytes without splitting a UTF-8 sequence.
std::string truncate_utf8(std::string_view s, size_t max_bytes);

// Given text and the index of an opening '{' or '[', returns the full balanced
// JSON value (respecting string literals), or an empty string on failure.
std::string extract_balanced_json(std::string_view text, size_t open_pos);

// Current UTC time, ISO-8601 ("2026-12-07T10:15:00Z") or compact ("20261207_101500").
std::string utc_timestamp_iso();
std::string utc_timestamp_compact();

}  // namespace jobscraper
