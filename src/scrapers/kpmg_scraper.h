#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// KPMG US careers (WordPress, server-rendered), e.g.
//   https://www.kpmguscareers.com/job-search/?career-level-parents=Experienced%7C&location-filter=Raleigh%2C%20NC%7C
// Pages are fetched with `spage=<n>`, keeping the URL's filters. When the URL
// has a `location-filter`, a matching city is used as each job's primary location.
class KpmgScraper : public Scraper {
public:
    std::string name() const override { return "kpmg"; }
    bool matches_url(const Url& url) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests.
    static HtmlPage parse_page(const std::string& html, const Url& url);
};

}  // namespace jobscraper
