// jobscraper - searches career sites and downloads job openings.
//
//   jobscraper serve  [--config FILE] [--host HOST] [--port N]
//   jobscraper scrape [--config FILE] [--max N] [--raw] [URL ...]
//   jobscraper sites  [--config FILE]

#include "api/api_server.h"
#include "engine/config.h"
#include "engine/job_store.h"
#include "engine/scrape_engine.h"
#include "util/log.h"

#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace jobscraper;

namespace {

ApiServer* g_server = nullptr;

void handle_signal(int) {
    if (g_server) g_server->stop();
}

void print_usage() {
    std::cout <<
        "Usage:\n"
        "  jobscraper serve  [--config FILE] [--host HOST] [--port N]\n"
        "      Start the REST API (default http://127.0.0.1:8080).\n"
        "  jobscraper scrape [--config FILE] [--max N] [--raw] [URL ...]\n"
        "      Scrape the given URLs (or every enabled site in the config) once,\n"
        "      print a summary and write JSON + CSV files to the output directory.\n"
        "  jobscraper sites  [--config FILE]\n"
        "      List configured sites.\n"
        "\n"
        "Options:\n"
        "  --config FILE   site list / settings (default: config/sites.json)\n"
        "  --output DIR    where downloaded jobs are written (default from config: output)\n"
        "  --max N         max jobs per site, 0 = unlimited (default from config: 200)\n"
        "  --raw           include each site's original JSON record in the output\n"
        "  --verbose       debug logging\n";
}

struct Args {
    std::string command;
    std::string config = "config/sites.json";
    std::string host;
    int port = 0;
    std::string output;
    long long max_jobs = -1;
    bool raw = false;
    bool verbose = false;
    std::vector<std::string> urls;
};

bool parse_args(int argc, char** argv, Args& a) {
    if (argc < 2) return false;
    a.command = argv[1];
    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::invalid_argument("missing value for " + arg);
            return argv[++i];
        };
        if (arg == "--config") a.config = next();
        else if (arg == "--host") a.host = next();
        else if (arg == "--port") a.port = std::stoi(next());
        else if (arg == "--output") a.output = next();
        else if (arg == "--max") a.max_jobs = std::stoll(next());
        else if (arg == "--raw") a.raw = true;
        else if (arg == "--verbose" || arg == "-v") a.verbose = true;
        else if (arg == "--help" || arg == "-h") return false;
        else if (!arg.empty() && arg[0] == '-') throw std::invalid_argument("unknown option " + arg);
        else a.urls.push_back(arg);
    }
    return true;
}

int run_scrape(const Args& args, SiteConfig& config, JobStore& store, const ScrapeEngine& engine) {
    const Settings settings = config.settings();
    std::vector<SiteRequest> requests;
    for (const auto& url : args.urls) requests.push_back(SiteRequest{derive_site_name(url), url, ""});
    if (requests.empty()) {
        for (const auto& s : config.sites()) {
            if (s.enabled) requests.push_back(s.request);
        }
    }
    if (requests.empty()) {
        std::cerr << "No URLs given and no enabled sites in " << config.path().string() << "\n";
        return 2;
    }

    ScrapeOptions options;
    options.max_jobs = args.max_jobs >= 0 ? static_cast<size_t>(args.max_jobs) : settings.max_jobs_per_site;
    options.include_raw = args.raw;
    options.page_delay_ms = settings.page_delay_ms;

    auto results = engine.scrape_all(requests, options, settings.parallel_sites);

    std::vector<Job> all;
    int failures = 0;
    std::cout << "\n";
    for (const auto& r : results) {
        if (r.ok) {
            std::cout << "  OK    " << r.site << " [" << r.scraper << "]: " << r.jobs.size() << " job(s)";
            if (r.total_available) std::cout << " of " << r.total_available << " available";
            std::cout << "\n";
        } else {
            ++failures;
            std::cout << "  FAIL  " << r.site << ": " << r.error << "\n";
        }
        all.insert(all.end(), r.jobs.begin(), r.jobs.end());
    }

    if (!all.empty()) {
        size_t added = store.merge(all);
        auto files = store.save_snapshot(all, requests.size() == 1 ? requests.front().name : "scrape");
        std::cout << "\n  " << all.size() << " job(s) downloaded (" << added << " new)\n"
                  << "  JSON: " << files.json_path << "\n"
                  << "  CSV:  " << files.csv_path << "\n";
    }
    return failures == static_cast<int>(results.size()) ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Args args;
    try {
        if (!parse_args(argc, argv, args)) {
            print_usage();
            return argc < 2 ? 2 : 0;
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n\n";
        print_usage();
        return 2;
    }
    if (args.verbose) log::set_level(log::Level::Debug);

    try {
        SiteConfig config(args.config);
        config.load();
        const Settings settings = config.settings();

        JobStore store(args.output.empty() ? settings.output_dir : args.output);
        store.load();
        ScrapeEngine engine;

        if (args.command == "serve") {
            ApiServer server(config, store, engine);
            g_server = &server;
            std::signal(SIGINT, handle_signal);
            std::signal(SIGTERM, handle_signal);
            const std::string host = args.host.empty() ? settings.host : args.host;
            const int port = args.port ? args.port : settings.port;
            if (!server.listen(host, port)) {
                log::error("could not listen on ", host, ":", port, " (port in use?)");
                return 1;
            }
            log::info("server stopped");
            return 0;
        }
        if (args.command == "scrape") return run_scrape(args, config, store, engine);
        if (args.command == "sites") {
            std::cout << nlohmann::json(config.sites()).dump(2) << "\n";
            return 0;
        }
        std::cerr << "unknown command '" << args.command << "'\n\n";
        print_usage();
        return 2;
    } catch (const std::exception& e) {
        log::error(e.what());
        return 1;
    }
}
