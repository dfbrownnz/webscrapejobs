#pragma once

#include "scrapers/scraper.h"

namespace jobscraper {

// Generic fallback: extracts schema.org JobPosting objects from
// <script type="application/ld+json"> blocks (what Google Jobs indexes).
// Works for many server-rendered job pages; single page only (no pagination).
class JsonLdScraper : public Scraper {
public:
    std::string name() const override { return "jsonld"; }
    bool matches_url(const Url&) const override { return false; }
    bool matches_html(const std::string& html) const override;
    void scrape(ScrapeContext& ctx, ScrapeResult& result) const override;

    // Exposed for tests.
    static std::vector<nlohmann::json> find_job_postings(const std::string& html);
};

}  // namespace jobscraper
