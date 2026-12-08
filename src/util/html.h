#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace jobscraper {

// Minimal helpers for pulling data out of server-rendered result pages. They
// work on raw markup (no DOM), which is enough for the repetitive card/table
// layouts of career sites.

// Splits `html` into one block per occurrence of `marker`; each block runs up
// to the next marker. The last block ends at `end_marker` (if given and found)
// so page footers don't leak into it.
std::vector<std::string_view> html_blocks(std::string_view html, std::string_view marker,
                                          std::string_view end_marker = {});

// Value of the first `name="..."` attribute in `html` (entity-decoded), or "".
// Matches whole attribute names only: "href" does not match "data-href".
std::string html_attr(std::string_view html, std::string_view name);

// Plain text of the element whose opening tag contains `marker`, e.g.
// html_text(card, R"(class="card-title")"). The element is assumed not to
// contain a nested element with the same tag name. Returns "" if not found.
std::string html_text(std::string_view html, std::string_view marker);

// html_text for every element whose opening tag contains `marker`.
std::vector<std::string> html_texts(std::string_view html, std::string_view marker);

// Leading number in text, ignoring thousands separators: "1,187 jobs" -> 1187.
// Returns 0 when there is no number.
size_t parse_count(std::string_view text);

}  // namespace jobscraper
