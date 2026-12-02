#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <curl/curl.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

enum Status { Ok = 0, Warning = 1, Critical = 2, Unknown = 3 };

// Allow for longer scheduler intervals and the first run's startup delay.
constexpr int default_max_age_seconds = 600;
constexpr long request_timeout_ms = 10000;

struct Options {
    std::string host = "localhost";
    std::string log = "/var/log/almond/almond.log";
    int port = 9099;
    double uptime_warning = 300;
    double fd_critical = 800;
    int grace_seconds = 60;
    int max_age_seconds = default_max_age_seconds;
};

struct Startup {
    std::time_t time = 0;
    bool listening = false;
};

struct Result {
    int status = Unknown;
    std::string message;
    CURLcode curl_error = CURLE_OK;
};

struct Sample {
    std::time_t started = 0;
    std::time_t recorded = 0;
    Result result;
};

void help(const char *name)
{
    std::cout << "Usage: " << name
              << " [-H host] [-P port] [-w uptime_warning] [-c fd_critical]\n"
                 "       [-l log_file] [-g startup_grace_seconds] [-a max_sample_age_seconds]\n"
                 "Defaults: localhost:9099, 300s, 800 FDs, /var/log/almond/almond.log, 60s, "
              << default_max_age_seconds << "s.\n";
}

double number(const char *text)
{
    char *end = nullptr;
    errno = 0;
    const double value = std::strtod(text, &end);
    if (end == text || *end != '\0' || errno == ERANGE || !std::isfinite(value))
        throw std::invalid_argument("expected a finite number");
    return value;
}

int integer(const char *text, int minimum, int maximum)
{
    const double value = number(text);
    if (value < minimum || value > maximum || std::trunc(value) != value)
        throw std::invalid_argument("integer out of range");
    return static_cast<int>(value);
}

Startup read_startup(const Options &options)
{
    std::ifstream log(options.log);
    if (!log)
        return {};

    // Consider recent complete records. An absent marker leaves API probing enabled.
    constexpr std::streamoff tail_size = 128 * 1024;
    log.seekg(0, std::ios::end);
    const auto size = log.tellg();
    if (size < 0)
        return {};
    const auto start = size > tail_size ? size - tail_size : std::streampos(0);
    log.seekg(start);

    Startup latest;
    std::string line;
    if (start != 0)
        std::getline(log, line);
    const std::string ready = "Ready listening on port " + std::to_string(options.port);
    while (std::getline(log, line)) {
        if (log.eof())
            break;
        constexpr char separator[] = " | [INFO]\t";
        constexpr std::size_t timestamp_length = 19;
        constexpr std::size_t offset = timestamp_length + sizeof(separator) - 1;
        if (line.size() < offset || line.compare(timestamp_length, sizeof(separator) - 1, separator) != 0)
            continue;
        const auto message = line.substr(offset);
        if (message.compare(0, 17, "Starting almond (") == 0) {
            std::tm local{};
            local.tm_isdst = -1;
            std::istringstream stamp(line.substr(0, timestamp_length));
            if (stamp >> std::get_time(&local, "%Y-%m-%d %H:%M:%S")) {
                const auto time = std::mktime(&local);
                if (time > 0 && time <= std::time(nullptr))
                    latest = {time, false};
            }
        } else if (latest.time && message == ready) {
            latest.listening = true;
        }
    }
    return latest;
}

size_t receive(char *bytes, size_t size, size_t count, void *target)
{
    auto &payload = *static_cast<std::string *>(target);
    constexpr size_t limit = 1024 * 1024;
    if (size != 0 && count > (limit - payload.size()) / size)
        return 0;
    try {
        payload.append(bytes, size * count);
        return size * count;
    } catch (const std::exception &) {
        return 0;
    }
}

