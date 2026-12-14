#include <charconv>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <curl/curl.h>
#include <json/json.h>

namespace {

constexpr int unknown_status = 3;
constexpr std::size_t max_response_size = 1024 * 1024;

enum class Mode { active, passive, dry_run };

struct Options {
    std::string host;
    int port = 0;
    std::string check;
    std::optional<int> id;
    std::optional<std::string> args;
    std::string local_token;
    std::string bearer_token;
    long timeout = 60;
    Mode mode = Mode::active;
    bool https = false;
    bool verbose = false;
    bool help = false;
};

void print_help()
{
    std::cout <<
        "Usage: check_almond -H HOST -P PORT (-c CHECK | -i ID) [options]\n"
        "  -p, --passive         Read the last stored result\n"
        "  -d, --dry-run         Execute without saving the result (requires -a)\n"
        "  -a, --args ARGS       Override the configured check arguments\n"
        "  -t, --token TOKEN     Local Almond execution token (or ALMOND_LOCAL_TOKEN)\n"
        "      --bearer-token T  IAM access token (or ALMOND_ACCESS_TOKEN)\n"
        "      --https           Use HTTPS (or give -H an https:// prefix)\n"
        "  -T, --timeout SEC     Total request timeout in seconds (default: 60)\n"
        "  -v, --verbose         Print request diagnostics to stderr\n"
        "  -h, --help            Print this help\n";
}

int positive_integer(std::string_view value, int max, const char* message)
{
    int number = 0;
    const auto end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || number < 1 || number > max)
        throw std::runtime_error(message);
    return number;
}

