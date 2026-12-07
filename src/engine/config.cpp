#include "engine/config.h"

#include "util/strings.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace jobscraper {

void to_json(nlohmann::json& j, const SiteEntry& s) {
    j = nlohmann::json{{"name", s.request.name}, {"url", s.request.url}, {"enabled", s.enabled}};
    if (!s.request.type.empty()) j["type"] = s.request.type;
}

void from_json(const nlohmann::json& j, SiteEntry& s) {
    s.request.name = j.at("name").get<std::string>();
    s.request.url = j.at("url").get<std::string>();
    s.request.type = j.value("type", std::string{});
    s.enabled = j.value("enabled", true);
}

SiteConfig::SiteConfig(fs::path path) : path_(std::move(path)) {}

void SiteConfig::load() {
    std::lock_guard lock(mutex_);
    if (!fs::exists(path_)) return;
    std::ifstream in(path_, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    auto j = nlohmann::json::parse(ss.str(), nullptr, true, /*ignore_comments=*/true);

    if (j.contains("settings")) {
        const auto& s = j["settings"];
        settings_.host = s.value("host", settings_.host);
        settings_.port = s.value("port", settings_.port);
        settings_.output_dir = s.value("outputDir", settings_.output_dir);
        settings_.max_jobs_per_site = s.value("maxJobsPerSite", settings_.max_jobs_per_site);
        settings_.parallel_sites = s.value("parallelSites", settings_.parallel_sites);
        settings_.page_delay_ms = s.value("pageDelayMs", settings_.page_delay_ms);
    }
    sites_ = j.value("sites", std::vector<SiteEntry>{});
}

void SiteConfig::save() const {
    std::lock_guard lock(mutex_);
    save_locked();
}

void SiteConfig::save_locked() const {
    nlohmann::json j = {
        {"settings",
         {{"host", settings_.host},
          {"port", settings_.port},
          {"outputDir", settings_.output_dir},
          {"maxJobsPerSite", settings_.max_jobs_per_site},
          {"parallelSites", settings_.parallel_sites},
          {"pageDelayMs", settings_.page_delay_ms}}},
        {"sites", sites_},
    };
    if (path_.has_parent_path()) fs::create_directories(path_.parent_path());
    std::ofstream out(path_, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write " + path_.string());
    out << j.dump(2) << '\n';
}

Settings SiteConfig::settings() const {
    std::lock_guard lock(mutex_);
    return settings_;
}

std::vector<SiteEntry> SiteConfig::sites() const {
    std::lock_guard lock(mutex_);
    return sites_;
}

std::optional<SiteEntry> SiteConfig::find(const std::string& name) const {
    std::lock_guard lock(mutex_);
    for (const auto& s : sites_) {
        if (to_lower(s.request.name) == to_lower(name)) return s;
    }
    return std::nullopt;
}

void SiteConfig::upsert(const SiteEntry& entry) {
    std::lock_guard lock(mutex_);
    bool replaced = false;
    for (auto& s : sites_) {
        if (to_lower(s.request.name) == to_lower(entry.request.name)) {
            s = entry;
            replaced = true;
            break;
        }
    }
    if (!replaced) sites_.push_back(entry);
    save_locked();
}

bool SiteConfig::remove(const std::string& name) {
    std::lock_guard lock(mutex_);
    auto before = sites_.size();
    std::erase_if(sites_, [&](const SiteEntry& s) { return to_lower(s.request.name) == to_lower(name); });
    if (sites_.size() == before) return false;
    save_locked();
    return true;
}

}  // namespace jobscraper
