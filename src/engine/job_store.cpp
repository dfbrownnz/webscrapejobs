#include "engine/job_store.h"

#include "util/log.h"
#include "util/strings.h"

#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace jobscraper {

namespace {

void write_file(const fs::path& path, const std::string& content) {
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("cannot write " + tmp.string());
        out << content;
    }
    fs::rename(tmp, path);
}

std::string safe_label(const std::string& label) {
    std::string s = slugify(label);
    return s.empty() ? "jobs" : s;
}

}  // namespace

JobStore::JobStore(fs::path output_dir) : output_dir_(std::move(output_dir)) {
    fs::create_directories(output_dir_);
}

void JobStore::load() {
    const fs::path path = output_dir_ / "jobs.json";
    if (!fs::exists(path)) return;
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    auto j = nlohmann::json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_array()) {
        log::warn("ignoring unreadable job database ", path.string());
        return;
    }
    std::lock_guard lock(mutex_);
    for (const auto& item : j) {
        Job job = item.get<Job>();
        jobs_[job.key()] = std::move(job);
    }
    log::info("loaded ", jobs_.size(), " job(s) from ", path.string());
}

size_t JobStore::merge(const std::vector<Job>& jobs) {
    std::lock_guard lock(mutex_);
    size_t added = 0;
    for (const auto& job : jobs) {
        auto [it, inserted] = jobs_.insert_or_assign(job.key(), job);
        if (inserted) ++added;
    }
    try {
        persist_locked();
    } catch (const std::exception& e) {
        log::error("failed to persist job database: ", e.what());
    }
    return added;
}

void JobStore::persist_locked() const {
    nlohmann::json all = nlohmann::json::array();
    for (const auto& [key, job] : jobs_) all.push_back(job);
    write_file(output_dir_ / "jobs.json", all.dump(2));
}

std::vector<Job> JobStore::query(const JobQuery& q, size_t* total_matches) const {
    std::lock_guard lock(mutex_);
    const std::string company = to_lower(q.company);
    std::vector<Job> out;
    size_t matched = 0;
    for (const auto& [key, job] : jobs_) {
        if (!company.empty() && to_lower(job.company) != company) continue;
        if (!q.source.empty() && job.source != q.source) continue;
        if (!q.text.empty() && !contains_icase(job.title, q.text) && !contains_icase(job.summary, q.text) &&
            !contains_icase(job.category, q.text)) {
            continue;
        }
        if (!q.location.empty()) {
            bool loc_match = contains_icase(job.location, q.location);
            for (const auto& l : job.locations) loc_match = loc_match || contains_icase(l, q.location);
            if (!loc_match) continue;
        }
        if (matched++ < q.offset) continue;
        if (q.limit == 0 || out.size() < q.limit) out.push_back(job);
    }
    if (total_matches) *total_matches = matched;
    return out;
}

std::optional<Job> JobStore::find(const std::string& company, const std::string& id) const {
    std::lock_guard lock(mutex_);
    for (const auto& [key, job] : jobs_) {
        if (job.id == id && to_lower(job.company) == to_lower(company)) return job;
    }
    return std::nullopt;
}

size_t JobStore::size() const {
    std::lock_guard lock(mutex_);
    return jobs_.size();
}

std::map<std::string, size_t> JobStore::counts_by_company() const {
    std::lock_guard lock(mutex_);
    std::map<std::string, size_t> counts;
    for (const auto& [key, job] : jobs_) ++counts[job.company];
    return counts;
}

void JobStore::clear() {
    std::lock_guard lock(mutex_);
    jobs_.clear();
    persist_locked();
}

SavedFiles JobStore::save_snapshot(const std::vector<Job>& jobs, const std::string& label) const {
    const std::string base = safe_label(label) + "_" + utc_timestamp_compact();
    SavedFiles files;
    files.json_path = (output_dir_ / (base + ".json")).string();
    files.csv_path = (output_dir_ / (base + ".csv")).string();
    nlohmann::json arr = jobs;
    write_file(files.json_path, arr.dump(2));
    write_file(files.csv_path, jobs_to_csv(jobs));
    return files;
}

}  // namespace jobscraper
