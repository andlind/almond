// Build: c++ -std=c++17 -O2 -Wall -Wextra check_howru.cpp -o check_howru $(pkg-config --cflags --libs libcurl json-c)
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <memory>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <arpa/inet.h>
#include <curl/curl.h>
#include <getopt.h>
#include <json-c/json.h>

namespace {

enum Status { OK, WARNING, CRITICAL, UNKNOWN };
constexpr std::array labels{"OK", "WARNING", "CRITICAL", "UNKNOWN"};
constexpr std::array severity{0, 2, 3, 1};  // Same priority as HowRU summaries.
constexpr std::size_t max_body = 64 * 1024 * 1024;

using Node = json_object;
using Json = std::unique_ptr<Node, decltype(&json_object_put)>;
using Error = std::runtime_error;

struct Result {
    Status code;
    std::string text;
};

struct Options {
    std::string host, api, name, index, file, server;
    int port = 0;
    int timeout = 10;
    int id = 0;
    int max_age = 0;
    int changes_window = -1;
    bool https = false;
    bool help = false;
};

constexpr auto usage = R"(Usage: check_howru -H HOST -A MODE [options]

Modes: plugin, howareyou, ok, warnings, criticals, changes, json
  -H, --host HOST                   HowRU hostname or IP address
  -A, --api MODE                    HowRU check mode
  -P, --port PORT                   Default 80, or 443 with --https
      --https                       Verify TLS using system certificates or CURL_CA_BUNDLE
  -T, --timeout SECONDS             Request deadline, default 10 seconds
  -i, --id NUMBER                   One-based plugin position; 0 selects by name
  -n, --name DESCRIPTION            Exact plugin description
      --index CHECK                 Stable check identifier, e.g. check_home
  -e, --servername NAME             Exact name of the monitored server
  -f, --file BASENAME               Published snapshot basename, without .json
  -l, --latencyaccepted SECONDS     Maximum age of lastRun; 0 disables the warning
  -t, --timeinterval SECONDS        Report latest transitions in the window with -A changes
  -h, --help                        Show this help

Timestamps without an offset are interpreted in the check runner's local timezone.
)";

int integer(std::string_view value, const char* field, int min, int max)
{
    int result = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result < min || result > max)
        throw Error(std::string(field) + " must be between " + std::to_string(min) + " and " + std::to_string(max));
    return result;
}

Options parse_options(int argc, char** argv)
{
    constexpr int index_flag = 256, https_flag = 257;
    static const option flags[] = {
        {"host", required_argument, nullptr, 'H'}, {"api", required_argument, nullptr, 'A'},
        {"port", required_argument, nullptr, 'P'}, {"timeout", required_argument, nullptr, 'T'},
        {"id", required_argument, nullptr, 'i'}, {"name", required_argument, nullptr, 'n'},
        {"file", required_argument, nullptr, 'f'}, {"servername", required_argument, nullptr, 'e'},
        {"sid", required_argument, nullptr, 'd'}, {"latencyaccepted", required_argument, nullptr, 'l'},
        {"timeintervall", required_argument, nullptr, 't'}, {"timeinterval", required_argument, nullptr, 't'},
        {"index", required_argument, nullptr, index_flag}, {"https", no_argument, nullptr, https_flag},
        {"help", no_argument, nullptr, 'h'}, {nullptr, 0, nullptr, 0},
    };
    Options options;
    opterr = 0;
    for (int flag; (flag = getopt_long(argc, argv, "H:A:P:T:i:n:f:e:d:l:t:h", flags, nullptr)) != -1;) {
        switch (flag) {
        case 'H': options.host = optarg; break;
        case 'A': options.api = optarg; break;
        case 'P': options.port = integer(optarg, "port", 1, 65535); break;
        case 'T': options.timeout = integer(optarg, "timeout", 1, 2147483647); break;
        case 'i': options.id = integer(optarg, "check ID", 0, 2147483647); break;
        case 'n': options.name = optarg; break;
        case 'f': options.file = optarg; break;
        case 'e': options.server = optarg; break;
        case 'l': options.max_age = integer(optarg, "maximum result age", 0, 2147483647); break;
        case 't': options.changes_window = integer(optarg, "change window", -1, 2147483647); break;
        case index_flag: options.index = optarg; break;
        case https_flag: options.https = true; break;
        case 'h': options.help = true; return options;
        case 'd': throw Error("use --servername to select a server; --sid never selected one");
        default: throw Error(std::string("unknown option or missing argument: ") + argv[optind - 1]);
        }
    }
    if (optind < argc)
        throw Error("unexpected argument; use --help for usage");
    if (options.name == "None")
        options.name.clear();
    static constexpr std::array<std::string_view, 7> modes{
        "plugin", "howareyou", "ok", "warnings", "criticals", "changes", "json"
    };
    if (options.host.empty() || std::find(modes.begin(), modes.end(), options.api) == modes.end())
        throw Error("specify --host and a valid --api mode; use --help for usage");
    const bool has_selector = options.id || !options.name.empty() || !options.index.empty();
    if (options.api == "plugin" && !has_selector)
        throw Error("-A plugin requires --id, --name or --index");
    if (options.api != "plugin" && has_selector)
        throw Error("--id, --name and --index require -A plugin");
    if (!options.index.empty() && (options.id || !options.name.empty()))
        throw Error("--index cannot be combined with --id or --name");
    if (options.changes_window != -1 && (options.changes_window < 1 || options.api != "changes"))
        throw Error("a positive change window requires -A changes");
    return options;
}

