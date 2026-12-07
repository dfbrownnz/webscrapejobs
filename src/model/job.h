#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace jobscraper {

// A single job opening, normalized across all supported career sites.
struct Job {
    std::string id;               // site-specific requisition / job id
    std::string company;          // site name from config, e.g. "Cisco"
    std::string title;
    std::string location;         // primary location as displayed
    std::vector<std::string> locations;  // all locations when the site lists several
    std::string url;              // public job-detail page
    std::string apply_url;        // direct apply link when the site provides one
    std::string posted;           // posted date/text as reported by the site
    std::string employment_type;  // "Full time", "Full-time", ...
    std::string remote_type;      // "Hybrid", "On-Site", "Remote", ...
    std::string category;         // job family / area of interest
    std::string experience_level; // "Senior Level", ...
    std::string summary;          // short plain-text description
    std::string source;           // scraper that produced it: workday, phenom, accenture, jsonld
    std::string source_url;       // the search URL that was scraped
    std::string scraped_at;       // ISO-8601 UTC
    nlohmann::json raw;           // original record (only when include_raw is requested)

    // Stable key used for de-duplication across runs.
    std::string key() const { return company + "|" + (id.empty() ? url : id); }
};

void to_json(nlohmann::json& j, const Job& job);
void from_json(const nlohmann::json& j, Job& job);

// CSV export (RFC 4180 quoting). Header row included.
std::string jobs_to_csv(const std::vector<Job>& jobs);

}  // namespace jobscraper
