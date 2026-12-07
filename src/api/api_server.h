#pragma once

#include "engine/config.h"
#include "engine/job_store.h"
#include "engine/scrape_engine.h"

#include <memory>
#include <string>

namespace httplib {
class Server;
}

namespace jobscraper {

// REST API (JSON over HTTP). See README.md for the endpoint reference.
class ApiServer {
public:
    ApiServer(SiteConfig& config, JobStore& store, const ScrapeEngine& engine);
    ~ApiServer();

    // Blocks until stop() is called. Returns false if the port could not be bound.
    bool listen(const std::string& host, int port);
    void stop();

private:
    void register_routes();

    SiteConfig& config_;
    JobStore& store_;
    const ScrapeEngine& engine_;
    std::unique_ptr<httplib::Server> server_;
};

// "https://careers.cisco.com/..." -> "cisco", "https://pwc.wd3.myworkdayjobs.com/..." -> "pwc"
std::string derive_site_name(const std::string& url);

}  // namespace jobscraper
