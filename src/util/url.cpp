#include "util/url.h"

#include "util/strings.h"

#include <cctype>
#include <charconv>

namespace jobscraper {

namespace {

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

std::string percent_decode(std::string_view s, bool plus_as_space) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '%' && i + 2 < s.size()) {
            int hi = hex_value(s[i + 1]);
            int lo = hex_value(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>(hi * 16 + lo));
                i += 2;
                continue;
            }
        }
        if (c == '+' && plus_as_space) {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string percent_encode(std::string_view s) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

QueryParams parse_query(std::string_view query) {
    QueryParams params;
    if (!query.empty() && query.front() == '?') query.remove_prefix(1);
    for (auto part : split(query, '&')) {
        if (part.empty()) continue;
        auto eq = part.find('=');
        if (eq == std::string_view::npos) {
            params.emplace_back(percent_decode(part), "");
        } else {
            params.emplace_back(percent_decode(part.substr(0, eq)), percent_decode(part.substr(eq + 1)));
        }
    }
    return params;
}

bool parse_url(std::string_view text, Url& out) {
    out = Url{};
    text = trim(text);

    auto scheme_end = text.find("://");
    if (scheme_end == std::string_view::npos) return false;
    out.scheme = to_lower(text.substr(0, scheme_end));
    if (out.scheme != "http" && out.scheme != "https") return false;
    text.remove_prefix(scheme_end + 3);

    auto authority_end = text.find_first_of("/?#");
    std::string_view authority = text.substr(0, authority_end);
    text = authority_end == std::string_view::npos ? std::string_view{} : text.substr(authority_end);

    // Drop any userinfo.
    if (auto at = authority.rfind('@'); at != std::string_view::npos) authority.remove_prefix(at + 1);

    auto colon = authority.rfind(':');
    if (colon != std::string_view::npos && authority.find(']') == std::string_view::npos) {
        auto port_text = authority.substr(colon + 1);
        int port = 0;
        auto [ptr, ec] = std::from_chars(port_text.data(), port_text.data() + port_text.size(), port);
        if (ec != std::errc{} || ptr != port_text.data() + port_text.size() || port <= 0 || port > 65535) {
            return false;
        }
        out.port = port;
        authority = authority.substr(0, colon);
    }
    out.host = to_lower(authority);
    if (out.host.empty()) return false;

    if (auto hash = text.find('#'); hash != std::string_view::npos) {
        out.fragment = std::string(text.substr(hash + 1));
        text = text.substr(0, hash);
    }
    if (auto q = text.find('?'); q != std::string_view::npos) {
        out.query = parse_query(text.substr(q + 1));
        text = text.substr(0, q);
    }
    out.path = text.empty() ? "/" : std::string(text);
    return true;
}

std::string Url::origin() const {
    std::string o = scheme + "://" + host;
    bool default_port = port == 0 || (scheme == "https" && port == 443) || (scheme == "http" && port == 80);
    if (!default_port) o += ":" + std::to_string(port);
    return o;
}

std::vector<std::string> Url::path_segments() const {
    std::vector<std::string> segments;
    for (auto part : split(path, '/')) {
        if (!part.empty()) segments.push_back(percent_decode(part, false));
    }
    return segments;
}

std::string Url::query_value(std::string_view key) const {
    for (const auto& [k, v] : query) {
        if (k == key) return v;
    }
    return {};
}

std::vector<std::string> Url::query_values(std::string_view key) const {
    std::vector<std::string> values;
    for (const auto& [k, v] : query) {
        if (k == key) values.push_back(v);
    }
    return values;
}

bool Url::has_query(std::string_view key) const {
    for (const auto& [k, v] : query) {
        if (k == key) return true;
    }
    return false;
}

std::string Url::with_query(const QueryParams& overrides) const {
    auto overridden = [&](const std::string& key) {
        for (const auto& [k, v] : overrides) {
            if (k == key) return true;
        }
        return false;
    };
    QueryParams params;
    for (const auto& kv : query) {
        if (!overridden(kv.first)) params.push_back(kv);
    }
    params.insert(params.end(), overrides.begin(), overrides.end());

    std::string out = origin() + path;
    char sep = '?';
    for (const auto& [k, v] : params) {
        out += sep;
        out += percent_encode(k);
        out += '=';
        out += percent_encode(v);
        sep = '&';
    }
    return out;
}

std::string last_path_segment(std::string_view path) {
    path = path.substr(0, path.find_first_of("?#"));
    while (!path.empty() && path.back() == '/') path.remove_suffix(1);
    auto slash = path.rfind('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

}  // namespace jobscraper