bool uses_snapshot(const Options& options)
{
    return options.api == "json" || (options.api == "changes" && options.changes_window > 0) ||
           (options.api == "howareyou" && (options.max_age || !options.server.empty()));
}

std::string url_host(const std::string& host)
{
    if (host.find_first_of("/?#@\\") != std::string::npos ||
        std::any_of(host.begin(), host.end(), [](unsigned char ch) { return std::isspace(ch) || std::iscntrl(ch); }))
        throw Error("invalid HowRU hostname");
    if (host.find(':') == std::string::npos) {
        if (host.find_first_of("[]%") != std::string::npos)
            throw Error("invalid HowRU hostname");
        return host;
    }
    const auto address = host.front() == '[' && host.back() == ']' ? host.substr(1, host.size() - 2) : host;
    const auto zone = address.find('%');
    in6_addr binary{};
    if (inet_pton(AF_INET6, address.substr(0, zone).c_str(), &binary) != 1)
        throw Error("invalid IPv6 address; specify the port with --port");
    if (zone == std::string::npos)
        return '[' + address + ']';
    const auto interface = address.substr(zone + 1);
    if (interface.empty() || interface.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~") != std::string::npos)
        throw Error("invalid IPv6 zone identifier");
    return '[' + address.substr(0, zone) + "%25" + interface + ']';
}

std::string build_url(CURL* curl, const Options& options)
{
    const int port = options.port ? options.port : options.https ? 443 : 80;
    const bool snapshot = uses_snapshot(options);
    std::string url = std::string(options.https ? "https://" : "http://") + url_host(options.host) + ':' +
                      std::to_string(port) + "/api/v1/" + (snapshot ? "json" : options.api);
    char separator = '?';
    const auto append = [&](const char* key, const std::string& value) {
        if (value.empty())
            return;
        std::unique_ptr<char, decltype(&curl_free)> escaped(curl_easy_escape(curl, value.c_str(), 0), curl_free);
        if (!escaped)
            throw Error("could not encode HowRU query parameter");
        url += separator;
        url += key;
        url += '=';
        url += escaped.get();
        separator = '&';
    };
    if (options.id)
        append("id", std::to_string(options.id - 1));
    else
        append("name", options.name);
    append("index", options.index);
    append("whichjson", options.file);
    if (!snapshot)
        append("server", options.server);
    return url;
}

struct HttpBody {
    std::string bytes;
    bool oversized = false;
};

std::size_t receive(char* data, std::size_t size, std::size_t count, void* context) noexcept
{
    auto& response = *static_cast<HttpBody*>(context);
    if (size && count > (max_body - response.bytes.size()) / size) {
        response.oversized = true;
        return 0;
    }
    const auto length = size * count;
    try {
        response.bytes.append(data, length);
        return length;
    } catch (const std::exception&) {
        return 0;
    }
}

Json fetch_json(const Options& options)
{
    HttpBody body;
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr, "Accept: application/json"), curl_slist_free_all);
    if (!headers)
        throw Error("could not allocate HTTP headers");
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl)
        throw Error("could not initialize libcurl");
    const auto url = build_url(curl.get(), options);
    const auto set = [&](CURLoption key, auto value) {
        const auto status = curl_easy_setopt(curl.get(), key, value);
        if (status != CURLE_OK)
            throw Error(curl_easy_strerror(status));
    };
    set(CURLOPT_URL, url.c_str());
    set(CURLOPT_HTTPHEADER, headers.get());
    set(CURLOPT_WRITEFUNCTION, receive);
    set(CURLOPT_WRITEDATA, &body);
    set(CURLOPT_NOSIGNAL, 1L);
    set(CURLOPT_TIMEOUT, static_cast<long>(options.timeout));
    set(CURLOPT_FOLLOWLOCATION, 1L);
    set(CURLOPT_MAXREDIRS, 5L);
    set(CURLOPT_SSL_VERIFYPEER, 1L);
    set(CURLOPT_SSL_VERIFYHOST, 2L);
    if (const char* certs = std::getenv("CURL_CA_BUNDLE"); certs && *certs)
        set(CURLOPT_CAINFO, certs);
