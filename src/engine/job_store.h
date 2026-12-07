#pragma once

#include "model/job.h"
#include "scrapers/scraper.h"

#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace jobscraper {

struct JobQuery {
    std::string text;      // matches title, summary, category (case-insensitive)
    std::string company;   // exact (case-insensitive)
    std::string location;  // substring of location(s)
    std::string source;    // scraper name
    size_t offset = 0;
    size_t limit = 100;    // 0 = no limit
};

struct SavedFiles {
    std::string json_path;
    std::string csv_path;
};

// Thread-safe, de-duplicated collection of every job downloaded so far.
// Persisted to <output_dir>/jobs.json so it survives restarts.
class JobStore {
public:
    explicit JobStore(std::filesystem::path output_dir);

    void load();  // reads <output_dir>/jobs.json if present

    // Merges jobs (new ones added, existing ones refreshed). Returns # new jobs.
    size_t merge(const std::vector<Job>& jobs);

    std::vector<Job> query(const JobQuery& q, size_t* total_matches = nullptr) const;
    std::optional<Job> find(const std::string& company, const std::string& id) const;
    size_t size() const;
    std::map<std::string, size_t> counts_by_company() const;
    void clear();

    // Writes a timestamped snapshot of `jobs` (JSON + CSV) to the output dir.
    SavedFiles save_snapshot(const std::vector<Job>& jobs, const std::string& label) const;

    const std::filesystem::path& output_dir() const { return output_dir_; }

private:
    void persist_locked() const;

    std::filesystem::path output_dir_;
    mutable std::mutex mutex_;
    std::map<std::string, Job> jobs_;  // key -> job
};

}  // namespace jobscraper
