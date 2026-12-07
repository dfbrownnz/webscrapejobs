#include "model/job.h"

#include "util/strings.h"

namespace jobscraper {

void to_json(nlohmann::json& j, const Job& job) {
    j = nlohmann::json{
        {"id", job.id},
        {"company", job.company},
        {"title", job.title},
        {"location", job.location},
        {"locations", job.locations},
        {"url", job.url},
        {"applyUrl", job.apply_url},
        {"posted", job.posted},
        {"employmentType", job.employment_type},
        {"remoteType", job.remote_type},
        {"category", job.category},
        {"experienceLevel", job.experience_level},
        {"summary", job.summary},
        {"source", job.source},
        {"sourceUrl", job.source_url},
        {"scrapedAt", job.scraped_at},
    };
    if (!job.raw.is_null()) j["raw"] = job.raw;
}

void from_json(const nlohmann::json& j, Job& job) {
    auto str = [&](const char* key) { return j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string{}; };
    job.id = str("id");
    job.company = str("company");
    job.title = str("title");
    job.location = str("location");
    job.locations = j.value("locations", std::vector<std::string>{});
    job.url = str("url");
    job.apply_url = str("applyUrl");
    job.posted = str("posted");
    job.employment_type = str("employmentType");
    job.remote_type = str("remoteType");
    job.category = str("category");
    job.experience_level = str("experienceLevel");
    job.summary = str("summary");
    job.source = str("source");
    job.source_url = str("sourceUrl");
    job.scraped_at = str("scrapedAt");
    job.raw = j.value("raw", nlohmann::json{});
}

namespace {

std::string csv_field(const std::string& value) {
    bool needs_quotes = value.find_first_of(",\"\r\n") != std::string::npos;
    if (!needs_quotes) return value;
    return "\"" + replace_all(value, "\"", "\"\"") + "\"";
}

}  // namespace

std::string jobs_to_csv(const std::vector<Job>& jobs) {
    std::string out =
        "id,company,title,location,locations,url,applyUrl,posted,employmentType,remoteType,"
        "category,experienceLevel,summary,source,sourceUrl,scrapedAt\r\n";
    for (const auto& job : jobs) {
        const std::string fields[] = {
            job.id, job.company, job.title, job.location, join(job.locations, "; "), job.url,
            job.apply_url, job.posted, job.employment_type, job.remote_type, job.category,
            job.experience_level, job.summary, job.source, job.source_url, job.scraped_at,
        };
        bool first = true;
        for (const auto& f : fields) {
            if (!first) out += ',';
            first = false;
            out += csv_field(f);
        }
        out += "\r\n";
    }
    return out;
}

}  // namespace jobscraper
