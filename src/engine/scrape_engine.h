#pragma once

#include "scrapers/scraper.h"

#include <memory>
#include <string>
#include <vector>

namespace jobscraper {

// Picks the right scraper for each site and runs sites concurrently.
class ScrapeEngine {
public:
    explicit ScrapeEngine(HttpClientOptions http_options = {});

    // Detection order: forced type -> URL match -> download page and match HTML.
    ScrapeResult scrape(const SiteRequest& request, const ScrapeOptions& options) const;

    // Runs up to `max_parallel` sites at a time; results keep the input order.
    std::vector<ScrapeResult> scrape_all(const std::vector<SiteRequest>& requests,
                                         const ScrapeOptions& options, size_t max_parallel = 4) const;

    std::vector<std::string> scraper_names() const;

private:
    const Scraper* find_by_name(const std::string& name) const;

    HttpClientOptions http_options_;
    std::vector<std::unique_ptr<Scraper>> scrapers_;
};

}  // namespace jobscraper