Result parse_metrics(const std::string &payload, const Options &options)
{
    constexpr const char *prefix = "almond_process_";
    std::map<std::string, double> metrics;
    std::istringstream input(payload);
    std::string line;
    while (std::getline(input, line)) {
        if (line.compare(0, std::strlen(prefix), prefix) != 0)
            continue;
        const auto end = line.find_first_of("{ \t");
        if (end == std::string::npos)
            continue;
        // These are Almond's own single-sample process metrics.
        const auto value_start = line[end] == '{' ? line.rfind('}') : end;
        if (value_start == std::string::npos)
            continue;
        std::istringstream value_fields(line.substr(value_start + 1));
        std::string token;
        if (!(value_fields >> token))
            continue;
        try {
            const auto value = number(token.c_str());
            if (value >= 0)
                metrics.emplace(line.substr(std::strlen(prefix), end - std::strlen(prefix)), value);
        } catch (const std::invalid_argument &) {
            continue;
        }
    }

    const auto pid = metrics.find("id");
    const auto uptime = metrics.find("uptime_seconds");
    const auto fd = metrics.find("open_file_descriptors");
    if (pid == metrics.end() || uptime == metrics.end() || fd == metrics.end())
        return {Critical, "CRITICAL - API response is missing required Almond metrics"};

    const int status = fd->second > options.fd_critical ? Critical
                     : uptime->second < options.uptime_warning ? Warning : Ok;
    const char *label = status == Critical ? "CRITICAL" : status == Warning ? "WARNING" : "OK";
    std::ostringstream result;
    result << std::fixed << std::setprecision(0) << label
           << " - Almond process active (PID: " << pid->second
           << ", Uptime: " << uptime->second << "s, FDs: " << fd->second << ") |"
           << " uptime=" << std::setprecision(2) << uptime->second << "s;"
           << std::defaultfloat << std::setprecision(15) << options.uptime_warning << ":;;0;"
           << " fds=" << fd->second << ";;" << options.fd_critical << ";0;";
    const struct {
        const char *metric;
        const char *label;
        const char *unit;
        int decimals;
    } extra[] = {
        {"resident_memory_bytes", "rss", "B", 0},
        {"heap_allocated_bytes", "heap_alloc", "B", 0},
        {"threads", "threads", "", 0},
        {"cpu_user_seconds_total", "cpu_user", "s", 2},
        {"cpu_system_seconds_total", "cpu_sys", "s", 2},
        {"io_storage_read_bytes_total", "io_read", "c", 0},
        {"io_storage_written_bytes_total", "io_write", "c", 0},
        {"major_page_faults_total", "page_faults", "c", 0},
        {"context_switches_involuntary_total", "context_switches", "c", 0},
    };
    for (const auto &item : extra) {
        const auto value = metrics.find(item.metric);
        if (value == metrics.end())
            continue;
        result << ' ' << item.label << '=' << std::fixed << std::setprecision(item.decimals)
               << value->second << item.unit << ";;;0;";
        if (std::strcmp(item.label, "heap_alloc") == 0) {
            const auto total = metrics.find("heap_total_bytes");
            if (total != metrics.end())
                result << total->second;
        }
    }
    return {status, result.str()};
}

