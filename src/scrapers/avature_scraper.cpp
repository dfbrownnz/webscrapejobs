#include "scrapers/avature_scraper.h"

#include "util/html.h"
#include "util/log.h"
#include "util/strings.h"

namespace jobscraper {

bool AvatureScraper::matches_url(const Url& url) const {
    return url.path.find("/careers/SearchJobs") != std::string::npos;
}

bool AvatureScraper::matches_html(const std::string& html) const {
    return html.find("article--result") != std::string::npos &&
           html.find("/careers/JobDetail/") != std::string::npos;
}

HtmlPage AvatureScraper::parse_page(const std::string& html) {
    HtmlPage page;
    for (auto card : html_blocks(html, "<article class=\"article--result")) {
        card = card.substr(0, card.find("</article>"));  // keep pagination out of the last card
        if (page.jobs.empty()) {
            // Exact count, or a capped one such as "999+" (treated as unknown).
            const std::string total = html_attr(card, "data-total");
            if (total.find('+') == std::string::npos) page.total = parse_count(total);
        }

        const auto title_at = card.find("article__header__text__title");
        if (title_at == std::string_view::npos) continue;
        Job job;
        job.title = html_text(card, "article__header__text__title");
        job.url = html_attr(card.substr(title_at), "href");
        job.id = last_path_segment(job.url);

        // Subtitle: "<member firm> | <business> | <location>"
        const auto sub_at = card.find("article__header__text__subtitle");
        if (sub_at != std::string_view::npos) {
            auto parts = html_texts(card.substr(sub_at), "<span");
            if (!parts.empty()) job.location = parts.back();
            if (parts.size() >= 2) job.category = parts[parts.size() - 2];
        }
        if (!job.location.empty()) job.locations.push_back(job.location);
        if (!job.title.empty()) page.jobs.push_back(std::move(job));
    }
    return page;
}

void AvatureScraper::scrape(ScrapeContext& ctx, ScrapeResult& result) const {
    const std::string search = ctx.url.query_value("search");
    log::info("[", ctx.request.name, "] Avature search ", ctx.url.origin(), ctx.url.path,
              search.empty() ? "" : " search=" + search);
    scrape_html_pages(
        ctx, result, name(),
        [&](size_t page, size_t rows) {
            return page == 0 ? ctx.request.url : ctx.url.with_query({{"jobOffset", std::to_string(rows)}});
        },
        [](const std::string& html) { return parse_page(html); });
}

}  // namespace jobscraper
