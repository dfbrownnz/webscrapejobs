// Offline unit tests (no network). Run: build/jobscraper_tests
#include "api/api_server.h"
#include "model/job.h"
#include "scrapers/accenture_scraper.h"
#include "scrapers/avature_scraper.h"
#include "scrapers/fidelity_scraper.h"
#include "scrapers/jibe_scraper.h"
#include "scrapers/jsonld_scraper.h"
#include "scrapers/kpmg_scraper.h"
#include "scrapers/phenom_scraper.h"
#include "scrapers/successfactors_scraper.h"
#include "scrapers/workday_scraper.h"
#include "util/html.h"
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

TEST(html_helpers) {
    const std::string html = R"(<div class="a"><a data-href="2" href="/x?y=1&amp;z=2">One <b>bold</b></a></div>
<div class="a"><a href="/y">Two</a></div><footer>tail</footer>)";
    auto blocks = html_blocks(html, "<div class=\"a\"", "<footer");
    CHECK_EQ(blocks.size(), size_t(2));
    CHECK(blocks[1].find("tail") == std::string_view::npos);
    CHECK_EQ(html_attr(blocks[0], "href"), std::string("/x?y=1&z=2"));
    CHECK_EQ(html_text(blocks[0], "<a"), std::string("One bold"));
    CHECK_EQ(html_texts(html, "<a").size(), size_t(2));
    CHECK_EQ(parse_count("Showing 1,187 jobs"), size_t(1187));
    CHECK_EQ(parse_count("none"), size_t(0));
    CHECK_EQ(last_path_segment("https://a.com/en_US/careers/JobDetail/Dev/377565?x=1"), std::string("377565"));

    Url u;
    CHECK(parse_url("https://a.com/jobs/?page=1&loc=A&loc=B#results", u));
    CHECK_EQ(u.with_query({{"page", "3"}}), std::string("https://a.com/jobs/?loc=A&loc=B&page=3"));
}

TEST(parses_successfactors_rows) {
    const std::string html = R"(<span class="paginationLabel">Results <b>1 &ndash; 25</b> of <b>1,250</b></span>
<table><tr class="data-row"><td class="colTitle"><span class="jobTitle hidden-phone">
<a href="/ey/job/Seattle-Architect-WA-98104/1436384733/" class="jobTitle-link">Architect - Manager</a></span>
<span class="jobLocation">
Seattle, WA, US, 98104
<small class="nobr">+80 more&hellip;</small></span></td></tr>
<tr class="data-row"><td><a class="jobTitle-link" href="/ey/job/Raleigh-Dev/99/">Dev</a>
<span class="jobLocation">Raleigh, NC, US</span></td></tr></table>)";
    Url u;
    CHECK(parse_url("https://careers.ey.com/ey/search/?q=&location=Raleigh", u));
    CHECK(SuccessFactorsScraper{}.matches_html(html));
    auto page = SuccessFactorsScraper::parse_page(html, u);
    CHECK_EQ(page.total, size_t(1250));
    CHECK_EQ(page.jobs.size(), size_t(2));
    CHECK_EQ(page.jobs[0].id, std::string("1436384733"));
    CHECK_EQ(page.jobs[0].title, std::string("Architect - Manager"));
    CHECK_EQ(page.jobs[0].location, std::string("Seattle, WA, US, 98104"));
    CHECK_EQ(page.jobs[0].url, std::string("https://careers.ey.com/ey/job/Seattle-Architect-WA-98104/1436384733/"));
    CHECK_EQ(page.jobs[1].id, std::string("99"));
}

TEST(parses_avature_cards) {
    const std::string html = R"(<main><article class="article--result " data-total="496">
<h3 class="article__header__text__title article__header__text__title--2">
<a href="https://apply.deloitte.com/en_US/careers/JobDetail/AI-Strategist/377565" class="link">
AI Strategist
</a></h3>
<div class="article__header__text__subtitle"><span>Deloitte US</span> | <span>Deloitte Consulting LLP</span> | <span>Raleigh</span></div>
</article>
<article class="article--result " data-total="496"><h3 class="article__header__text__title"><a href="https://apply.deloitte.com/en_US/careers/JobDetail/Tax/1">Tax</a></h3></article></main>
<nav><span>1</span><span>2</span></nav>)";
    CHECK(AvatureScraper{}.matches_html(html));
    Url u;
    CHECK(parse_url("https://apply.deloitte.com/en_US/careers/SearchJobs/?search=Raleigh", u));
    CHECK(AvatureScraper{}.matches_url(u));
    auto page = AvatureScraper::parse_page(html);
    CHECK_EQ(page.total, size_t(496));
    CHECK_EQ(page.jobs.size(), size_t(2));
    CHECK_EQ(page.jobs[0].id, std::string("377565"));
    CHECK_EQ(page.jobs[0].title, std::string("AI Strategist"));
    CHECK_EQ(page.jobs[0].location, std::string("Raleigh"));
    CHECK_EQ(page.jobs[0].category, std::string("Deloitte Consulting LLP"));
    CHECK_EQ(page.jobs[1].location, std::string());  // pagination must not leak into the last card
    CHECK_EQ(AvatureScraper::parse_page(R"(<article class="article--result" data-total="999+"><h3 class="article__header__text__title"><a href="/a/1">A</a></h3></article>)").total, size_t(0));
}

