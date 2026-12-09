#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// iCIMS Jibe career sites (First Citizens Bank, ...), e.g.
//   https://jobs.firstcitizens.com/jobs?locations=Raleigh,North%20Carolina,United%20States&tags1=Full-Time
// The search page renders results with JavaScript from `GET /api/jobs`, which
// accepts the same query parameters as the page. Pages are fetched with
// `page=<n>&limit=100`, keeping the URL's filters.
class JibeScraper : public Scraper {
public:
    std::string name() const override { return "jibe"; }
    bool matches_url(const Url& url) const override;
    bool matches_html(const std::string& html) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests.
    static std::string api_url(const Url& url, size_t page, size_t limit);
    static Job to_job(const nlohmann::json& data, const Url& url);
};

}  // namespace jobscraper