#if LIBCURL_VERSION_NUM >= 0x075500
    set(CURLOPT_PROTOCOLS_STR, "http,https");
    set(CURLOPT_REDIR_PROTOCOLS_STR, options.https ? "https" : "http,https");
#else
    set(CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
    set(CURLOPT_REDIR_PROTOCOLS, options.https ? CURLPROTO_HTTPS : CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    const auto status = curl_easy_perform(curl.get());
    if (body.oversized)
        throw Error("HowRU response exceeds 64 MiB");
    if (status == CURLE_OPERATION_TIMEDOUT)
        throw Error("HowRU request timed out");
    if (status != CURLE_OK)
        throw Error(std::string("Could not read the HowRU response: ") + curl_easy_strerror(status));
    long http_status = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &http_status);
    if (http_status < 200 || http_status >= 300)
        throw Error("HowRU returned HTTP " + std::to_string(http_status));
    if (body.bytes.find('\0') != std::string::npos)
        throw Error("HowRU did not return valid JSON");
    std::unique_ptr<json_tokener, decltype(&json_tokener_free)> parser(json_tokener_new(), json_tokener_free);
    if (!parser)
        throw Error("could not initialize the JSON parser");
    int parser_flags = JSON_TOKENER_STRICT;
#ifdef JSON_TOKENER_VALIDATE_UTF8
    parser_flags |= JSON_TOKENER_VALIDATE_UTF8;
#endif
    json_tokener_set_flags(parser.get(), parser_flags);
    Json result(json_tokener_parse_ex(parser.get(), body.bytes.c_str(), static_cast<int>(body.bytes.size() + 1)),
                json_object_put);
    if (json_tokener_get_error(parser.get()) != json_tokener_success)
        throw Error("HowRU did not return valid JSON");
    return result;
}

bool is(const Node* node, json_type type)
{
    return json_object_is_type(node, type);
}

Node* get(Node* row, const char* key)
{
    Node* value = nullptr;
    json_object_object_get_ex(row, key, &value);
    return value;
}

std::string_view text(Node* node)
{
    if (!is(node, json_type_string))
        return {};
    return {json_object_get_string(node), static_cast<std::size_t>(json_object_get_string_len(node))};
}

Node* object_row(Node* node)
{
    if (!is(node, json_type_object))
        throw Error("Unexpected HowRU response format");
    for (auto value : {get(node, "info"), get(node, "error"), get(get(node, "monitoring"), "info")}) {
        if (!text(value).empty())
            throw Error(std::string(text(value)));
    }
    return node;
}

std::vector<Node*> list_rows(Node* node)
{
    if (!is(node, json_type_array)) {
        object_row(node);  // Preserve any structured error sent by HowRU.
        throw Error("Expected a list in the HowRU response");
    }
    std::vector<Node*> rows;
    const auto length = json_object_array_length(node);
    rows.reserve(length);
    for (std::size_t index = 0; index < length; ++index)
        rows.push_back(json_object_array_get_idx(node, index));
    return rows;
}

