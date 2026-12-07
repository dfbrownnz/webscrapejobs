#include "scrapers/accenture_scraper.h"

#include "util/log.h"
#include "util/strings.h"

#include <algorithm>
#include <stdexcept>

namespace jobscraper {

namespace {

constexpr size_t kPageSize = 100;

struct ParamMapping {
    const char* param;
    const char* field;
};

// Mirrors the site's queryParamSerializationMapping.
constexpr ParamMapping kParamFields[] = {
    {"ct", "location.keyword"},
    {"jf", "function.keyword"},
    {"aoi", "areaOfInterestTitle.keyword"},
    {"et", "employeeType.keyword"},
    {"jt", "jobTypeDescription.keyword"},  // "Experience: 3-5 years" values go to yearsOfExperience
    {"ed", "education.keyword"},
    {"rt", "remoteType.keyword"},
    {"id", "requisitionId.keyword"},
};

// Accenture returns some list fields as Python-style strings: "['A', 'B']".
std::vector<std::string> parse_py_list(const std::string& s) {
    std::vector<std::string> out;
    std::string_view v = trim(s);
    if (v.size() < 2 || v.front() != '[' || v.back() != ']') {
        if (!v.empty()) out.emplace_back(v);
        return out;
    }
    v = v.substr(1, v.size() - 2);
    size_t i = 0;
    while (i < v.size()) {
        while (i < v.size() && (v[i] == ' ' || v[i] == ',')) ++i;
        if (i >= v.size()) break;
        char quote = v[i];
        if (quote == '\'' || quote == '"') {
            size_t end = v.find(quote, i + 1);
            if (end == std::string_view::npos) end = v.size();
            out.emplace_back(v.substr(i + 1, end - i - 1));
            i = end + 1;
        } else {
            size_t end = v.find(',', i);
            if (end == std::string_view::npos) end = v.size();
            out.emplace_back(trim(v.substr(i, end - i)));
            i = end;
        }
    }
    return out;
}

// Value of the first `attr="..."` occurrence in the page.
// List fields arrive either as JSON arrays or as Python-style strings.
std::vector<std::string> list_field(const nlohmann::json& p, const char* key) {
    auto it = p.find(key);
    if (it == p.end() || it->is_null()) return {};
    if (it->is_array()) return json_string_list(p, key);
    return parse_py_list(json_string(p, key));
}

std::string find_attr(const std::string& html, const std::string& attr) {
    const std::string needle = attr + "=\"";
    auto pos = html.find(needle);
    if (pos == std::string::npos) return {};
    pos += needle.size();
    auto end = html.find('"', pos);
    if (end == std::string::npos) return {};
    return decode_html_entities(std::string_view(html).substr(pos, end - pos));
}

}  // namespace

bool AccentureScraper::matches_url(const Url& url) const {
    bool host_ok = url.host == "accenture.com" ||
                   (url.host.size() > 14 && url.host.ends_with(".accenture.com")) ||
                   url.host == "www.accenture.cn";
    return host_ok && url.path.find("/careers/jobsearch") != std::string::npos;
}

nlohmann::json AccentureScraper::build_filters(const Url& url) {
    nlohmann::json filters = nlohmann::json::array();
    for (const auto& mapping : kParamFields) {
        std::vector<std::string> regular, years;
        for (const auto& raw : url.query_values(mapping.param)) {
            for (auto item : split(raw, '|')) {
                item = trim(item);
                if (item.empty()) continue;
                bool is_years = std::string_view(mapping.param) == "jt" && item.starts_with("Experience:");
                (is_years ? years : regular).emplace_back(item);
            }
        }
        if (!regular.empty()) {
            filters.push_back({{"fieldName", mapping.field}, {"items", regular}, {"multiSelect", false}});
        }
        if (!years.empty()) {
            filters.push_back({{"fieldName", "yearsOfExperience.keyword"}, {"items", years}, {"multiSelect", false}});
        }
    }
    return filters;
}

void AccentureScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    auto segments = ctx.url.path_segments();
    if (segments.empty()) throw std::runtime_error("cannot determine Accenture country site from URL");
    const std::string country_site = segments.front();  // "us-en"

    if (!ctx.html) {
        HttpResponse page = ctx.http.get(ctx.request.url);
        if (page.ok()) ctx.html = std::move(page.body);
        else log::warn("[", ctx.request.name, "] could not load search page; using defaults");
    }
    const std::string html = ctx.html.value_or("");

