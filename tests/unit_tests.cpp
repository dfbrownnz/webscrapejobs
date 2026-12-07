// Offline unit tests (no network). Run: build/jobscraper_tests
#include "api/api_server.h"
#include "model/job.h"
#include "scrapers/accenture_scraper.h"
#include "scrapers/jsonld_scraper.h"
#include "scrapers/phenom_scraper.h"
#include "scrapers/workday_scraper.h"
#include "util/strings.h"
#include "util/url.h"

#include <functional>
#include <iostream>
#include <string>
#include <vector>

using namespace jobscraper;

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        ++g_checks;                                                                   \
        if (!(cond)) {                                                                \
            ++g_failures;                                                             \
            std::cerr << "  FAILED " << __FILE__ << ":" << __LINE__ << ": " #cond "\n"; \
        }                                                                             \
    } while (0)

#define CHECK_EQ(a, b)                                                                       \
    do {                                                                                     \
        ++g_checks;                                                                          \
        auto _va = (a);                                                                      \
        auto _vb = (b);                                                                      \
        if (!(_va == _vb)) {                                                                 \
            ++g_failures;                                                                    \
            std::cerr << "  FAILED " << __FILE__ << ":" << __LINE__ << ": " #a " == " #b     \
                      << "\n    got: " << _va << "\n    expected: " << _vb << "\n";          \
        }                                                                                    \
    } while (0)

std::vector<std::pair<std::string, std::function<void()>>>& tests() {
    static std::vector<std::pair<std::string, std::function<void()>>> t;
    return t;
}

struct Register {
    Register(const char* name, std::function<void()> fn) { tests().emplace_back(name, std::move(fn)); }
};

#define TEST(name)                                     \
    void name();                                       \
    static Register reg_##name(#name, name);           \
    void name()

}  // namespace

TEST(parses_urls_and_queries) {
    Url u;
    CHECK(parse_url("https://careers.cisco.com/global/en/search-results?keywords=United%20States", u));
    CHECK_EQ(u.scheme, std::string("https"));
    CHECK_EQ(u.host, std::string("careers.cisco.com"));
    CHECK_EQ(u.path, std::string("/global/en/search-results"));
    CHECK_EQ(u.query_value("keywords"), std::string("United States"));
    CHECK_EQ(u.origin(), std::string("https://careers.cisco.com"));
    CHECK_EQ(u.path_segments().size(), size_t(3));

    CHECK(parse_url("http://Example.com:8080/a?x=1&x=2&y=a+b#frag", u));
    CHECK_EQ(u.host, std::string("example.com"));
    CHECK_EQ(u.origin(), std::string("http://example.com:8080"));
    CHECK_EQ(u.query_values("x").size(), size_t(2));
    CHECK_EQ(u.query_value("y"), std::string("a b"));
    CHECK_EQ(u.fragment, std::string("frag"));

    CHECK(!parse_url("ftp://example.com", u));
    CHECK(!parse_url("not a url", u));
    CHECK(!parse_url("https://host:99999/", u));
    CHECK_EQ(percent_decode("100%"), std::string("100%"));
    CHECK_EQ(percent_encode("a b&c"), std::string("a%20b%26c"));
}

TEST(resolves_workday_urls) {
    Url u;
    WorkdayScraper::Target t;
    CHECK(parse_url("https://pwc.wd3.myworkdayjobs.com/en-US/US_Experienced_Careers/userHome", u));
    CHECK(WorkdayScraper::resolve(u, t));
    CHECK_EQ(t.tenant, std::string("pwc"));
    CHECK_EQ(t.site, std::string("US_Experienced_Careers"));
    CHECK_EQ(t.locale, std::string("en-US"));
    CHECK_EQ(t.api_url, std::string("https://pwc.wd3.myworkdayjobs.com/wday/cxs/pwc/US_Experienced_Careers/jobs"));
    CHECK_EQ(t.public_base, std::string("https://pwc.wd3.myworkdayjobs.com/en-US/US_Experienced_Careers"));

    CHECK(parse_url("https://acme.wd1.myworkdayjobs.com/External", u));
    CHECK(WorkdayScraper::resolve(u, t));
    CHECK_EQ(t.site, std::string("External"));
    CHECK(t.locale.empty());

    CHECK(parse_url("https://wd5.myworkdaysite.com/en-US/recruiting/acme/Careers/details/x", u));
    CHECK(WorkdayScraper::resolve(u, t));
    CHECK_EQ(t.tenant, std::string("acme"));
    CHECK_EQ(t.site, std::string("Careers"));
    CHECK_EQ(t.api_url, std::string("https://wd5.myworkdaysite.com/wday/cxs/acme/Careers/jobs"));

    CHECK(parse_url("https://pwc.wd3.myworkdayjobs.com/", u));
    CHECK(!WorkdayScraper::resolve(u, t));
    CHECK(parse_url("https://example.com/en-US/careers", u));
    CHECK(!WorkdayScraper::resolve(u, t));
}