Status check_status(Node* node)
{
    if (is(node, json_type_int)) {
        const auto code = json_object_get_int64(node);
        if (code >= OK && code <= UNKNOWN)
            return static_cast<Status>(code);
    }
    const auto value = text(node);
    if (value.size() == 1 && value.front() >= '0' && value.front() <= '3')
        return static_cast<Status>(value.front() - '0');
    throw Error("Invalid or missing status code in the HowRU response");
}

Status worst(Status left, Status right)
{
    return severity[left] > severity[right] ? left : right;
}

std::optional<double> age_seconds(std::string_view timestamp, double now)
{
    static const std::regex pattern(
        R"((\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2}):(\d{2})(\.\d+)?(Z|([+-])(\d{2}):?(\d{2}))?)");
    std::match_results<std::string_view::const_iterator> match;
    if (timestamp.size() < 19 || timestamp.size() > 64 ||
        !std::regex_match(timestamp.begin(), timestamp.end(), match, pattern))
        return std::nullopt;
    std::tm parsed{};
    parsed.tm_year = std::stoi(match[1].str()) - 1900;
    parsed.tm_mon = std::stoi(match[2].str()) - 1;
    parsed.tm_mday = std::stoi(match[3].str());
    parsed.tm_hour = std::stoi(match[4].str());
    parsed.tm_min = std::stoi(match[5].str());
    parsed.tm_sec = std::stoi(match[6].str());
    parsed.tm_isdst = -1;
    const auto original = parsed;
    const auto seconds = match[8].matched ? timegm(&parsed) : std::mktime(&parsed);
    if (parsed.tm_year != original.tm_year || parsed.tm_mon != original.tm_mon ||
        parsed.tm_mday != original.tm_mday || parsed.tm_hour != original.tm_hour ||
        parsed.tm_min != original.tm_min || parsed.tm_sec != original.tm_sec)
        return std::nullopt;
    int offset = 0;
    if (match[9].matched) {
        const int hours = std::stoi(match[10].str()), minutes = std::stoi(match[11].str());
        if (hours > 23 || minutes > 59)
            return std::nullopt;
        offset = (60 * hours + minutes) * 60 * (match[9].str() == "+" ? 1 : -1);
    }
    // Convert fractional seconds ourselves so the process locale cannot change their interpretation.
    double fraction = 0;
    if (match[7].matched) {
        double place = 0.1;
        for (auto digit = match[7].first + 1; digit != match[7].second; ++digit) {
            fraction += (*digit - '0') * place;
            place *= 0.1;
        }
    }
    const double age = now - (static_cast<double>(seconds) + fraction - offset);
    return age >= 0 ? std::optional<double>(age) : std::nullopt;
}

Result freshness(Node* check, int limit, double now)
{
    if (!limit)
        return {OK, {}};
    const auto age = age_seconds(text(get(check, "lastRun")), now);
    if (!age)
        return {UNKNOWN, "missing, invalid or future lastRun"};
    if (*age > limit)
        return {WARNING, "last run " + std::to_string(static_cast<long long>(*age)) +
                         "s ago, limit " + std::to_string(limit) + 's'};
    return {OK, {}};
}

std::string_view trim(std::string_view value)
{
    constexpr auto space = " \t\r\n\v\f";
    const auto start = value.find_first_not_of(space);
    if (start == std::string_view::npos)
        return {};
    return value.substr(start, value.find_last_not_of(space) - start + 1);
}

std::string_view remove_status_prefix(std::string_view output)
{
    output = trim(output);
    for (const std::string_view label : labels) {
        if (output.size() < label.size() ||
            !std::equal(label.begin(), label.end(), output.begin(), [](char left, unsigned char right) {
                return left == std::toupper(right);
            }))
            continue;
        auto rest = output.substr(label.size());
        if (!rest.empty() && rest.front() != ':' && rest.front() != '-' &&
            !std::isspace(static_cast<unsigned char>(rest.front())))
            break;
        rest = trim(rest);
        if (!rest.empty() && (rest.front() == '-' || rest.front() == ':'))
            rest.remove_prefix(1);
        return trim(rest);
    }
    return output;
}

