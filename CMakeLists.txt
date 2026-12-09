cmake_minimum_required(VERSION 3.20)
project(jobscraper VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

find_package(OpenSSL 3.0 REQUIRED)
find_package(Threads REQUIRED)

# Everything except main.cpp, shared by the executable and the tests.
add_library(jobscraper_core STATIC
  src/util/url.cpp
  src/util/strings.cpp
  src/util/log.cpp
  src/util/html.cpp
  src/http/http_client.cpp
  src/model/job.cpp
  src/scrapers/scraper.cpp
  src/scrapers/workday_scraper.cpp
  src/scrapers/phenom_scraper.cpp
  src/scrapers/accenture_scraper.cpp
  src/scrapers/successfactors_scraper.cpp
  src/scrapers/avature_scraper.cpp
  src/scrapers/kpmg_scraper.cpp
  src/scrapers/fidelity_scraper.cpp
  src/scrapers/jibe_scraper.cpp
  src/scrapers/jsonld_scraper.cpp
  src/engine/scrape_engine.cpp
  src/engine/job_store.cpp
  src/engine/config.cpp
  src/api/api_server.cpp
)
target_include_directories(jobscraper_core PUBLIC src)
target_include_directories(jobscraper_core SYSTEM PUBLIC third_party third_party/httplib)
target_compile_definitions(jobscraper_core PUBLIC CPPHTTPLIB_OPENSSL_SUPPORT)
target_link_libraries(jobscraper_core PUBLIC OpenSSL::SSL OpenSSL::Crypto Threads::Threads)

if(WIN32)
  target_compile_definitions(jobscraper_core PUBLIC _WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(jobscraper_core PUBLIC ws2_32 crypt32)
endif()

if(MSVC)
  target_compile_options(jobscraper_core PUBLIC /W4 /utf-8 /bigobj)
else()
  target_compile_options(jobscraper_core PUBLIC -Wall -Wextra)
  if(MINGW)
    target_compile_options(jobscraper_core PUBLIC -Wa,-mbig-obj)
  endif()
endif()

add_executable(jobscraper src/main.cpp)
target_link_libraries(jobscraper PRIVATE jobscraper_core)

enable_testing()
add_executable(jobscraper_tests tests/unit_tests.cpp)
target_link_libraries(jobscraper_tests PRIVATE jobscraper_core)
add_test(NAME unit_tests COMMAND jobscraper_tests)
