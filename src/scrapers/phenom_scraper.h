#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// Phenom People career sites (Cisco and many others), e.g.
//   https://careers.cisco.com/global/en/search-results?keywords=United%20States
// Reads the site config embedded in the search page (`var phApp = ...`) and
// pages through results with the site's `/widgets` refineSearch API.
// URL query params: keywords -> keywords, other params -> selected_fields facets.
class PhenomScraper : public Scraper {
public:
    std::string name() const override { return "phenom"; }
    bool matches_url(const Url& url) const override;
    bool matches_html(const std::string& html) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;
};

}  // namespace jobscraper