Options parse_options(int argc, char* argv[])
{
    Options options;
    bool passive = false;
    bool dry_run = false;
    std::optional<std::string> local_token;
    std::optional<std::string> bearer_token;

    for (int i = 1; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        const auto value = [&]() -> const char* {
            if (++i == argc)
                throw std::runtime_error("Missing option value. See --help.");
            return argv[i];
        };

        if (flag == "-h" || flag == "--help") {
            options.help = true;
            return options;
        } else if (flag == "-H")
            options.host = value();
        else if (flag == "-P")
            options.port = positive_integer(value(), 65535, "Port must be an integer from 1 to 65535");
        else if (flag == "-c")
            options.check = value();
        else if (flag == "-i")
            options.id = positive_integer(value(), std::numeric_limits<int>::max(), "Check ID must be a positive integer");
        else if (flag == "-a" || flag == "--args")
            options.args = value();
        else if (flag == "-t" || flag == "--token")
            local_token = value();
        else if (flag == "--bearer-token")
            bearer_token = value();
        else if (flag == "-T" || flag == "--timeout")
            options.timeout = positive_integer(value(), std::numeric_limits<int>::max(), "Timeout must be a positive number of seconds");
        else if (flag == "-p" || flag == "--passive")
            passive = true;
        else if (flag == "-d" || flag == "--dry-run")
            dry_run = true;
        else if (flag == "--https")
            options.https = true;
        else if (flag == "-v" || flag == "--verbose")
            options.verbose = true;
        else
            throw std::runtime_error("Unrecognized option. See --help.");
    }

    if (options.host.empty() || !options.port || (!options.id && options.check.empty()))
        throw std::runtime_error("Specify -H HOST, -P PORT and -c CHECK or -i ID. See --help.");
    if (passive && dry_run)
        throw std::runtime_error("Choose either --passive or --dry-run");
    if (passive) {
        options.mode = Mode::passive;
        return options;
    }
    if (dry_run) {
        if (!options.args)
            throw std::runtime_error("--dry-run requires -a so Almond can return the check's exit code");
        options.mode = Mode::dry_run;
    }

    if (!local_token && !bearer_token) {
        if (const char* token = std::getenv("ALMOND_LOCAL_TOKEN"); token && *token)
            local_token = token;
        if (const char* token = std::getenv("ALMOND_ACCESS_TOKEN"); token && *token)
            bearer_token = token;
    }
    if (local_token && bearer_token)
        throw std::runtime_error("Specify a single execution credential");
    if (bearer_token) {
        if (bearer_token->empty() || bearer_token->find_first_not_of(
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/=") != std::string::npos)
            throw std::runtime_error("Invalid Bearer token format");
        options.bearer_token = std::move(*bearer_token);
    } else {
        if (!local_token || local_token->empty())
            throw std::runtime_error("An execution token is required");
        options.local_token = std::move(*local_token);
    }
    return options;
}

std::string endpoint(const Options& options)
{
    std::string host = options.host;
    bool https = options.https;
    if (host.compare(0, 8, "https://") == 0) {
        https = true;
        host.erase(0, 8);
    } else if (host.compare(0, 7, "http://") == 0) {
        if (https)
            throw std::runtime_error("--https conflicts with an http:// host");
        host.erase(0, 7);
    }

    constexpr std::string_view host_characters =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-_:%[]";
    if (host.empty() || host.find_first_not_of(host_characters) != std::string::npos)
        throw std::runtime_error("Invalid host. Supply a hostname or IP address and use -P for the port.");
    if (host.find(':') != std::string::npos && host.front() != '[')
        host = '[' + host + ']';

    return std::string(https ? "https://" : "http://") + host + ':' + std::to_string(options.port) + '/';
}

std::string make_request(const Options& options)
{
    Json::Value request(Json::objectValue);
    if (options.id)
        request["id"] = std::to_string(*options.id);
    else
        request["name"] = options.check;

    request["flags"] = "verbose";
    if (options.mode == Mode::passive) {
        request["action"] = "read";
    } else {
        if (options.mode == Mode::dry_run) {
            request["action"] = "execute";
            request["flags"] = "dry";
        } else {
            request["action"] = options.args ? "execute" : "runread";
        }
        if (options.args)
            request["args"] = *options.args;
        if (!options.local_token.empty())
            request["token"] = options.local_token;
    }
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    return Json::writeString(writer, request);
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

using Headers = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;

void append_header(Headers& headers, const char* value)
{
    auto* list = curl_slist_append(headers.get(), value);
    if (!list)
        throw std::runtime_error("Could not build HTTP headers");
    headers.release();
    headers.reset(list);
}

struct ResponseBody {
    std::string text;
    bool too_large = false;
};

size_t receive(char* data, size_t size, size_t count, void* context) noexcept
{
    auto& response = *static_cast<ResponseBody*>(context);
    if (size != 0 && count > (max_response_size - response.text.size()) / size) {
        response.too_large = true;
        return 0;
    }
    const size_t bytes = size * count;
    try {
        response.text.append(data, bytes);
    } catch (...) {
        return 0;
    }
    return bytes;
}

std::string post(const Options& options, const std::string& url, const std::string& request)
{
    const CurlSession session;
    ResponseBody response;
    Headers headers(nullptr, curl_slist_free_all);
    append_header(headers, "Content-Type: application/json");
    if (!options.bearer_token.empty())
        append_header(headers, ("Authorization: Bearer " + options.bearer_token).c_str());

    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl)
        throw std::runtime_error("Could not allocate an HTTP request");

    const auto set_option = [&](CURLoption option, auto value) {
        if (curl_easy_setopt(curl.get(), option, value) != CURLE_OK)
            throw std::runtime_error("Could not configure the HTTP request");
    };

    set_option(CURLOPT_URL, url.c_str());
    set_option(CURLOPT_HTTPHEADER, headers.get());
    set_option(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.size()));
    set_option(CURLOPT_POSTFIELDS, request.data());
    set_option(CURLOPT_WRITEFUNCTION, static_cast<curl_write_callback>(receive));
    set_option(CURLOPT_WRITEDATA, &response);
    set_option(CURLOPT_CONNECTTIMEOUT, 5L);
    set_option(CURLOPT_TIMEOUT, options.timeout);
    set_option(CURLOPT_NOSIGNAL, 1L);
    set_option(CURLOPT_SSL_VERIFYPEER, 1L);
    set_option(CURLOPT_SSL_VERIFYHOST, 2L);
    if (const char* ca_bundle = std::getenv("CURL_CA_BUNDLE"); ca_bundle && *ca_bundle)
        set_option(CURLOPT_CAINFO, ca_bundle);

    const CURLcode result = curl_easy_perform(curl.get());
    if (response.too_large)
        throw std::runtime_error("Almond response exceeded 1 MiB");
    if (result != CURLE_OK)
        throw std::runtime_error(std::string("Almond request failed: ") + curl_easy_strerror(result));

    long status = 0;
    if (curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK)
        throw std::runtime_error("Could not read the Almond HTTP status");
    if (status < 200 || status >= 300)
        throw std::runtime_error("Almond returned HTTP " + std::to_string(status));
    return std::move(response.text);
}

struct CheckResult {
    int code;
    std::string output;
};

CheckResult parse_result(const std::string& response, Mode mode)
{
    Json::CharReaderBuilder builder;
    builder["collectComments"] = false;
    builder["allowComments"] = false;
    builder["allowTrailingCommas"] = false;
    builder["failIfExtra"] = true;
    builder["rejectDupKeys"] = true;
    builder["stackLimit"] = 64;
    const std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    Json::Value root;
    if (!reader->parse(response.data(), response.data() + response.size(), &root, nullptr) || !root.isObject())
        throw std::runtime_error("Almond returned an invalid JSON object");

    const Json::Value& reply = root;
    if (reply["return"] == "Access denied: You need a valid token.")
        throw std::runtime_error("Almond denied the execution request");
    if (reply["almond"] == "Invalid check - no such plugin or flag")
        throw std::runtime_error("Almond could not find the requested check");
    if (reply.isMember("failedToRun"))
        throw std::runtime_error("Almond could not execute the requested check");

    const Json::Value& object = mode == Mode::passive ? reply : reply["result"];
    if (!object.isObject() || !object["pluginOutput"].isString())
        throw std::runtime_error("Almond returned no check result");

    const auto& status = object["pluginStatusCode"];
    if ((status.type() == Json::intValue || status.type() == Json::uintValue) && status.isInt()) {
        const int code = status.asInt();
        if (code >= 0 && code <= unknown_status)
            return {code, object["pluginOutput"].asString()};
    }
    if (status.isString()) {
        const auto code = status.asString();
        if (code.size() == 1 && code[0] >= '0' && code[0] <= '3')
            return {code[0] - '0', object["pluginOutput"].asString()};
    }
    throw std::runtime_error("Almond returned an invalid Nagios status code");
}

}  // namespace

int main(int argc, char* argv[])
{
    try {
        const auto options = parse_options(argc, argv);
        if (options.help) {
            print_help();
            return 0;
        }

        const auto url = endpoint(options);
        if (options.verbose) {
            const char* mode = options.mode == Mode::passive ? "passive"
                : options.mode == Mode::dry_run ? "dry-run" : "active";
            std::cerr << "check_almond: " << mode << " request to " << url
                      << " (timeout " << options.timeout << "s)\n";
        }

        const auto result = parse_result(post(options, url, make_request(options)), options.mode);
        if (result.output.empty()) {
            constexpr const char* status_names[] = {"OK", "WARNING", "CRITICAL", "UNKNOWN"};
            std::cout << status_names[result.code] << " - Almond returned an empty plugin output\n";
        } else {
            std::cout << result.output;
            if (result.output.back() != '\n')
                std::cout << '\n';
        }
        return result.code;
    } catch (const std::exception& error) {
        std::cout << "UNKNOWN - " << error.what() << '\n';
        return unknown_status;
    }
}
