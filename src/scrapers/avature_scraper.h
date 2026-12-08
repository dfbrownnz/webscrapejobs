#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// Avature career portals (Deloitte and others), e.g.
//   https://apply.deloitte.com/en_US/careers/SearchJobs/?search=Raleigh
// Results are server-rendered `article.article--result` cards; pages are
// fetched by adding `jobOffset=<offset>` to the URL, keeping its filters.
class AvatureScraper : public Scraper {
public:
    std::string name() const override { return "avature"; }
    bool matches_url(const Url& url) const override;
    bool matches_html(const std::string& html) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests.
    static HtmlPage parse_page(const std::string& html);
};

}  // namespace jobscraper
