# jobscraper

A C++20 REST API and CLI that searches a list of career websites and downloads their job openings into JSON and CSV.

Where a site has a JSON API, it calls that directly: the same endpoint the site's JavaScript uses. Sites that render results on the server are read from the HTML search pages. Either way, no headless browser is needed.

| Scraper     | Platform / site                     | Endpoint used                                   | Example URL |
|-------------|-------------------------------------|-------------------------------------------------|-------------|
| `phenom`    | Phenom People sites (Cisco, ...)    | `POST /widgets` (refineSearch)                  | `https://careers.cisco.com/global/en/search-results?keywords=United%20States` |
| `workday`   | Any `*.myworkdayjobs.com` / `myworkdaysite.com` tenant | `POST /wday/cxs/<tenant>/<site>/jobs` | `https://pwc.wd3.myworkdayjobs.com/en-US/US_Experienced_Careers/userHome` |
| `accenture` | accenture.com job search            | `POST /api/accenture/elastic/findjobs`          | `https://www.accenture.com/us-en/careers/jobsearch?jt=Senior%20Level&et=Full-time&aoi=Cloud` |
| `successfactors` | SAP SuccessFactors career sites (EY, ...) | the search page itself (`startrow=` paging)  | `https://careers.ey.com/ey/search/?q=&location=Raleigh` |
| `avature`   | Avature portals (Deloitte, ...)      | the search page itself (`jobOffset=` paging)    | `https://apply.deloitte.com/en_US/careers/SearchJobs/?search=Raleigh` |
| `kpmg`      | kpmguscareers.com                    | the search page itself (`spage=` paging)        | `https://www.kpmguscareers.com/job-search/?location-filter=Raleigh%2C%20NC%7C` |
| `fidelity`  | jobs.fidelity.com                    | the search page itself (`page=` paging)         | `https://jobs.fidelity.com/en/jobs/?region=North+Carolina&location=Durham` |
| `jibe`      | iCIMS Jibe sites (First Citizens, ...) | `GET /api/jobs` (`page=` / `limit=` paging)   | `https://jobs.firstcitizens.com/jobs?locations=Raleigh,North%20Carolina,United%20States&tags1=Full-Time` |
| `jsonld`    | Fallback for any page with schema.org `JobPosting` data | the page itself                      | — |

The scraper is chosen automatically. The URL is checked first. If that doesn't identify the platform, the page is downloaded once and inspected, so Phenom and Workday sites on custom domains are detected too. You can also force a scraper with `"type"` in the config.

Search filters come from the URL you paste from your browser:
- **Workday:** `q` becomes the search text, and every other parameter becomes a facet.
- **Phenom:** `keywords` becomes the search keywords, and other parameters become facets.
- **Accenture:** `jk`, `jt`, `et`, `aoi`, `ct`, `jf`, `ed`, `rt` (values may be `|`-separated).
- **Jibe:** every URL parameter is passed to the API unchanged, so browser filters apply.
- **SuccessFactors, Avature, KPMG, Fidelity:** the URL is used as-is, so any filter you set in the browser applies. Only the paging parameter is changed.

## Quick start (Windows / PowerShell)

Run these from the project folder.

**1. Put MSYS2 on PATH** for the current terminal session. `jobscraper.exe` needs the OpenSSL and C++ runtime DLLs from this folder, or it won't start:
```powershell
$env:PATH = "D:\app\c\ucrt64\bin;$env:PATH"
```

**2. Build** (only needed the first time and after code changes):
```powershell
.\build.ps1 -MingwBin D:\app\c\ucrt64\bin
```

**3a. One-off scrape** of every enabled site in `config\sites.json`:
```powershell
.\build\jobscraper.exe scrape
```
This prints a summary and writes `output\scrape_<timestamp>.json` and `.csv`. You can also pass URLs directly; `--max 0` removes the 200-jobs-per-site limit:
```powershell
.\build\jobscraper.exe scrape --max 0 "https://careers.cisco.com/global/en/search-results?keywords=United%20States"
```

**3b. Or run the API server:**
```powershell
.\build\jobscraper.exe serve
```
It listens on `http://127.0.0.1:8080`; press Ctrl+C to stop it. Open that address in a browser to see the list of endpoints. From a second terminal:
```powershell
# Scrape all configured sites
Invoke-RestMethod -Method Post http://127.0.0.1:8080/api/scrape -Body '{"includeJobs":false}'

# Query what was downloaded
Invoke-RestMethod "http://127.0.0.1:8080/api/jobs?company=pwc&q=manager&limit=5"

# Export as CSV
Invoke-WebRequest "http://127.0.0.1:8080/api/jobs?format=csv" -OutFile jobs.csv
```

**To change which sites are searched,** edit `config\sites.json`. Paste a search URL from your browser, with whatever filters you want applied.

## Build

