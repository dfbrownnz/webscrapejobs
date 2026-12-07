#pragma once

#include "scrapers/scraper.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace jobscraper {

struct SiteEntry {
    SiteRequest request;
    bool enabled = true;
};

struct Settings {
    std::string host = "127.0.0.1";
    int port = 8080;
    std::string output_dir = "output";
    size_t max_jobs_per_site = 200;
    size_t parallel_sites = 4;
    int page_delay_ms = 250;
};

// The list of career sites to search, stored in a JSON file (config/sites.json).
// Thread-safe; changes made through the API are written back to disk.
class SiteConfig {
public:
    explicit SiteConfig(std::filesystem::path path);

    void load();  // throws on malformed file; missing file = empty config
    void save() const;

    Settings settings() const;
    std::vector<SiteEntry> sites() const;
    std::optional<SiteEntry> find(const std::string& name) const;
    void upsert(const SiteEntry& entry);  // matched by name (case-insensitive)
    bool remove(const std::string& name);

    const std::filesystem::path& path() const { return path_; }

private:
    void save_locked() const;

    std::filesystem::path path_;
    mutable std::mutex mutex_;
    Settings settings_;
    std::vector<SiteEntry> sites_;
};

void to_json(nlohmann::json& j, const SiteEntry& s);
void from_json(const nlohmann::json& j, SiteEntry& s);

}  // namespace jobscraper
