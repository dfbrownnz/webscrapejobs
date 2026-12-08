#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// SAP SuccessFactors Career Site Builder sites (EY and many others), e.g.
//   https://careers.ey.com/ey/search/?q=&location=Raleigh
// The search page is server-rendered as a table of `tr.data-row` rows; pages
// are fetched by adding `startrow=<offset>` to the URL, so every filter in the
// URL (q, location, ...) is kept as-is. Detected from the page markup.
class SuccessFactorsScraper : public Scraper {
public:
    std::string name() const override { return "successfactors"; }
    bool matches_url(const Url&) const override { return false; }
    bool matches_html(const std::string& html) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests.
    static HtmlPage parse_page(const std::string& html, const Url& url);
};

}  // namespace jobscraper
