#include "scrapers/kpmg_scraper.h"

#include "util/html.h"
#include "util/log.h"
#include "util/strings.h"

namespace jobscraper {

bool KpmgScraper::matches_url(const Url& url) const {
    return (url.host == "www.kpmguscareers.com" || url.host == "kpmguscareers.com") &&
           url.path.rfind("/job-search", 0) == 0;
}

HtmlPage KpmgScraper::parse_page(const std::string& html, const Url& url) {
    // location-filter=Raleigh, NC|Durham, NC|
    std::vector<std::string> wanted;
    for (const auto& value : url.query_values("location-filter")) {
        for (auto part : split(value, '|')) {
            if (!trim(part).empty()) wanted.emplace_back(trim(part));
        }
    }

    HtmlPage page;
    page.total = parse_count(html_text(html, "data-action=\"count\""));

    for (auto card : html_blocks(html, "<div class=\"search--item", "holder--pagination")) {
        const std::string href = html_attr(card, "href");  // "/jobdetail/?jobId=135530"
        if (href.find("jobId=") == std::string::npos) continue;

        Job job;
        job.id = std::string(trim(std::string_view(href).substr(href.find("jobId=") + 6)));
        job.url = href.rfind("http", 0) == 0 ? href : url.origin() + href;
        job.experience_level = html_text(card, "bg-search");

        // The list view holds the title and "<practice area> | <loc>; <loc>; ...".
        const auto list_at = card.find("class=\"list-view");
        const auto details_html = list_at == std::string_view::npos ? card : card.substr(list_at);
        job.title = html_text(details_html, "class=\"h5");
        if (job.title.empty()) job.title = html_text(card, "class=\"h4");

        const std::string details = html_text(details_html, "class=\"text-xs");
        std::string_view locations = details;
        if (auto bar = details.find(" | "); bar != std::string::npos) {
            job.category = std::string(trim(std::string_view(details).substr(0, bar)));
            locations = std::string_view(details).substr(bar + 3);
        }
        for (auto loc : split(locations, ';')) {
            if (!trim(loc).empty()) job.locations.emplace_back(trim(loc));
        }
        for (const auto& loc : job.locations) {
            for (const auto& w : wanted) {
                if (job.location.empty() && contains_icase(loc, w)) job.location = loc;
            }
        }
        if (job.location.empty() && !job.locations.empty()) job.location = job.locations.front();

        if (!job.title.empty()) page.jobs.push_back(std::move(job));
    }
    return page;
}

void KpmgScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    log::info("[", ctx.request.name, "] KPMG job search");
    scrape_html_pages(
        ctx, result, name(),
        [&](size_t page, size_t) {
            return page == 0 ? ctx.request.url : ctx.url.with_query({{"spage", std::to_string(page + 1)}});
        },
        [&](const std::string& html) { return parse_page(html, ctx.url); });
}

}  // namespace jobscraper
