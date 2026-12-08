#include "scrapers/scraper.h"

#include "util/log.h"
#include "util/strings.h"

#include <chrono>
#include <stdexcept>
#include <unordered_set>
#include <thread>

namespace jobscraper {

void to_json(nlohmann::json& j, const ScrapeResult& r) {
    j = nlohmann::json{
        {"site", r.site},
        {"url", r.url},
        {"scraper", r.scraper},
        {"ok", r.ok},
        {"error", r.error},
        {"totalAvailable", r.total_available},
        {"downloaded", r.jobs.size()},
        {"seconds", r.seconds},
    };
}

std::string json_string(const nlohmann::json& j, const char* key) {
    if (!j.is_object()) return {};
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return {};
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number() || it->is_boolean()) return it->dump();
    return {};
}

std::vector<std::string> json_string_list(const nlohmann::json& j, const char* key) {
    std::vector<std::string> out;
    if (!j.is_object()) return out;
    auto it = j.find(key);
    if (it == j.end()) return out;
    if (it->is_array()) {
        for (const auto& v : *it) {
            if (v.is_string()) out.push_back(v.get<std::string>());
        }
    } else if (it->is_string()) {
        out.push_back(it->get<std::string>());
    }
    return out;
}

bool reached_limit(const ScrapeOptions& options, size_t count) {
    return options.max_jobs != 0 && count >= options.max_jobs;
}

void polite_delay(const ScrapeOptions& options) {
    if (options.page_delay_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(options.page_delay_ms));
    }
}

void scrape_html_pages(ScrapeContext& ctx, ScrapeResult& result, const std::string& scraper_name,
                       const std::function<std::string(size_t, size_t)>& page_url,
                       const std::function<HtmlPage(const std::string&)>& parse) {
    constexpr size_t kMaxPages = 1000;  // safety net against sites that never run out
    const std::string now = utc_timestamp_iso();
    std::unordered_set<std::string> seen;
    size_t rows = 0;

    for (size_t page = 0; page < kMaxPages; ++page) {
        const std::string url = page_url(page, rows);
        std::string html;
        if (page == 0 && ctx.html && url == ctx.request.url) {
            html = std::move(*ctx.html);
            ctx.html.reset();
        } else {
            if (page > 0) polite_delay(ctx.options);
            HttpResponse resp = ctx.http.get(url);
            if (!resp.ok()) {
                // A failure after some pages still leaves usable results.
                if (page > 0 && !result.jobs.empty()) {
                    log::warn("[", ctx.request.name, "] stopping at page ", page + 1, ": ", url, " returned ",
                              resp.status ? std::to_string(resp.status) : resp.error);
                    return;
                }
                throw std::runtime_error("search page " + url + " returned " +
                                         (resp.status ? std::to_string(resp.status) : resp.error));
            }
            html = std::move(resp.body);
        }

        HtmlPage parsed = parse(html);
        rows += parsed.jobs.size();
        if (page == 0) {
            result.total_available = parsed.total;
            if (parsed.jobs.empty() && parsed.total != 0) {
                throw std::runtime_error("the page reports " + std::to_string(parsed.total) +
                                         " jobs but none could be parsed (the site layout may have changed)");
            }
        }

        size_t added = 0;
        for (auto& job : parsed.jobs) {
            job.company = ctx.request.name;
            job.source = scraper_name;
            job.source_url = ctx.request.url;
            job.scraped_at = now;
            if (!seen.insert(job.key()).second) continue;
            result.jobs.push_back(std::move(job));
            ++added;
            if (reached_limit(ctx.options, result.jobs.size())) return;
        }
        if (added == 0) return;
        if (result.total_available != 0 && result.jobs.size() >= result.total_available) return;
    }
    log::warn("[", ctx.request.name, "] stopped after ", kMaxPages, " pages");
}

}  // namespace jobscraper
