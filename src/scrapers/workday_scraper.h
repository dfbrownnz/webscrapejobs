#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// Workday-hosted career sites, e.g.
//   https://pwc.wd3.myworkdayjobs.com/en-US/US_Experienced_Careers/userHome
//   https://wd5.myworkdaysite.com/recruiting/<tenant>/<site>
// Uses the public CXS JSON API: POST /wday/cxs/<tenant>/<site>/jobs
// URL query params: q -> searchText, every other param -> appliedFacets.
class WorkdayScraper : public Scraper {
public:
    std::string name() const override { return "workday"; }
    bool matches_url(const Url& url) const override;
    bool matches_html(const std::string& html) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    struct Target {
        std::string tenant;
        std::string site;
        std::string locale;       // may be empty
        std::string api_url;      // .../wday/cxs/<tenant>/<site>/jobs
        std::string public_base;  // prefix for externalPath to build job URLs
    };
    // Exposed for tests.
    static bool resolve(const Url& url, Target& out);
};

}  // namespace jobscraper
