#include "engine/scrape_engine.h"

#include "scrapers/accenture_scraper.h"
#include "scrapers/avature_scraper.h"
#include "scrapers/fidelity_scraper.h"
#include "scrapers/jibe_scraper.h"
#include "scrapers/jsonld_scraper.h"
#include "scrapers/kpmg_scraper.h"
#include "scrapers/phenom_scraper.h"
#include "scrapers/successfactors_scraper.h"
#include "scrapers/workday_scraper.h"
#include "util/log.h"

#include <atomic>
#include <chrono>
#include <exception>
#include <thread>

namespace jobscraper {

ScrapeEngine::ScrapeEngine(HttpClientOptions http_options) : http_options_(std::move(http_options)) {
    // Order matters for HTML detection: specific platforms first, JSON-LD last.
    scrapers_.push_back(std::make_unique<WorkdayScraper>());
    scrapers_.push_back(std::make_unique<PhenomScraper>());
    scrapers_.push_back(std::make_unique<AccentureScraper>());
    scrapers_.push_back(std::make_unique<KpmgScraper>());
    scrapers_.push_back(std::make_unique<FidelityScraper>());
    scrapers_.push_back(std::make_unique<JibeScraper>());
    scrapers_.push_back(std::make_unique<SuccessFactorsScraper>());
    scrapers_.push_back(std::make_unique<AvatureScraper>());
    scrapers_.push_back(std::make_unique<JsonLdScraper>());
}

std::vector<std::string> ScrapeEngine::scraper_names() const {
    std::vector<std::string> names;
    for (const auto& s : scrapers_) names.push_back(s->name());
    return names;
}

const Scraper* ScrapeEngine::find_by_name(const std::string& name) const {
    for (const auto& s : scrapers_) {
        if (s->name() == name) return s.get();
    }
    return nullptr;
}

ScrapeResult ScrapeEngine::scrape(const SiteRequest& request, const ScrapeOptions& options) const {
    const auto started = std::chrono::steady_clock::now();
    ScrapeResult result;
    result.site = request.name;
    result.url = request.url;

    auto finish = [&]() -> ScrapeResult {
        result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        if (result.ok) {
            log::info("[", request.name, "] ", result.jobs.size(), " job(s) downloaded (",
                      result.total_available, " available) via ", result.scraper, " in ",
                      static_cast<int>(result.seconds * 1000), "ms");
        } else {
            log::error("[", request.name, "] failed: ", result.error);
        }
        return std::move(result);
    };

    Url url;
    if (!parse_url(request.url, url)) {
        result.error = "invalid URL (must be absolute http/https): " + request.url;
        return finish();
    }

    HttpClient http(http_options_);
    ScrapeContext ctx{request, url, options, http, std::nullopt};

    try {
        const Scraper* chosen = nullptr;
        if (!request.type.empty() && request.type != "auto") {
            chosen = find_by_name(request.type);
            if (!chosen) throw std::runtime_error("unknown scraper type '" + request.type + "'");
        }
        if (!chosen) {
            for (const auto& s : scrapers_) {
                if (s->matches_url(url)) {
                    chosen = s.get();
                    break;
                }
            }
        }
        if (!chosen) {
            // Unknown host: download the page once and sniff the platform.
            HttpResponse page = http.get(request.url);
            if (!page.ok()) {
                throw std::runtime_error("search page returned " +
                                         (page.status ? std::to_string(page.status) : page.error));
            }
            ctx.html = std::move(page.body);
            for (const auto& s : scrapers_) {
                if (s->matches_html(*ctx.html)) {
                    chosen = s.get();
                    break;
                }
            }
            if (!chosen) chosen = find_by_name("jsonld");  // reports a helpful error
        }

        result.scraper = chosen->name();
        chosen->scrape(ctx, result);
        result.ok = true;
    } catch (const std::exception& e) {
        result.error = e.what();
    }
    return finish();
}

std::vector<ScrapeResult> ScrapeEngine::scrape_all(const std::vector<SiteRequest>& requests,
                                                   const ScrapeOptions& options, size_t max_parallel) const {
    std::vector<ScrapeResult> results(requests.size());
    if (requests.empty()) return results;
    if (max_parallel == 0) max_parallel = 1;

    std::atomic<size_t> next{0};
    auto worker = [&] {
        for (size_t i = next++; i < requests.size(); i = next++) {
            results[i] = scrape(requests[i], options);
        }
    };

    std::vector<std::thread> threads;
    const size_t n = std::min(max_parallel, requests.size());
    for (size_t t = 0; t < n; ++t) threads.emplace_back(worker);
    for (auto& t : threads) t.join();
    return results;
}

}  // namespace jobscraper
