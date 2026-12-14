#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include <curl/curl.h>
#include <cxxopts.hpp>
#include <nlohmann/json.hpp>

namespace {

using Json = nlohmann::json;

enum Status { ok = 0, warning = 1, critical = 2, unknown = 3 };
enum class Comparison { less, less_equal, greater, greater_equal };

struct Threshold {
    std::string text;
    double value;
};

constexpr std::size_t max_response_size = 1024 * 1024;

double finite_number(const std::string& text, const char* error)
{
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    double value = 0;
    if (!(input >> std::noskipws >> value) || !input.eof() || !std::isfinite(value))
        throw std::runtime_error(error);
    return value;
}

long timeout_seconds(const std::string& text)
{
    long seconds = 0;
    const auto* end = text.data() + text.size();
    const auto converted = std::from_chars(text.data(), end, seconds);
    if (converted.ec != std::errc{} || converted.ptr != end || seconds < 1)
        throw std::runtime_error("Timeout must be a positive number of seconds");
    return seconds;
}

Comparison parse_comparison(std::string_view text)
{
    if (text == ">" || text == "gt")
        return Comparison::greater;
    if (text == ">=")
        return Comparison::greater_equal;
    if (text == "<" || text == "lt")
        return Comparison::less;
    if (text == "<=")
        return Comparison::less_equal;
    throw std::runtime_error("Use >, >=, < or <= for --comparison");
}

bool exceeds(double value, double threshold, Comparison comparison)
{
    switch (comparison) {
    case Comparison::less: return value < threshold;
    case Comparison::less_equal: return value <= threshold;
    case Comparison::greater: return value > threshold;
    case Comparison::greater_equal: return value >= threshold;
    }
    return false;
}

class CurlSession {
public:
    CurlSession()
    {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            throw std::runtime_error("Could not initialize libcurl");
    }
    ~CurlSession() { curl_global_cleanup(); }
    CurlSession(const CurlSession&) = delete;
    CurlSession& operator=(const CurlSession&) = delete;
};

std::string url_part(CURLU* url, CURLUPart part)
{
    char* value = nullptr;
    if (curl_url_get(url, part, &value, 0) != CURLUE_OK)
        throw std::runtime_error("Invalid Prometheus URL");
    const std::unique_ptr<char, decltype(&curl_free)> owned_value(value, curl_free);
    return owned_value.get();
}

std::string query_url(const std::string& base_url, const std::string& query, bool authenticated)
{
    if (base_url.find_first_of("?#") != std::string::npos)
        throw std::runtime_error("Supply a Prometheus base URL without a query string or fragment");

    const std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> url(curl_url(), curl_url_cleanup);
    if (!url || curl_url_set(url.get(), CURLUPART_URL, base_url.c_str(), CURLU_DISALLOW_USER) != CURLUE_OK)
        throw std::runtime_error("Invalid Prometheus base URL");

    const auto scheme = url_part(url.get(), CURLUPART_SCHEME);
    if (scheme != "http" && scheme != "https")
        throw std::runtime_error("Prometheus URL must use HTTP or HTTPS");
    if (authenticated && scheme != "https")
        throw std::runtime_error("A bearer token requires an HTTPS URL");

    auto path = url_part(url.get(), CURLUPART_PATH);
    const auto last = path.find_last_not_of('/');
    path = (last == std::string::npos ? std::string{} : path.substr(0, last + 1)) + "/api/v1/query";
    if (curl_url_set(url.get(), CURLUPART_PATH, path.c_str(), 0) != CURLUE_OK ||
        curl_url_set(url.get(), CURLUPART_QUERY, ("query=" + query).c_str(),
                     CURLU_APPENDQUERY | CURLU_URLENCODE) != CURLUE_OK)
        throw std::runtime_error("Could not build the Prometheus query URL");
    return url_part(url.get(), CURLUPART_URL);
}

struct Response {
    std::string body;
    bool too_large = false;
};

std::size_t receive(char* data, std::size_t size, std::size_t count, void* context) noexcept
{
    auto& response = *static_cast<Response*>(context);
    if (size != 0 && count > (max_response_size - response.body.size()) / size) {
        response.too_large = true;
        return 0;
    }
    const std::size_t bytes = size * count;
    try {
        response.body.append(data, bytes);
    } catch (...) {
        return 0;
    }
    return bytes;
}

std::string query_prometheus(const std::string& base_url, const std::string& query,
                             long timeout, const std::string& token)
{
    const CurlSession session;
    const auto url = query_url(base_url, query, !token.empty());
    Response response;
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr, curl_slist_free_all);

    if (!token.empty()) {
        constexpr std::string_view token_characters =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/=";
        if (token.find_first_not_of(token_characters) != std::string::npos)
            throw std::runtime_error("Invalid bearer token format");
        headers.reset(curl_slist_append(nullptr, ("Authorization: Bearer " + token).c_str()));
        if (!headers)
            throw std::runtime_error("Could not allocate the authorization header");
    }

    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl)
        throw std::runtime_error("Could not allocate an HTTP request");

    const auto set_option = [&](CURLoption option, auto value) {
        if (curl_easy_setopt(curl.get(), option, value) != CURLE_OK)
            throw std::runtime_error("Could not configure the HTTP request");
    };
    set_option(CURLOPT_URL, url.c_str());
    set_option(CURLOPT_HTTPHEADER, headers.get());
    set_option(CURLOPT_WRITEFUNCTION, static_cast<curl_write_callback>(receive));
    set_option(CURLOPT_WRITEDATA, &response);
    set_option(CURLOPT_CONNECTTIMEOUT, 5L);
    set_option(CURLOPT_TIMEOUT, timeout);
    set_option(CURLOPT_NOSIGNAL, 1L);
    set_option(CURLOPT_SSL_VERIFYPEER, 1L);
    set_option(CURLOPT_SSL_VERIFYHOST, 2L);
    if (const char* ca_bundle = std::getenv("CURL_CA_BUNDLE"); ca_bundle && *ca_bundle)
        set_option(CURLOPT_CAINFO, ca_bundle);

    const auto result = curl_easy_perform(curl.get());
    if (response.too_large)
        throw std::runtime_error("Prometheus response exceeded 1 MiB");
    if (result != CURLE_OK)
        throw std::runtime_error(std::string("Prometheus request failed: ") + curl_easy_strerror(result));

    long status = 0;
    if (curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK)
        throw std::runtime_error("Could not read the Prometheus HTTP status");
    if (status != 200)
        throw std::runtime_error("Prometheus returned HTTP " + std::to_string(status));
    return response.body;
}