Requirements: a C++20 compiler and OpenSSL 3. On Windows, use MSYS2 UCRT64:
`pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-openssl`.
The other dependencies, [cpp-httplib](https://github.com/yhirose/cpp-httplib) v0.70.0 and [nlohmann/json](https://github.com/nlohmann/json) v3.12.0, are vendored in `third_party/`.

**Without CMake (Windows / PowerShell):**
```powershell
.\build.ps1 -MingwBin D:\app\c\ucrt64\bin -Test     # -> build\jobscraper.exe
```

**With CMake:**
```sh
cmake -S . -B build/cmake -G Ninja                   # add -DOPENSSL_ROOT_DIR=<msys64>/ucrt64 if CMake is not MSYS2's own
cmake --build build/cmake
ctest --test-dir build/cmake
```

At runtime, the OpenSSL DLLs (`libssl-3-x64.dll`, `libcrypto-3-x64.dll`) must be on `PATH`, or copied next to the exe.

## Usage

```sh
jobscraper scrape                       # scrape every enabled site in config/sites.json
jobscraper scrape --max 0 <url> <url>   # scrape specific URLs, no per-site limit
jobscraper serve --port 8080            # start the REST API
jobscraper sites                        # list configured sites
```

Each scrape writes a timestamped `output/<name>_<time>.json` and a matching `.csv`. All jobs ever downloaded are also kept, de-duplicated, in `output/jobs.json`, which the API serves from.

## Configuration: `config/sites.json`

```json
{
  "settings": { "host": "127.0.0.1", "port": 8080, "outputDir": "output",
                "maxJobsPerSite": 200, "parallelSites": 4, "pageDelayMs": 250 },
  "sites": [
    { "name": "Cisco", "url": "https://careers.cisco.com/global/en/search-results?keywords=United%20States", "enabled": true },
    { "name": "PwC", "url": "https://pwc.wd3.myworkdayjobs.com/en-US/US_Experienced_Careers/userHome", "enabled": true }
  ]
}
```

## REST API

| Method & path | Description |
|---|---|
| `GET /health` | Liveness check |
| `GET /api/sites` | List configured sites |
| `POST /api/sites` | Add or replace a site: `{"name":"Acme","url":"...","type":"auto","enabled":true}` (saved to the config file) |
| `DELETE /api/sites/{name}` | Remove a site |
| `POST /api/scrape` | Run a scrape (see below) and return a per-site summary, plus jobs |
| `GET /api/jobs` | Query downloaded jobs: `?q=&company=&location=&source=&limit=100&offset=0&format=json\|csv` |
| `GET /api/jobs/{company}/{id}` | A single job |
| `DELETE /api/jobs` | Clear the job database |
| `GET /api/stats` | Job counts per company |

`POST /api/scrape` body. Every field is optional; an empty body scrapes all enabled sites:
```json
{
  "sites": ["Cisco", "PwC"],
  "urls": ["https://acme.wd1.myworkdayjobs.com/External?q=engineer", {"name": "X", "url": "...", "type": "workday"}],
  "maxJobsPerSite": 100,
  "includeRaw": false,
  "includeJobs": true,
  "save": true
}
```
The call returns `200` if at least one site succeeded and `502` if every site failed. Errors for each site are reported in `sites[].error`.

Example:
```sh
curl -X POST localhost:8080/api/scrape -d "{\"maxJobsPerSite\":50,\"includeJobs\":false}"
curl "localhost:8080/api/jobs?company=pwc&q=manager&limit=5"
curl "localhost:8080/api/jobs?location=Texas&format=csv" -o texas.csv
```

### Job record
```json
{ "id": "2031960", "company": "Cisco", "title": "...", "location": "San Jose, California, United States of America",
  "locations": ["..."], "url": "https://careers.cisco.com/global/en/job/2031960/...", "applyUrl": "...",
  "posted": "2026-11-17T00:00:00.000+0000", "employmentType": "Full time", "remoteType": "Hybrid",
  "category": "Product and Engineering", "experienceLevel": "", "summary": "...",
  "source": "phenom", "sourceUrl": "...", "scrapedAt": "2026-12-07T16:12:29Z" }
```

## Project layout

```
src/
  main.cpp                 CLI (serve / scrape / sites)
  api/api_server.*         REST endpoints (cpp-httplib)
  engine/scrape_engine.*   scraper detection + parallel execution
  engine/job_store.*       de-duplicated job database, JSON/CSV snapshots
  engine/config.*          sites.json load/save
  scrapers/*               one class per platform (implement Scraper to add more)
  http/http_client.*       HTTPS client with retries/backoff
  model/job.*              normalized Job + JSON/CSV
  util/*                   URL parsing, string helpers, logging
tests/unit_tests.cpp       offline unit tests
```

### Adding a site type
1. Subclass `Scraper` in `src/scrapers/`.
2. Implement `matches_url` and/or `matches_html`, and `scrape`.
3. Register it in `ScrapeEngine`'s constructor and add the `.cpp` to `CMakeLists.txt`.

## Notes
- Requests are paced (`pageDelayMs`), and transient errors (429/5xx) are retried with backoff. Keep scrape volumes reasonable and check each site's terms of use.
- These endpoints are undocumented and can change without notice. If a site stops working, its scraper is the only file that needs updating.
- Workday tenants report at most 2000 for `total`.
