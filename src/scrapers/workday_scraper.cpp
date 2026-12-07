#include "scrapers/workday_scraper.h"

#include "util/log.h"
#include "util/strings.h"

#include <regex>
#include <stdexcept>

namespace jobscraper {

namespace {

constexpr size_t kPageSize = 20;  // Workday rejects limit > 20

bool ends_with(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

bool is_locale_segment(const std::string& s) {
    static const std::regex kLocale(R"(^[a-zA-Z]{2}(-[a-zA-Z]{2})?$)");
    return std::regex_match(s, kLocale);
}

// Params that appear in Workday URLs but are not search facets.
bool is_non_facet_param(const std::string& key) {
    return key == "q" || key == "source" || key == "ref" || key == "src" || key.rfind("utm_", 0) == 0;
}

}  // namespace

bool WorkdayScraper::resolve(const Url& url, Target& out) {
    out = Target{};
    auto segments = url.path_segments();
    size_t i = 0;
    if (i < segments.size() && is_locale_segment(segments[i])) out.locale = segments[i++];

    std::string base = url.origin();
    if (!out.locale.empty()) base += "/" + out.locale;

    if (ends_with(url.host, ".myworkdayjobs.com")) {
        // <tenant>.wdN.myworkdayjobs.com/[locale/]<site>/...
        out.tenant = url.host.substr(0, url.host.find('.'));
        if (i >= segments.size()) return false;
        out.site = segments[i];
        out.public_base = base + "/" + out.site;
    } else if (ends_with(url.host, ".myworkdaysite.com")) {
        // wdN.myworkdaysite.com/[locale/]recruiting/<tenant>/<site>/...
        if (segments.size() < i + 3 || segments[i] != "recruiting") return false;
        out.tenant = segments[i + 1];
        out.site = segments[i + 2];
        out.public_base = base + "/recruiting/" + out.tenant + "/" + out.site;
    } else {
        return false;
    }
    if (out.tenant.empty() || out.site.empty() || out.site == "wday") return false;
    out.api_url = url.origin() + "/wday/cxs/" + out.tenant + "/" + out.site + "/jobs";
    return true;
}

bool WorkdayScraper::matches_url(const Url& url) const {
    Target t;
    return resolve(url, t);
}

bool WorkdayScraper::matches_html(const std::string& html) const {
    // Custom domains fronting Workday still embed the CXS client.
    return html.find("myworkdayjobs.com") != std::string::npos &&
           html.find("wday/cxs") != std::string::npos;
}

void WorkdayScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    Target target;
    if (!resolve(ctx.url, target)) {
        throw std::runtime_error("not a recognizable Workday job-board URL: " + ctx.request.url);
    }

    nlohmann::json applied_facets = nlohmann::json::object();
    for (const auto& [key, value] : ctx.url.query) {
        if (is_non_facet_param(key) || value.empty()) continue;
        applied_facets[key].push_back(value);
    }
    const std::string search_text = ctx.url.query_value("q");

    log::info("[", ctx.request.name, "] Workday tenant=", target.tenant, " site=", target.site,
              search_text.empty() ? "" : " q=" + search_text);

    const HeaderList headers = {{"Origin", ctx.url.origin()}, {"Referer", ctx.request.url}};
    const std::string now = utc_timestamp_iso();

    size_t offset = 0;
    while (true) {
        nlohmann::json body = {{"appliedFacets", applied_facets},
                               {"limit", kPageSize},
                               {"offset", offset},
                               {"searchText", search_text}};
        HttpResponse resp = ctx.http.post_json(target.api_url, body, headers);
        if (!resp.ok()) {
            throw std::runtime_error("Workday API " + target.api_url + " returned " +
                                     (resp.status ? std::to_string(resp.status) : resp.error));
        }
        auto data = nlohmann::json::parse(resp.body, nullptr, false);
        if (data.is_discarded()) throw std::runtime_error("Workday API returned invalid JSON");

        // Workday only reports a reliable total on the first page.
        if (offset == 0) result.total_available = data.value("total", 0);

        const auto& postings = data.value("jobPostings", nlohmann::json::array());
        if (!postings.is_array() || postings.empty()) break;

        for (const auto& p : postings) {
            Job job;
            job.company = ctx.request.name;
            job.title = json_string(p, "title");
            auto bullets = json_string_list(p, "bulletFields");
            job.id = bullets.empty() ? json_string(p, "externalPath") : bullets.front();
            job.location = json_string(p, "locationsText");
            const std::string path = json_string(p, "externalPath");
            job.url = path.empty() ? std::string{} : target.public_base + path;
            job.apply_url = job.url.empty() ? std::string{} : job.url + "/apply";
            job.posted = json_string(p, "postedOn");
            job.employment_type = json_string(p, "timeType");
            job.remote_type = json_string(p, "remoteType");
            job.source = name();
            job.source_url = ctx.request.url;
            job.scraped_at = now;
            if (ctx.options.include_raw) job.raw = p;
            result.jobs.push_back(std::move(job));
            if (reached_limit(ctx.options, result.jobs.size())) return;
        }

        offset += postings.size();
        if (result.total_available != 0 && offset >= result.total_available) break;
        polite_delay(ctx.options);
    }
}

}  // namespace jobscraper
