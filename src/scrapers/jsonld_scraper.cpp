#include "scrapers/jsonld_scraper.h"

#include "util/log.h"
#include "util/strings.h"

#include <stdexcept>

namespace jobscraper {

namespace {

bool has_type(const nlohmann::json& node, std::string_view type) {
    if (!node.is_object()) return false;
    auto it = node.find("@type");
    if (it == node.end()) return false;
    if (it->is_string()) return it->get<std::string>() == type;
    if (it->is_array()) {
        for (const auto& t : *it) {
            if (t.is_string() && t.get<std::string>() == type) return true;
        }
    }
    return false;
}

void collect(const nlohmann::json& node, std::vector<nlohmann::json>& out, int depth = 0) {
    if (depth > 8) return;
    if (node.is_array()) {
        for (const auto& child : node) collect(child, out, depth + 1);
    } else if (node.is_object()) {
        if (has_type(node, "JobPosting")) {
            out.push_back(node);
            return;
        }
        for (const char* key : {"@graph", "itemListElement", "item", "mainEntity"}) {
            if (auto it = node.find(key); it != node.end()) collect(*it, out, depth + 1);
        }
    }
}

std::string format_address(const nlohmann::json& place) {
    const auto& addr = place.is_object() ? place.value("address", nlohmann::json{}) : nlohmann::json{};
    if (addr.is_string()) return addr.get<std::string>();
    std::vector<std::string> parts;
    for (const char* key : {"addressLocality", "addressRegion", "addressCountry"}) {
        const auto& v = addr.is_object() ? addr.value(key, nlohmann::json{}) : nlohmann::json{};
        if (v.is_string() && !v.get<std::string>().empty()) parts.push_back(v.get<std::string>());
        else if (v.is_object() && v.contains("name")) parts.push_back(json_string(v, "name"));
    }
    return join(parts, ", ");
}

std::string first_string(const nlohmann::json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_array() && !v.empty() && v.front().is_string()) return v.front().get<std::string>();
    return {};
}

}  // namespace

std::vector<nlohmann::json> JsonLdScraper::find_job_postings(const std::string& html) {
    std::vector<nlohmann::json> postings;
    const std::string lower = to_lower(html);
    size_t pos = 0;
    while ((pos = lower.find("application/ld+json", pos)) != std::string::npos) {
        size_t start = lower.find('>', pos);
        if (start == std::string::npos) break;
        ++start;
        size_t end = lower.find("</script", start);
        if (end == std::string::npos) break;
        auto j = nlohmann::json::parse(html.substr(start, end - start), nullptr, false);
        if (!j.is_discarded()) collect(j, postings);
        pos = end;
    }
    return postings;
}

bool JsonLdScraper::matches_html(const std::string& html) const {
    return !find_job_postings(html).empty();
}

void JsonLdScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    if (!ctx.html) {
        HttpResponse page = ctx.http.get(ctx.request.url);
        if (!page.ok()) {
            throw std::runtime_error("page returned " + (page.status ? std::to_string(page.status) : page.error));
        }
        ctx.html = std::move(page.body);
    }
    auto postings = find_job_postings(*ctx.html);
    if (postings.empty()) {
        throw std::runtime_error(
            "no supported job API detected and the page has no schema.org JobPosting data "
            "(the site probably renders jobs with JavaScript; add a dedicated scraper)");
    }
    log::info("[", ctx.request.name, "] JSON-LD: found ", postings.size(), " JobPosting record(s)");

    const std::string now = utc_timestamp_iso();
    result.total_available = postings.size();
    for (const auto& p : postings) {
        Job job;
        job.company = ctx.request.name;
        const auto& ident = p.value("identifier", nlohmann::json{});
        job.id = ident.is_object() ? json_string(ident, "value") : json_string(p, "identifier");
        job.title = json_string(p, "title");
        const auto& loc = p.value("jobLocation", nlohmann::json{});
        if (loc.is_array()) {
            for (const auto& l : loc) job.locations.push_back(format_address(l));
        } else if (loc.is_object()) {
            job.locations.push_back(format_address(loc));
        }
        if (!job.locations.empty()) job.location = job.locations.front();
        if (json_string(p, "jobLocationType") == "TELECOMMUTE") job.remote_type = "Remote";
        job.url = json_string(p, "url");
        if (job.url.empty()) job.url = ctx.request.url;
        job.posted = json_string(p, "datePosted");
        job.employment_type = first_string(p.value("employmentType", nlohmann::json{}));
        job.category = first_string(p.value("occupationalCategory", nlohmann::json{}));
        job.summary = truncate_utf8(strip_html(json_string(p, "description")), 600);
        job.source = name();
        job.source_url = ctx.request.url;
        job.scraped_at = now;
        if (ctx.options.include_raw) job.raw = p;
        result.jobs.push_back(std::move(job));
        if (reached_limit(ctx.options, result.jobs.size())) break;
    }
}

}  // namespace jobscraper
