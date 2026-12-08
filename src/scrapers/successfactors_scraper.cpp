#include "scrapers/successfactors_scraper.h"

#include "util/html.h"
#include "util/log.h"
#include "util/strings.h"

namespace jobscraper {

bool SuccessFactorsScraper::matches_html(const std::string& html) const {
    return html.find("class=\"data-row") != std::string::npos &&
           html.find("jobTitle-link") != std::string::npos;
}

HtmlPage SuccessFactorsScraper::parse_page(const std::string& html, const Url& url) {
    HtmlPage page;
    // "Results <b>1 – 25</b> of <b>250</b>"
    if (auto results = html.find("Results <b>"); results != std::string::npos) {
        if (auto of = html.find("of <b>", results); of != std::string::npos) {
            page.total = parse_count(std::string_view(html).substr(of + 6, 20));
        }
    }

    for (auto row : html_blocks(html, "<tr class=\"data-row", "</table>")) {
        const auto link_at = row.find("jobTitle-link");
        if (link_at == std::string_view::npos) continue;
        // The href sits in the same <a> tag as the class, on either side of it.
        const auto tag_start = row.rfind('<', link_at);
        const auto tag = row.substr(tag_start, row.find('>', link_at) - tag_start);

        Job job;
        job.title = html_text(row, "jobTitle-link");
        const std::string href = html_attr(tag, "href");
        job.url = href.rfind("http", 0) == 0 ? href : url.origin() + href;
        job.id = last_path_segment(href);

        job.location = html_text(row, "class=\"jobLocation\"");
        // Multi-location jobs end with "+80 more…"; keep it as a separate hint.
        const std::string more = html_text(row, "class=\"nobr\"");
        if (!more.empty() && job.location.size() >= more.size() &&
            job.location.compare(job.location.size() - more.size(), more.size(), more) == 0) {
            job.location = std::string(trim(std::string_view(job.location).substr(0, job.location.size() - more.size())));
        }
        if (!job.location.empty()) job.locations.push_back(job.location);
        job.posted = html_text(row, "class=\"jobDate");
        if (!job.title.empty()) page.jobs.push_back(std::move(job));
    }
    return page;
}

void SuccessFactorsScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    log::info("[", ctx.request.name, "] SuccessFactors search ", ctx.url.origin(), ctx.url.path);
    scrape_html_pages(
        ctx, result, name(),
        [&](size_t page, size_t rows) {
            return page == 0 ? ctx.request.url : ctx.url.with_query({{"startrow", std::to_string(rows)}});
        },
        [&](const std::string& html) { return parse_page(html, ctx.url); });
}

}  // namespace jobscraper
