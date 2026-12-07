#include "scrapers/scraper.h"

#include <chrono>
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

}  // namespace jobscraper
