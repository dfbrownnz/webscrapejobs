#include "http/http_client.h"

#include "util/log.h"

#include <httplib.h>

#include <chrono>
#include <thread>

namespace jobscraper {

namespace {

// Splits "https://host:port/path?query" into ("https://host:port", "/path?query")
// without re-encoding anything.
bool split_origin(const std::string& url, std::string& origin, std::string& path_and_query) {
    auto scheme_end = url.find("://");
    if (scheme_end == std::string::npos) return false;
    auto path_start = url.find_first_of("/?#", scheme_end + 3);
    if (path_start == std::string::npos) {
        origin = url;
        path_and_query = "/";
        return true;
    }
    origin = url.substr(0, path_start);
    path_and_query = url.substr(path_start);
    if (auto hash = path_and_query.find('#'); hash != std::string::npos) path_and_query.resize(hash);
    if (path_and_query.empty() || path_and_query.front() != '/') path_and_query.insert(0, "/");
    return true;
}

bool is_retryable(const HttpResponse& r) {
    return r.status == 0 || r.status == 429 || (r.status >= 500 && r.status <= 599);
}

}  // namespace

HttpClient::HttpClient(HttpClientOptions options) : options_(std::move(options)) {}

HttpResponse HttpClient::get(const std::string& url, const HeaderList& headers) {
    return send(Method::Get, url, {}, {}, headers);
}

HttpResponse HttpClient::post_json(const std::string& url, const nlohmann::json& body,
                                   const HeaderList& headers) {
    return send(Method::PostJson, url, body.dump(), {}, headers);
}

HttpResponse HttpClient::post_multipart(const std::string& url, const FormFields& fields,
                                        const HeaderList& headers) {
    return send(Method::PostMultipart, url, {}, fields, headers);
}

HttpResponse HttpClient::send(Method method, const std::string& url, const std::string& json_body,
                              const FormFields& fields, const HeaderList& headers) {
    std::string origin, path;
    if (!split_origin(url, origin, path)) {
        return HttpResponse{0, {}, "invalid URL: " + url};
    }

    httplib::Client client(origin);
    client.set_follow_location(true);
    client.set_connection_timeout(options_.connect_timeout_sec, 0);
    client.set_read_timeout(options_.read_timeout_sec, 0);
    client.enable_server_certificate_verification(options_.verify_tls);

    httplib::Headers h{
        {"User-Agent", options_.user_agent},
        {"Accept-Language", "en-US,en;q=0.9"},
    };
    bool has_accept = false;
    for (const auto& [k, v] : headers) {
        // httplib sets Content-Type for request bodies itself; a second copy makes
        // some servers (e.g. several Workday tenants) answer 500.
        if (httplib::detail::case_ignore::equal(k, "Content-Type")) continue;
        if (httplib::detail::case_ignore::equal(k, "Accept")) has_accept = true;
        h.emplace(k, v);
    }
    if (!has_accept) {
        h.emplace("Accept", method == Method::Get ? "text/html,application/json;q=0.9,*/*;q=0.8"
                                                  : "application/json, text/plain, */*");
    }

    HttpResponse response;
    int backoff = options_.retry_backoff_ms;
    for (int attempt = 0; attempt <= options_.max_retries; ++attempt) {
        httplib::Result result;
        switch (method) {
            case Method::Get:
                result = client.Get(path, h);
                break;
            case Method::PostJson:
                result = client.Post(path, h, json_body, "application/json");
                break;
            case Method::PostMultipart: {
                httplib::UploadFormDataItems items;
                items.reserve(fields.size());
                for (const auto& [name, value] : fields) items.push_back({name, value, "", ""});
                result = client.Post(path, h, items);
                break;
            }
        }

        response = HttpResponse{};
        if (result) {
            response.status = result->status;
            response.body = std::move(result->body);
        } else {
            response.error = httplib::to_string(result.error());
        }

        if (!is_retryable(response) || attempt == options_.max_retries) break;

        log::warn("HTTP ", (response.status ? std::to_string(response.status) : response.error),
                  " for ", url, "; retrying in ", backoff, "ms");
        std::this_thread::sleep_for(std::chrono::milliseconds(backoff));
        backoff *= 2;
    }
    return response;
}

}  // namespace jobscraper
