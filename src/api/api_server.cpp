#include "api/api_server.h"

#include "util/log.h"
#include "util/strings.h"
#include "util/url.h"

#include <httplib.h>

#include <chrono>

namespace jobscraper {

namespace {

using nlohmann::json;

void send_json(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    res.set_content(body.dump(2), "application/json; charset=utf-8");
}

void send_error(httplib::Response& res, int status, const std::string& message) {
    send_json(res, json{{"error", message}}, status);
}

size_t param_size(const httplib::Request& req, const char* key, size_t fallback) {
    if (!req.has_param(key)) return fallback;
    try {
        long long v = std::stoll(req.get_param_value(key));
        return v < 0 ? fallback : static_cast<size_t>(v);
    } catch (...) {
        return fallback;
    }
}

bool parse_body(const httplib::Request& req, httplib::Response& res, json& out) {
    if (req.body.empty()) {
        out = json::object();
        return true;
    }
    out = json::parse(req.body, nullptr, false);
    if (out.is_discarded() || !out.is_object()) {
        send_error(res, 400, "request body must be a JSON object");
        return false;
    }
    return true;
}

}  // namespace

std::string derive_site_name(const std::string& url_text) {
    Url url;
    if (!parse_url(url_text, url)) return "site";
    auto labels = split(url.host, '.');
    if (url.host.ends_with(".myworkdayjobs.com")) return std::string(labels.front());
    static const char* kGeneric[] = {"www", "careers", "career", "jobs", "job", "apply", "join", "boards"};
    for (size_t i = 0; i + 1 < labels.size(); ++i) {
        bool generic = false;
        for (const char* g : kGeneric) generic = generic || labels[i] == g;
        if (!generic) return std::string(labels[i]);
    }
    return url.host;
}

ApiServer::ApiServer(SiteConfig& config, JobStore& store, const ScrapeEngine& engine)
    : config_(config), store_(store), engine_(engine), server_(std::make_unique<httplib::Server>()) {
    register_routes();
}

ApiServer::~ApiServer() = default;

bool ApiServer::listen(const std::string& host, int port) {
    log::info("API listening on http://", host, ":", port);
    return server_->listen(host, port);
}

void ApiServer::stop() { server_->stop(); }

void ApiServer::register_routes() {
    auto& srv = *server_;
    srv.set_read_timeout(30, 0);
    srv.set_write_timeout(600, 0);  // scrapes can take a while

    srv.set_default_headers({{"Access-Control-Allow-Origin", "*"},
                             {"Access-Control-Allow-Methods", "GET, POST, DELETE, OPTIONS"},
                             {"Access-Control-Allow-Headers", "Content-Type"}});

    srv.set_logger([](const httplib::Request& req, const httplib::Response& res) {
        log::info(req.method, " ", req.path, " -> ", res.status);
    });

    srv.set_exception_handler([](const httplib::Request&, httplib::Response& res, std::exception_ptr ep) {
        std::string message = "internal error";
        try {
            if (ep) std::rethrow_exception(ep);
        } catch (const std::exception& e) {
            message = e.what();
        } catch (...) {
        }
        send_error(res, 500, message);
    });

    srv.Options(R"(/.*)", [](const httplib::Request&, httplib::Response& res) { res.status = 204; });

    srv.Get("/", [this](const httplib::Request&, httplib::Response& res) {
        send_json(res, json{
            {"service", "jobscraper"},
            {"scrapers", engine_.scraper_names()},
            {"endpoints",
             {"GET    /health",
              "GET    /api/sites",
              "POST   /api/sites            {name, url, type?, enabled?}",
              "DELETE /api/sites/{name}",
              "POST   /api/scrape           {sites?, urls?, maxJobsPerSite?, includeRaw?, includeJobs?, save?}",
              "GET    /api/jobs             ?q=&company=&location=&source=&limit=&offset=&format=json|csv",
              "GET    /api/jobs/{company}/{id}",
              "DELETE /api/jobs",
              "GET    /api/stats"}},
        });
    });

    srv.Get("/health", [](const httplib::Request&, httplib::Response& res) {
        send_json(res, json{{"status", "ok"}, {"time", utc_timestamp_iso()}});
    });

    // ---- sites -------------------------------------------------------------

    srv.Get("/api/sites", [this](const httplib::Request&, httplib::Response& res) {
        send_json(res, json{{"sites", config_.sites()}});
    });

    srv.Post("/api/sites", [this](const httplib::Request& req, httplib::Response& res) {
        json body;
        if (!parse_body(req, res, body)) return;
        SiteEntry entry;
        entry.request.url = body.value("url", std::string{});
        Url parsed;
        if (!parse_url(entry.request.url, parsed)) return send_error(res, 400, "'url' must be an absolute http(s) URL");
        entry.request.name = body.value("name", derive_site_name(entry.request.url));
        entry.request.type = body.value("type", std::string{});
        entry.enabled = body.value("enabled", true);
        bool existed = config_.find(entry.request.name).has_value();
        config_.upsert(entry);
        send_json(res, json(entry), existed ? 200 : 201);
    });

    srv.Delete("/api/sites/:name", [this](const httplib::Request& req, httplib::Response& res) {
        const std::string name = req.path_params.at("name");
        if (!config_.remove(name)) return send_error(res, 404, "no site named '" + name + "'");
        res.status = 204;
    });

    // ---- scraping ----------------------------------------------------------

    srv.Post("/api/scrape", [this](const httplib::Request& req, httplib::Response& res) {
        json body;
        if (!parse_body(req, res, body)) return;
        const Settings settings = config_.settings();

        std::vector<SiteRequest> requests;
        if (body.contains("sites")) {
            if (!body["sites"].is_array()) return send_error(res, 400, "'sites' must be an array of site names");
            for (const auto& n : body["sites"]) {
                if (!n.is_string()) return send_error(res, 400, "'sites' must be an array of site names");
                auto site = config_.find(n.get<std::string>());
                if (!site) return send_error(res, 404, "no site named '" + n.get<std::string>() + "'");
                requests.push_back(site->request);
            }
        }
        if (body.contains("urls")) {
            if (!body["urls"].is_array()) return send_error(res, 400, "'urls' must be an array");
            for (const auto& u : body["urls"]) {
                SiteRequest r;
                if (u.is_string()) {
                    r.url = u.get<std::string>();
                } else if (u.is_object()) {
                    r.url = u.value("url", std::string{});
                    r.name = u.value("name", std::string{});
                    r.type = u.value("type", std::string{});
                }
                Url parsed;
                if (!parse_url(r.url, parsed)) return send_error(res, 400, "invalid URL in 'urls': " + r.url);
                if (r.name.empty()) r.name = derive_site_name(r.url);
                requests.push_back(std::move(r));
            }
        }
        if (!body.contains("sites") && !body.contains("urls")) {
            for (const auto& s : config_.sites()) {
                if (s.enabled) requests.push_back(s.request);
            }
        }
        if (requests.empty()) return send_error(res, 400, "nothing to scrape: no sites configured or requested");

        ScrapeOptions options;
        options.max_jobs = body.value("maxJobsPerSite", settings.max_jobs_per_site);
        options.include_raw = body.value("includeRaw", false);
        options.page_delay_ms = settings.page_delay_ms;
        const bool include_jobs = body.value("includeJobs", true);
        const bool save = body.value("save", true);

        const std::string started_at = utc_timestamp_iso();
        const auto started = std::chrono::steady_clock::now();
        auto results = engine_.scrape_all(requests, options, settings.parallel_sites);

        std::vector<Job> all_jobs;
        json summaries = json::array();
        size_t failures = 0;
        for (const auto& r : results) {
            summaries.push_back(r);
            if (!r.ok) ++failures;
            all_jobs.insert(all_jobs.end(), r.jobs.begin(), r.jobs.end());
        }

        json response = {
            {"startedAt", started_at},
            {"seconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count()},
            {"sites", summaries},
            {"jobCount", all_jobs.size()},
            {"newJobs", store_.merge(all_jobs)},
        };
        if (save && !all_jobs.empty()) {
            auto files = store_.save_snapshot(all_jobs, requests.size() == 1 ? requests.front().name : "scrape");
            response["savedTo"] = {{"json", files.json_path}, {"csv", files.csv_path}};
        }
        if (include_jobs) response["jobs"] = all_jobs;

        // 200 if anything succeeded, 502 if every site failed.
        send_json(res, response, failures == results.size() ? 502 : 200);
    });

    // ---- jobs --------------------------------------------------------------

    srv.Get("/api/jobs", [this](const httplib::Request& req, httplib::Response& res) {
        JobQuery q;
        q.text = req.get_param_value("q");
        q.company = req.get_param_value("company");
        q.location = req.get_param_value("location");
        q.source = req.get_param_value("source");
        q.offset = param_size(req, "offset", 0);
        q.limit = param_size(req, "limit", 100);

        size_t total = 0;
        auto jobs = store_.query(q, &total);
        if (req.get_param_value("format") == "csv") {
            res.set_header("Content-Disposition", "attachment; filename=\"jobs.csv\"");
            res.set_content(jobs_to_csv(jobs), "text/csv; charset=utf-8");
            return;
        }
        send_json(res, json{{"total", total}, {"offset", q.offset}, {"count", jobs.size()}, {"jobs", jobs}});
    });

    srv.Get("/api/jobs/:company/:id", [this](const httplib::Request& req, httplib::Response& res) {
        auto job = store_.find(req.path_params.at("company"), req.path_params.at("id"));
        if (!job) return send_error(res, 404, "job not found");
        send_json(res, json(*job));
    });

    srv.Delete("/api/jobs", [this](const httplib::Request&, httplib::Response& res) {
        store_.clear();
        res.status = 204;
    });

    srv.Get("/api/stats", [this](const httplib::Request&, httplib::Response& res) {
        send_json(res, json{{"totalJobs", store_.size()}, {"byCompany", store_.counts_by_company()}});
    });
}

}  // namespace jobscraper
