#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// accenture.com job search, e.g.
//   https://www.accenture.com/us-en/careers/jobsearch?jt=Senior%20Level&et=Full-time&aoi=Cloud
// Uses the site's own API: POST /api/accenture/elastic/findjobs (multipart form).
// URL query params (values may be '|' separated):
//   jk=keyword  ct=location  jf=job function  aoi=area of interest  et=employee type
//   jt=experience level  ed=education  rt=remote type  id=requisition id  sb=sort (0 relevance, 1 newest)
class AccentureScraper : public Scraper {
public:
    std::string name() const override { return "accenture"; }
    bool matches_url(const Url& url) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests: builds the `jobFilters` JSON from the search URL.
    static nlohmann::json build_filters(const Url& url);
};

}  // namespace jobscraper