TEST(parses_kpmg_cards) {
    const std::string html = R"(<div class="eyebrow"><span data-action="count">92</span> Results</div>
<div class="search--item mb-2 search--experienced "><a href="/jobdetail/?jobId=135530" data-id="832" class="box-shadow">
<div class="grid-view"><div class="px-3 py-1 eyebrow bg-search eyebrow text-white"> Experienced </div>
<div class="h4 mb-4">Associate Director, iPaaS</div><div class="text-xs text-dark-grey">49 Locations</div></div>
<div class="list-view d-flex"><div class="p-2 ps-4"><div class="h5 text-dark-grey">Associate Director, iPaaS</div>
<div class="text-xs text-dark-grey">Business Support Services | Albany, NY; Atlanta, GA; Raleigh, NC</div></div></div></a></div>
<nav class="holder--pagination"></nav>)";
    Url u;
    CHECK(parse_url("https://www.kpmguscareers.com/job-search/?location-filter=Raleigh%2C%20NC%7C&spage=1", u));
    CHECK(KpmgScraper{}.matches_url(u));
    auto page = KpmgScraper::parse_page(html, u);
    CHECK_EQ(page.total, size_t(92));
    CHECK_EQ(page.jobs.size(), size_t(1));
    const Job& j = page.jobs[0];
    CHECK_EQ(j.id, std::string("135530"));
    CHECK_EQ(j.title, std::string("Associate Director, iPaaS"));
    CHECK_EQ(j.category, std::string("Business Support Services"));
    CHECK_EQ(j.experience_level, std::string("Experienced"));
    CHECK_EQ(j.locations.size(), size_t(3));
    CHECK_EQ(j.location, std::string("Raleigh, NC"));
    CHECK_EQ(j.url, std::string("https://www.kpmguscareers.com/jobdetail/?jobId=135530"));
}

TEST(parses_fidelity_cards) {
    const std::string html = R"(<div class="grid job-listing" id="js-job-search-results" data-results="60">
<div class="card card-job" data-id="2136726"><div class="card-body">
<h2 class="card-title"><a class="stretched-link js-view-job" href="/en/jobs/2136726/principal-mobile-developer/">Principal, Mobile Developer</a></h2>
<div class="card-job-actions js-job" data-id="2136726"><button><span class="visually-hidden">Save</span></button></div>
<ul class="list-inline job-meta"><li class="list-inline-item"><span>Technology</span><span>Posted Dec 07</span></li>
<li class="list-inline-item">Salt Lake City, UT / Durham, NC</li><li class="list-inline-item work-pattern">Onsite</li></ul>
</div></div><nav><ul class="pagination"></ul></nav>)";
    Url u;
    CHECK(parse_url("https://jobs.fidelity.com/en/jobs/?region=North+Carolina&pagesize=20#results", u));
    CHECK(FidelityScraper{}.matches_url(u));
    auto page = FidelityScraper::parse_page(html, u);
    CHECK_EQ(page.total, size_t(60));
    CHECK_EQ(page.jobs.size(), size_t(1));
    const Job& j = page.jobs[0];
    CHECK_EQ(j.id, std::string("2136726"));
    CHECK_EQ(j.title, std::string("Principal, Mobile Developer"));
    CHECK_EQ(j.url, std::string("https://jobs.fidelity.com/en/jobs/2136726/principal-mobile-developer/"));
    CHECK_EQ(j.category, std::string("Technology"));
    CHECK_EQ(j.posted, std::string("Dec 07"));
    CHECK_EQ(j.remote_type, std::string("Onsite"));
    CHECK_EQ(j.locations.size(), size_t(2));
    CHECK_EQ(j.location, std::string("Salt Lake City, UT"));
}

TEST(parses_jibe_jobs) {
    Url u;
    CHECK(parse_url("https://jobs.firstcitizens.com/jobs?locations=Raleigh,North%20Carolina,United%20States&page=3&tags1=Full-Time", u));
    CHECK(JibeScraper{}.matches_url(u));
    CHECK(JibeScraper{}.matches_html("<script>window._jibe = {};</script>"));
    CHECK_EQ(JibeScraper::api_url(u, 2, 100),
             std::string("https://jobs.firstcitizens.com/api/jobs?locations=Raleigh%2CNorth%20Carolina%2CUnited%20States"
                         "&tags1=Full-Time&page=2&limit=100"));
    const auto data = nlohmann::json::parse(R"({"slug":"40418","req_id":"40418","title":"Senior Manager",
        "full_location":"Phoenix, Arizona; Raleigh, North Carolina","short_location":"Phoenix, Arizona",
        "categories":[{"name":"Compliance or Risk"}],"tags1":["Full-Time"],"tags2":["Remote"],
        "description":"<b>Overview</b><p>Leads a team.</p>","posted_date":"2026-12-08T16:25:00+0000",
        "apply_url":"https://external-firstcitizens.icims.com/jobs/40418/login",
        "meta_data":{"canonical_url":"https://jobs.firstcitizens.com/jobs/40418?lang=en-us"}})");
    const Job j = JibeScraper::to_job(data, u);
    CHECK_EQ(j.id, std::string("40418"));
    CHECK_EQ(j.title, std::string("Senior Manager"));
    CHECK_EQ(j.locations.size(), size_t(2));
    CHECK_EQ(j.location, std::string("Phoenix, Arizona"));
    CHECK_EQ(j.url, std::string("https://jobs.firstcitizens.com/jobs/40418?lang=en-us"));
    CHECK_EQ(j.employment_type, std::string("Full-Time"));
    CHECK_EQ(j.remote_type, std::string("Remote"));
    CHECK_EQ(j.category, std::string("Compliance or Risk"));
    CHECK(j.summary.find("Leads a team.") != std::string::npos);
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
