#pragma once

#include <nlohmann/json.hpp>

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace jobscraper {

struct HttpResponse {
    int status = 0;          // 0 when the request never got a response
    std::string body;
    std::string error;       // transport error description, if any

    bool ok() const { return status >= 200 && status < 300; }
};

struct HttpClientOptions {
    std::string user_agent =
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/131.0 Safari/537.36";
    int connect_timeout_sec = 15;
    int read_timeout_sec = 45;
    int max_retries = 2;          // extra attempts for 429/5xx/transport errors
    int retry_backoff_ms = 1000;  // doubled each retry
    bool verify_tls = true;
};

using HeaderList = std::vector<std::pair<std::string, std::string>>;
using FormFields = std::vector<std::pair<std::string, std::string>>;

// Thin synchronous HTTP(S) client on top of cpp-httplib. Follows redirects and
// retries transient failures. Safe to use from one thread at a time; create one
// per worker thread.
class HttpClient {
public:
    explicit HttpClient(HttpClientOptions options = {});

    HttpResponse get(const std::string& url, const HeaderList& headers = {});
    HttpResponse post_json(const std::string& url, const nlohmann::json& body,
                           const HeaderList& headers = {});
    HttpResponse post_multipart(const std::string& url, const FormFields& fields,
                                const HeaderList& headers = {});

private:
    enum class Method { Get, PostJson, PostMultipart };
    HttpResponse send(Method method, const std::string& url, const std::string& json_body,
                      const FormFields& fields, const HeaderList& headers);

    HttpClientOptions options_;
};

}  // namespace jobscraper