Result plugin_result(Node* payload, const Options& options, double now)
{
    Node* check = nullptr;
    std::string_view header;
    for (auto* item : list_rows(payload)) {
        if (text(item).substr(0, 15) == "server_search: ")
            continue;
        object_row(item);
        if (json_object_object_length(item) == 1 && is(get(item, "name"), json_type_string)) {
            header = text(get(item, "name"));
            continue;
        }
        const auto server = is(get(item, "server"), json_type_string) ? text(get(item, "server")) : header;
        if (!options.server.empty() && server != options.server)
            continue;
        if (check)
            throw Error("Check matched multiple results; select a server with --servername");
        check = item;
    }
    if (!check)
        throw Error("Check or server was not found");
    const auto code = check_status(get(check, "pluginStatusCode"));
    const auto output_node = get(check, "pluginOutput");
    if (!is(output_node, json_type_string))
        throw Error("Missing plugin output in the HowRU response");
    const auto output = text(output_node);
    const auto separator = output.find('|');
    auto summary = std::string(remove_status_prefix(output.substr(0, separator)));
    if (summary.empty())
        summary = text(get(check, "name"));
    if (summary.empty())
        summary = "Plugin returned no text";
    const auto fresh = freshness(check, options.max_age, now);
    if (!fresh.text.empty())
        summary += " (" + fresh.text + ')';
    if (separator != std::string_view::npos)
        summary += " | " + std::string(trim(output.substr(separator + 1)));
    return {worst(code, fresh.code), std::move(summary)};
}

using Group = std::pair<std::string_view, std::vector<Node*>>;
using Check = std::pair<std::string_view, Node*>;

std::vector<Group> groups(Node* payload, bool snapshot)
{
    std::vector<Group> result;
    if (snapshot) {
        auto* servers = get(object_row(payload), "server");
        const auto rows = servers ? list_rows(servers) : std::vector<Node*>{payload};
        for (auto* row : rows) {
            const auto name = text(get(object_row(get(object_row(row), "host")), "name"));
            if (name.empty())
                throw Error("Missing server name in the HowRU snapshot");
            auto checks = list_rows(get(row, "monitoring"));
            for (auto* check : checks)
                object_row(check);
            result.emplace_back(name, std::move(checks));
        }
    } else {
        const auto rows = list_rows(payload);
        if (rows.empty())
            return result;
        const auto servers = is(rows.front(), json_type_array) ? rows : std::vector<Node*>{payload};
        for (auto* server : servers) {
            auto checks = list_rows(server);
            if (checks.empty())
                throw Error("Missing server header in the HowRU response");
            const auto name = text(get(object_row(checks.front()), "name"));
            if (name.empty())
                throw Error("Missing server name in the HowRU response");
            checks.erase(checks.begin());
            for (auto* check : checks)
                check_status(get(object_row(check), "pluginStatusCode"));
            result.emplace_back(name, std::move(checks));
        }
    }
    return result;
}

std::string count_statuses(const std::array<std::size_t, 4>& counts)
{
    return std::to_string(counts[CRITICAL]) + " critical, " + std::to_string(counts[WARNING]) +
           " warning, " + std::to_string(counts[UNKNOWN]) + " unknown";
}

Result summary_result(Node* payload)
{
    const auto rows = list_rows(is(payload, json_type_object) ? get(object_row(payload), "server") : payload);
    if (rows.empty())
        throw Error("No servers in the HowRU summary");
    std::array<std::size_t, 4> counts{};
    auto status = OK;
    for (auto* row : rows) {
        if (is(row, json_type_array) && json_object_array_length(row) == 1)
            row = json_object_array_get_idx(row, 0);
        const auto code = check_status(get(object_row(row), "return_code"));
        if (rows.size() == 1 && is(get(row, "answer"), json_type_string))
            return {code, std::string(text(get(row, "answer")))};
        ++counts[code];
        status = worst(status, code);
    }
    return {status, std::to_string(rows.size()) + " server(s): " + count_statuses(counts)};
}

std::string check_label(const Check& check)
{
    const auto name = text(get(check.second, "name"));
    return std::string(check.first) + '/' + std::string(name.empty() ? "?" : name);
}

Result describe_freshness(const std::vector<Check>& checks, int max_age, double now)
{
    Result result{OK, {}};
    if (!max_age)
        return result;
    std::size_t count = 0;
    for (const auto& check : checks) {
        const auto entry = freshness(check.second, max_age, now);
        if (entry.text.empty())
            continue;
        result.code = worst(result.code, entry.code);
        if (++count <= 3) {
            if (count > 1)
                result.text += ", ";
            result.text += check_label(check) + " (" + entry.text + ')';
        }
    }
    if (count)
        result.text = std::to_string(count) + " freshness issue(s): " + result.text;
    return result;
}