Result probe(const Options &options, long timeout_ms)
{
    char error_detail[CURL_ERROR_SIZE] = {};
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> http(curl_easy_init(), curl_easy_cleanup);
    if (!http)
        return {Unknown, "UNKNOWN - Cannot initialize the HTTP request"};
    const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>
        headers(curl_slist_append(nullptr, "Content-Type: application/json"), curl_slist_free_all);
    if (!headers)
        return {Unknown, "UNKNOWN - Cannot allocate the HTTP headers"};

    std::string host = options.host;
    if (host.find(':') != std::string::npos && host[0] != '[')
        host = '[' + host + ']';
    const auto url = "http://" + host + ':' + std::to_string(options.port) + '/';
    std::string payload;
    curl_easy_setopt(http.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(http.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(http.get(), CURLOPT_POSTFIELDS, R"({"action":"almond","name":"metrics"})");
    curl_easy_setopt(http.get(), CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(http.get(), CURLOPT_WRITEDATA, &payload);
    curl_easy_setopt(http.get(), CURLOPT_TIMEOUT_MS, timeout_ms);
    curl_easy_setopt(http.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(http.get(), CURLOPT_ERRORBUFFER, error_detail);
    const auto error = curl_easy_perform(http.get());
    if (error != CURLE_OK) {
        const char *detail = error == CURLE_OPERATION_TIMEDOUT && error_detail[0]
                           ? error_detail : curl_easy_strerror(error);
        return {Critical, std::string("CRITICAL - API request failed: ") + detail, error};
    }

    long code = 0;
    curl_easy_getinfo(http.get(), CURLINFO_RESPONSE_CODE, &code);
    if (code != 200)
        return {Critical, "CRITICAL - Almond API returned HTTP " + std::to_string(code)};
    return parse_metrics(payload, options);
}

std::string cache_path(const Options &options)
{
    const auto uid = geteuid();
    const auto directory = "/tmp/almond-api-cpp-" + std::to_string(uid);
    if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST)
        throw std::runtime_error("cannot create the sample directory");
    struct stat status{};
    if (lstat(directory.c_str(), &status) != 0 || !S_ISDIR(status.st_mode) ||
        status.st_uid != uid || (status.st_mode & 077) != 0)
        throw std::runtime_error("sample directory must be private and owned by the check user");

    std::ostringstream key;
    key << options.host << '\n' << options.port << '\n' << options.log << '\n'
        << std::setprecision(17) << options.uptime_warning << '\n' << options.fd_critical;
    return directory + '/' + std::to_string(std::hash<std::string>{}(key.str()));
}

Sample read_sample(const std::string &path)
{
    std::ifstream file(path);
    Sample sample;
    if (!(file >> sample.started >> sample.recorded >> sample.result.status) ||
        sample.result.status < Ok || sample.result.status > Unknown)
        return {};
    file.ignore(1, '\n');
    if (!std::getline(file, sample.result.message))
        return {};
    return sample;
}

void save_sample(const std::string &path, std::time_t startup, const Result &result)
{
    auto temporary = path + ".tmp.XXXXXX";
    const int descriptor = mkstemp(temporary.data());
    if (descriptor < 0)
        return;
    FILE *file = fdopen(descriptor, "w");
    if (file) {
        const bool written = std::fprintf(file, "%lld %lld %d\n%s\n",
            static_cast<long long>(startup), static_cast<long long>(std::time(nullptr)),
            result.status, result.message.c_str()) >= 0;
        if (std::fclose(file) == 0 && written)
            std::rename(temporary.c_str(), path.c_str());
    } else {
        close(descriptor);
    }
    unlink(temporary.c_str());
}

bool detach_from_scheduler(int lock)
{
    if (setsid() < 0)
        return false;
    const int null = open("/dev/null", O_RDWR);
    if (null < 0)
        return false;
    for (int stream = 0; stream < 3; ++stream) {
        if (dup2(null, stream) < 0)
            return false;
    }
    if (null > STDERR_FILENO)
        close(null);

    DIR *descriptors = opendir("/proc/self/fd");
    if (!descriptors)
        return false;
    while (const auto *entry = readdir(descriptors)) {
        char *end = nullptr;
        const long number = std::strtol(entry->d_name, &end, 10);
        if (*end == '\0' && number > STDERR_FILENO && number != lock &&
            number != dirfd(descriptors))
            close(static_cast<int>(number));
    }
    closedir(descriptors);
    return true;
}

void sample_in_background(const Options &options, const std::string &path,
                          std::time_t startup, int remaining, int lock)
{
    if (!detach_from_scheduler(lock))
        _exit(1);

    Result result;
    if (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) {
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + std::chrono::seconds(remaining);
        bool retry_timeout = remaining == 0;
        for (;;) {
            long timeout = request_timeout_ms;
            if (remaining) {
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
                if (left.count() < timeout)
                    timeout = left.count() > 0 ? static_cast<long>(left.count()) : 100;
            }
            result = probe(options, timeout);
            if (retry_timeout && result.curl_error == CURLE_OPERATION_TIMEDOUT) {
                retry_timeout = false;
                sleep(1);
                continue;
            }
            const auto error = result.curl_error;
            const bool connection_failed = error == CURLE_COULDNT_CONNECT ||
                error == CURLE_OPERATION_TIMEDOUT || error == CURLE_RECV_ERROR || error == CURLE_GOT_NOTHING;
            if (!remaining || !connection_failed || Clock::now() >= deadline)
                break;
            sleep(1);
        }
        curl_global_cleanup();
    } else {
        result = {Unknown, "UNKNOWN - Cannot initialize libcurl"};
    }

    save_sample(path, startup, result);
    _exit(0);
}

int check(const Options &options)
{
    const auto startup = read_startup(options);
    const long age = std::time(nullptr) - startup.time;
    const int remaining = startup.time && !startup.listening && age >= 0 && age < options.grace_seconds
                        ? options.grace_seconds - static_cast<int>(age) : 0;
    const auto path = cache_path(options);
    const int lock = open((path + ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock < 0)
        throw std::runtime_error("cannot open the sampler lock");
    const bool owns_lock = flock(lock, LOCK_EX | LOCK_NB) == 0;
    if (!owns_lock && errno != EWOULDBLOCK) {
        close(lock);
        throw std::runtime_error("cannot lock the API sampler");
    }

    const auto sample = read_sample(path);
    const bool current_start = sample.recorded && (!startup.time || sample.started == startup.time);
    if (owns_lock) {
        const pid_t worker = fork();
        if (worker == 0)
            sample_in_background(options, path, startup.time ? startup.time : sample.started,
                                 current_start ? 0 : remaining, lock);
        if (worker < 0) {
            close(lock);
            throw std::runtime_error("cannot start the API sampler");
        }
    }
    close(lock);

    const auto now = std::time(nullptr);
    if (current_start && now >= sample.recorded && now - sample.recorded <= options.max_age_seconds) {
        std::cout << sample.result.message << '\n';
        return sample.result.status;
    }
    std::cout << (current_start ? "UNKNOWN - API sample is stale" :
                  remaining ? "UNKNOWN - API loading" : "UNKNOWN - Waiting for first API sample") << '\n';
    return Unknown;
}

} // namespace

int main(int argc, char **argv)
{
    Options options;
    opterr = 0;
    try {
        int option;
        while ((option = getopt(argc, argv, "hH:P:w:c:l:g:a:")) != -1) {
            switch (option) {
                case 'h': help(argv[0]); return Ok;
                case 'H': options.host = optarg; break;
                case 'P': options.port = integer(optarg, 1, 65535); break;
                case 'w': options.uptime_warning = number(optarg); break;
                case 'c': options.fd_critical = number(optarg); break;
                case 'l': options.log = optarg; break;
                case 'g': options.grace_seconds = integer(optarg, 0, 3600); break;
                case 'a': options.max_age_seconds = integer(optarg, 1, 86400); break;
                default: throw std::invalid_argument("invalid option. Use -h for usage");
            }
        }
        if (optind != argc || options.host.empty() || options.log.empty() ||
            options.uptime_warning < 0 || options.fd_critical < 0)
            throw std::invalid_argument("invalid arguments. Use -h for usage");
        return check(options);
    } catch (const std::exception &error) {
        std::cout << "UNKNOWN - " << error.what() << '\n';
        return Unknown;
    }
}