    std::string country = find_attr(html, "data-countrycode");
    std::string language = find_attr(html, "data-language-code");
    std::string min_score = find_attr(html, "data-minscore");
    if (language.empty()) language = country_site.substr(country_site.find('-') + 1);
    if (min_score.empty()) min_score = "0.6";
    if (country.empty()) {
        if (country_site.rfind("us-", 0) == 0) {
            country = "USA";
        } else {
            throw std::runtime_error("could not determine Accenture country code from the search page");
        }
    }

    const nlohmann::json filters = build_filters(ctx.url);
    const std::string keyword = ctx.url.query_value("jk");
    const std::string sort_by = ctx.url.has_query("sb") ? ctx.url.query_value("sb") : "0";
    const std::string api = ctx.url.origin() + "/api/accenture/elastic/findjobs";

    log::info("[", ctx.request.name, "] Accenture site=", country_site, " country=", country,
              " filters=", filters.dump(), keyword.empty() ? "" : " keyword=" + keyword);

    const HeaderList headers = {{"Origin", ctx.url.origin()}, {"Referer", ctx.request.url}};
    const std::string now = utc_timestamp_iso();

    size_t start = 0;
    while (true) {
        size_t size = kPageSize;
        if (ctx.options.max_jobs) size = std::min(size, ctx.options.max_jobs - result.jobs.size());

        FormFields form = {
            {"startIndex", std::to_string(start)},
            {"maxResultSize", std::to_string(size)},
            {"jobKeyword", keyword},
            {"jobCountry", country},
            {"jobLanguage", language},
            {"countrySite", country_site},
            {"sortBy", sort_by},
            {"searchType", "vectorSearch"},
            {"enableQueryBoost", "true"},
            {"minScore", min_score},
            {"getFeedbackJudgmentEnabled", "true"},
            {"useCleanEmbedding", "true"},
            {"score", "true"},
            {"totalHits", "true"},
            {"debugQuery", "false"},
            {"jobFilters", filters.dump()},
        };
        HttpResponse resp = ctx.http.post_multipart(api, form, headers);
        if (!resp.ok()) {
            throw std::runtime_error("Accenture findjobs API returned " +
                                     (resp.status ? std::to_string(resp.status) : resp.error));
        }
        auto data = nlohmann::json::parse(resp.body, nullptr, false);
        if (data.is_discarded()) throw std::runtime_error("Accenture findjobs API returned invalid JSON");

        if (start == 0) {
            const auto& total = data.value("totalHits", nlohmann::json{});
            result.total_available = total.is_object() ? total.value("total", 0) : total.is_number() ? total.get<size_t>() : 0;
        }
        const auto jobs = data.value("data", nlohmann::json::array());
        if (!jobs.is_array() || jobs.empty()) break;

        for (const auto& p : jobs) {
            Job job;
            job.company = ctx.request.name;
            job.id = json_string(p, "requisitionId");
            job.title = json_string(p, "title");
            job.locations = list_field(p, "location");
            job.location = json_string(p, "feedCity");
            if (job.location.empty() && !job.locations.empty()) job.location = job.locations.front();
            job.url = replace_all(json_string(p, "jobDetailUrl"), "{0}", country_site);
            job.posted = json_string(p, "postedDateText");
            if (job.posted.empty()) job.posted = json_string(p, "updateDate");
            job.employment_type = json_string(p, "employeeType");
            job.remote_type = json_string(p, "remoteType");
            job.category = join(list_field(p, "areaOfInterest"), ", ");
            job.experience_level = json_string(p, "jobTypeDescription");
            job.summary = json_string(p, "jobOverview");
            if (job.summary.empty()) job.summary = strip_html(json_string(p, "jobDescription"));
            job.summary = truncate_utf8(job.summary, 600);
            job.source = name();
            job.source_url = ctx.request.url;
            job.scraped_at = now;
            if (ctx.options.include_raw) job.raw = p;
            result.jobs.push_back(std::move(job));
            if (reached_limit(ctx.options, result.jobs.size())) return;
        }
        start += jobs.size();
        if (result.total_available != 0 && start >= result.total_available) break;
        polite_delay(ctx.options);
    }
}

}  // namespace jobscraper
