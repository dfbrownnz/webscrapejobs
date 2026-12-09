#include "scrapers/jibe_scraper.h"

#include "util/log.h"
#include "util/strings.h"

#include <algorithm>
#include <stdexcept>

namespace jobscraper {

namespace {

constexpr size_t kPageSize = 100;  // the API rejects larger limits (HTTP 422)
constexpr size_t kSummaryBytes = 500;

// Jibe clients use custom tag fields (tags1..tagsN); pick the work-arrangement one.
std::string find_remote_type(const nlohmann::json& data) {
    for (const auto& [key, value] : data.items()) {
        if (key.rfind("tags", 0) != 0 || !value.is_array()) continue;
        for (const auto& v : value) {
            if (!v.is_string()) continue;
            const std::string lower = to_lower(v.get<std::string>());
            if (lower == "remote" || lower == "hybrid" || lower == "in office" || lower == "on-site" ||
                lower == "onsite" || lower == "on site") {
                return v.get<std::string>();
            }
        }
    }
    return {};
}

}  // namespace

bool JibeScraper::matches_url(const Url& url) const {
    return url.host == "jobs.firstcitizens.com";
}

bool JibeScraper::matches_html(const std::string& html) const {
    return html.find("window._jibe") != std::string::npos;
}

std::string JibeScraper::api_url(const Url& url, size_t page, size_t limit) {
    Url api = url;
    api.path = "/api/jobs";
    return api.with_query({{"page", std::to_string(page)}, {"limit", std::to_string(limit)}});
}

Job JibeScraper::to_job(const nlohmann::json& data, const Url& url) {
    Job job;
    job.id = json_string(data, "req_id");
    if (job.id.empty()) job.id = json_string(data, "slug");
    job.title = json_string(data, "title");

    const std::string full_location = json_string(data, "full_location");  // split() returns views into it
    for (auto loc : split(full_location, ';')) {
        if (!trim(loc).empty()) job.locations.emplace_back(trim(loc));
    }
    job.location = job.locations.empty() ? json_string(data, "short_location") : job.locations.front();

    if (data.contains("meta_data")) job.url = json_string(data["meta_data"], "canonical_url");
    const std::string slug = json_string(data, "slug");
    if (job.url.empty() && !slug.empty()) job.url = url.origin() + "/jobs/" + slug;
    job.apply_url = json_string(data, "apply_url");
    job.posted = json_string(data, "posted_date");

    const auto tags1 = json_string_list(data, "tags1");
    job.employment_type = tags1.empty() ? json_string(data, "employment_type") : tags1.front();
    job.remote_type = find_remote_type(data);

    std::vector<std::string> categories;
    if (auto it = data.find("categories"); it != data.end() && it->is_array()) {
        for (const auto& c : *it) {
            const std::string name = json_string(c, "name");
            if (!name.empty()) categories.push_back(name);
        }
    }
    job.category = join(categories, ", ");
    job.summary = truncate_utf8(std::string(trim(strip_html(json_string(data, "description")))), kSummaryBytes);
    job.source = "jibe";
    return job;
}

void JibeScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    log::info("[", ctx.request.name, "] Jibe job search");
    const HeaderList headers = {{"Accept", "application/json"}, {"Referer", ctx.request.url}};
    const std::string now = utc_timestamp_iso();

    for (size_t page = 1;; ++page) {
        size_t limit = kPageSize;
        if (ctx.options.max_jobs) limit = std::min(limit, ctx.options.max_jobs - result.jobs.size());

        HttpResponse resp = ctx.http.get(api_url(ctx.url, page, limit), headers);
        if (!resp.ok()) {
            throw std::runtime_error("Jibe /api/jobs returned " +
                                     (resp.status ? std::to_string(resp.status) : resp.error));
        }
        auto body = nlohmann::json::parse(resp.body, nullptr, false);
        if (body.is_discarded() || !body.is_object()) {
            throw std::runtime_error("Jibe /api/jobs did not return JSON");
        }
        if (page == 1) result.total_available = body.value("totalCount", size_t{0});

        const auto jobs = body.value("jobs", nlohmann::json::array());
        if (!jobs.is_array() || jobs.empty()) break;
        for (const auto& entry : jobs) {
            const auto& data = entry.contains("data") ? entry["data"] : entry;
            Job job = to_job(data, ctx.url);
            job.company = ctx.request.name;
            job.source_url = ctx.request.url;
            job.scraped_at = now;
            if (ctx.options.include_raw) job.raw = data;
            result.jobs.push_back(std::move(job));
            if (reached_limit(ctx.options, result.jobs.size())) return;
        }
        if (result.jobs.size() >= result.total_available || jobs.size() < limit) break;
        polite_delay(ctx.options);
    }
}

}  // namespace jobscraper
