#pragma once

#include "http/http_client.h"
#include "model/job.h"
#include "util/url.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace jobscraper {

// One career-site search to scrape.
struct SiteRequest {
    std::string name;  // label used as Job::company ("Cisco", "PwC", ...)
    std::string url;   // search-results URL exactly as seen in a browser
    std::string type;  // optional forced scraper ("workday", "phenom", "accenture", "jsonld")
};

struct ScrapeOptions {
    size_t max_jobs = 200;      // per site; 0 = no limit
    int page_delay_ms = 250;    // politeness delay between page requests
    bool include_raw = false;   // attach the site's original JSON record to each job
};

struct ScrapeResult {
    std::string site;
    std::string url;
    std::string scraper;          // which scraper handled it
    bool ok = false;
    std::string error;
    size_t total_available = 0;   // total matches reported by the site (0 = unknown)
    std::vector<Job> jobs;
    double seconds = 0.0;
};

void to_json(nlohmann::json& j, const ScrapeResult& r);  // summary only (no jobs)

// Context passed to a scraper. `html` is the search page if it was already
// downloaded during detection (scrapers may fetch it themselves otherwise).
struct ScrapeContext {
    const SiteRequest& request;
    const Url& url;
    const ScrapeOptions& options;
    HttpClient& http;
    std::optional<std::string> html;
};

class Scraper {
public:
    virtual ~Scraper() = default;

    virtual std::string name() const = 0;

    // Cheap detection from the URL alone (no network).
    virtual bool matches_url(const Url& url) const = 0;

    // Detection from the downloaded search page, used when no scraper matched
    // the URL. Default: not supported.
    virtual bool matches_html(const std::string& /*html*/) const { return false; }

    // Fills result.jobs / total_available. Throw std::runtime_error on failure.
    virtual void scrape(ScrapeContext& ctx, ScrapeResult& result) const = 0;
};

// Helpers shared by scrapers.
std::string json_string(const nlohmann::json& j, const char* key);
std::vector<std::string> json_string_list(const nlohmann::json& j, const char* key);
bool reached_limit(const ScrapeOptions& options, size_t count);
void polite_delay(const ScrapeOptions& options);

// One parsed page of a server-rendered result list.
struct HtmlPage {
    std::vector<Job> jobs;
    size_t total = 0;  // total matches reported by the page (0 = unknown)
};

// Pages through a server-rendered search (no JSON API). `page_url(page_index,
// rows_so_far)` builds the URL of each page, where rows_so_far counts every row
// parsed from earlier pages (use it for offset-style paging); `parse(html)`
// extracts a page's jobs.
// Stops at an empty page, a page with only already-seen jobs (some sites repeat
// the last page), the reported total, or options.max_jobs. Fills company,
// source, source_url and scraped_at on every job.
void scrape_html_pages(ScrapeContext& ctx, ScrapeResult& result, const std::string& scraper_name,
                       const std::function<std::string(size_t page_index, size_t rows_so_far)>& page_url,
                       const std::function<HtmlPage(const std::string& html)>& parse);

}  // namespace jobscraper
