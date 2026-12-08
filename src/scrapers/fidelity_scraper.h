#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// Fidelity Investments careers (server-rendered), e.g.
//   https://jobs.fidelity.com/en/jobs/?region=North+Carolina&location=Durham&pagesize=20
// Pages are fetched with `page=<n>`, keeping the URL's filters.
class FidelityScraper : public Scraper {
public:
    std::string name() const override { return "fidelity"; }
    bool matches_url(const Url& url) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests.
    static HtmlPage parse_page(const std::string& html, const Url& url);
};

}  // namespace jobscraper