bool recent_change(const Check& check, int window, double now)
{
    Node* last_change = nullptr;
    if (!json_object_object_get_ex(check.second, "lastChange", &last_change))
        throw Error("Missing lastChange in the HowRU snapshot");
    if (!last_change || (is(last_change, json_type_string) && text(last_change).empty()))
        return false;
    const auto age = age_seconds(text(last_change), now);
    if (!age)
        throw Error("Invalid or future lastChange in the HowRU snapshot");
    return *age <= window;
}

Result grouped_result(const std::vector<Group>& data, const Options& options, double now)
{
    std::vector<Check> checks;
    std::size_t servers = 0;
    for (const auto& [name, rows] : data) {
        if (!options.server.empty() && name != options.server)
            continue;
        ++servers;
        for (auto* row : rows)
            checks.emplace_back(name, row);
    }
    if (!servers)
        throw Error(options.server.empty() ? "No servers in the HowRU response" :
                    "Server '" + options.server + "' was not found");
    const auto fresh = describe_freshness(checks, options.max_age, now);
    const auto server_count = std::to_string(servers) + " server(s)";
    Result result{OK, {}};
    if (options.api == "json") {
        result.text = "HowRU returned snapshots for " + server_count;
    } else if (options.api == "howareyou") {
        if (checks.empty())
            throw Error("No monitoring checks in the HowRU snapshot");
        std::array<std::size_t, 4> counts{};
        for (const auto& check : checks) {
            const auto code = check_status(get(check.second, "pluginStatusCode"));
            ++counts[code];
            result.code = worst(result.code, code);
        }
        result.text = std::to_string(checks.size()) + " check(s) on " + server_count + ": " + count_statuses(counts);
    } else if (options.api == "changes") {
        if (options.changes_window > 0) {
            const auto outside_window = [&](const Check& check) { return !recent_change(check, options.changes_window, now); };
            checks.erase(std::remove_if(checks.begin(), checks.end(), outside_window), checks.end());
        }
        result = {checks.empty() ? OK : WARNING, std::to_string(checks.size()) + " check(s) changed state"};
    } else if (options.api == "ok") {
        result = {checks.empty() ? CRITICAL : OK, std::to_string(checks.size()) + " check(s) OK on " + server_count};
    } else {
        const Status code = options.api == "criticals" ? CRITICAL : WARNING;
        result = {checks.empty() ? OK : code, std::to_string(checks.size()) + ' ' + options.api + " on " + server_count};
    }
    if (!checks.empty() && (options.api == "changes" || options.api == "warnings" || options.api == "criticals")) {
        for (std::size_t index = 0; index < std::min(checks.size(), std::size_t{5}); ++index)
            result.text += (index ? ", " : ": ") + check_label(checks[index]);
        if (checks.size() > 5)
            result.text += ", +" + std::to_string(checks.size() - 5) + " more";
    }
    if (!fresh.text.empty())
        result.text += ". " + fresh.text;
    result.code = worst(result.code, fresh.code);
    return result;
}

Result evaluate(Node* payload, const Options& options, double now)
{
    if (options.api == "plugin")
        return plugin_result(payload, options, now);
    const auto snapshot = uses_snapshot(options);
    if (options.api == "howareyou" && !snapshot)
        return summary_result(payload);
    return grouped_result(groups(payload, snapshot), options, now);
}

}  // namespace

int main(int argc, char** argv)
{
    Result result{UNKNOWN, {}};
    try {
        const auto options = parse_options(argc, argv);
        if (options.help) {
            std::cout << usage;
            return OK;
        }
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            throw Error("could not initialize libcurl");
        struct CurlCleanup { ~CurlCleanup() { curl_global_cleanup(); } } cleanup;
        const auto snapshot = fetch_json(options);
        const double now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        result = evaluate(snapshot.get(), options, now);
    } catch (const std::exception& error) {
        result = {UNKNOWN, error.what()};
    }
    for (auto& ch : result.text) {
        if (std::iscntrl(static_cast<unsigned char>(ch)))
            ch = ' ';
    }
    std::cout << labels[result.code] << ": " << trim(result.text) << '\n';
    return result.code;
}
