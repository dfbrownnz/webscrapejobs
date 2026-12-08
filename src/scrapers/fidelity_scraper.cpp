#include "scrapers/fidelity_scraper.h"

#include "util/html.h"
#include "util/log.h"
#include "util/strings.h"

namespace jobscraper {

bool FidelityScraper::matches_url(const Url& url) const {
    return url.host == "jobs.fidelity.com" && url.path.find("/jobs") != std::string::npos;
}

HtmlPage FidelityScraper::parse_page(const std::string& html, const Url& url) {
    HtmlPage page;
    page.total = parse_count(html_attr(html, "data-results"));

    for (auto card : html_blocks(html, "<div class=\"card card-job\"", "class=\"pagination")) {
        Job job;
        job.id = html_attr(card, "data-id");
        job.title = html_text(card, "class=\"card-title\"");
        const auto title_at = card.find("class=\"card-title\"");
        const std::string href = title_at == std::string_view::npos ? std::string{} : html_attr(card.substr(title_at), "href");
        job.url = href.empty() || href.rfind("http", 0) == 0 ? href : url.origin() + href;

        // <ul class="job-meta">: <li><span>Category</span><span>Posted Dec 07</span></li>
        //                         <li>City, ST / City, ST</li> <li class="... work-pattern">Onsite</li>
        const auto meta_at = card.find("job-meta");
        if (meta_at != std::string_view::npos) {
            const auto meta = card.substr(meta_at);
            for (const auto& span : html_texts(meta, "<span")) {
                if (span.rfind("Posted ", 0) == 0) job.posted = span.substr(7);
                else if (job.category.empty()) job.category = span;
            }
            for (const auto& item : html_texts(meta, "class=\"list-inline-item\"")) {
                if (item.find("Posted ") != std::string::npos) continue;  // category/date item
                for (auto loc : split(item, '/')) {
                    if (!trim(loc).empty()) job.locations.emplace_back(trim(loc));
                }
            }
            job.remote_type = html_text(meta, "work-pattern");
        }
        if (!job.locations.empty()) job.location = job.locations.front();
        if (!job.title.empty()) page.jobs.push_back(std::move(job));
    }
    return page;
}

void FidelityScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    log::info("[", ctx.request.name, "] Fidelity job search");
    scrape_html_pages(
        ctx, result, name(),
        [&](size_t page, size_t) {
            return page == 0 ? ctx.request.url : ctx.url.with_query({{"page", std::to_string(page + 1)}});
        },
        [&](const std::string& html) { return parse_page(html, ctx.url); });
}

}  // namespace jobscraper
