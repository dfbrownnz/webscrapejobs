#include "scrapers/phenom_scraper.h"

#include "util/log.h"
#include "util/strings.h"

#include <algorithm>
#include <stdexcept>

namespace jobscraper {

namespace {

constexpr size_t kPageSize = 100;

// Parses the JSON object that follows `marker` in the page (e.g. "phApp.ddo = ").
nlohmann::json extract_js_object(const std::string& html, std::string_view marker) {
    auto pos = html.find(marker);
    if (pos == std::string::npos) return {};
    auto brace = html.find('{', pos + marker.size());
    if (brace == std::string::npos) return {};
    std::string text = extract_balanced_json(html, brace);
    if (text.empty()) return {};
    auto j = nlohmann::json::parse(text, nullptr, false);
    return j.is_discarded() ? nlohmann::json{} : j;
}

bool is_non_facet_param(const std::string& key) {
    static const char* kIgnored[] = {"keywords", "from", "s", "size", "sortBy", "so", "m", "lang",
                                     "ref", "src", "source"};
    for (const char* k : kIgnored) {
        if (key == k) return true;
    }
    return key.rfind("utm_", 0) == 0;
}

Job to_job(const nlohmann::json& p, const std::string& base_url, const ScrapeContext& ctx,
           const std::string& now) {
    Job job;
    job.company = ctx.request.name;
    job.id = json_string(p, "jobId");
    if (job.id.empty()) job.id = json_string(p, "reqId");
    job.title = json_string(p, "title");
    job.location = json_string(p, "location");
    if (job.location.empty()) job.location = json_string(p, "cityStateCountry");
    job.locations = json_string_list(p, "multi_location");
    if (!job.id.empty() && !base_url.empty()) {
        job.url = base_url + "job/" + job.id + "/" + slugify(job.title);
    }
    job.apply_url = json_string(p, "applyUrl");
    job.posted = json_string(p, "postedDate");
    job.employment_type = json_string(p, "type");
    job.remote_type = json_string(p, "RemoteType");
    if (job.remote_type.empty()) job.remote_type = json_string(p, "remoteType");
    job.category = json_string(p, "category");
    job.experience_level = json_string(p, "experienceLevel");
    job.summary = strip_html(json_string(p, "descriptionTeaser"));
    job.source = "phenom";
    job.source_url = ctx.request.url;
    job.scraped_at = now;
    if (ctx.options.include_raw) job.raw = p;
    return job;
}

}  // namespace

bool PhenomScraper::matches_url(const Url& url) const {
    // Phenom sites usually live on custom domains; only claim well-known ones
    // here and rely on HTML detection for the rest.
    return url.host == "careers.cisco.com" || url.host == "jobs.cisco.com";
}

bool PhenomScraper::matches_html(const std::string& html) const {
    return html.find("phApp.ddo") != std::string::npos ||
           (html.find("var phApp") != std::string::npos && html.find("phenompeople") != std::string::npos);
}

void PhenomScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    if (!ctx.html) {
        HttpResponse page = ctx.http.get(ctx.request.url);
        if (!page.ok()) {
            throw std::runtime_error("search page returned " +
                                     (page.status ? std::to_string(page.status) : page.error));
        }
        ctx.html = std::move(page.body);
    }
    const std::string& html = *ctx.html;

    nlohmann::json app = extract_js_object(html, "var phApp = phApp ||");
    if (app.is_null()) app = extract_js_object(html, "var phApp =");
    nlohmann::json ddo = extract_js_object(html, "phApp.ddo = ");
    if (app.is_null() && ddo.is_null()) {
        throw std::runtime_error("page does not look like a Phenom career site (no phApp config)");
    }

    const std::string widgets = app.value("widgetApiEndpoint", ctx.url.origin() + "/widgets");
    std::string base_url = app.value("baseUrl", std::string{});
    if (!base_url.empty() && base_url.back() != '/') base_url.push_back('/');

    nlohmann::json selected_fields = nlohmann::json::object();
    for (const auto& [key, value] : ctx.url.query) {
        if (is_non_facet_param(key) || value.empty()) continue;
        selected_fields[key].push_back(value);
    }
    const std::string keywords = ctx.url.query_value("keywords");

    log::info("[", ctx.request.name, "] Phenom site=", app.value("refNum", std::string{"?"}),
              keywords.empty() ? "" : " keywords=" + keywords);

    const HeaderList headers = {{"Origin", ctx.url.origin()}, {"Referer", ctx.request.url}};
    const std::string now = utc_timestamp_iso();

    size_t from = 0;
    while (true) {
        size_t size = kPageSize;
        if (ctx.options.max_jobs) size = std::min(size, ctx.options.max_jobs - result.jobs.size());

        nlohmann::json body = {
            {"lang", app.value("locale", std::string{"en_us"})},
            {"deviceType", app.value("deviceType", std::string{"desktop"})},
            {"country", app.value("country", std::string{"us"})},
            {"pageName", app.value("pageName", std::string{"search-results"})},
            {"pageId", app.value("pageId", std::string{})},
            {"siteType", app.value("siteType", std::string{"external"})},
            {"ddoKey", "refineSearch"},
            {"sortBy", ctx.url.query_value("sortBy")},
            {"subsearch", ""},
            {"from", from},
            {"size", size},
            {"jobs", true},
            {"counts", false},
            {"all_fields", nlohmann::json::array()},
            {"clearAll", false},
            {"jdsource", "facets"},
            {"isSliderEnable", false},
            {"keywords", keywords},
            {"global", true},
            {"selected_fields", selected_fields},
            {"locationData", nlohmann::json::object()},
        };

        HttpResponse resp = ctx.http.post_json(widgets, body, headers);
        nlohmann::json search;
        if (resp.ok()) {
            auto data = nlohmann::json::parse(resp.body, nullptr, false);
            if (!data.is_discarded()) search = data.value("refineSearch", nlohmann::json{});
        }

        if (search.is_null() || !search.contains("data")) {
            // Fall back to the results embedded in the page for the first page.
            if (from == 0 && ddo.contains("eagerLoadRefineSearch")) {
                log::warn("[", ctx.request.name, "] widgets API unavailable (",
                          resp.status ? std::to_string(resp.status) : resp.error,
                          "); using results embedded in the page only");
                search = ddo["eagerLoadRefineSearch"];
            } else {
                throw std::runtime_error("Phenom widgets API returned " +
                                         (resp.status ? std::to_string(resp.status) : resp.error));
            }
        }

        if (from == 0) result.total_available = search.value("totalHits", 0);
        const auto jobs = search["data"].value("jobs", nlohmann::json::array());
        if (!jobs.is_array() || jobs.empty()) break;

        for (const auto& p : jobs) {
            result.jobs.push_back(to_job(p, base_url, ctx, now));
            if (reached_limit(ctx.options, result.jobs.size())) return;
        }
        from += jobs.size();
        if (from >= result.total_available || !resp.ok()) break;
        polite_delay(ctx.options);
    }
}

}  // namespace jobscraper