TEST(detects_scrapers_by_url) {
    Url u;
    CHECK(parse_url("https://www.accenture.com/us-en/careers/jobsearch?jt=Senior%20Level", u));
    CHECK(AccentureScraper{}.matches_url(u));
    CHECK(!WorkdayScraper{}.matches_url(u));
    CHECK(parse_url("https://www.accenture.com/us-en/insights", u));
    CHECK(!AccentureScraper{}.matches_url(u));
    CHECK(parse_url("https://notaccenture.com/us-en/careers/jobsearch", u));
    CHECK(!AccentureScraper{}.matches_url(u));
    CHECK(parse_url("https://careers.cisco.com/global/en/search-results", u));
    CHECK(PhenomScraper{}.matches_url(u));
    CHECK(PhenomScraper{}.matches_html("<script>var phApp = phApp || {}; phApp.ddo = {}</script>"));
}

TEST(builds_accenture_filters_from_url) {
    Url u;
    CHECK(parse_url("https://www.accenture.com/us-en/careers/jobsearch?jt=Senior%20Level&et=Full-time&aoi=Cloud|Security&jk=java", u));
    auto f = AccentureScraper::build_filters(u);
    CHECK_EQ(f.size(), size_t(3));
    nlohmann::json expected_aoi = {{"fieldName", "areaOfInterestTitle.keyword"},
                                   {"items", {"Cloud", "Security"}},
                                   {"multiSelect", false}};
    bool found_aoi = false, found_jt = false, found_et = false;
    for (const auto& item : f) {
        if (item == expected_aoi) found_aoi = true;
        if (item["fieldName"] == "jobTypeDescription.keyword" && item["items"][0] == "Senior Level") found_jt = true;
        if (item["fieldName"] == "employeeType.keyword" && item["items"][0] == "Full-time") found_et = true;
    }
    CHECK(found_aoi);
    CHECK(found_jt);
    CHECK(found_et);
}

TEST(extracts_json_ld_job_postings) {
    const std::string html = R"(<html><head>
      <script type="application/ld+json">{"@context":"https://schema.org","@type":"Organization","name":"X"}</script>
      <script TYPE="application/ld+json">
        {"@graph":[{"@type":"JobPosting","title":"Engineer &amp; Lead","identifier":{"@type":"PropertyValue","value":"R1"},
          "datePosted":"2026-12-01","employmentType":["FULL_TIME"],
          "jobLocation":{"@type":"Place","address":{"addressLocality":"Austin","addressRegion":"TX","addressCountry":"US"}},
          "description":"<p>Build <b>things</b></p>"}]}
      </script></head></html>)";
    auto postings = JsonLdScraper::find_job_postings(html);
    CHECK_EQ(postings.size(), size_t(1));
    CHECK(JsonLdScraper{}.matches_html(html));
    CHECK(!JsonLdScraper{}.matches_html("<html></html>"));
}

TEST(string_helpers) {
    CHECK_EQ(slugify("Advanced Packaging Design Engineering Team Lead (Hybrid)"),
             std::string("Advanced-Packaging-Design-Engineering-Team-Lead-Hybrid"));
    CHECK_EQ(strip_html("<p>Hello&nbsp;<b>world</b></p>\n\n<ul><li>x</li></ul>"), std::string("Hello world x"));
    CHECK_EQ(extract_balanced_json(R"(x = {"a":"}{","b":[1,{"c":2}]}; y = 3)", 4),
             std::string(R"({"a":"}{","b":[1,{"c":2}]})"));
    CHECK_EQ(extract_balanced_json("{unterminated", 0), std::string());
    CHECK_EQ(truncate_utf8("h\xC3\xA9llo", 2), std::string("h..."));
}

TEST(csv_quotes_fields) {
    Job j;
    j.id = "1";
    j.title = "Engineer, \"Senior\"";
    j.locations = {"A", "B"};
    std::string csv = jobs_to_csv({j});
    CHECK(csv.find("\"Engineer, \"\"Senior\"\"\"") != std::string::npos);
    CHECK(csv.find(",A; B,") != std::string::npos);
}

TEST(job_json_round_trip) {
    Job j;
    j.id = "R1";
    j.company = "Acme";
    j.title = "Dev";
    j.locations = {"X"};
    nlohmann::json json = j;
    Job back = json.get<Job>();
    CHECK_EQ(back.key(), j.key());
    CHECK_EQ(back.locations.size(), size_t(1));
    CHECK(!json.contains("raw"));
}

TEST(derives_site_names) {
    CHECK_EQ(derive_site_name("https://careers.cisco.com/global/en/search-results"), std::string("cisco"));
    CHECK_EQ(derive_site_name("https://pwc.wd3.myworkdayjobs.com/en-US/X"), std::string("pwc"));
    CHECK_EQ(derive_site_name("https://www.accenture.com/us-en/careers/jobsearch"), std::string("accenture"));
}

int main() {
    for (const auto& [name, fn] : tests()) {
        int before = g_failures;
        fn();
        std::cout << (g_failures == before ? "[PASS] " : "[FAIL] ") << name << "\n";
    }
    std::cout << "\n" << g_checks << " checks, " << g_failures << " failure(s)\n";
    return g_failures == 0 ? 0 : 1;
}