std::string sample_text(const std::string& body)
{
    const auto payload = Json::parse(body);
    if (payload.at("status") != "success")
        throw std::runtime_error("Prometheus reported an unsuccessful query");

    const auto& data = payload.at("data");
    const auto& type = data.at("resultType");
    const auto& result = data.at("result");
    const Json* sample = &result;

    if (type == "vector") {
        if (!result.is_array())
            throw std::runtime_error("Invalid Prometheus vector result");
        if (result.empty())
            throw std::runtime_error("Prometheus query returned no series");
        if (result.size() != 1)
            throw std::runtime_error("Prometheus query returned multiple series. Select or aggregate to one series.");
        const auto& series = result.at(0);
        if (series.contains("histogram"))
            throw std::runtime_error("Prometheus returned a histogram. Query a numeric value from it.");
        sample = &series.at("value");
    } else if (type != "scalar") {
        throw std::runtime_error("Prometheus query must return a scalar or a one-series instant vector");
    }

    if (!sample->is_array() || sample->size() != 2 || !sample->at(0).is_number())
        throw std::runtime_error("Invalid Prometheus sample");
    return sample->at(1).get<std::string>();
}

int unknown_result(const char* message)
{
    std::cout << "UNKNOWN - " << message << '\n';
    return Status::unknown;
}

}  // namespace

int main(int argc, char* argv[])
{
    try {
        cxxopts::Options options("check_prometheus", "Check a numeric PromQL instant query against Nagios thresholds.");
        options.add_options()
            ("H,url", "Prometheus base URL", cxxopts::value<std::string>()->default_value("http://localhost:9090"))
            ("q,query", "PromQL instant query", cxxopts::value<std::string>())
            ("w,warning", "Warning threshold (default: 0.10 for upper, 0.15 for lower)", cxxopts::value<std::string>())
            ("c,critical", "Critical threshold (default: 0.15 for upper, 0.10 for lower)", cxxopts::value<std::string>())
            ("t,comparison", "Comparison operator: >, >=, < or <=", cxxopts::value<std::string>()->default_value(">="))
            ("T,timeout", "Total HTTP timeout in seconds", cxxopts::value<std::string>()->default_value("10"))
            ("bearer-token", "API access token (or PROMETHEUS_ACCESS_TOKEN), using HTTPS", cxxopts::value<std::string>())
            ("h,help", "Print usage");

        const auto args = options.parse(argc, argv);
        if (args.count("help")) {
            std::cout << options.help() << '\n';
            return Status::ok;
        }
        if (!args.count("query"))
            return unknown_result("Specify a PromQL query with -q. See --help.");
        const auto query = args["query"].as<std::string>();
        if (query.find_first_not_of(" \t\r\n") == std::string::npos)
            return unknown_result("PromQL query is empty");

        const auto comparison_text = args["comparison"].as<std::string>();
        const auto comparison = parse_comparison(comparison_text);
        const bool lower = comparison == Comparison::less || comparison == Comparison::less_equal;
        const auto warning_text = args.count("warning") ? args["warning"].as<std::string>() : lower ? "0.15" : "0.10";
        const auto critical_text = args.count("critical") ? args["critical"].as<std::string>() : lower ? "0.10" : "0.15";
        const Threshold warn{warning_text, finite_number(warning_text, "Warning threshold must be a finite number")};
        const Threshold crit{critical_text, finite_number(critical_text, "Critical threshold must be a finite number")};
        if (lower && crit.value > warn.value)
            return unknown_result("Use critical <= warning for lower thresholds");
        if (!lower && crit.value < warn.value)
            return unknown_result("Use critical >= warning for upper thresholds");

        const char* env_token = std::getenv("PROMETHEUS_ACCESS_TOKEN");
        const auto token = args.count("bearer-token") ? args["bearer-token"].as<std::string>()
                                                     : std::string(env_token ? env_token : "");
        if (args.count("bearer-token") && token.empty())
            return unknown_result("Bearer token is empty");

        const auto sample = sample_text(query_prometheus(args["url"].as<std::string>(), query,
                                                         timeout_seconds(args["timeout"].as<std::string>()), token));
        const auto value = finite_number(sample, "Prometheus returned a non-finite or invalid numeric value");
        const auto status = exceeds(value, crit.value, comparison) ? Status::critical
                          : exceeds(value, warn.value, comparison) ? Status::warning : Status::ok;
        constexpr const char* names[] = {"OK", "WARNING", "CRITICAL"};
        std::cout << names[status] << " - Prometheus value " << sample
                  << " (warning " << comparison_text << ' ' << warn.text
                  << ", critical " << comparison_text << ' ' << crit.text << ")\n";
        return status;
    } catch (const cxxopts::exceptions::exception&) {
        return unknown_result("Invalid command-line options. See --help.");
    } catch (const Json::exception&) {
        return unknown_result("Invalid Prometheus JSON response");
    } catch (const std::exception& error) {
        return unknown_result(error.what());
    }
}
