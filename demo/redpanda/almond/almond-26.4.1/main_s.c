#define _GNU_SOURCE
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE
#ifndef VERSION
#define VERSION "26.4.1"
#endif
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <unistd.h>
#include <netdb.h>
#include <time.h>
#include <pthread.h>
#include <signal.h>
#include <math.h>
#include <malloc.h>
#include <zlib.h>
#include <stddef.h>
#include <limits.h>
#include <fcntl.h>
#include <jwt.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <json-c/json.h>
#include <curl/curl.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/err.h>
#include <arpa/inet.h>
#include "uthash.h"
#include "data.h"
#include "constants.h"
#include "configuration.h"
#include "logger.h"
#include "plugins.h"
#include "collect.h"
#include "api.h"
#include "main.h"
#include "daemon_support.h"
#include "jwt_validate.h"
#include "prometheus_metrics.h"
#include "api_audit.h"
#include "api_server.h"
#include "api_request_state.h"
#include "alerting.h"
#include "heal.h"

#define MAX_COLUMNS 2
#define MAX_STRING_SIZE 50
#define MAX_CONSTANTS 50
#define JSON_OUTPUT 0
#define METRICS_OUTPUT 1
#define JSON_AND_METRICS_OUTPUT 2
#define PROMETHEUS_OUTPUT 3
#define JSON_AND_PROMETHEUS_OUTPUT 4
#define HOWRU_API 10
#define ALMOND_API_PORT 9165
#define SOCKET_READY 1
#define NO_SOCKET -1
#define TIME_BUF_LEN 80
/*#define CMD_BUF_SIZE      1024
#define LINE_BUF_SIZE     1024
#define TIMESTAMP_SIZE     64*/
/*#if defined(_BSD_SOURCE) || defined(_SVID_SOURCE) || defined(_XOPEN_SOURCE)
#define HAS_BIRTHTIME 1
#else
#define HAS_BIRTHTIME 0
#endif*/

enum shutdown_reason {
    SR_NORMAL,
    SR_SIGINT,
    SR_SIGKILL,
    SR_SIGTERM,
    SR_SIGSTOP,
    SR_ERROR
};

void safe_free_str(char **ptr);
char constantsFile[26] = "/opt/almond/memalloc.alm";
char allowed_hosts_file[26] = "/etc/almond/allowed_hosts";
char* confDir = NULL;
char* dataDir = NULL;
char* storeDir = NULL;
char* pluginDir = NULL;
char* logDir = NULL;
char* pluginDeclarationFile = NULL;
char* hostName = NULL;
char* fileName = NULL;
char* jsonFileName = NULL;
char* metricsFileName = NULL;
char* inventoryFileName = NULL;
char* gardenerScript = NULL;
char* metricsOutputPrefix = NULL;
char* infostr = NULL;
char* logmessage = NULL;
char* logfile = NULL;
char* dataFileName = NULL;
char* backupDirectory = NULL;
char* newFileName = NULL;
char* gardenerRetString = NULL;
char* pluginCommand = NULL;
char* pluginReturnString = NULL;
char* push_url = NULL;
char* storeName = NULL;
char* almondCertificate = NULL;
char* almondKey = NULL;
char *iam_public_key_file = NULL;
char *iam_issuer = NULL;
char *iam_aud = NULL;
char **iam_roles_accepted = NULL;
char *hosts_allowed[MAX_HOSTS];
PluginItem **g_plugins   = NULL;
PluginItem *g_plugin_map   = NULL;
PluginItem *update_g_plugins = NULL;
Scheduler *scheduler = NULL;
struct sockaddr_in address;
SSL_CTX *ctx;
SSL *ssl;
int initSleep;
int updateInterval;
int push_interval = 120;
int hosts_allowed_count = 0;
int iam_roles_count = 0;
bool allowAllHosts = true;
bool autoDetectPlugins = false;
bool autoMemoryOptimization = false;
bool passiveMemoryOptimization = false;
bool confDirSet = false;
bool dataDirSet = false;
bool storeDirSet = false;
bool logDirSet = false;
bool pluginDirSet = false;
bool logPluginOutput = false;
bool pluginResultToFile = false;
bool saveOnExit = false;
bool save_inventory = true;
bool dockerLog = false;
bool enableGardener = false;
bool runGardenerAtStart = false;
bool enableClearDataCache = false;
bool enableCollector = false;
bool enableIamAud = false;
bool enableIamRoles = false;
bool enableTimeTuner = false;
bool standalone = false;
bool quick_start = false;
bool local_api = false;
bool use_push = false;
bool use_metrics_push = false;
bool use_file_push = false;
bool external_scheduler = false;
bool use_ssl = false;
bool truncateLog = false;
bool timeScheduler = false;
bool collector_metrics = false;
bool collector_server = true;
bool collector_metadata = false;
bool collector_verbose = false;
bool send_alerts_to_slack = false;
bool send_alerts_to_email = false;
bool try_to_heal = false;
bool log_heal_command = false;
static AlertConfig alert_config;
int schedulerSleep = 5000;
int decCount = 0;
int timeTunerMaster = 1;
int timeTunerCycle = 15;
int timeTunerCounter = 0;
int local_port = 9909;
int tspr = 0;
int config_memalloc_fails = 0;
int trunc_time = 0;
int max_try = 60;
int push_port = 0;
int g_plugin_count = 0;
static int g_current_scheduler_cnt = 0;
size_t infostr_size = 400;
size_t gardenermessage_size = 1035;
size_t pluginmessage_size = 2300;
size_t storename_size = 100;
size_t apimessage_size = 2000;
size_t socketservermessage_size = 2000;
size_t socketclientmessage_size = 8192;
size_t logmessage_size = 1545;
size_t confdir_size = 50;
size_t datadir_size = 50;
size_t plugindeclarationfile_size = 75;
size_t metricsoutputprefix_size = 30;
size_t datafilename_size = 100;
size_t jsonfilename_size = 50;
size_t metricsfilename_size = 50;
size_t inventoryfilename_size = 125;
size_t gardenerscript_size = 75;
size_t logdir_size = 50;
size_t hostname_size = 255;
size_t plugindir_size = 50;
size_t pluginitemname_size = 50;
size_t pluginitemdesc_size = 100;
size_t pluginitemcmd_size = 255;
size_t pluginoutput_size = 1800;
size_t plugincommand_size = 250;
size_t newfilename_size = 250;
size_t storedir_size = 50;
size_t backupdirectory_size = 100;
size_t filename_size = 150;
size_t logfile_size = 100;
size_t max_timestamp_size = 64;
int is_file_open = 0;
size_t declaration_size = 0;
size_t output_size = 0;
size_t update_output_size = 0;
size_t update_declaration_size = 0;
signed int truncateLogInterval = 604800;
unsigned int socket_is_ready = 0;
unsigned int gardenerInterval = 43200;
unsigned int clearDataCacheInterval = 300;
unsigned int dataCacheTimeFrame = 330;
unsigned int volatile thread_counter = 0;
unsigned char output_type = 0;
time_t tLastUpdate, tnextUpdate;
time_t tnextGardener;
time_t tnextClearDataCache;
time_t tPluginFile;
struct sockaddr_in address;
int server_fd = -1;
static pthread_mutex_t api_listener_lock = PTHREAD_MUTEX_INITIALIZER;
FILE *fptr = NULL;
char constants[MAX_CONSTANTS][50];
int values[50];
unsigned short *threadIds = NULL;
int logmessage_id[5];
int logrecord = 0;
int shutdown_phase = 0;
struct json_object *plugin_labels = NULL;
volatile sig_atomic_t is_stopping = 0;
volatile sig_atomic_t shutdown_reason = SR_NORMAL;
//pthread_mutex_t file_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t file_opened = PTHREAD_COND_INITIALIZER;
pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
/* Acquire the cycle mutex before mtx when both are needed. */
static pthread_mutex_t plugin_cycle_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t plugin_workers_idle = PTHREAD_COND_INITIALIZER;
static unsigned int plugin_workers;
static time_t observed_plugin_file_time;
static void publish_plugin_results(void);
static int checkApiCmds(void);
int checkPluginFileStat(const char *path, time_t oldMTime, int set);
pthread_mutex_t update_mtx = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t hostname_mutex = PTHREAD_MUTEX_INITIALIZER;

void flushLog();
int isConstantsEnabled();
int getConstants();
void initNewPlugin(int index);
void initScheduler(int, int, bool);
void apiReadAll();
static void runPluginCommand(int id, const char *command);
//void runPlugin(int, int);
void executeGardener();
int initTimeScheduler(bool);
void process_autodetect_plugins(ConfVal);
void process_automemory_optimization(ConfVal);
void process_iam_aud(ConfVal);
void process_iam_issuer(ConfVal);
void process_iam_public_key_file(ConfVal);
void process_metrics_output_prefix(ConfVal);
void process_save_on_exit(ConfVal);
void process_plugin_declaration(ConfVal);
void process_plugin_directory(ConfVal);
void process_clear_data_cache_interval(ConfVal);
void process_conf_dir(ConfVal);
void process_data_cache_time_frame(ConfVal);
void process_enable_clear_data_cache( ConfVal);
void process_enable_gardener(ConfVal);
void process_almond_format(ConfVal);
void process_gardener_run_interval(ConfVal);
void process_gardener_script(ConfVal);
void process_host_name(ConfVal);
void process_init_sleep(ConfVal);
void process_data_dir(ConfVal);
void process_log_dir(ConfVal);
void process_log_plugin_output(ConfVal);
void process_log_to_stdout(ConfVal);
void process_almond_quickstart(ConfVal);
void process_run_gardener_at_start(ConfVal);
void process_store_results(ConfVal);
void process_almond_sleep( ConfVal);
static void process_plugin_timeout(ConfVal);
void process_store_dir(ConfVal);
void process_truncate_log(ConfVal);
void process_truncate_log_interval(ConfVal);
void process_tune_master(ConfVal);
void process_tune_cycle(ConfVal);
void process_tune_timer(ConfVal);
void process_almond_scheduler_type(ConfVal);
void process_external_scheduler(ConfVal);
void writePluginResultToFile(int, int);
void run_plugin(PluginItem *item);

ConfigEntry config_entries[] = {
    {"almond.alertsToMail", process_mail_alerts},
    {"almond.alertsToSlack", process_slack_alerts},
    {"almond.api", process_almond_api},
    {"almond.autodetectPlugins", process_autodetect_plugins},
    {"almond.autoMemoryOptimization", process_automemory_optimization},
    {"almond.certificate", process_almond_certificate},
    {"almond.enableCollector", process_enable_collector},
    {"almond.enableIamAud", process_enable_iam_aud},
    {"almond.enforceIAMRoles", process_enable_iam_roles},
    {"almond.iamAud", process_iam_aud},
    {"almond.iamIssuer", process_iam_issuer},
    {"almond.iamRolesAccepted", process_iam_roles_accepted},
    {"almond.iamPublicKeyFile", process_iam_public_key_file},
    {"almond.iamNextPublicKeyFile", process_iam_next_public_key_file},
    {"almond.iamProvider", process_iam_provider},
    {"almond.iamRequiredScope", process_iam_required_scope},
    {"almond.inventoryFileName", process_inventory_file_name},
    {"almond.key", process_almond_key},
    {"almond.logHealCommand", process_almond_log_heal},
    {"almond.port", process_almond_port},
    {"almond.pushInterval", process_push_interval},
    {"almond.pushPort", process_push_port},
    {"almond.pushUrl", process_push_url},
    {"almond.saveInventory", process_save_inventory},
    {"almond.standalone", process_almond_standalone},
    {"almond.tryToHeal", process_almond_heal},
    {"almond.useFilePush", process_file_push},
    {"almond.useMetricsPush", process_metrics_push},
    {"almond.usePush", process_almond_push},
    {"almond.useSSL", process_almond_api_tls},
    {"collector.getPluginMetrics", process_collector_metrics},
    {"collector.getPluginMetadata", process_collector_metadata},
    {"collector.getPluginMetaData", process_collector_metadata},
    {"collector.getServerData", process_collector_server},
    {"collector.isVerbose", process_collector_verbose},
    {"data.jsonFile", process_json_file},
    {"data.metricsFile", process_metrics_file},
    {"data.metricsOutputPrefix", process_metrics_output_prefix},
    {"data.saveOnExit", process_save_on_exit},
    {"plugins.declaration", process_plugin_declaration},
    {"plugins.directory", process_plugin_directory},
    {"scheduler.allowAllHosts", process_allow_all_hosts},
    {"scheduler.certificate", process_almond_certificate},
    {"scheduler.clearDataCacheInterval", process_clear_data_cache_interval},
    {"scheduler.confDir", process_conf_dir},
    {"scheduler.dataCacheTimeFrame", process_data_cache_time_frame},
    {"scheduler.dataDir", process_data_dir},
    {"scheduler.enableClearDataCache", process_enable_clear_data_cache},
    {"scheduler.enableGardener", process_enable_gardener},
    {"scheduler.format", process_almond_format},
    {"scheduler.gardenerRunInterval", process_gardener_run_interval},
    {"scheduler.gardenerScript", process_gardener_script},
    {"scheduler.hostName", process_host_name},
    {"scheduler.initSleepMs", process_init_sleep},
    {"scheduler.key", process_almond_key},
    {"scheduler.logDir", process_log_dir},
    {"scheduler.logPluginOutput", process_log_plugin_output},
    {"scheduler.logToStdout", process_log_to_stdout},
    {"scheduler.quickStart", process_almond_quickstart},
    {"scheduler.runGardenerAtStart", process_run_gardener_at_start},
    {"scheduler.storeResults", process_store_results},
    {"scheduler.sleepMs", process_almond_sleep},
    {"scheduler.pluginTimeoutSeconds", process_plugin_timeout},
    {"scheduler.storeDir", process_store_dir},
    {"scheduler.truncateLog", process_truncate_log},
    {"scheduler.truncateLogInterval", process_truncate_log_interval},
    {"scheduler.tuneMaster", process_tune_master},
    {"scheduler.tuneCycle", process_tune_cycle},
    {"scheduler.tuneTimer", process_tune_timer},
    {"scheduler.type", process_almond_scheduler_type},
    {"scheduler.useExternal", process_external_scheduler},
    {"scheduler.useTLS", process_almond_api_tls}
};

struct resp_buf { char *data; size_t len; };

static size_t file_read_cb(void *ptr, size_t size, size_t nmemb, void *stream) {
    return fread(ptr, size, nmemb, (FILE*)stream);
}

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t real = size * nmemb;
    struct resp_buf *rb = userdata;
    char *tmp = realloc(rb->data, rb->len + real + 1);
    if (!tmp) return 0;
    rb->data = tmp;
    memcpy(rb->data + rb->len, ptr, real);
    rb->len += real;
    rb->data[rb->len] = '\0';
    return real;
}

static inline struct json_object* safe_json_string(const char *s) {
    // If the string is NULL (e.g., during interrupted startup), return an empty string
    return json_object_new_string(s ? s : "");
}

void removeChar(char *str, char garbage) {
        char *src, *dest;
        for (src = dest = str; *src != '\0'; src++){
                *dest = *src;
                if (*dest != garbage) dest++;
        }
        *dest ='\0';
}

char *replaceWord(char *sentence, char *find, char *replace) {
	char *dest = malloc((size_t)strlen(sentence)-strlen(find)+strlen(replace)+1);
	if (dest != NULL)
		dest[0] = '\0';
	strcpy(dest,sentence);
	char buffer[1024] = { 0 };
	char *insert_point = &buffer[0];
	const char *tmp = dest;
	size_t needle_len = strlen(find);
    	size_t repl_len = strlen(replace);
	while (1) {
        	const char *p = strstr(tmp, find);

        	if (p == NULL) {
            		strcpy(insert_point, tmp);
            		break;
        	}
        	memcpy(insert_point, tmp, (size_t)(p - tmp));
        	insert_point += p - tmp;
		memcpy(insert_point, replace, repl_len);
        	insert_point += repl_len;
        	tmp = p + needle_len;
	}
    	strcpy(dest, buffer);
    	return dest;
}


int autodetect_plugins() {
        FILE *cmd_fp;
        char buffer[1024];

        cmd_fp = popen("python3 /opt/almond/scripts/almond_autodiscovery_agent.py --apply --force", "r");
   
        if (cmd_fp == NULL) {
                perror("Failed to execute autodetectionscript");
                return 1;
        } else {
                printf("Running plugin autodetection script:\n");
                while (fgets(buffer, sizeof(buffer), cmd_fp) != NULL) {
                         printf("%s", buffer);
                }
                pclose(cmd_fp);
        }

        const char *conf_path = "/etc/almond/almond.conf";
        const char *temp_path = "/etc/almond/almond.conf.tmp";
   
        FILE *conf_file = fopen(conf_path, "r");
        FILE *temp_file = fopen(temp_path, "w");

        if (conf_file == NULL || temp_file == NULL) {
                perror("Failed to open configuration files");
                if (conf_file) fclose(conf_file);
                if (temp_file) fclose(temp_file);
                return 1;
        } else {
                char line[1024];
		char value[16];
                while (fgets(line, sizeof(line), conf_file) != NULL) {
                        //if (strstr(line, "almond.autodetectPlugins = true") != NULL) {
			if (sscanf(line, " almond.autodetectPlugins = %15s", value) == 1 && strcmp(value, "true") == 0) {
                                fprintf(temp_file, "almond.autodetectPlugins=false\n");
                        } else {
                                fprintf(temp_file, "%s", line);
                        }
                }
    
                fclose(conf_file);
                fclose(temp_file);

                if (rename(temp_path, conf_path) != 0) {
                        perror("Failed to update the config file");
                        return 1;
                }

        }
        return 0;
}

int auto_memory_optimization(bool passive) {
        FILE *cmd_fp;
        char buffer[1024];

        if (passive)
                cmd_fp = popen("python3 /opt/almond/scripts/almond_memalloc_autosize.py", "r");
        else
                cmd_fp = popen("python3 /opt/almond/scripts/almond_memalloc_autosize.py --apply --force", "r");

        if (cmd_fp == NULL) {
                perror("Failed to execute memory autosize script");
                return 1;
        } else {
                printf("Running plugin memory autosize script:\n");
                while (fgets(buffer, sizeof(buffer), cmd_fp) != NULL) {
                         printf("%s", buffer);
                }
                pclose(cmd_fp);
        }

        const char *conf_path = "/etc/almond/almond.conf";
        const char *temp_path = "/etc/almond/almond.conf.tmp";

        FILE *conf_file = fopen(conf_path, "r");
        FILE *temp_file = fopen(temp_path, "w");

        if (conf_file == NULL || temp_file == NULL) {
                perror("Failed to open configuration files");
                if (conf_file) fclose(conf_file);
                if (temp_file) fclose(temp_file);
                return 1;
        } else {
                char line[1024];
		char value[16];
                while (fgets(line, sizeof(line), conf_file) != NULL) {
                        /*if ((strstr(line, "almond.autoMemoryOptimization = true") != NULL) ||
                           (strstr(line, "almond.autoMemoryOptimization = passive") != NULL)) {*/
			if ((sscanf(line, " almond.autoMemoryOptimization = %15s", value) == 1 && strcmp(value, "true") == 0) ||
                            (sscanf(line, " almond.autodetectPlugins = %15s", value) == 1 && strcmp(value, "passive") == 0)) {
                                fprintf(temp_file, "almond.autoMemoryOptimization=false\n");
                        } else {
                                fprintf(temp_file, "%s", line);
                        }
                }

                fclose(conf_file);
                fclose(temp_file);

                if (rename(temp_path, conf_path) != 0) {
                        perror("Failed to update the config file");
                        return 1;
                }

        }
        return 0;
}

int create_tar_archive(const char *tar_path,
                       const char *storeDir,
                       const char *metricsFileName)
{
        pid_t pid = fork();

        if (pid < 0) {
                perror("fork failed");
                return -1;
        }

        if (pid == 0) {
                /* Child process */

                char *const args[] = {
                        "tar",
                        "-czf",
                        (char *)tar_path,
                        "-C",
                        (char *)storeDir,
                        "--exclude",
                        (char *)metricsFileName,
                        ".",
                        NULL
                };

                execvp("tar", args);

                /* Only reached if execvp fails */
                perror("execvp tar failed");
                _exit(127);
        }

        /* Parent process */
        int status;

        while (waitpid(pid, &status, 0) == -1) {
                if (errno == EINTR)
                        continue;

                perror("waitpid failed");
                return -1;
        }

        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                return 0;

        if (WIFEXITED(status)) {
                fprintf(stderr, "tar failed with exit code %d\n",
                        WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
                fprintf(stderr, "tar terminated by signal %d\n",
                        WTERMSIG(status));
        }

        return -1;
}

int check_plugin_exists(const char *pluginDir, const char *pluginCommand) {
    char path[1024];
    char pluginName[512];       
        
    // Extract the executable name, excluding its arguments.
    int n = sscanf(pluginCommand, "%511s", pluginName);
        
    if (n != 1) {
        fprintf(stderr, "Invalid plugin command\n");
        return 0;
    }           
                
    // Construct the full executable path.
    n = snprintf(path, sizeof(path), "%s/%s", 
                 pluginDir, pluginName);
                        
    if (n < 0 || (size_t)n >= sizeof(path)) {
        fprintf(stderr, "Plugin path too long\n");
        return 0;               
    }                                   
    // Check that the executable exists and is executable.
    if (access(path, X_OK) != 0) {
        fprintf(stderr, "Plugin missing or not executable: %s\n", path);
        return 0;
    }   
        
    return 1;
}       

static int contains_scheme(const char *s) {
        return (strstr(s, "http://") == s) || (strstr(s, "https://") == s);
}

static void get_iso_timestamp(char *buf, size_t len) {
	time_t now = time(NULL);
  	struct tm *tm_info = gmtime(&now);
	strftime(buf, len, "%Y-%m-%dT%H:%M:%SZ", tm_info);
}

struct json_object *get_labels_by_id(int id)
{
    if (!plugin_labels || !json_object_is_type(plugin_labels, json_type_array))
        return NULL;

    int len = json_object_array_length(plugin_labels);

    for (int i = 0; i < len; i++) {
        struct json_object *entry = json_object_array_get_idx(plugin_labels, i);
        if (!entry) continue;

        struct json_object *jid = NULL;
        if (!json_object_object_get_ex(entry, "id", &jid))
            continue;
        const char *idstr = json_object_get_string(jid);
        if (atoi(idstr) == id) {
        //if (json_object_get_int(jid) == id) {
            struct json_object *labels = NULL;
            if (json_object_object_get_ex(entry, "labels", &labels))
                return labels;   // DO NOT json_object_put() this
            return NULL;
        }
    }

    return NULL; // not found
}

static int has_port_in_host(const char *s) {
        // crude check: if there's a ':' after the host part but before any '/' then assume port present
         const char *p = strstr(s, "://");
        if (p) s = p + 3;
        const char *slash = strchr(s, '/');
        const char *colon = strchr(s, ':');
        return (colon && (!slash || colon < slash));
}

static int is_ipv6_literal_no_brackets(const char *s) {
        // IPv6 literal contains ':' and does not start with '[' and does not contain scheme
        return (strchr(s, ':') != NULL) && (s[0] != '[') && !contains_scheme(s);
}


static void compare_json_nodes(struct json_object *old_node,
                               struct json_object *new_node,
                               const char *path,
                               struct json_object *changes_array,
                               const char *timestamp)
{
    if (!old_node || !new_node) return;
   
    enum json_type old_type = json_object_get_type(old_node);
    enum json_type new_type = json_object_get_type(new_node);

    // Type mismatch between runs
    if (old_type != new_type) {
        struct json_object *entry = json_object_new_object();
        json_object_object_add(entry, "field", json_object_new_string(path));
        json_object_object_add(entry, "previous_value", json_tokener_parse(json_object_to_json_string(old_node)));
        json_object_object_add(entry, "new_value", json_tokener_parse(json_object_to_json_string(new_node)));
        json_object_object_add(entry, "timestamp", json_object_new_string(timestamp));
        json_object_array_add(changes_array, entry);
        return;
    }

    // Objects
    if (old_type == json_type_object) {
        json_object_object_foreach(new_node, key, val_new) {
            char subpath[256];
            snprintf(subpath, sizeof(subpath), "%s%s%s", path, (path[0] ? "." : ""), key);

            struct json_object *val_old = NULL;
            if (json_object_object_get_ex(old_node, key, &val_old)) {
                compare_json_nodes(val_old, val_new, subpath, changes_array, timestamp);
            } else {
                // Key added
                struct json_object *entry = json_object_new_object();
                json_object_object_add(entry, "field", json_object_new_string(subpath));
                json_object_object_add(entry, "previous_value", NULL);
                json_object_object_add(entry, "new_value", json_tokener_parse(json_object_to_json_string(val_new)));
                json_object_object_add(entry, "timestamp", json_object_new_string(timestamp));
                json_object_array_add(changes_array, entry);
            }
        }
    }
    // Arrays
    else if (old_type == json_type_array) {
        size_t old_len = json_object_array_length(old_node);
        size_t new_len = json_object_array_length(new_node);
        size_t max_len = old_len > new_len ? old_len : new_len;

        for (size_t i = 0; i < max_len; i++) {
            char subpath[256];
            snprintf(subpath, sizeof(subpath), "%s[%zu]", path, i);

            struct json_object *item_old = (i < old_len) ? json_object_array_get_idx(old_node, i) : NULL;
            struct json_object *item_new = (i < new_len) ? json_object_array_get_idx(new_node, i) : NULL;

            if (item_old && item_new) {
                compare_json_nodes(item_old, item_new, subpath, changes_array, timestamp);
            } else {
                // Item added or removed
                struct json_object *entry = json_object_new_object();
                json_object_object_add(entry, "field", json_object_new_string(subpath));
                json_object_object_add(entry, "previous_value", item_old ? json_tokener_parse(json_object_to_json_string(item_old)) : NULL);
                json_object_object_add(entry, "new_value", item_new ? json_tokener_parse(json_object_to_json_string(item_new)) : NULL);
                json_object_object_add(entry, "timestamp", json_object_new_string(timestamp));
                json_object_array_add(changes_array, entry);
            }
        }
    }
    else {
        const char *str_old = json_object_to_json_string(old_node);
        const char *str_new = json_object_to_json_string(new_node);

        if (strcmp(str_old, str_new) != 0) {
            struct json_object *entry = json_object_new_object();
            json_object_object_add(entry, "field", json_object_new_string(path));
            json_object_object_add(entry, "previous_value", json_tokener_parse(str_old));
            json_object_object_add(entry, "new_value", json_tokener_parse(str_new));
            json_object_object_add(entry, "timestamp", json_object_new_string(timestamp));
            json_object_array_add(changes_array, entry);
        }
    }
}

void build_push_url(char *out, size_t outlen, const char *push_url, int port, const char *path) {
        const char *p = push_url ? push_url : "";
        const char *final_path = path ? path : "";

        if (contains_scheme(p)) {
                // push_url already has scheme
                if (has_port_in_host(p)) {
                        // already has port, just append path if provided
                        snprintf(out, outlen, "%s%s", p, final_path);
                } else {
                        // add port after host portion
                        // find end of host (first '/' after scheme)
                        const char *host_end = strchr(p + (strstr(p, "://") - p) + 3, '/');
                        if (!host_end) {
                                snprintf(out, outlen, "%s:%d%s", p, port, final_path);
                        } else {
                                // insert :port before host_end
                                size_t prefix_len = host_end - p;
                                if (prefix_len + 32 + strlen(final_path) + 1 > outlen) {
                                        out[0] = '\0';
                                        return;
                                }
                                strncpy(out, p, prefix_len);
                                out[prefix_len] = '\0';
                                snprintf(out + prefix_len, outlen - prefix_len, ":%d%s", port, final_path);
                        }
                }
        }
        else {
                // no scheme: decide if IPv6 literal
                if (is_ipv6_literal_no_brackets(p)) {
                        // wrap in brackets
                        snprintf(out, outlen, "http://[%s]:%d%s", p, port, final_path);
                } else {
                        // hostname or IPv4
                        snprintf(out, outlen, "http://%s:%d%s", p, port, final_path);
                }
        }
}

int load_allowed_hosts(const char *filename) {
	FILE *fp = fopen(filename, "r");
	if (!fp) {
        	perror("Failed to open allow_hosts file");
        	return -1;
    	}

        for (int i = 0; i < hosts_allowed_count; ++i) {
            free(hosts_allowed[i]);
            hosts_allowed[i] = NULL;
        }
        hosts_allowed_count = 0;
    	char line[256];
    	while (fgets(line, sizeof(line), fp)) {
        	// Trim newline
        	line[strcspn(line, "\r\n")] = 0;
        	if (strlen(line) == 0) continue; // skip empty lines

        	if (hosts_allowed_count < MAX_HOSTS) {
            		char *entry = strdup(line);
                if (!entry) { fclose(fp); return -1; }
                hosts_allowed[hosts_allowed_count++] = entry;
        	}
    	}
    	fclose(fp);
    	return 0;
}

int is_host_allowed(const char *client_ip) {
	for (int i = 0; i < hosts_allowed_count; i++) {
        	if (strcmp(client_ip, hosts_allowed[i]) == 0) {
            		return 1; // exact match
        	}
        	if (strstr(hosts_allowed[i], "/24")) {
        		char prefix[INET_ADDRSTRLEN];
			size_t len = strlen(hosts_allowed[i]);
			if (len > 3) {
				memcpy(prefix, hosts_allowed[i], len -3);
				prefix[len -3] = '\0';
			}
            		//strncpy(prefix, hosts_allowed[i], strlen(hosts_allowed[i]) - 3);
            		//prefix[strlen(hosts_allowed[i]) - 3] = '\0';
            		if (strncmp(client_ip, prefix, strlen(prefix)) == 0) {
                		return 1;
            		}
        	}
    	}
    	return 0;
}


int getNextMessage() {
	int count = 0;
	for (int i = 0; i < 5; ++i) {
		if (logmessage_id[i] == 0) {
			logmessage_id[i] = 1;
			//printf("DEBUG count is %d\n", count);
			return count;
		}
		count++;
	}
	// Buffer full clear it
	/*for (int j = 0; j < 5; j++) {
		logmessage_id[j] = 0;
		//memset(logmessages[j], 0, logmessage_size * sizeof(char));
		if (logmessages[j] != NULL && logmessage_size > 0) {
			 printf("DEBUG: logmessage[%d] = %s\n", j, logmessages[j]);
			 printf("Now clear with memset...\n"); 
   			 memset(logmessages[j], 0, logmessage_size * sizeof(char));
		} else {
    			// Handle the error, e.g., log an error message or exit the program
    			fprintf(stderr, "Error: logmessages[j] is NULL or logmessage_size is invalid.\n");
    			exit(EXIT_FAILURE);
		}
	}*/
	return 0;
}

void logError(const char* message, int severity, int mode) {
        writeLog(message, severity, mode);
        fprintf(stderr, "%s\n", message);
}

void logInfo(const char*message, int severity,int mode) {
        writeLog(message, severity, mode);
        printf("%s\n", message);
}


static void updateHostName(const char *name)
{
    snprintf(hostName, hostname_size + 1, "%s", name);
    almond_api_publish_hostname(hostName);
}

int parse__conf_line(char *buf, const char *pluginDir) {
    int i;
    int x = -1;
    int s_count = 0;
    int p_count = 0;

    for (i = 0; i < 1000; i++) {
        if (buf[i] == '\0' || buf[i] == '\n')
            break;
        if (buf[i] == ';')
            s_count++;
        if (buf[i] == '[' || buf[i] == ']')
            p_count++;
    }

    char *saveptr = NULL;
    char *p = strtok_r(buf, ";", &saveptr);
    char *array[4];
    i = 0;
   
    while (p != NULL && i < 4) {
        array[i++] = p;
        p = strtok_r(NULL, ";", &saveptr);
    }

    if (i < 4) {
        printf("Not enough tokens...\n");
        writeLog("[parse__conf_line] Not enough tokens. Faulty config file.", 1, 0);
        return 2;
    }

    /* Validate active flag */
    if (strcmp(array[2], "0") == 0) {
        x = 0;
    } else if (strcmp(array[2], "1") == 0) {
        x = 1;
    } else {
        return 2;
    }

    /* Validate interval */
    char *endptr;
    long interval = strtol(array[3], &endptr, 10);

    if (endptr == array[3] || interval <= 0) {
        return 2;
    }

    while (*endptr == ' ' || *endptr == '\t' || *endptr == '\r' || *endptr == '\n') {
        endptr++;
    }

    /* Fix: Allow trailing JSON. Only fail if the remaining string isn't JSON metadata. */
    if (*endptr != '\0' && *endptr != '{') {
        return 2;
    }

    /* Validate plugin name */
    if (x == 1 && !check_plugin_exists(pluginDir, array[1])) {
        writeLog("[parse__conf_line] Plugin does not exist or is not executable.", 1, 0);
        return 2;
    }

    if (s_count >= 3 && p_count == 2) { // Changed == 3 to >= 3 in case JSON has semicolons
        return 0;
    }

    return 2;
}


static int compress_log(const char* src_filename, const char* dest_filename) {
	gzFile dest = NULL;
	FILE* source = NULL;
	char buffer[8192];
	size_t bytes_read;

	source = fopen(src_filename, "rb");
	if (!source) {
		fprintf(stderr, "Error opening %s: %s\n", src_filename, strerror(errno));
		writeLog("Failed to open the log source file for compression.", 1, 1);
		return -1;
	}
	dest = gzopen(dest_filename, "wb");
	if (!dest) {
		fprintf(stderr, "Error opening %s: %s\n", dest_filename, strerror(errno));
		writeLog("Failed to create the compressed log file.", 1, 1);
		if (source) fclose(source);
		return -1;
	}
	while ((bytes_read = fread(buffer, 1, sizeof(buffer), source)) > 0) {
		if (gzwrite(dest, buffer, (unsigned int)bytes_read) != (int)bytes_read) {
			fprintf(stderr, "Compression failed: %s\n", strerror(errno));
			writeLog("Compression of log file failed.", 1, 1);
			fclose(source);
			gzclose(dest);
			return -1;
		}
	}
    bool read_error = ferror(source) != 0;
    int source_result = fclose(source);
    int archive_result = gzclose(dest);
    return !read_error && source_result == 0 && archive_result == Z_OK ? 0 : -1;
}

/*void run_plugin(PluginItem *item) {
    if (!item) return;

    int    prevRet = item->output.retCode;
    clock_t start  = clock();
    time_t  now    = time(NULL);

    char cmd[plugincommand_size];
    snprintf(cmd, plugincommand_size, "%s/%s", pluginDir, item->command);
    printf("Running: %s\n", cmd);

    TrackedPopen tp = tracked_popen(cmd);
    if (!tp.fp) {
        perror("tracked_popen");
        item->output.retCode = -1;
    }
    else {
        add_plugin_pid(tp.pid);

        char *last_line = NULL;
        char  buf[pluginoutput_size];

        while (fgets(buf, sizeof buf, tp.fp)) {
            char *t = trim(buf);
            if (*t) {
                free(last_line);
                last_line = strdup(t);
            }
        }
        int rc = tracked_pclose(&tp);
        remove_plugin_pid(tp.pid);

        if      (rc == 126)           item->output.retCode = 0;
        else if (rc == 256)           item->output.retCode = 1;
        else if (rc == 512)           item->output.retCode = 2;
        else                          item->output.retCode = rc;

        free(item->output.retString);
        item->output.retString = NULL;

        if (last_line) {
            size_t len = strlen(last_line);
            if (len >= (size_t)pluginoutput_size) {
                len = pluginoutput_size - 1;
            }
            item->output.retString = malloc(len + 1);
            if (item->output.retString) {
                memcpy(item->output.retString, last_line, len);
                item->output.retString[len] = '\0';
            }
            free(last_line);
        }
    }
    char ts_now[TIMESTAMP_SIZE];
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    strftime(ts_now, sizeof ts_now, "%Y-%m-%d %H:%M:%S", &tm_now);
    if (prevRet != item->output.retCode) {
        memcpy(item->statusChanged, "1", 2);
        strncpy(item->lastChangeTimestamp,
                ts_now,
                sizeof item->lastChangeTimestamp - 1);
        item->lastChangeTimestamp[sizeof item->lastChangeTimestamp - 1] = '\0';
    }
    else {
        memcpy(item->statusChanged, "0", 2);
    }

    strncpy(item->lastRunTimestamp,
            ts_now,
            sizeof item->lastRunTimestamp - 1);
    item->lastRunTimestamp[sizeof item->lastRunTimestamp - 1] = '\0';

    time_t next = now + (item->interval * 60);
    struct tm tm_next;
    localtime_r(&next, &tm_next);
    strftime(item->nextRunTimestamp,
             sizeof item->nextRunTimestamp,
             "%Y-%m-%d %H:%M:%S",
             &tm_next);
    item->nextRun = next;

    item->output.prevRetCode = prevRet;

    double ms = (double)(clock() - start) * 1000.0 / CLOCKS_PER_SEC;
    printf("%s executed in %.0f ms (ret=%d)\n\n",
           item->name,
           ms,
           item->output.retCode);
}*/

static void record_plugin_attempt(PluginItem *item, const PluginAttempt *attempt, bool allow_heal)
{
    int prevRet = item->output.retCode;
    bool had_previous_state = item->statusInitialized;
    time_t now = attempt->started_at;
    item->output.retCode = attempt->status;
    free(item->output.retString);
    item->output.retString = attempt->output;

    /* 6) Format current timestamp */
		char ts_now[TIMESTAMP_SIZE];
		char iso_ts_now[TIMESTAMP_SIZE];
		struct tm tm_now;
		localtime_r(&now, &tm_now);
		strftime(ts_now, sizeof ts_now, "%Y-%m-%d %H:%M:%S", &tm_now);
		struct tm iso_tm_now;
		gmtime_r(&now, &iso_tm_now);
		strftime(iso_ts_now, sizeof iso_ts_now, "%Y-%m-%dT%H:%M:%SZ", &iso_tm_now);
        const char *alert_state;
        switch (item->output.retCode) {
        	case 0: alert_state = "OK"; break;
                case 1: alert_state = "WARNING"; break;
                case 2: alert_state = "CRITICAL"; break;
                default: alert_state = "UNKNOWN"; break;
	}


		/* 7) Update status metadata and retain the five most recent runs */
		item->statusChangedValue = item->statusInitialized && prevRet != item->output.retCode;
		item->statusChanged[0] = item->statusChangedValue ? '1' : '0';
		item->statusChanged[1] = '\0';
		if (!item->statusInitialized || item->statusChangedValue) {
			item->statusChangedAtEpoch = now;
			strncpy(item->statusChangedAt, iso_ts_now, sizeof item->statusChangedAt - 1);
			item->statusChangedAt[sizeof item->statusChangedAt - 1] = '\0';
		}
		item->statusDuration = (long)difftime(now, item->statusChangedAtEpoch);
		if (item->statusDuration < 0) item->statusDuration = 0;
		item->statusInitialized = true;
		if (item->historyCount == PLUGIN_HISTORY_SIZE) {
			memmove(&item->history[1], &item->history[0],
					(PLUGIN_HISTORY_SIZE - 1) * sizeof item->history[0]);
		} else {
			memmove(&item->history[1], &item->history[0],
					item->historyCount * sizeof item->history[0]);
			item->historyCount++;
		}
		item->history[0].statusCode = item->output.retCode;
		strncpy(item->history[0].timestamp, iso_ts_now,
				sizeof item->history[0].timestamp - 1);
		item->history[0].timestamp[sizeof item->history[0].timestamp - 1] = '\0';

		if (item->statusChangedValue) {
        	strncpy(item->lastChangeTimestamp,
                ts_now,
                sizeof item->lastChangeTimestamp - 1);
        	item->lastChangeTimestamp[sizeof item->lastChangeTimestamp - 1] = '\0';
    	}
	// Check alert details
        if (send_alerts_to_slack || send_alerts_to_email) {
                AlertDetails alert = {
                        .host = hostName,
                        .check_name = item->name,
                        .state = alert_state,
                        .summary = item->output.retString,
                        .details = item->output.retString,
                        .timestamp = ts_now
                };      
                alert_notify_check(&alert_config, item, &alert, 
                                           send_alerts_to_slack, send_alerts_to_email);
        }       

    	/* 8) Update lastRunTimestamp */
    	strncpy(item->lastRunTimestamp,
            ts_now,
            sizeof item->lastRunTimestamp - 1);
    	item->lastRunTimestamp[sizeof item->lastRunTimestamp - 1] = '\0';

    	/* 9) Compute and store nextRunTimestamp */
    	time_t next = now + (item->interval * 60);
    	struct tm tm_next;
    	localtime_r(&next, &tm_next);
    	strftime(item->nextRunTimestamp,
             sizeof item->nextRunTimestamp,
             "%Y-%m-%d %H:%M:%S",
             &tm_next);
    	item->nextRun = next;

    	/* 10) Save prevRetCode for next iteration */
    	item->output.prevRetCode = prevRet;

    	snprintf(infostr, infostr_size, "%s executed in %llu ms (ret=%d)", item->name,
                 (unsigned long long)attempt->duration_ms, item->output.retCode);
	writeLog(trim(infostr), 0, 0);
     	//ct = clock() -ct;
        //snprintf(infostr, infostr_size, "%s executed. Execution took %.0f milliseconds.\n", g_plugins[storeIndex]->name, (double)ct);
        //writeLog(trim(infostr), 0, 0);
        if (logPluginOutput) {
                char* o_info;
                int o_info_size = pluginmessage_size + 195;
                o_info = malloc((size_t)o_info_size * sizeof(char));
                if (o_info == NULL) {
                        writeLog("Could not allocate memory for variable 'o_info'.", 2, 0);
                }
		else {
                	snprintf(o_info, (size_t)o_info_size, "%s : %s", item->name, item->output.retString ? item->output.retString : "");
                	writeLog(trim(o_info), 0, 0);
                	free(o_info);
                	o_info = NULL;
		}
        }
        if (pluginResultToFile) {
                writePluginResultToFile(item->id, 0);
        }
        heal_check_result(item, prevRet, had_previous_state, allow_heal);
}

static void run_plugin_check(PluginItem *item, bool allow_heal)
{
    if (!item)
        return;
    PluginAttempt attempt = almond_prepare_plugin_attempt(item->command, true);
    almond_execute_plugin_attempt(&attempt);
    record_plugin_attempt(item, &attempt, allow_heal);
}

void run_plugin(PluginItem *item)
{
    run_plugin_check(item, true);
}

/* The caller holds plugin_cycle_mutex, so no new API request or check can be queued. */
static int reload_plugin_configuration(bool preserve_state)
{
    checkPluginFileStat(pluginDeclarationFile, tPluginFile, 0);
    pthread_mutex_lock(&mtx);
    while (plugin_workers)
        pthread_cond_wait(&plugin_workers_idle, &mtx);
    if (almond_stop_requested()) {
        pthread_mutex_unlock(&mtx);
        return -1;
    }

    /* Execute pending API commands against the IDs they were issued for. */
    checkApiCmds();
    heal_set_reload_in_progress(true);
    int result = reload_plugins(preserve_state);
    heal_set_reload_in_progress(false);
    if (result == 0) {
        tPluginFile = observed_plugin_file_time;
        almond_api_publish_plugin_count(decCount);
        declaration_size = output_size = getPluginCount();
        rescheduleChecks();
        if (!almond_stop_requested())
            publish_plugin_results();
    }
    pthread_mutex_unlock(&mtx);
    return result;
}

void execute_all_plugins(void) {
    for (int i = 0; i < g_plugin_count; ++i) {
        PluginItem *item = g_plugins[i];
        if (item && item->active) {
            run_plugin(item);
        }
    }
}

static int toggleHostName(const char *name)
{
    return almond_write_config_value("scheduler.hostName", name);
}

static int toggleExportFileName(const char *name, int mode)
{
    return almond_write_config_value(mode ? "data.metricsFile" : "data.jsonFile", name);
}

static bool valid_export_filename(const char *value, int mode)
{
    size_t size = mode ? metricsfilename_size : jsonfilename_size;
    const char *suffix = mode ? ".metrics" : ".json";
    if (!*value || strchr(value, '/') || strcmp(value, ".") == 0 || strcmp(value, "..") == 0)
        return false;
    return strlen(value) + (strchr(value, '.') ? 0 : strlen(suffix)) < size;
}

static int updateFileName(const char *value, int mode)
{
    if (!valid_export_filename(value, mode))
        return -1;
    char *filename = mode ? metricsFileName : jsonFileName;
    size_t size = mode ? metricsfilename_size : jsonfilename_size;
    const char *directory = mode ? storeDir : dataDir;
    const char *suffix = strchr(value, '.') ? "" : mode ? ".metrics" : ".json";
    char *updated = NULL;
    if (asprintf(&updated, "%s%s", value, suffix) < 0)
        return -1;
    int result = toggleExportFileName(updated, mode);
    if (result == 0 && strcmp(filename, updated) != 0) {
        char *old_path = NULL;
        if (asprintf(&old_path, "%s/%s", directory, filename) >= 0) {
            if (unlink(old_path) != 0 && errno != ENOENT)
                writeLog("Could not remove the previous export file.", 1, 0);
            free(old_path);
        }
        snprintf(filename, size, "%s", updated);
    }
    free(updated);
    return result;
}

/*int compare_timestamps(const void* a, const void* b) {
        struct Scheduler* sa = (struct Scheduler*)a;
        struct Scheduler* sb = (struct Scheduler*)b;
        if (sb->timestamp > sa->timestamp) return -1;
        if (sb->timestamp < sa->timestamp) return 1;
        if (sa->id > sb->id) return -1;
        if (sa->id < sb->id) return 1;
        return 0;
}*/

int compare_timestamps(const void* a, const void* b) {
    const struct Scheduler* sa = (const struct Scheduler*)a;
    const struct Scheduler* sb = (const struct Scheduler*)b;
    //printf("DEBUG: Comparing: sa->timestamp=%ld, sb->timestamp=%ld\n", sa->timestamp, sb->timestamp);

    if (sa->timestamp < sb->timestamp) return -1;
    if (sa->timestamp > sb->timestamp) return 1;

    // Tie-breaker: sort by ID ascending
    if (sa->id < sb->id) return -1;
    if (sa->id > sb->id) return 1;

    return 0;
}


void print_io_stats() {
    FILE *fp = fopen("/proc/self/io", "r");
    if (!fp) return;

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        printf("%s", line);  // e.g., "read_bytes: 1024"
    }
    fclose(fp);
}


int check_plugin_conf_file(char *declarationFile)
{
    return validate_plugin_declarations(declarationFile, NULL) == 0 ? 0 : 2;
}


void rescheduleChecks()
{
    if (initTimeScheduler(true) == 0 && g_current_scheduler_cnt > 1)
        qsort(scheduler, (size_t)g_current_scheduler_cnt, sizeof *scheduler, compare_timestamps);
}

static void replace_plugin_output(PluginItem *item, const char *text)
{
    char *result = strndup(text, pluginoutput_size ? pluginoutput_size - 1 : 0);
    if (result) {
        free(item->output.retString);
        item->output.retString = result;
    }
}

static int updateValuesFromUdfFile(const char *id)
{
    int file_id;
    if (!almond_parse_int(id, 0, INT_MAX, &file_id))
        return -1;
    char path[PATH_MAX];
    snprintf(path, sizeof path, ALMOND_API_COMMAND_DIR "/%s.udf", id);
    FILE *file = almond_open_command_file(path);
    if (!file)
        return -1;

    size_t capacity = pluginoutput_size + 64;
    char *record = malloc(capacity);
    if (!record) {
        fclose(file);
        return -1;
    }

    PluginItem *item = NULL;
    int status;
    while ((status = almond_read_record(file, record, capacity)) == 1) {
        char *value = strchr(record, '\t');
        if (!value) {
            status = -1;
            break;
        }
        *value++ = '\0';
        value = trim(value);
        if (strcmp(record, "item_id") == 0) {
            int plugin_id;
            item = almond_parse_int(value, 0, INT_MAX, &plugin_id) ?
                getPluginItem((size_t)plugin_id) : NULL;
            if (!item) {
                status = -1;
                break;
            }
        } else if (item && strcmp(record, "item_lastruntimestamp") == 0) {
            snprintf(item->lastRunTimestamp, sizeof item->lastRunTimestamp, "%s", value);
        } else if (item && strcmp(record, "item_lastchangetimestamp") == 0) {
            snprintf(item->lastChangeTimestamp, sizeof item->lastChangeTimestamp, "%s", value);
        } else if (item && strcmp(record, "item_nextruntimestamp") == 0) {
            struct tm next = {.tm_isdst = -1};
            const char *end = strptime(value, "%Y-%m-%d %H:%M:%S", &next);
            time_t timestamp = end && !*end ? mktime(&next) : (time_t)-1;
            if (timestamp != (time_t)-1) {
                item->nextRun = timestamp;
                snprintf(item->nextRunTimestamp, sizeof item->nextRunTimestamp, "%s", value);
            }
        } else if (item && strcmp(record, "item_statuschanged") == 0) {
            if (strcmp(value, "0") == 0 || strcmp(value, "1") == 0)
                snprintf(item->statusChanged, sizeof item->statusChanged, "%s", value);
        } else if (item && strcmp(record, "output_retcode") == 0) {
            int code;
            if (almond_parse_int(value, 0, 3, &code))
                item->output.retCode = code;
        } else if (item && strcmp(record, "output_retstring") == 0) {
            replace_plugin_output(item, value);
        }
    }
    free(record);
    fclose(file);
    if (unlink(path) != 0 && errno != ENOENT)
        writeLog("Could not remove the processed plugin update file.", 1, 0);
    if (timeScheduler)
        rescheduleChecks();
    return status < 0 || !item ? -1 : 0;
}

static int replace_command_value(char **destination, const char *value)
{
    char *copy = strdup(value);
    if (!copy)
        return -1;
    free(*destination);
    *destination = copy;
    return 0;
}

static int apply_api_command(const char *verb, char *value)
{
    value = trim(value);
    if (!*value)
        return -1;
    if (strcmp(verb, "hostname") == 0) {
        if (strlen(value) > hostname_size || toggleHostName(value) != 0)
            return -1;
        updateHostName(value);
        return 0;
    }
    if (strcmp(verb, "jsonfilename") == 0 || strcmp(verb, "metricsfilename") == 0)
        return updateFileName(value, strcmp(verb, "metricsfilename") == 0);
    if (strcmp(verb, "execute") == 0 || strcmp(verb, "executeargs") == 0) {
        char *command = NULL;
        if (strcmp(verb, "executeargs") == 0) {
            command = strchr(value, ';');
            if (!command)
                return -1;
            *command++ = '\0';
            command = trim(command);
            if (!*command)
                return -1;
        }
        int id;
        if (!almond_parse_int(trim(value), 0, INT_MAX, &id))
            return -1;
        PluginItem *item = getPluginItem((size_t)id);
        if (!item)
            return -1;
        if (command)
            runPluginCommand(id, command);
        else
            run_plugin(item);
        if (timeScheduler)
            rescheduleChecks();
        return 0;
    }
    if (strcmp(verb, "metricsprefix") == 0) {
        if (strlen(value) > metricsoutputprefix_size)
            return -1;
        memcpy(metricsOutputPrefix, value, strlen(value) + 1);
        return 0;
    }
    if (strcmp(verb, "update") == 0)
        return updateValuesFromUdfFile(value);
    if (strcmp(verb, "scheduler") == 0) {
        if (strcmp(value, "external") != 0 && strcmp(value, "internal") != 0)
            return -1;
        external_scheduler = strcmp(value, "external") == 0;
        return 0;
    }
    if (strcmp(verb, "pushurl") == 0)
        return replace_command_value(&push_url, value);
    return -1;
}

static int checkApiCmds(void)
{
    return almond_drain_commands(apply_api_command);
}

static void initConstants(void)
{
    logmessage = calloc(logmessage_size + 1, 1);
    if (!logmessage) {
        fprintf(stderr, "Could not allocate the startup log message buffer.\n");
        exit(EXIT_FAILURE);
    }
    if (isConstantsEnabled() > 0)
        getConstants();

    logfile = calloc(logfile_size, 1);
    confDir = calloc(confdir_size, 1);
    dataDir = calloc(datadir_size, 1);
    pluginDir = calloc(plugindir_size, 1);
    pluginDeclarationFile = calloc(plugindeclarationfile_size, 1);
    jsonFileName = calloc(jsonfilename_size + 1, 1);
    metricsFileName = calloc(metricsfilename_size + 1, 1);
    inventoryFileName = calloc(inventoryfilename_size + 1, 1);
    gardenerScript = calloc(gardenerscript_size + 1, 1);
    storeDir = calloc(storedir_size, 1);
    logDir = calloc(logdir_size, 1);
    infostr = calloc(infostr_size, 1);
    hostName = calloc(hostname_size + 1, 1);
    fileName = calloc(filename_size, 1);
    metricsOutputPrefix = calloc(metricsoutputprefix_size + 1, 1);
    dataFileName = calloc(datafilename_size, 1);
    backupDirectory = calloc(backupdirectory_size, 1);
    newFileName = calloc(newfilename_size, 1);
    gardenerRetString = calloc(gardenermessage_size, 1);
    pluginCommand = calloc(plugincommand_size, 1);
    pluginReturnString = calloc(pluginmessage_size, 1);
    storeName = calloc(storename_size, 1);
    if (!logfile || !confDir || !dataDir || !pluginDir || !pluginDeclarationFile ||
        !jsonFileName || !metricsFileName || !inventoryFileName || !gardenerScript ||
        !storeDir || !logDir || !infostr || !hostName || !fileName ||
        !metricsOutputPrefix || !dataFileName || !backupDirectory || !newFileName ||
        !gardenerRetString || !pluginCommand || !pluginReturnString || !storeName) {
        fprintf(stderr, "Could not allocate Almond startup buffers.\n");
        exit(EXIT_FAILURE);
    }
    snprintf(jsonFileName, jsonfilename_size + 1, "%s", "monitor_data.json");
    snprintf(metricsFileName, metricsfilename_size + 1, "%s", "monitor.metrics");
    snprintf(inventoryFileName, inventoryfilename_size + 1, "%s", "/opt/almond/data/inventory.json");
    snprintf(gardenerScript, gardenerscript_size + 1, "%s", "/opt/almond/gardener.py");
    snprintf(hostName, hostname_size + 1, "%s", "None");
    snprintf(metricsOutputPrefix, metricsoutputprefix_size + 1, "%s", "almond");
}

int getConstants() {
    struct SizeSetting { const char *name; size_t *value; };
    const struct SizeSetting settings[] = {
        {"CONFDIR_SIZE", &confdir_size},
        {"DATADIR_SIZE", &datadir_size},
        {"PLUGINDECLARATIONFILE_SIZE", &plugindeclarationfile_size},
        {"JSONFILENAME_SIZE", &jsonfilename_size},
        {"METRICSFILENAME_SIZE", &metricsfilename_size},
        {"INVENTORYFILENAME_SIZE", &inventoryfilename_size},
        {"GARDENERSCRIPT_SIZE", &gardenerscript_size},
        {"HOSTNAME_SIZE", &hostname_size},
        {"METRICSOUTPUTPREFIX_SIZE", &metricsoutputprefix_size},
        {"STOREDIR_SIZE", &storedir_size},
        {"LOGDIR_SIZE", &logdir_size},
        {"INFOSTR_SIZE", &infostr_size},
        {"PLUGINDIR_SIZE", &plugindir_size},
        {"FILENAME_SIZE", &filename_size},
        {"LOGMESSAGE_SIZE", &logmessage_size},
        {"LOGFILE_SIZE", &logfile_size},
        {"DATAFILENAME_SIZE", &datafilename_size},
        {"BACKUPDIRECTORY_SIZE", &backupdirectory_size},
        {"NEWFILENAME_SIZE", &newfilename_size},
        {"GARDENERMESSAGE_SIZE", &gardenermessage_size},
        {"PLUGINCOMMAND_SIZE", &plugincommand_size},
        {"PLUGINMESSAGE_SIZE", &pluginmessage_size},
        {"STORENAME_SIZE", &storename_size},
        {"APIMESSAGE_SIZE", &apimessage_size},
        {"SOCKETSERVERMESSAGE_SIZE", &socketservermessage_size},
        {"SOCKETCLIENTMESSAGE_SIZE", &socketclientmessage_size},
        {"PLUGINITEMNAME_SIZE", &pluginitemname_size},
        {"PLUGINITEMDESC_SIZE", &pluginitemdesc_size},
        {"PLUGINITEMCMD_SIZE", &pluginitemcmd_size},
        {"PLUGINOUTPUT_SIZE", &pluginoutput_size},
    };
    const size_t setting_count = sizeof(settings) / sizeof(settings[0]);
    size_t pending[sizeof(settings) / sizeof(settings[0])];
    for (size_t i = 0; i < setting_count; ++i) pending[i] = *settings[i].value;

    FILE *file = fopen(constantsFile, "r");
    if (!file) {
        writeLog("Could not open memory constants file; keeping defaults.", 1, 1);
        return 1;
    }
    writeLog("Reading memory variable constants.", 0, 1);
    char *line = NULL;
    size_t capacity = 0;
    int count = 0;
    for (;;) {
        errno = 0;
        if (getline(&line, &capacity, file) < 0) {
            if (ferror(file) || errno != 0) goto invalid;
            break;
        }
        char *text = line;
        while (isspace((unsigned char)*text)) ++text;
        if (!*text) continue;
        char key[50], extra;
        unsigned long long raw;
        if (++count > MAX_CONSTANTS || sscanf(text, "%49s %llu %c", key, &raw, &extra) != 2 ||
            raw == 0 || raw > INT_MAX - 1ULL || raw > SIZE_MAX - 2ULL) goto invalid;
        bool found = false;
        for (size_t i = 0; i < setting_count; ++i) {
            if (strcmp(key, settings[i].name) == 0) {
                pending[i] = (size_t)raw + 1;
                found = true;
                break;
            }
        }
        if (!found) {
            char warning[160];
            snprintf(warning, sizeof(warning), "Memory constant '%s' is not implemented; ignored.", key);
            writeLog(warning, 1, 1);
        }
    }
    free(line);
    fclose(file);

    /* The logger is already in use during bootstrap. Replace its allocation
     * BEFORE publishing a larger size; leave all settings unchanged on failure. */
    size_t new_log_size = logmessage_size;
    for (size_t i = 0; i < setting_count; ++i) {
        if (settings[i].value == &logmessage_size) new_log_size = pending[i];
    }
    char *new_logmessage = calloc(new_log_size + 1, sizeof(char));
    if (!new_logmessage) {
        writeLog("Could not allocate resized logging buffer; keeping defaults.", 2, 1);
        return -1;
    }
    char *previous_logmessage = logmessage;
    logmessage = new_logmessage;
    for (size_t i = 0; i < setting_count; ++i) *settings[i].value = pending[i];
    free(previous_logmessage);
    writeLog("Memory variable constants loaded.", 0, 1);
    return 0;

invalid:
    free(line);
    fclose(file);
    writeLog("Invalid memory constants file; all default sizes retained.", 2, 1);
    return 1;
}

void constructSocketMessage(const char* action, const char* message) {
	/*int size = strlen(action) + strlen(message);
	size += 11;*/
	int needed = snprintf(NULL, 0, "{ \"%s\":\"%s\" }\n", action, message);
	if (needed <  0) {
		perror("[constructSocketMessage] snprintf");
		writeLog("Could not compute size of socket message.", 2, 0);
		return;
	} 
	socket_message = malloc((size_t)needed + 1);
    	if (socket_message == NULL) {
        	printf("Memory allocation failed.\n");
		writeLog("Memory allocation failed [constructSocketMessage:socket_message]", 2, 0);
        	return;
    	}
	//else
	//	memset(socket_message, '\0', (size_t)size * sizeof(char));
    	int written = snprintf(socket_message, (size_t)needed + 1, "{ \"%s\":\"%s\" }\n", action, message);
	if (written != needed) {
		writeLog("[constructSocketMessage] snprintf mismatch. This should not really ever happen.", 2, 0);
		free(socket_message);
		socket_message = NULL;
	}
}

int directoryExists(const char *checkDir, size_t length) {
        snprintf(infostr, infostr_size, "Checking directory %s", checkDir);
        writeLog(trim(infostr), 0, 1);

        DIR* dir = opendir(checkDir);
        if (dir) {
                closedir(dir);
                return 0;
        }
        else if (ENOENT == errno) {
                return 1;
        }
        else { return 2; }
}

int getIdFromName(char *plugin_name) {
	char* pluginName = NULL;
	int retVal = -1;

	for (int i = 0; i < decCount; i++) {
		pluginName = malloc((size_t)pluginitemname_size * sizeof(char)+1);
		if (pluginName == NULL) {
			fprintf(stderr, "Failed to allocate memory.\n");
			writeLog("Failed to allocate memory [getIdFromName:pluginName]", 2, 0);
			return -1;
		}
		else
			memset(pluginName, '\0', (size_t)pluginitemname_size+1 * sizeof(char));
                strncpy(pluginName, g_plugins[i]->name, pluginitemname_size + 1);
		pluginName[pluginitemname_size] = '\0';
		removeChar(pluginName, '[');
		removeChar(pluginName, ']');
		if (strcmp(trim(plugin_name), pluginName) == 0) {
			retVal = g_plugins[i]->id;
			free(pluginName);
			break;
		}
		free(pluginName);
		pluginName = NULL;
	}
	retVal++;
	return retVal;
}

static char *dispatch_api_command(json_object *request, const char *jwt_user);

static void *apiThread(void *data)
{
    int listener = (int)(intptr_t)data;
    if (almond_api_serve(listener, use_ssl ? ctx : NULL, socketclientmessage_size,
                         VERSION, dispatch_api_command) != 0)
        writeLog("Almond API listener stopped after an error.", LOG_ERROR, 0);

    pthread_mutex_lock(&api_listener_lock);
    close(listener);
    server_fd = -1;
    pthread_mutex_unlock(&api_listener_lock);

    pthread_mutex_lock(&mtx);
    --thread_counter;
    pthread_mutex_unlock(&mtx);
    return NULL;
}

void startApiSocket(void)
{
    almond_api_publish_hostname(hostName);
    almond_api_publish_plugin_count(decCount);
    if (almond_api_listen(server_fd) != 0) {
        writeLog("Could not listen on the Almond API socket.", LOG_ERROR, 0);
        close(server_fd);
        server_fd = -1;
        socket_is_ready = 0;
        return;
    }

    pthread_t thread;
    pthread_mutex_lock(&mtx);
    ++thread_counter;
    int error = almond_thread_create(&thread, NULL, apiThread, (void *)(intptr_t)server_fd);
    if (error != 0)
        --thread_counter;
    pthread_mutex_unlock(&mtx);
    if (error != 0) {
        writeLog("Could not start the Almond API listener.", LOG_ERROR, 0);
        close(server_fd);
        server_fd = -1;
        socket_is_ready = 0;
        return;
    }
    pthread_detach(thread);
    writeLog("Almond API listener started.", LOG_INFO, 0);
}


void setCollectorModule(int mode, char* value) {
        bool setMode = false;
        if (strcmp(value, "enable") == 0) {
                setMode = true;
        }
        switch (mode) {
                case 0:
                        enableCollector = setMode;
                        break;
                case 1:
                        collector_metadata = setMode;
                        break;
                case 2:
                        collector_metrics = setMode;
                        break;
                case 3:
                        collector_server = setMode;
                        break;
                case 4:
                        collector_verbose = setMode;
                        break;
        }
}

void setMaintenanceStatus(int id, char* value) {
	if (!getPluginItem((size_t)id))
		return;
	int maintenance_status_value = 1;
	if (strcmp(value, "true") == 0) {
		maintenance_status_value = 0;
	}
	if (g_plugins[id]->active != maintenance_status_value)
		g_plugins[id]->active = maintenance_status_value;
        snprintf(infostr, infostr_size, "Updating maintenance status to %d for plugin '%s'.", maintenance_status_value, g_plugins[id]->name);
	writeLog(infostr, 1, 0);
}

void setPluginOutput(int newval) {
	logPluginOutput = (newval > 0);
}

static int toggleQuickStart(int on)
{
    if (almond_write_config_value("scheduler.quickStart", on ? "1" : "0") != 0) {
        writeLog("Could not save quick start setting.", 1, 0);
        return -1;
    }
    quick_start = on != 0;
    return 0;
}

static void prepare_socket_message(int id, int aflags)
{
        if (args_set == 0) {
                switch (api_action) {
                        case API_READ:
                                apiReadData(id, aflags);
                                break;
                        case API_MONITOR:
                                apiMonitorItem(id, aflags);
                                break;
                        case API_RUN:
                                apiRunPlugin(id, aflags);
                                break;
                        case API_DRY_RUN:
                                apiDryRun(id);
                                break;
                        case API_EXECUTE_AND_READ:
                                apiRunAndRead(id, aflags);
                                break;
                        case API_GET_METRICS:
                                apiGetMetrics();
                                break;
                        case API_READ_ALL:
                                apiReadAll();
                                break;
                        case API_EXECUTE_GARDENER:
                                executeGardener();
                                constructSocketMessage("execute", "Almond gardener script executed.");
                                break;
                        case API_ENABLE_TIMETUNER:
                                enableTimeTuner = true;
                                writeLog("Time tuner enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Time tuner is now enabled.");
                                break;
                        case API_DISABLE_TIMETUNER:
                                enableTimeTuner = false;
                                writeLog("Time tuner disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Time tuner is now disabled.");
                                break;
                        case API_ENABLE_GARDENER:
                                enableGardener = true;
                                writeLog("Gardener enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Gardener is now enabled.");
                                break;
                        case API_DISABLE_GARDENER:
                                enableGardener = false;
                                writeLog("Gardener disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Gardener is now disabled.");
                                break;
                        case API_ENABLE_CLEARCACHE:
                                enableClearDataCache = true;
                                writeLog("ClearDataCache enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "ClearDataCache is now enabled.");
                                break;
                        case API_DISABLE_CLEARCACHE:
                                enableClearDataCache = false;
                                writeLog("ClearDataCache disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "ClearDataCache is now disabled.");
                                break;
                        case API_ENABLE_QUICKSTART:
                                if (toggleQuickStart(1) != 0) {
                                    constructSocketMessage("return", "Error: Could not save quick start setting.");
                                    break;
                                }
                                writeLog("Quick start enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Quick start is now enabled.");
                                break;
                        case API_DISABLE_QUICKSTART:
                                if (toggleQuickStart(0) != 0) {
                                    constructSocketMessage("return", "Error: Could not save quick start setting.");
                                    break;
                                }
                                writeLog("Quick start disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Quick start is now disabled");
                                break;
                        case API_ENABLE_STANDALONE:
                                standalone = true;
                                writeLog("Standalone mode enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Standalone mode is now enabled");
                                break;
                        case API_DISABLE_STANDALONE:
                                standalone = false;
                                writeLog("Standalone mode disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Standalone mode is now disabled.");
                                break;
                        case API_ENABLE_PUSH:
                                use_push = true;
                                writeLog("Almond push enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Almond push is now enabled.");
                                break;
                        case API_DISABLE_PUSH:
                                use_push = false;
                                writeLog("Almond push disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Almond push is now disabled.");
                                break;
                        case API_ENABLE_METRICS_PUSH:
                                use_metrics_push = true;
                                writeLog("Almond metrics push enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Almond metrics push is now enabled.");
                                break;
                        case API_DISABLE_METRICS_PUSH:
                                use_metrics_push = false;
                                writeLog("Almond metrics push disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Almond metrics push is now disabled.");
                                break;
                        case API_ENABLE_COLLECTOR:
                                enableCollector = true;
                                writeLog("Collector module enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Collector module is now enabled.");
                                break;
                        case API_DISABLE_COLLECTOR:
                                enableCollector = false;
                                writeLog("Collector module disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Collector module is now disabled.");
                                break;
                        case API_SET_PLUGINOUTPUT:
                                writeLog("Log plugin output toggled through API call.", 0, 0);
                                constructSocketMessage("set", "Log plugin output toggled.");
                                break;
                        case API_SET_SAVEONEXIT:
                                writeLog("Save on exit is toggled through API call.", 0, 0);
                                constructSocketMessage("set", "Save on exit output toggled.");
                                break;
                        case API_SET_SLEEP:
                                writeLog("Scheduler sleep toggled through API call.", 1, 0);
                                constructSocketMessage("set", "Scheduler sleep toggled");
                                break;
                        case API_SET_HOSTNAME:
                                writeLog("The virtual hostname of the unit has been changed through API call.", 1, 0);
                                constructSocketMessage("set", "Virtual hostname has been toggled.");
                                break;
                        case API_SET_METRICSPREFIX:
                                writeLog("Metrics prefix is toggled through API call.", 0, 0);
                                constructSocketMessage("set", "Metrics prefix will be changed.");
                                break;
                        case API_SET_JSONFILENAME:
                                writeLog("Json file name is toggled through API call.", 1, 0);
                                constructSocketMessage("set", "Json export file name toggled.");
                                break;
                        case API_SET_METRICSFILENAME:
                                writeLog("Metrics file name is toggled through API call.", 1, 0);
                                constructSocketMessage("set", "Metrics file name toggled.");
                                break;
                        case API_SET_MAINTENANCE_STATUS:
                                writeLog("Maintenance has been toggled through API call.", 1, 0);
                                constructSocketMessage("maintenance", "Maintenance status has been updated.");
                                break;
                        case API_SET_SCHEDULER_TYPE:
                                writeLog("Scheduler type changed through API call.", 1, 0);
                                constructSocketMessage("scheduler", "Scheduler type changed");
                                break;
                        case API_SET_PUSH_URL:
                                writeLog("Push url changed through API call.", 1, 0);
                                constructSocketMessage("pushurl", "Push url changed");
                                break;
                        case API_SET_PUSH_PORT:
                                writeLog("Push port changed through API call.", 1, 0);
                                constructSocketMessage("pushport", "Push port changed");
                                break;
                        case API_SET_PUSH_INTERVAL:
                                writeLog("Push interval changed through API call.", 1, 0);
                                constructSocketMessage("pushinterval", "Push interval changed");
                                break;
                        case API_COLLECTOR_INVALID:
                                writeLog("Collector module changes did not update from API call. Wrong or missing params sent.", 1, 0);
                                constructSocketMessage("collector", "Error: Wrong or invalid parameters");
                                break;
                        case API_COLLECTOR_STATE:
                                writeLog("Collector module enabled or disabled from APU call.", 0, 0);
                                constructSocketMessage("collector", "Collector state has been updated");
                                break;
                        case API_COLLECTOR_METADATA:
                                writeLog("Collector metadata toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "getPluginMetadata:enabled/disabled");
                                break;
                        case API_COLLECTOR_METRICS:
                                writeLog("Collector metrics toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "getPluginMetrics:enabled/disabled");
                                break;
                        case API_COLLECTOR_SYSTEM:
                                writeLog("Collector module 'system info' toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "getSystemData:enabled/disabled");
                                break;
                        case API_COLLECTOR_VERBOSE:
                                writeLog("Collector verbose flag toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "isVerbose:true/false");
                                break;
                        case API_GET_HOSTNAME:
                                apiGetHostName();
                                break;
                        case API_GET_METRICSPREFIX:
                                apiGetVars(2);
                                break;
                        case API_GET_JSONFILENAME:
                                apiGetVars(3);
                                break;
                        case API_GET_METRICSFILENAME:
                                apiGetVars(4);
                                break;
                        case API_GET_SLEEP:
                                apiGetVars(6);
                                break;
                        case API_GET_SAVEONEXIT:
                                apiGetVars(7);
                                break;
                        case API_GET_PLUGINOUTPUT:
                                apiGetVars(8);
                                break;
                        case API_GET_PLUGIN_RELOAD_TS:
                                apiGetVars(10);
                                break;
                        case API_GET_SCHEDULER:
                                apiGetVars(11);
                                break;
                        case API_GET_PUSH_URL:
                                apiGetVars(12);
                                break;
                        case API_GET_PUSH_PORT:
                                apiGetVars(13);
                                break;
                        case API_GET_PUSH_INTERVAL:
                                apiGetVars(14);
                                break;
                        case API_CHECK_PLUGIN_CONFIG:
                                apiCheckPluginConf();
                                break;
                        case API_RELOAD_CONFIG_HARD:
                                apiReloadConfigHard();
                                break;
                        case API_RELOAD_CONFIG_SOFT:
                                apiReloadConfigSoft();
                                break;
                        case API_RELOAD_ALMOND:
                                apiReload();
                                break;
                        case API_ALMOND_PLUGINSTATUS:
                                apiShowPluginStatus();
                                break;
                        case API_GET_INVENTORY:
                                apiGetInventory(2);
                                break;
                        case API_GET_INVENTORY_FULL:
                                apiGetInventory(0);
                                break;
                        case API_GET_INVENTORY_CHANGES:
                                apiGetInventory(1);
                                break;
                        case API_DENIED:
                                constructSocketMessage("return", "Access denied: You need a valid token.");
                                break;
                        case API_ERROR:
                                constructSocketMessage("return", "Error: Could not parse API call parameters.");
                                break;
                        default:
                                //printf("The request did not trigger any action.\n");
                                constructSocketMessage("return", "The request id did not trigger any action.");
                }
        }
        else {
                if (api_action == API_MONITOR) {
                        apiMonitorItem(id, aflags);
                }
                args_set = 0;
        }
}


/*void send_socket_message(int socket, SSL* ssl,  int id, int aflags) {
        //char header[100] = "HTTP/1.1 200 OK\nContent-Type:application/txt\nContent-Length: ";
	const char *fmt = 
		"HTTP/1.1 200 OK\n"
  		"Content-Type:application/txt\n"
  		"Content-Length: %zu\n\n";
	char * send_message = NULL;
	size_t content_length = 0;
	size_t total = 0;
	//char lenbuf[21];

	if (args_set == 0) {
		switch (api_action) {
        		case API_READ:
				apiReadData(id, aflags);
                        	break;
			case API_MONITOR:
                                apiMonitorItem(id, aflags);
                                break;
			case API_RUN:
				apiRunPlugin(id, aflags);
				break;
                	case API_DRY_RUN:
				apiDryRun(id);	
                       	 	break;
                	case API_EXECUTE_AND_READ:
				apiRunAndRead(id, aflags);
                        	break;
			case API_GET_METRICS:
				apiGetMetrics();
				break;
			case API_READ_ALL:
				apiReadAll();
				break;
			case API_EXECUTE_GARDENER:
                                executeGardener();
				constructSocketMessage("execute", "Almond gardener script executed.");
                                break;
                        case API_ENABLE_TIMETUNER:
                                enableTimeTuner = true;
                                writeLog("Time tuner enabled through API call.", 0, 0);
				constructSocketMessage("enable", "Time tuner is now enabled.");
                                break;
                        case API_DISABLE_TIMETUNER:
                                enableTimeTuner = false;
                                writeLog("Time tuner disabled through API call.", 0, 0);
				constructSocketMessage("disable", "Time tuner is now disabled.");
                                break;
                        case API_ENABLE_GARDENER:
                                enableGardener = true;
                                writeLog("Gardener enabled through API call.", 0, 0);
				constructSocketMessage("enable", "Gardener is now enabled.");
                                break;
                        case API_DISABLE_GARDENER:
                                enableGardener = false;
                                writeLog("Gardener disabled through API call.", 0, 0);
				constructSocketMessage("disable", "Gardener is now disabled.");
                                break;
			case API_ENABLE_CLEARCACHE:
                                enableClearDataCache = true;
                                writeLog("ClearDataCache enabled through API call.", 0, 0);
				constructSocketMessage("enable", "ClearDataCache is now enabled.");
                                break;
                        case API_DISABLE_CLEARCACHE:
                                enableClearDataCache = false;
                                writeLog("ClearDataCache disabled through API call.", 0, 0);
				constructSocketMessage("disable", "ClearDataCache is now disabled.");
                                break;
                        case API_ENABLE_QUICKSTART:
                                if (toggleQuickStart(1) != 0) {
                                    constructSocketMessage("return", "Error: Could not save quick start setting.");
                                    break;
                                }
                                writeLog("Quick start enabled through API call.", 0, 0);
				constructSocketMessage("enable", "Quick start is now enabled.");
                                break;
                        case API_DISABLE_QUICKSTART:
                                if (toggleQuickStart(0) != 0) {
                                    constructSocketMessage("return", "Error: Could not save quick start setting.");
                                    break;
                                }
                                writeLog("Quick start disabled through API call.", 0, 0);
				constructSocketMessage("disable", "Quick start is now disabled");
                                break;
                        case API_ENABLE_STANDALONE:
                                standalone = true;
                                writeLog("Standalone mode enabled through API call.", 0, 0);
				constructSocketMessage("enable", "Standalone mode is now enabled");
                                break;
                        case API_DISABLE_STANDALONE:
                                standalone = false;
                                writeLog("Standalone mode disabled through API call.", 0, 0);
				constructSocketMessage("disable", "Standalone mode is now disabled.");
                                break;
                        case API_ENABLE_PUSH:
                                use_push = true;
                                writeLog("Almond push enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Almond push is now enabled.");
                                break;
                        case API_DISABLE_PUSH:
                                use_push = false;
                                writeLog("Almond push disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Almond push is now disabled.");
                                break;
                        case API_ENABLE_METRICS_PUSH:
                                use_metrics_push = true;
                                writeLog("Almond metrics push enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Almond metrics push is now enabled.");
                                break;
                        case API_DISABLE_METRICS_PUSH:
                                use_metrics_push = false;
                                writeLog("Almond metricd push disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Almond metrics push is now disabled.");
                                break;
                        case API_ENABLE_COLLECTOR:
                                enableCollector = true;
                                writeLog("Collector module enabled through API call.", 0, 0);
                                constructSocketMessage("enable", "Collector module is now enabled.");
                                break;
                        case API_DISABLE_COLLECTOR:
                                enableCollector = false;
                                writeLog("Collector module disabled through API call.", 0, 0);
                                constructSocketMessage("disable", "Collector module is now disabled.");
                                break;
			case API_SET_PLUGINOUTPUT:
                                writeLog("Log plugin output toggled through API call.", 0, 0);
				constructSocketMessage("set", "Log plugin output toggled.");
                                break;
			case API_SET_SAVEONEXIT:
                                writeLog("Save on exit is toggled through API call.", 0, 0);
				constructSocketMessage("set", "Save on exit output toggled.");
                                break;
			case API_SET_SLEEP:
				writeLog("Scheduler sleep toggled through API call.", 1, 0);
				constructSocketMessage("set", "Scheduler sleep toggled");
                                break;
			case API_SET_HOSTNAME:
				writeLog("The virtual hostname of the unit has been changed through API call.", 1, 0);
				constructSocketMessage("set", "Virtual hostname has been toggled.");
				break;
			case API_SET_METRICSPREFIX:
				writeLog("Metrics prefix is toggled through API call.", 0, 0);
				constructSocketMessage("set", "Metrics prefix will be changed.");
				break;
			case API_SET_JSONFILENAME:
				writeLog("Json file name is toggled through API call.", 1, 0);
				constructSocketMessage("set", "Json export file name toggled.");
				break;
			case API_SET_METRICSFILENAME:
				writeLog("Metrics file name is toggled through API call.", 1, 0);
				constructSocketMessage("set", "Metrics file name toggled.");
				break;
                        case API_SET_MAINTENANCE_STATUS:
                                writeLog("Maintenance has been toggled through API call.", 1, 0);
                                constructSocketMessage("maintenance", "Maintenance status has been updated.");
                                break;
			case API_SET_SCHEDULER_TYPE:
				writeLog("Scheduler type changed through API call.", 1, 0);
				constructSocketMessage("scheduler", "Scheduler type changed");
				break;
			case API_SET_PUSH_URL:
                                writeLog("Push url changed through API call.", 1, 0);
                                constructSocketMessage("push", "Push url changed");
                                break;
			case API_SET_PUSH_PORT:
                                writeLog("Push port changed through API call.", 1, 0);
                                constructSocketMessage("pushport", "Push port changed");
                                break;
                        case API_SET_PUSH_INTERVAL:
                                writeLog("Push interval changed through API call.", 1, 0);
                                constructSocketMessage("pushinterval", "Push interval changed");
                                break;
                        case API_COLLECTOR_INVALID:
                                writeLog("Collector module changes did not update from API call. Wrong or missing params sent.", 1, 0);
                                constructSocketMessage("collector", "Error: Wrong or invalid parameters");
                                break;
                        case API_COLLECTOR_STATE:
                                writeLog("Collector module enabled or disabled from APU call.", 0, 0);
                                constructSocketMessage("collector", "Collector state has been updated");
                                break;
                        case API_COLLECTOR_METADATA:
                                writeLog("Collector metadata toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "getPluginMetadata:enabled/disabled");
                                break;
                        case API_COLLECTOR_METRICS:
                                writeLog("Collector metrics toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "getPluginMetrics:enabled/disabled");
                                break;
                        case API_COLLECTOR_SYSTEM:
                                writeLog("Collector module 'system info' toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "getSystemData:enabled/disabled");
                                break;
                        case API_COLLECTOR_VERBOSE:
                                writeLog("Collector verbose flag toggled from API call.", 0, 0);
                                constructSocketMessage("collector", "isVerbose:true/false");
                                break;
			case API_GET_HOSTNAME:
				apiGetHostName();
				break;
			case API_GET_METRICSPREFIX:
				apiGetVars(2);
				break;
			case API_GET_JSONFILENAME:
				apiGetVars(3);
				break;
			case API_GET_METRICSFILENAME:
				apiGetVars(4);
				break;
			case API_GET_SLEEP:
				apiGetVars(6);
				break;
			case API_GET_SAVEONEXIT:
				apiGetVars(7);
				break;
			case API_GET_PLUGINOUTPUT:
				apiGetVars(8);
				break;
		        case API_GET_PLUGIN_RELOAD_TS:
				apiGetVars(10);
				break;
			case API_GET_SCHEDULER:
				apiGetVars(11);
				break;
			case API_GET_PUSH_URL:
                                apiGetVars(12);
                                break;
			case API_CHECK_PLUGIN_CONFIG:
				apiCheckPluginConf();
				break;
			case API_RELOAD_CONFIG_HARD:
				apiReloadConfigHard();
				break;
			case API_RELOAD_CONFIG_SOFT:
				apiReloadConfigSoft();
				break;
			case API_RELOAD_ALMOND:
				apiReload();
				break;
			case API_ALMOND_VERSION:
				apiShowVersion();
				break;
			case API_ALMOND_STATUS:
				apiShowStatus(false);
				break;
			case API_ALMOND_METRICS:
                                apiShowStatus(true);
                                break;
			case API_ALMOND_PLUGINSTATUS:
				apiShowPluginStatus();
				break;
			case API_DENIED:
				constructSocketMessage("return", "Access denied: You need a valid token.");
                                break;
                        case API_ERROR:
				constructSocketMessage("return", "Error: Could not parse API call parameters.");
				break;
                	default:
                        	//printf("The request did not trigger any action.\n");
				constructSocketMessage("return", "The request id did not trigger any action.");
		}
        }
	else {
        	if (api_action == API_MONITOR) {
                        apiMonitorItem(id, aflags);
                }
                args_set = 0;
        }
	content_length = (size_t)strlen(socket_message); 
	int hdr_len = snprintf(NULL, 0, fmt, content_length);
	if (hdr_len < 0) {
		writeLog("[send_socket_message] snprintf size calculation failed.", 2, 0);
		return;
	}
	//sprintf(len, "%li", content_length);
	char *header = malloc((size_t)hdr_len +1);
	if (!header) {
		writeLog("[send_socket_message] Out of memory allocating header.", 2, 0);
		return;
	}
	snprintf(header, (size_t)hdr_len + 1, fmt, content_length);
	//content_length += (size_t)strlen(header);
	total = (size_t)hdr_len + content_length;
	send_message = malloc(total +1);
	if (send_message == NULL) {
		perror("Failed to allocate memory for send_message");
		writeLog("Could not allocate memory [send_socket_message:send_message]", 2, 0);
		free(header);
		return;
	}
	memcpy(send_message, header, hdr_len);
	memcpy(send_message + hdr_len, socket_message, content_length);
	send_message[total] = '\0';
	if (use_ssl) {
		if (SSL_write(ssl, send_message, strlen(send_message)) <= 0) {
			writeLog("Could not send ssl message to client", 1, 0);
		}
	}
	else {
        	if (send(socket, send_message, strlen(send_message), 0) < 0) {
                	writeLog("Could not send message to client.", 1, 0);
        	}
	}
	writeLog("Message sent on socket. Closing connection.", 0, 0);
        close(socket);
	free(send_message);
	free(header);
	send_message = NULL;
}*/

struct json_object* getJsonValue(struct json_object *jobj, const char* key) {
        struct json_object *tmp;
        if (json_object_object_get_ex(jobj, key, &tmp)) {
                return tmp;
        }
        return NULL;
}

static void parseClientMessage(json_object *jobj, int arr[], const char *jwt_user) {
        struct json_object *jaction, *jid, *jname,  *jflags;
        struct json_object *jargs, *jvalue, *jmode, *joption;
	struct json_object *jtoken;
    char action[32] = {0};
    char sid[32] = {0};
    char flags[16] = {0};
    char args[1024] = {0};
    char sval[1024] = {0};
    char name[256] = {0};
    char mode[16] = {0};
    char option[256] = {0};
    char token_user[API_AUDIT_USER_SIZE] = {0};
    const char *audit_user = jwt_user;
    int id = -1;
    int aflags = 0;
    api_action = 0;
    args_set = 0;
    jaction = getJsonValue(jobj, "action");
    jid = getJsonValue(jobj, "id");
    jname = getJsonValue(jobj, "name");
    jflags = getJsonValue(jobj, "flags");
    jargs = getJsonValue(jobj, "args");
    jtoken = getJsonValue(jobj, "token");
    jvalue = getJsonValue(jobj, "value");
    jmode = getJsonValue(jobj, "mode");
    joption = getJsonValue(jobj, "option");
    if (!almond_copy_json_field(jaction, action, sizeof action) ||
        !almond_copy_json_field(jid, sid, sizeof sid) ||
        !almond_copy_json_field(jname, name, sizeof name) ||
        !almond_copy_json_field(jflags, flags, sizeof flags) ||
        !almond_copy_json_field(jargs, args, sizeof args) ||
        !almond_copy_json_field(jvalue, sval, sizeof sval) ||
        !almond_copy_json_field(jmode, mode, sizeof mode) ||
        !almond_copy_json_field(joption, option, sizeof option)) {
        api_action = API_ERROR;
        return;
    }
    if (strcmp(trim(flags), "verbose") == 0)
        aflags = 1;
    else if (strcmp(trim(flags), "dry") == 0)
        aflags = API_DRY_RUN;
    else if (strcmp(trim(flags), "all") == 0)
        aflags = 10;
    else if (strcmp(trim(flags), "soft") == 0)
        aflags = API_MONITOR_SOFT;
    else if (strcmp(trim(flags), "hard") == 0)
        aflags = API_MONITOR_HARD;
    if (aflags == API_DRY_RUN && strcmp(trim(action), "run") != 0 &&
        strcmp(action, "execute") != 0) {
        api_action = API_ERROR;
        return;
    }
    bool have_args = jargs != NULL;
	if (!audit_user && authenticate_api_token("/etc/almond/tokens", jtoken,
	                                         token_user, sizeof(token_user))) {
		audit_user = token_user;
	}
	bool bExecute = audit_user != NULL;
        if ((strcmp(trim(action), "read") == 0) || (strcmp(trim(action), "get") == 0)) {
		if (aflags == 10) {
			api_action = API_READ_ALL;
		}
		else {
                	api_action = API_READ;
		}
        }
	else if (strcmp(trim(action), "monitor") == 0) {
        if (aflags == API_MONITOR_HARD && !bExecute)
            api_action = API_DENIED;
        else {
            api_action = API_MONITOR;
            if (jargs && joption && (aflags == API_MONITOR_HARD || aflags == API_MONITOR_SOFT)) {
                if (asprintf(&customMonitorVals, "%s;%s", args, option) < 0) {
                    customMonitorVals = NULL;
                    api_action = API_ERROR;
                    return;
                }
                aflags = aflags == API_MONITOR_HARD ? API_MONITOR_HARD_VALUE : API_MONITOR_SOFT_VALUE;
            }
        }
        }
        else if ((strcmp(trim(action), "execute") == 0)|| (strcmp(trim(action), "run") == 0)) {
		if (bExecute > 0) {
                        if (strcmp(trim(name), "gardener") == 0) {
                                api_action = aflags == API_DRY_RUN ? API_ERROR : API_EXECUTE_GARDENER;
                        }
                        else
                            api_action = aflags == API_DRY_RUN ? API_DRY_RUN : API_RUN;
                }
                else api_action = API_DENIED;
        }
	else if ((strcmp(trim(action), "runread") == 0) || (strcmp(trim(action), "exread") == 0)) {
		if (bExecute != 0)
			api_action = API_EXECUTE_AND_READ;
		else 
			api_action = API_DENIED;
	}
	else if ((strcmp(trim(action), "metrics") == 0) || (strcmp(trim(action), "getm") == 0)) { 
		api_action = API_GET_METRICS;
	}
        else if (strcmp(trim(action), "maintenance") == 0) {
        if (!bExecute) {
            api_action = API_DENIED;
            return;
        }
                if (jid == NULL) {
                	id = getIdFromName(trim(name));
                }
                else {
			if (!almond_parse_int(trim(sid), 1, INT_MAX, &id))
                id = -1;
		}
		if (id <= 0 || id > g_plugin_count) {
			api_action = API_ERROR;
		}
		else {
			if ((strcmp(trim(sval), "true") == 0) || (strcmp(trim(sval), "false") == 0)) {
				setMaintenanceStatus(id - 1, trim(sval));
        			api_action = API_SET_MAINTENANCE_STATUS;
			}
			else {
				api_action = API_ERROR;
			}
		}
        }
        else if (strcmp(trim(action), "collector") == 0) {
                if (bExecute != 0) {
                        if ((strcmp(trim(flags), "enable") == 0) || (strcmp(trim(flags), "disable") == 0)) {
                                if ((strcmp(trim(name), "metadata") == 0) || (strcmp(trim(name), "metrics") == 0) ||
                                    (strcmp(trim(name), "system") == 0) || (strcmp(trim(name), "verbose") == 0)) {
                                        if (strcmp(trim(name), "metadata") == 0) {
                                                setCollectorModule(1, trim(flags));
                                                api_action = API_COLLECTOR_METADATA;
                                        }
                                        else if (strcmp(trim(name), "metrics") == 0) {
                                                setCollectorModule(2, trim(flags));
                                                api_action = API_COLLECTOR_METRICS;
                                        }
                                        else if (strcmp(trim(name), "system") == 0) {
                                                setCollectorModule(3, trim(flags));
                                                api_action = API_COLLECTOR_SYSTEM;
                                        }
                                        else {
                                                setCollectorModule(4, trim(flags));
                                                api_action = API_COLLECTOR_VERBOSE;
                                        }
                                }
                                else {
                                        setCollectorModule(0, trim(flags));
                                        api_action = API_COLLECTOR_STATE;
                                }
                        }
                        else {
                                // No valid flags
                                api_action = API_COLLECTOR_INVALID;
                        }
                }
                else
                        api_action = API_DENIED;
        }
	else if ((strcmp(trim(action), "enable") == 0) || (strcmp(trim(action), "disable") == 0)) {
		printf("Action is enable or disable\n");
 		if (bExecute != 0) {
 			if (strcmp(trim(name), "timetuner") == 0) {
 				if (strcmp(trim(action), "enable") == 0)
 					api_action = API_ENABLE_TIMETUNER;
 				else if (strcmp(trim(action), "disable") == 0)
 					api_action = API_DISABLE_TIMETUNER;
 			}
 			if (strcmp(trim(name), "gardener") == 0) {
 				if (strcmp(trim(action), "enable") == 0)
 					api_action = API_ENABLE_GARDENER;
 				else if (strcmp(trim(action), "disable") == 0)
 					api_action = API_DISABLE_GARDENER;
 			}
                        if (strcmp(trim(name), "cleancache") == 0) {
                                if (strcmp(trim(action), "enable") == 0)
                                        api_action = API_ENABLE_CLEARCACHE;
                                else if (strcmp(trim(action), "disable") == 0)
                                        api_action = API_DISABLE_CLEARCACHE;
                        }
			if (strcmp(trim(name), "quickstart") == 0) {
                                if (strcmp(trim(action), "enable") == 0)
                                        api_action = API_ENABLE_QUICKSTART;
                                else if (strcmp(trim(action), "disable") == 0)
                                        api_action = API_DISABLE_QUICKSTART;
                        }
			if (strcmp(trim(name), "standalone") == 0) {
                                if (strcmp(trim(action), "enable") == 0)
                                        api_action = API_ENABLE_STANDALONE;
                                else if (strcmp(trim(action), "disable") == 0)
                                        api_action = API_DISABLE_STANDALONE;
                        }
                        if (strcmp(trim(name), "push") == 0) {
                                if (strcmp(trim(action), "enable") == 0)
                                        api_action = API_ENABLE_PUSH;
                                else if (strcmp(trim(action), "disable") == 0)
                                        api_action = API_DISABLE_PUSH;
                        }
                        if (strcmp(trim(name), "pushmetrics") == 0) {
                                if (strcmp(trim(action), "enable") == 0)
                                        api_action = API_ENABLE_METRICS_PUSH;
                                else if (strcmp(trim(action), "disable") == 0)
                                        api_action = API_ENABLE_METRICS_PUSH;
                        }
			if (strcmp(trim(name), "collector") == 0) {
				if (strcmp(trim(action), "enable") == 0)
                                        api_action = API_ENABLE_COLLECTOR;
                                else if (strcmp(trim(action), "disable") == 0)
                                        api_action = API_DISABLE_COLLECTOR;
                        }
 		}
		else
			api_action = API_DENIED;
	}
	else if ((strcmp(trim(action), "set") == 0) || (strcmp(trim(action), "setvar") == 0)) {
		if (bExecute != 0) {
			pthread_mutex_lock(&update_mtx);
            const char *key = trim(name);
            const char *value = trim(sval);
            int number;
            api_action = API_ERROR;
            if (strcmp(key, "pluginoutput") == 0 && almond_parse_int(value, 0, 1, &number)) {
                setPluginOutput(number);
                api_action = API_SET_PLUGINOUTPUT;
            } else if (strcmp(key, "saveonexit") == 0 && almond_parse_int(value, 0, 1, &number)) {
                saveOnExit = number != 0;
                api_action = API_SET_SAVEONEXIT;
            } else if (strcmp(key, "sleep") == 0 && almond_parse_int(value, 1000, 60000, &number)) {
                schedulerSleep = number;
                api_action = API_SET_SLEEP;
            } else if (strcmp(key, "pushport") == 0 && almond_parse_int(value, 0, 65535, &number)) {
                push_port = number;
                api_action = API_SET_PUSH_PORT;
            } else if (strcmp(key, "pushinterval") == 0 && almond_parse_int(value, 15, INT_MAX, &number)) {
                push_interval = number;
                api_action = API_SET_PUSH_INTERVAL;
            } else {
                int queued_action = 0;
                if (strcmp(key, "jsonfilename") == 0 && valid_export_filename(value, 0))
                    queued_action = API_SET_JSONFILENAME;
                else if (strcmp(key, "metricsfilename") == 0 && valid_export_filename(value, 1))
                    queued_action = API_SET_METRICSFILENAME;
                else if (strcmp(key, "pushurl") == 0)
                    queued_action = API_SET_PUSH_URL;
                else if (strcmp(key, "hostname") == 0 && strlen(value) <= hostname_size)
                    queued_action = API_SET_HOSTNAME;
                else if (strcmp(key, "metricsprefix") == 0 && strlen(value) <= metricsoutputprefix_size)
                    queued_action = API_SET_METRICSPREFIX;
                else if (strcmp(key, "scheduler") == 0 &&
                         (strcmp(value, "external") == 0 || strcmp(value, "internal") == 0))
                    queued_action = API_SET_SCHEDULER_TYPE;
                if (queued_action) {
                    if (setApiCmdFile(key, value) == 0)
                        api_action = queued_action;
                    else {
                        constructSocketMessage("return", "Error: Could not queue API command.");
                        api_action = 0;
                    }
                }
            }
            pthread_mutex_unlock(&update_mtx);
		}
		else {
			writeLog("API action was denied. Wrong or no token supplied.", 1, 0);
			api_action = API_DENIED;
		}
	}
	else if (strcmp(trim(action), "getvar") == 0) {
                if (strcmp(trim(name), "hostname") == 0) {
                        api_action = API_GET_HOSTNAME;
                }
		else if (strcmp(trim(name), "metricsprefix") == 0) {
			api_action = API_GET_METRICSPREFIX;
		}
		else if (strcmp(trim(name), "jsonfilename") == 0) {
			api_action = API_GET_JSONFILENAME;
		}
		else if (strcmp(trim(name), "metricsfilename") == 0) {
			api_action = API_GET_METRICSFILENAME;
		}
		else if (strcmp(trim(name), "sleep") == 0) {
                        api_action = API_GET_SLEEP;
                }
		else if (strcmp(trim(name), "saveonexit") == 0) {
			api_action = API_GET_SAVEONEXIT;
		}
		else if (strcmp(trim(name), "pluginoutput") == 0) {
			api_action = API_GET_PLUGINOUTPUT;
		}
		else if (strcmp(trim(name), "scheduler") == 0) {
			api_action = API_GET_SCHEDULER;
		}
		else if (strcmp(trim(name), "pushurl") == 0) {
                        api_action = API_GET_PUSH_URL;
                }
		else if (strcmp(trim(name), "pushport") == 0) {
                        api_action = API_GET_PUSH_PORT;
                }
                else if (strcmp(trim(name), "pushinterval") == 0) {
                        api_action = API_GET_PUSH_INTERVAL;
                }
		else {
			api_action = -1;
		}
        }
	else if (strcmp(trim(action), "check") == 0) {
		if (strcmp(trim(name), "pluginconfig") == 0) {
			api_action = API_CHECK_PLUGIN_CONFIG;
		}
		else if (strcmp(trim(name), "pluginconfigts") == 0) {
			api_action = API_GET_PLUGIN_RELOAD_TS;
		}
		else {
			api_action = -1;
		}
	}
	else if (strcmp(trim(action), "reload") == 0) {
		if (bExecute != 0) {
			if (strcmp(trim(name), "almond") == 0) {
				api_action = API_RELOAD_ALMOND;
			}
			else if (strcmp(trim(name), "plugins") == 0) {
				if (strcmp(trim(mode), "hard") == 0) {
					api_action = API_RELOAD_CONFIG_HARD;
				}
				else if (strcmp(trim(mode), "soft") == 0) {
					api_action = API_RELOAD_CONFIG_SOFT;
				}
				else {
					api_action = -1;
				}
			}
			else {
				api_action = -1;
			}
		}
		else
			api_action = API_DENIED;
	}
	else if (strcmp(trim(action), "almond") == 0) {
        api_action = strcmp(trim(name), "plugins") == 0 ? API_ALMOND_PLUGINSTATUS : API_ERROR;
    }
        else {
                api_action = 0;
        }
    if (api_action <= 0)
        return;

    bool targets_plugin = api_action == API_READ || api_action == API_MONITOR ||
        api_action == API_RUN || api_action == API_EXECUTE_AND_READ ||
        api_action == API_DRY_RUN || api_action == API_SET_MAINTENANCE_STATUS;
    if (targets_plugin && api_action != API_SET_MAINTENANCE_STATUS) {
        if (jid && !almond_parse_int(trim(sid), 0, INT_MAX, &id)) {
            api_action = API_ERROR;
            return;
        }
        if ((!jid || id == 0) && jname)
            id = getIdFromName(name);
    }
    int audit_id = targets_plugin && id > 0 && id <= decCount ? id : 0;
    audit_api_request(audit_user, jwt_user != NULL, api_action, audit_id);

    int plugin_index = id > 0 ? id - 1 : -1;
    if (have_args && (api_action == API_RUN || api_action == API_DRY_RUN ||
                      api_action == API_EXECUTE_AND_READ)) {
        api_args = strdup(args);
        if (!api_args) {
            api_action = API_ERROR;
            return;
        }
        args_set = 1;
        runPluginArgs(plugin_index, aflags, api_action);
        if (timeScheduler)
            rescheduleChecks();
    }
    arr[0] = plugin_index;
    arr[1] = aflags;
}

SSL_CTX *create_context() {
    	const SSL_METHOD *method;
    	SSL_CTX *ctx;

   	method = TLS_server_method();

    	ctx = SSL_CTX_new(method);
	if (!ctx) {
        	perror("Unable to create SSL context");
        	ERR_print_errors_fp(stderr);
        	exit(EXIT_FAILURE);
    	}
    	return ctx;
}

void configure_context(SSL_CTX *ctx) {
	/* Set the key and cert */
   	if (SSL_CTX_use_certificate_file(ctx, almondCertificate, SSL_FILETYPE_PEM) <= 0) {
        	ERR_print_errors_fp(stderr);
        	exit(EXIT_FAILURE);
    	}
    	if (SSL_CTX_use_PrivateKey_file(ctx, almondKey, SSL_FILETYPE_PEM) <= 0 ) {
        	ERR_print_errors_fp(stderr);
        	exit(EXIT_FAILURE);
    	}
	/*if (!SSL_CTX_use_certificate_chain_file(ctx, "almonds.crt"))
        	ERR_print_errors_fp(stderr);*/
	SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, NULL);

    	if(!SSL_CTX_check_private_key(ctx)) {
        	fprintf(stderr, "Private key does not match the certificate public key\n");
        	exit(EXIT_FAILURE);
    	}
}

int initSocket () {
        int opt = 1;
        if ((server_fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP)) < 0) {
                perror("Socket failed");
                writeLog("Could not initiate socket.", 2, 0);
                return -1;
        }
	/*int flags = fcntl(server_fd, F_GETFL, 0);
	if (flags == -1) {
    		perror("fcntl F_GETFL failed");
    		writeLog("Failed to get socket flags.", 2, 0);
    		return -1;
	}
	if (fcntl(server_fd, F_SETFL, flags | O_NONBLOCK) == -1) {
    		perror("fcntl F_SETFL failed");
    		writeLog("Failed to set socket to non-blocking.", 2, 0);
    		return -1;
	}*/
        if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt,sizeof(opt))) {
                perror("setsockopt");
                writeLog("Setsockopt failed.", 2, 0);
                return -1;
        }
	bzero((char *)&address, sizeof(address));
	//memset(&address, 0, sizeof(address);
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        if (local_port == ALMOND_API_PORT)
                address.sin_port = htons((uint16_t)ALMOND_API_PORT);
        else
                address.sin_port = htons((uint16_t)local_port);
        if (bind(server_fd, (struct sockaddr*)&address,sizeof(address))< 0) {
                perror("bind failed");
                writeLog("Failed to bind port.", 2, 0);
                return -1;
        }
	if (use_ssl) {
    		OpenSSL_add_all_algorithms();
		SSL_load_error_strings();
        	ctx = create_context();
                configure_context(ctx);
        }
        writeLog("Almond socket initialized.", 0, 0);
        socket_is_ready = 1;
        return socket_is_ready;
}


static char *dispatch_api_command(json_object *request, const char *jwt_user)
{
    struct AlmondApiCommandState state = {0};
    pthread_mutex_lock(&plugin_cycle_mutex);
    pthread_mutex_lock(&mtx);
    while (plugin_workers)
        pthread_cond_wait(&plugin_workers_idle, &mtx);
    pthread_mutex_unlock(&mtx);
    if (!almond_stop_requested()) {
        int params[2] = {-1, 0};
        almond_api_command_state = &state;
        parseClientMessage(request, params, jwt_user);
        if (!state.response)
            prepare_socket_message(params[0], params[1]);
        almond_api_command_state = NULL;
    }
    pthread_mutex_unlock(&plugin_cycle_mutex);
    free(state.arguments);
    free(state.monitor_values);
    return state.response;
}

void closeSocket(void)
{
    pthread_mutex_lock(&api_listener_lock);
    if (server_fd >= 0)
        shutdown(server_fd, SHUT_RDWR);
    pthread_mutex_unlock(&api_listener_lock);
}

void closejsonfile() {
	const char bFolderName[7] = "backup";
	char ch = '/';
	char dot = '.';
        
	snprintf(dataFileName, datafilename_size, "%s%c%s", dataDir, ch, jsonFileName);


	if (!saveOnExit) {
		//printf("\nDEBUG: Save on exit. Remove %s\n", dataFileName);
		remove(dataFileName);
	}
	else {
		char date[13];
		time_t now = time(NULL);
		struct tm *t = localtime(&now);
                strftime(date, sizeof(date), "%Y%m%d%H%M", t);
		snprintf(backupDirectory, backupdirectory_size, "%s%c%s", dataDir, ch, bFolderName);
		if (directoryExists(backupDirectory, 100) != 0) {
			int status = mkdir(trim(backupDirectory), S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
			if (status != 0 && errno != EEXIST) {
				printf("Failed to create backup directory. Errno: %d\n", errno);
				return;
			}
		}
		char bd[backupdirectory_size];
		char jfn[filename_size];
		memset(bd, 0, sizeof(bd));
		memset(jfn, 0, sizeof(jfn));
		strncpy(bd, backupDirectory, backupdirectory_size);
		strncpy(jfn, jsonFileName, filename_size);
		snprintf(newFileName, newfilename_size, "%s%c%s%c%s", bd, ch, jfn, dot, date);
		rename(dataFileName, newFileName);
	}	
}

void safe_free(void** ptr) {
	if (*ptr != NULL) {
		free(*ptr);
		*ptr = NULL;
	}
}

void safe_free_str(char **ptr) {
	if (ptr && *ptr) {
        	free(*ptr);
        	*ptr = NULL;
    	}
}

void free_constants() {
	safe_free_str(&confDir);
	safe_free_str(&dataDir);
	safe_free_str(&storeDir);
	safe_free_str(&logDir);
	safe_free_str(&pluginDeclarationFile);
	safe_free_str(&jsonFileName);
	safe_free_str(&metricsFileName);
	safe_free_str(&inventoryFileName);
	safe_free_str(&gardenerScript);
	safe_free_str(&infostr);
	safe_free_str(&pluginDir);
	safe_free_str(&hostName);
	safe_free_str(&fileName);
	safe_free_str(&metricsOutputPrefix);
	safe_free_str(&logfile);
	safe_free_str(&dataFileName);
	safe_free_str(&backupDirectory);
	safe_free_str(&newFileName);
	safe_free_str(&gardenerRetString);
	safe_free_str(&pluginCommand);
	safe_free_str(&pluginReturnString);
	safe_free_str(&storeName);
	safe_free_str(&push_url);
        safe_free_str(&iam_issuer);
        safe_free_str(&iam_public_key_file);
        jwt_shutdown();
        safe_free_str(&iam_aud);
        safe_free_str(&almondCertificate);
        safe_free_str(&almondKey);
        for (int i = 0; i < iam_roles_count; ++i) free(iam_roles_accepted[i]);
        free(iam_roles_accepted);
        iam_roles_accepted = NULL;
        iam_roles_count = 0;
        for (int i = 0; i < hosts_allowed_count; ++i) {
            free(hosts_allowed[i]);
            hosts_allowed[i] = NULL;
        }
        hosts_allowed_count = 0;
	//safe_free_str(&logmessage);
	writeLog("All constants freed from memory.", 0, 0);
}


void free_all_plugins(void)
{
    destroy_plugins();
}

void free_structures(int numOfS) {
	free_all_plugins();
	/*if (scheduler != NULL) {
		free(scheduler);
	}*/
}

void freemem() {
	confDir = NULL;
	dataDir = NULL;
	storeDir = NULL;
	pluginDir = NULL;
	logDir = NULL;
	pluginDeclarationFile = NULL;
	hostName = NULL;
	fileName = NULL;
	jsonFileName = NULL;
	metricsFileName = NULL;
	inventoryFileName = NULL;
	gardenerScript = NULL;
	infostr = NULL;
	dataFileName = NULL;
	backupDirectory = NULL;
	newFileName = NULL;
	gardenerRetString = NULL;
	pluginCommand = NULL;
	pluginReturnString = NULL;
	storeName = NULL;
        if (update_g_plugins != NULL) {
		for (int i = 0; i < update_declaration_size; i++) {
                	free(update_g_plugins[i].name);
                        free(update_g_plugins[i].description);
                        free(update_g_plugins[i].command);
			update_g_plugins[i].name = NULL;
			update_g_plugins[i].description = NULL;
			update_g_plugins[i].command = NULL;
                }
                free(update_g_plugins);
		update_g_plugins = NULL;
	}
	/*if (update_outputs != NULL) {
		for (int i=0; i < update_output_size; i++) {
			free(update_outputs[i].retString);
			update_outputs[i].retString = NULL;
		}
		free(update_outputs);
	}*/
}

void destroy_mutexes() {
	pthread_mutex_destroy(&mtx);
	pthread_mutex_destroy(&update_mtx);
	destroy_log_mutex();
}

void sig_exit_app() {
	closeSocket();
	shutdown_phase = 1;
        flushLog();
	/* Worker threads are detached; threadIds contains 0/1 status flags,
	 * NOT pthread_t handles. Joining these values was invalid. Give
	 * outstanding workers time to finish before freeing their state. */
	unsigned int active_workers = 0;
	for (int attempt = 0; attempt < 100; ++attempt) {
		/* A worker may hold mtx while running a plugin. Never block
		 * indefinitely while waiting for that mutex on shutdown. */
		if (pthread_mutex_trylock(&mtx) == 0) {
			active_workers = thread_counter;
			pthread_mutex_unlock(&mtx);
		} else {
			active_workers = 1;
		}
		if (active_workers == 0)
			break;
		usleep(100000);
	}
	if (active_workers != 0) {
		fprintf(stderr, "Shutdown: %u worker(s) still running; avoiding unsafe cleanup.\n",
			active_workers);
		/* Ending the process is safer than freeing data still used by
		 * detached workers; the OS reclaims the remaining allocations. */
		_Exit(EXIT_FAILURE);
	}
	heal_free();
	closejsonfile();
	writeLog("Almond says goodbye.", 0, 0);
	/* All counted daemon workers have finished. */
	shutdown_phase = 2;
	closeLog();
        almond_api_free_metadata();
        SSL_CTX_free(ctx);
        ctx = NULL;
        free_structures(decCount);
	if (scheduler) {
		free(scheduler);
		scheduler = NULL;
	}
        //free(outputs);
        jwt_shutdown();
        free_constants();
        //free(threadIds);
        freemem();

	destroy_mutexes();
        fflush(stdout);
        fflush(stderr);
	if (logmessage) {
        	memset(logmessage, 0, strlen(logmessage));  // Optional: zero out content
                free(logmessage);
                logmessage = NULL;
        }
        printf("\nExiting application.\n");
}


int fileExists(const char *checkFile) {
	if (access(checkFile, F_OK) == 0) 
		return 0;
	else
		return 1;
}

int checkPluginFileStat(const char *path, time_t oldMTime, int set)
{
    static struct stat previous;
    static bool seen;
    struct stat current;
    (void)oldMTime;
    if (!path || stat(path, &current) != 0)
        return 0;

    bool changed = !seen || current.st_dev != previous.st_dev ||
                   current.st_ino != previous.st_ino ||
                   current.st_mtim.tv_sec != previous.st_mtim.tv_sec ||
                   current.st_mtim.tv_nsec != previous.st_mtim.tv_nsec ||
                   current.st_size != previous.st_size;
    previous = current;
    seen = true;
    observed_plugin_file_time = current.st_mtime;
    if (set)
        tPluginFile = observed_plugin_file_time;
    return !set && changed;
}


void process_almond_format(ConfVal value) {
	if (strcmp(value.strval, "json") == 0){
		printf ("Export to json\n");
		writeLog("Export to format 'json'.", 0, 1);
		output_type= JSON_OUTPUT;
	}
	else if (strcmp(value.strval, "metrics") == 0) {
		printf ("Export to metrics file\n");
		writeLog("Export to standard metrics.", 0, 1);
		output_type = METRICS_OUTPUT;
	}
	else if (strcmp(value.strval, "jsonmetrics") == 0) {
		printf ("Export both to json and metrics file.\n");
		writeLog("Exporting both to json and to metrics file.", 0, 1);
		output_type = JSON_AND_METRICS_OUTPUT;
	}
	else if (strcmp(value.strval, "prometheus") == 0) {
		printf("Export to prometheus.\n");
		writeLog("Export to prometheus style metrics.", 0, 1);
		output_type = PROMETHEUS_OUTPUT;
	}
	else if (strcmp(value.strval, "jsonprometheus") == 0) {
		printf("Export to both json and Prometheus style metrics.\n");
		writeLog("Exporting to both json and prometheus style metrics.", 0, 1);
		output_type = JSON_AND_PROMETHEUS_OUTPUT;
	}
	else {
		printf("%s is not a valid value.  supported at this moment.\n", value.strval);
		writeLog("Unsupported value in configuration scheduler.format.", 1, 1);
		writeLog("Using standard output (JSON_OUTPUT).", 0, 1);
		output_type = JSON_OUTPUT;
	}
}

void process_conf_dir(ConfVal value) {
	if (confDir == NULL) {
		confDir = malloc((size_t)50 * sizeof(char));
		if (!confDir) {
			writeLog("Failed to allocate memory.", 1, 1);
			return;
		}
	}
	if (confDir != NULL)
        	memset(confDir, '\0', 50 * sizeof(char));
	if (directoryExists(value.strval, 255) == 0) {
        	//strncpy(confDir, value.strval, strlen(value.strval));
		//confDir[strlen(value.strval)] = '\0';
		snprintf(confDir, 50, "%s", value.strval);
        	confDirSet = true;
	}
        else {
        	int status = mkdir(value.strval, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
        	if(status != 0 && errno != EEXIST){
        		printf("Failed to create directory. Errno: %d\n", errno);
        		writeLog("Error creating configuration directory.", 2, 1);
        	}
        	else {
        		//strncpy(confDir, value.strval, strlen(value.strval));
			//confDir[strlen(value.strval)] = '\0';
			snprintf(confDir, 50, "%s", value.strval);
        		confDirSet = true;
        	}
        }
        writeLog("Configuration directory is set.", 0, 1);
}

void process_almond_quickstart(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval >= 1)) {
                writeLog("Almond scheduler have quick start activated.", 0, 1);
                quick_start = true;
        }
} 

void process_init_sleep(ConfVal value) {
	int i = strtol(value.strval, NULL, 0);
	if (i < 2000)
		i = 6000;
	initSleep = i;
	writeLog("Init sleep for scheduler read.", 0, 1);
}

void process_almond_scheduler_type(ConfVal value)
{
    timeScheduler = strcmp(value.strval, "time") == 0;
    writeLog(timeScheduler ? "Almond will use a time scheduler." :
                             "Almond will use classic scheduler.", 0, 1);
}   

void process_almond_sleep(ConfVal value)
{
    int milliseconds;
    if (!almond_parse_int(value.strval, 0, INT_MAX, &milliseconds)) {
        writeLog("Invalid scheduler.sleepMs value.", 1, 1);
        return;
    }
    schedulerSleep = milliseconds < 1000 ? 1000 : milliseconds;
}

static void process_plugin_timeout(ConfVal value)
{
    int seconds;
    if (almond_parse_int(value.strval, 1, INT_MAX, &seconds))
        almond_set_plugin_timeout((unsigned int)seconds);
    else
        writeLog("Invalid scheduler.pluginTimeoutSeconds value.", 1, 1);
}

void process_data_dir(ConfVal value) {
	if (directoryExists(value.strval, 255) == 0) {
		//strncpy(dataDir, value.strval, strlen(value.strval));
		//dataDir[strlen(value.strval)] = '\0';
		snprintf(dataDir, datadir_size, "%s", value.strval);
		dataDirSet = true;
	}
	else {
		int status = mkdir(value.strval, 0755);
		if (status != 0 && errno != EEXIST) {
			printf("Failed to create directory. Errno: %d\n", errno);
			writeLog("Error creating Almond data directory.", 2, 1);
			return;
		}
		else {
			//strncpy(dataDir, value.strval, strlen(value.strval));
			//dataDir[strlen(value.strval)] = '\0';
			snprintf(dataDir, datadir_size, "%s", value.strval);
			dataDirSet = true;
		}
	}
	snprintf(infostr, infostr_size, "Almond data dir is set to %s.", dataDir);
	writeLog(infostr, 0, 1);
}

void process_store_dir(ConfVal value) {
	if (directoryExists(value.strval, 255) == 0) {
		strncpy(storeDir, value.strval, storedir_size);
                storeDirSet = true;
        }
        else {
        	int status = mkdir(value.strval, 0755);
		if (status != 0 && errno != EEXIST) {
                	printf("Failed to create directory. Errno: %d\n", errno);
                        writeLog("Error creating Almond store directory.", 2, 1);
			return;
                }
                else {
                	//strncpy(storeDir, value.strval, strlen(value.strval));
			//storeDir[strlen(value.strval)] = '\0';
			snprintf(storeDir, storedir_size, "%s", value.strval);
                        storeDirSet = true;
                }
	}
	snprintf(infostr, infostr_size, "Almond store dir is set to %s.", storeDir);
        writeLog(infostr, 0, 1);
}

void process_truncate_log(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval >= 1)) {
                writeLog("Almond will truncate it logs..", 0, 1);
                truncateLog = true;
        }       
}      

void process_external_scheduler(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval >= 1)) {
                writeLog("Almond is set to use external scheduler.", 0, 1);
                writeLog("Almond will after initialization only respond to api calls to execute commands.", 1, 1);
                external_scheduler = true;
                writeLog("Almond scheduler is inactivated for running command checks.", 0, 1);
        }       
}

void process_truncate_log_interval(ConfVal value) {
	int i = strtol(value.strval, NULL, 0);
	if (i < 3600) {
		writeLog("Truncate log interval configuration value too low. Minumum value is 3600.", 1, 1);
		writeLog("Truncate log interval value will not be changed.", 0, 1);
	}
	else if (i > 2147483647) {
		writeLog("Truncate log interval configuration value too high. Maximum value is 2147483647.", 1, 1);
		writeLog("Truncate log interval value will not be changed.", 0, 1);
	}
	else {
		truncateLogInterval = i;
		writeLog("Truncate log interval value updated from configuration.", 0, 1);
	}
}

void process_log_to_stdout(ConfVal value)
{
    bool enabled;
    if (!config_parse_bool(value, &enabled)) {
        config_report_error("Invalid scheduler.logToStdout value.");
        return;
    }
    setLogToStdout(enabled);
}   

void process_log_dir(ConfVal value)
{
    const char *directory = value.strval;
    if (!logDir || !directory || !*directory || strlen(directory) >= logdir_size) {
        config_report_error("Invalid or oversized scheduler.logDir value.");
        return;
    }
    if (mkdir(directory, 0755) != 0 && errno != EEXIST) {
        config_report_error("Could not create the configured log directory.");
        return;
    }
    if (openLog(directory) != 0) {
        config_report_error("Could not activate the configured log directory.");
        return;
    }
    memcpy(logDir, directory, strlen(directory) + 1);
    logDirSet = true;
}

void process_log_plugin_output(ConfVal value) {
	if (value.intval == 0) {
        	writeLog("Plugin outputs will not be written in the log file", 0, 1);
	}
        else {
        	writeLog("Plugin outputs will be written to the log file", 0, 1);
        	logPluginOutput = true;
        }
}

void process_store_results(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval > 0)) {
                writeLog("Plugin results will be stored in csv file.", 0, 1);
                pluginResultToFile = true;
        }
        else {
                writeLog("Plugin results is not stored in specific csv file.", 0, 1);
        }
}   

void process_host_name(ConfVal value) {
	/*strncpy(hostName, value.strval, strlen(value.strval));
	hostName[strlen(value.strval)] = '\0';*/
	snprintf(hostName, hostname_size, "%s", value.strval);
	almond_api_publish_hostname(hostName);
	snprintf(infostr, infostr_size, "Scheduler will give this host the virtual name: %s", hostName);
	writeLog(trim(infostr), 0, 1);
}

void process_plugin_directory(ConfVal value) {
	if (directoryExists(value.strval, 255) == 0) {
       		//strncpy(pluginDir, value.strval, strlen(value.strval));
		//pluginDir[strlen(value.strval)-1] = '\0';
		snprintf(pluginDir, plugindir_size, "%s", value.strval);
                pluginDirSet = true;
        }
        else {
        	int status = mkdir(value.strval, 0755);
                if (status != 0 && errno != EEXIST) {
                	printf("Failed to create directory. Errno: %d\n", errno);
                        writeLog("Error creating plugins directory.", 2, 1);
                }
                else {
			//strncpy(pluginDir, value.strval, strlen(value.strval));
			//pluginDir[strlen(value.strval)-1] = '\0';
			snprintf(pluginDir, plugindir_size, "%s", value.strval);
			pluginDirSet = true;
			writeLog("Created new plugin directory. It most likely is empty!", 1, 1);
                }
        }
}

void process_plugin_declaration(ConfVal v) {
	if (access(v.strval, F_OK) == 0){
		/*strncpy(pluginDeclarationFile, v.strval, strlen(v.strval));
		pluginDeclarationFile[strlen(v.strval)] = '\0';*/
		//strlcpy(pluginDeclarationFile, v.strval, sizeof(pluginDeclarationFile);
		snprintf(pluginDeclarationFile, plugindeclarationfile_size, "%s", v.strval);
        }
        else {
        	printf("ERROR: Plugin declaration file does not exist.");
        	writeLog("Plugin declaration file does not exist.", 2, 1);
		config_memalloc_fails++;
		return;
	}
	snprintf(infostr, infostr_size, "Plugin g_plugins file is set to '%s'.", pluginDeclarationFile);
	writeLog(trim(infostr), 0, 1);
}

void process_autodetect_plugins(ConfVal value) {
	 if ((strcmp(value.strval, "true") == 0) || (value.intval > 0)) {
                autoDetectPlugins = true;
        }

}

void process_automemory_optimization(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (strcmp(value.strval, "passive") == 0)) {
                autoMemoryOptimization = true;
                if (strcmp(value.strval, "passive") == 0) {
                        passiveMemoryOptimization = true;
                }
        }
}

void process_enable_gardener(ConfVal value) { 
        if ((strcmp(value.strval, "true") == 0) || (value.intval > 0)) {
                writeLog("Gardener script is enabled.", 0, 1);
                enableGardener = true;
        }       
        else {
                writeLog("Gardener script is not enabled.", 0, 1);
        }
}  

void process_gardener_run_interval(ConfVal value) {
	int i = strtol(value.strval, NULL, 0);
	if (i < 60)
		i = 43200;
	snprintf(infostr, infostr_size, "Gardener run interval is %d seconds.", i);
        writeLog(trim(infostr), 0, 1);
        gardenerInterval = i;
}

void process_clear_data_cache_interval(ConfVal v) {
	int i = strtol(v.strval, NULL, 0);
	if (i < 60)
		i = 300;
	snprintf(infostr, infostr_size, "Clear data cache is %d seconds.", i);
	writeLog(trim(infostr), 0, 1);
	clearDataCacheInterval = i;
}

void process_data_cache_time_frame(ConfVal val) {
	int i = strtol(val.strval, NULL, 0);
	if (i < 180)
		i = 330;
	snprintf(infostr, infostr_size, "Data cache time frame is set to %d seconds.", i);
	writeLog(trim(infostr), 0, 1);
	dataCacheTimeFrame = i;
}

void process_tune_timer(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval > 0)) {
                writeLog("Timer tuner is enabled.", 0, 1);
                enableTimeTuner = true;
        }
        else {
                writeLog("Timer tuner is not enabled.", 0, 1);
        }
}   
 
void process_tune_cycle(ConfVal val) {
	int i = strtol(val.strval, NULL, 15);
	snprintf(infostr, infostr_size, "Time tuner cycle is set to %d.", i);
	writeLog(trim(infostr), 0, 1);
	timeTunerCycle = i;
}

void process_tune_master(ConfVal value) {
	int i = strtol(value.strval, NULL, 1);
	snprintf(infostr, infostr_size, "Time tuner cycle is set to %d.", i);
	writeLog(trim(infostr), 0, 1);
	timeTunerMaster = i;
}

void process_run_gardener_at_start(ConfVal v) {
        if ((strcmp(v.strval, "true") == 0) || (v.intval > 0)) { 
                writeLog("Gardener will run during startup.", 0, 1);
                runGardenerAtStart = true;
        }       
} 

void process_gardener_script(ConfVal value) {
	if (access(value.strval, F_OK) == 0){
		strncpy(gardenerScript, value.strval, gardenerscript_size);
		//gardenerScript[strlen(value.strval)] = '\0';
		gardenerScript[gardenerscript_size] = '\0';
	}
	else {
		enableGardener = false;
		writeLog("Gardener script file could not be found", 1, 1);
		writeLog("Gardener is disabled.", 2, 1);
	}
}

void process_enable_clear_data_cache(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval > 0)) {
                writeLog("Clear data cache is enabled.", 0, 1);
                enableClearDataCache = true;
        }
        else {
                writeLog("Clear data cache is not enabled.", 0, 1);
        }
}

void process_metrics_output_prefix(ConfVal value) {
	if ((int)strlen(value.strval) <= 30) {
		//size_t len = strlen(value.strval);
		//strncpy(metricsOutputPrefix, value.strval, len);
		//metricsOutputPrefix[len] = '\0';
		snprintf(metricsOutputPrefix, 31, "%s", value.strval);
		snprintf(infostr, infostr_size, "Metrics output prefix is set to '%s'", metricsOutputPrefix);
		writeLog(trim(infostr), 0, 1);
	}
	else {
		writeLog("Could not change metricsOutputPrefix. Prefix too long.", 1, 1);
	}
}

void process_save_on_exit(ConfVal value) {
        if ((strcmp(value.strval, "true") == 0) || (value.intval > 0)) {
                writeLog("Data file will be saved in data directory after shutdown.", 0, 1);    
                saveOnExit = true;
        }
        else {  
                writeLog("Json data will be deleted on shutdown.", 0, 1);
        }
}   

int getConfigurationValues(void)
{
    static bool loaded = false;
    int result = read_almond_config("/etc/almond/almond.conf", config_entries,
                                  sizeof config_entries / sizeof config_entries[0], loaded);
    if (result != 0)
        return result;

    if (!loaded)
        jwt_initialize();
    loaded = true;
    updateInterval = 60;
    return 0;
}

/*int dep_getConfigurationValues() {
	char* file_name = NULL;
	char* line = NULL;
	size_t len = 0;
	ssize_t read;
	FILE *fp = NULL;
	int index = 0;
	file_name = "/etc/almond/almond.conf";
        fp = fopen(file_name, "r");
	char confName[MAX_STRING_SIZE] = "";
        char confValue[MAX_STRING_SIZE] = "";

	if (fp == NULL)
   	{
      		perror("Error while opening the file.\n");
		writeLog("Error opening configuration file", 2, 1);
      		exit(EXIT_FAILURE);
   	}

	while ((read = getline(&line, &len, fp)) != -1) {
	   char * token = strtok(line, "=");
	   while (token != NULL)
	   {
		   if (index == 0)
		   {
			   strncpy(confName, token, sizeof(confName));
		   }
		   else
		   {
			   strncpy(confValue, token, sizeof(confValue));
		   }
		   token = strtok(NULL, "=");
		   index++;
		   if (index == 2) index = 0;
           }
	   if (strcmp(confName, "almond.api") == 0) {
		   int i = strtol(trim(confValue), NULL, 0);
		   if (i >= 1) {
			   local_api = 1;
		   }
	   }
	   if (strcmp(confName, "almond.standalone") == 0) {
		   int i = strtol(trim(confValue), NULL, 0);
		   if (i >= 1) {
			   writeLog("Almond will run standalone. No monitor data will be sent to HowRU.", 0, 1);
			   standalone = 1;
		   }
	   }
           if (strcmp(confName, "almond.port") == 0) {
		   int i = strtol(trim(confValue), NULL, 0);
		   if (i >= 1) {
			   local_port = i;
		   }
		   else local_port = ALMOND_API_PORT;
		   if (local_api > 0) {
			   writeLog("Almond will enable local api.", 0, 1);
		   }
	   }
	   if (strcmp(confName, "scheduler.confDir") == 0) {
		   confDir = malloc((size_t)50 * sizeof(char));
		   if (confDir != NULL)
		   	   memset(confDir, '\0', 50 * sizeof(char));
		   if (directoryExists(confValue, 255) == 0) {
			   strncpy(confDir,trim(confValue), strlen(confValue));
			   snprintf(confDir, 
			   confDirSet = true;
		   }
		   else {
			   int status = mkdir(trim(confValue), S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
			   if(status != 0 && errno != EEXIST){
                               printf("Failed to create directory. Errno: %d\n", errno);
			       writeLog("Error creating configuration directory.", 2, 1);
                           }
			   else{
			       strncpy(confDir, trim(confValue), strlen(confValue));
			       confDirSet = true;
			   }
		  }
		  writeLog("Configuration directory is set.", 0, 1);
	   }
	   if (strcmp(confName, "scheduler.quickStart") == 0) {
                   int i = strtol(trim(confValue), NULL, 0);
                   if (i >= 1) {
                           writeLog("Almond scheduler have quick start activated.", 0, 1);
                           quick_start = 1;
                   }
           }
	   if ((strcmp(confName, "scheduler.useTLS") == 0) || (strcmp(confName, "almond.useSSL") == 0)) {
		   int i = strtol(trim(confValue), NULL, 0);
		   if (i >= 1) {
			   writeLog("Almond scheduler use TLS encryption.", 0, 1);
			   use_ssl = 1;
		   }
	   }
	   if ((strcmp(confName, "scheduler.certificate") == 0) || (strcmp(confName, "almond.certificate") == 0)) {
                   almondCertificate = malloc((size_t)strlen(confValue)+1);
                   if (almondCertificate == NULL) {
                           fprintf(stderr, "Failed to allocate memory [almondCertificate].\n");
                           writeLog("Failed to allocate memory [almondCertificate]", 2, 1);
                           return 2;
                   }
                   strncpy(almondCertificate, trim(confValue), strlen(confValue));
                   if (use_ssl > 0) {
                        writeLog("Certificate for Almond is not provided. Almond API will not run with TLS encryption.", 1, 1);
                        use_ssl = 0;
                   }
           }
           if ((strcmp(confName, "scheduler.key") == 0) || (strcmp(confName, "almond.key") == 0)) {
                   almondKey = malloc((size_t)strlen(confValue)+1);
                   if (almondKey == NULL) {
                           fprintf(stderr, "Failed to allocate memory [almondSSLKey].\n");
                           writeLog("Failed to allocate memory [almondSSLKey]", 2, 1);
                           return 2;
                   }
                   strcpy(almondKey, trim(confValue));
                   if (use_ssl > 0) {
                        writeLog("No SSL key for Almond certificate provided. Almond API will not run with SSL encryption.", 1, 1);
                        use_ssl = 0;
                   }
           }
	   if (strcmp(confName, "scheduler.format") == 0) {
           	if (strcmp(trim(confValue), "json") == 0){
			printf ("Export to json\n");
		      	output_type= JSON_OUTPUT;
	      	}
	      	else if (strcmp(trim(confValue), "metrics") == 0) {
			printf ("Export to metrics file\n");
		      	output_type = METRICS_OUTPUT;
	      	}
	      	else if (strcmp(trim(confValue), "jsonmetrics") == 0) {
			printf ("Export both to json and metrics file.\n");
		      	writeLog("Exporting both to json and to metrics file.", 0, 1);
		      	output_type = JSON_AND_METRICS_OUTPUT;
	      	}
	      	else if (strcmp(trim(confValue), "prometheus") == 0) {
			printf("Export to prometheus.\n");
		      	writeLog("Export to prometheus style metrics.", 0, 1);
		      	output_type = PROMETHEUS_OUTPUT;
	      	}
	      	else if (strcmp(trim(confValue), "jsonprometheus") == 0) {
                      	printf("Export to both json and Prometheus style metrics.\n");
                      	writeLog("Exporting to both json and prometheus style metrics.", 0, 1);
                      	output_type = JSON_AND_PROMETHEUS_OUTPUT;
              	}
	      	else {
		      	printf("%s is not a valid value.  supported at this moment.\n", confValue);
		      	writeLog("Unsupported value in configuration scheduler.format.", 1, 1);
		      	writeLog("Using standard output (JSON_OUTPUT).", 0, 1);
		      	output_type = JSON_OUTPUT;
	   	}
	   }
	   if (strcmp(confName, "scheduler.initSleepMs") == 0) {
              int i = strtol(trim(confValue), NULL, 0);
	      if (i < 5000)
		      i = 7000;
	      initSleep = i;
	      writeLog("Init sleep for scheduler read.", 0, 1);
	   }
	   if (strcmp(confName, "scheduler.type") == 0) {
		   if (strcmp(trim(confValue), "time") == 0){
			   timeScheduler = 1;
			   writeLog("Almond will use a time scheduler.", 0, 1);
		   }
		   else {
			   writeLog("Almond will useclassic scheduler.", 0, 1);
		   }
	   }
	   if (strcmp(confName, "scheduler.sleepMs") == 0) {
		   int i = strtol(trim(confValue), NULL, 0);
		   if (i < 2000)
			   i = 2000;
                   snprintf(infostr, infostr_size, "Scheduler sleep time is %d ms.", i);
		   writeLog(trim(infostr), 0, 1);
		   schedulerSleep = i;
	   }
	   if (strcmp(confName, "scheduler.dataDir") == 0) {
		   if (directoryExists(confValue, 255) == 0) {
			   strncpy(dataDir, trim(confValue), strlen(confValue));
			   dataDirSet = true;
		   }
		   else {
			   int status = mkdir(trim(confValue), 0755);
			   if (status != 0 && errno != EEXIST) {
				   printf("Failed to create directory. Errno: %d\n", errno);
				   writeLog("Error creating HowRU dataDir.", 2, 1);
			   }
			   else {
				   strncpy(dataDir, trim(confValue), strlen(confValue));
				   dataDirSet = true;
			   }
		   }
	   }
	   if (strcmp(confName, "scheduler.storeDir") == 0) {
                   if (directoryExists(confValue, 255) == 0) {
			   strncpy(storeDir, trim(confValue), storedir_size);
                           storeDirSet = true;
                   }
                   else {
                           int status = mkdir(trim(confValue), 0755);
                           if (status != 0 && errno != EEXIST) {
                                   printf("Failed to create directory. Errno: %d\n", errno);
                                   writeLog("Error creating HowRU storeDir.", 2, 1);
                           }
                           else {
                                   strncpy(storeDir, trim(confValue), strlen(confValue));
                                   storeDirSet = true;
                           }
                   }
           }
	   if (strcmp(confName, "scheduler.logToStdout") == 0) {
 		   printf("Found logToStdout\n");
 		   dockerLog = atoi(confValue);
 	   }
	   if (strcmp(confName, "scheduler.logDir") == 0) {
		   if (directoryExists(confValue, 255) == 0) {
			   strncpy(logDir, trim(confValue), strlen(confValue));
			   logDirSet = true;
		   }
		   else {
			   int status = mkdir(trim(confValue), 0755);
			   if (status != 0 && errno != EEXIST) {
				   printf("Failed to create directory. Errno: %d\n", errno);
				   writeLog("Error creating log directory.", 2, 1);
			   }
			   else {
				   strncpy(logDir, trim(confValue), strlen(confValue));
				   logDirSet = true;
			   }
		   }
		   if (strcmp(confValue, "/var/log/almond") != 0) {
			   char ch =  '/';
			   FILE *logFile;
			   strcpy(fileName, logDir);
        		   strncat(fileName, &ch, 1);
                           strcat(fileName, "almond.log");
			   writeLog("Closing logfile...", 0, 1);
			   fclose(fptr);
			   fptr = NULL;
			   sleep(0.2);
                           logFile = fopen("/var/log/almond/almond.log", "r");
			   fptr = fopen(fileName, "a");
			   if (fptr == NULL) {
				   fclose(logFile);
				   logFile = NULL;
				   fptr = fopen("/var/log/almond/almond.log", "a");
				   writeLog("Could not create new logfile.", 1, 1);
				   writeLog("Reopened logfile '/var/log/almond/almond.log'.", 0, 1);
				   strcpy(logfile, "/var/log/almond/almond.log");
			   }
			   else {
				   while ( (ch = fgetc(logFile)) != EOF)
					   fputc(ch, fptr);
				   fclose(logFile);
				   logFile = NULL;
				   writeLog("Created new logfile.", 0, 1);
				   strcpy(logfile, fileName);
			   }
		   }
		   else {
			   strcpy(logfile, "/var/log/almond/almond.log");
		   }

	   }
	   if (strcmp(confName, "scheduler.logPluginOutput") == 0) {
	   	if (atoi(confValue) == 0) {
			writeLog("Plugin outputs will not be written in the log file", 0, 1);
		}
		else {
			writeLog("Plugin outputs will be written to the log file", 0, 1);
			logPluginOutput = 1;
		}
	   }
           if (strcmp(confName, "scheduler.storeResults") == 0) {
		   if (atoi(confValue) == 0) {
			   writeLog("Plugin results is not stored in specific csv file.", 0, 1);
		   }
		   else {
			   writeLog("Plugin results will be stored in csv file.", 0, 1);
			   pluginResultToFile = 1;
		   }
	   }
	   if (strcmp(confName, "scheduler.hostName") == 0) {
		  strncpy(hostName, trim(confValue), strlen(confValue));
		  snprintf(infostr, infostr_size, "Scheduler will name this host: %s", hostName);
		  writeLog(trim(infostr), 0, 1);
	   }
	   if (strcmp(confName, "plugins.directory") == 0) {
		   if (directoryExists(confValue, 255) == 0) {
			   strcpy(pluginDir, trim(confValue));
			   pluginDirSet = true;
		   }
		   else {
			   int status = mkdir(trim(confValue), 0755);
			   if (status != 0 && errno != EEXIST) {
				   printf("Failed to create directory. Errno: %d\n", errno);
				   writeLog("Error creating plugins directory.", 2, 1);
			   }
			   else {
				   strncpy(pluginDir, trim(confValue), strlen(confValue));
				   pluginDirSet = true;
			   }
		   }
	   }
	   if (strcmp(confName, "plugins.declaration") == 0) {
		   if (access(trim(confValue), F_OK) == 0){
			   strncpy(pluginDeclarationFile, trim(confValue), strlen(confValue));
		   }
		   else {
			   printf("ERROR: Plugin declaration file does not exist.");
			   writeLog("Plugin declaration file does not exist.", 2, 1);
			   return 1;
		   }
	   }
	   if (strcmp(confName, "scheduler.enableGardener") == 0) {
		   if (atoi(confValue) == 0) {
                           writeLog("Metrics gardener is not enabled.", 0, 1);
                   }
                   else {
                           writeLog("Metrics gardener is enabled.", 0, 1);
                           enableGardener = 1;
                   }
           }
	   if (strcmp(confName, "scheduler.runGardenerAtStart") == 0) {
                   if (atoi(confValue) > 0) {
                           writeLog("Gardener will run during startup.", 0, 1);
                           runGardenerAtStart = 1;
                   }
           }
	   if (strcmp(confName, "scheduler.gardenerScript") == 0) {
                   if (access(trim(confValue), F_OK) == 0){
                        strncpy(gardenerScript, trim(confValue), strlen(confValue));
                   }
                   else {
                        enableGardener = 0;
                        writeLog("Gardener script file could not be found", 1, 1);
                        writeLog("Metrics gardener is disabled.", 2, 1);
                   }
           }
	   if (strcmp(confName, "scheduler.enableClearDataCache") == 0) {
                   if (atoi(confValue) == 0) {
                           writeLog("Clear data cache is not enabled.", 0, 1);
                   }
                   else {
                           writeLog("Clear data cache is enabled.", 0, 1);
                           enableClearDataCache = 1;
                   }
           }
	   if (strcmp(confName, "scheduler.gardenerRunInterval") == 0) {
                   int i = strtol(trim(confValue), NULL, 0);
                   if (i < 60)
                           i = 43200;
                   snprintf(infostr, infostr_size, "Gardener run interval is %d seconds.", i);
                   writeLog(trim(infostr), 0, 1);
                   gardenerInterval = i;
           }
	   if (strcmp(confName, "scheduler.clearDataCacheInterval") == 0) {
                   int i = strtol(trim(confValue), NULL, 0);
                   if (i < 60)
                           i = 300;
                   snprintf(infostr, infostr_size, "Clear data cache is %d seconds.", i);
                   writeLog(trim(infostr), 0, 1);
                   clearDataCacheInterval = i;
           }
  	   if (strcmp(confName, "scheduler.dataCacheTimeFrame") == 0) {
                   int i = strtol(trim(confValue), NULL, 0);
                   if (i < 180)
                           i = 330;
                   snprintf(infostr, infostr_size, "Data cache time frame is set to %d seconds.", i);
                   writeLog(trim(infostr), 0, 1);
                   dataCacheTimeFrame = i;
           }
	   if (strcmp(confName, "scheduler.tuneTimer") == 0) {
		   if (atoi(confValue) == 0) {
			   writeLog("Timer tuner is not enabled.", 0, 1);
		   }
		   else {
			   writeLog("Timer tuner is enabled.", 0, 1);
			   enableTimeTuner = 1;
		   }
	   }
	   if (strcmp(confName, "scheduler.tunerCycle") == 0) {
		   int i = strtol(trim(confValue), NULL, 15);
                   snprintf(infostr, infostr_size, "Time tuner cycle is set to %d.", i);
		   writeLog(trim(infostr), 0, 1);
		   timeTunerCycle = i;
	   }
           if (strcmp(confName, "scheduler.tuneMaster") == 0) {
                   int i = strtol(trim(confValue), NULL, 1);
                   snprintf(infostr, infostr_size, "Time tuner cycle is set to %d.", i);
                   writeLog(trim(infostr), 0, 1);
                   timeTunerMaster = i;
           } 
	   if (strcmp(confName, "data.jsonFile") == 0) {
		   strncpy(jsonFileName, trim(confValue), strlen(confValue));
		   jsonFileName[strlen(confValue)] = '\0';
		   snprintf(infostr, infostr_size, "Json data will be collected in file: %s.", jsonFileName);
		   writeLog(trim(infostr), 0, 1);
	   }
	   if (strcmp(confName, "data.metricsFile") == 0) {
		strncpy(metricsFileName, trim(confValue), strlen(confValue));
		snprintf(infostr, infostr_size, "Metrics will be collected in file: %s", metricsFileName);
		writeLog(trim(infostr), 0, 1);
	   }
	   if (strcmp(confName, "data.metricsOutputPrefix") == 0) {
                   if ((int)strlen(confValue) <= 30) {
                        strncpy(metricsOutputPrefix, trim(confValue), strlen(confValue));
                        snprintf(infostr, infostr_size, "Metrics output prefix is set to '%s'", metricsOutputPrefix);
                        writeLog(trim(infostr), 0, 1);
                   }
                   else {
                        writeLog("Could not change metricsOutputPrefix. Prefix too long.", 1, 1);
                   }
           }
	   if (strcmp(confName, "data.saveOnExit") == 0) {
		if (atoi(confValue) == 0) {
			writeLog("Json data will be deleted on shutdown.", 0, 1);
		}
		else {
			writeLog("Data file will be saved in data directory after shutdown.", 0, 1);
			saveOnExit = 1;
		}
	   }
 	}

	updateInterval = 60;

   	fclose(fp);
	fp = NULL;
   	if (line){
        	free(line);
		line = NULL;
	}
   	return 0;
}*/

int truncateLogs(void)
{
    char *previous = rotateLog();
    if (!previous)
        return -1;

    char *compressed = NULL;
    int result = -1;
    if (asprintf(&compressed, "%s.tar.gz", previous) >= 0) {
        if (compress_log(previous, compressed) == 0) {
            result = 0;
            if (unlink(previous) != 0)
                writeLog("Could not remove the uncompressed log archive.", LOG_WARNING, 0);
        } else {
            unlink(compressed);
        }
        free(compressed);
    }
    if (result != 0)
        writeLog("Log compression failed. The uncompressed archive was retained.", LOG_WARNING, 0);
    free(previous);
    return result;
}

int check_file_truncation() {
	struct stat filestat;
	time_t current_time, diff_seconds;

	if (statLog(&filestat) != 0) {
		writeLog("Failed to get filestat from logfile. This will make truncation impossible", 1, 1);
		return 0;
	}
	current_time = time(NULL);
	#ifdef HAS_BIRTHTIME
		diff_seconds = current_time - filestat.st_birthtime;
	#else
		diff_seconds = current_time - filestat.st_mtime;
		writeLog("Could not get birthtime from file. Truncation will be omitted.", 1, 1);
	#endif
	if (diff_seconds > truncateLogInterval) {
		printf("Will start truncating the Almond log.");
		writeLog("It is time to truncate the Almond log.", 0, 1);
		sleep(1);
		truncateLogs();
	}
	return diff_seconds;
}

void apiReadAll() {
        //char ch = '/';

        /*strcpy(fileName, dataDir);
        strncat(fileName, &ch, 1);
        strcat(fileName, jsonFileName);*/
        int written = snprintf(fileName, filename_size, "%s/%s", dataDir, jsonFileName);
        if (written < 0) {
                writeLog("Could not read from jsonfile. Encoding error getting file name.", 1, 0);
        }
        else if ((size_t)written >= filename_size) {
                writeLog("Could not get jsonfile. Name is too long.", 1, 0);
        }
        else
                apiReadFile(fileName, 0);
}

static const char *plugin_status_name_json_minimal(int status_code) {
	switch (status_code) {
		case 0: return "OK";
		case 1: return "WARNING";
		case 2: return "CRITICAL";
		default: return "UNKNOWN";
	}
}

static void add_plugin_status_metadata_json_minimal(struct json_object *object,
													const PluginItem *item) {
	struct json_object *history = json_object_new_array();
	for (size_t i = 0; i < item->historyCount; ++i) {
		struct json_object *entry = json_object_new_object();
		json_object_object_add(entry, "state",
							   json_object_new_string(plugin_status_name_json_minimal(
								   item->history[i].statusCode)));
		json_object_object_add(entry, "timestamp",
							   json_object_new_string(item->history[i].timestamp));
		json_object_array_add(history, entry);
	}
	json_object_object_add(object, "previousStatus",
						   json_object_new_string(plugin_status_name_json_minimal(
							   item->output.prevRetCode)));
	json_object_object_add(object, "statusChanged",
						   json_object_new_boolean(item->statusChanged[0] == '1'));
	json_object_object_add(object, "statusChangedAt",
						   json_object_new_string(item->statusChangedAt));
	json_object_object_add(object, "statusDuration",
						   json_object_new_int64(item->statusDuration));
	json_object_object_add(object, "history", history);
}

void collectJsonData(int decLen){
    char *pluginName = NULL;
    char plts[32];
    FILE *tf = NULL;
    int tmpfd = -1;
    char tmpname[1024];
    char targetname[1024];
    clock_t t;

    if (fileName == NULL || dataDir == NULL) {
        printf("Variables in collectJsonData is empty.\n");
        return;
    }

    pthread_mutex_lock(&update_mtx);

    /* build target path */
    int written = snprintf(targetname, sizeof(targetname), "%s/%s", dataDir, jsonFileName);
    if (written < 0) {
        writeLog("Could not write to json file", 2, 0);
        pthread_mutex_unlock(&update_mtx);
        return;
    }
    if ((size_t)written >= sizeof(targetname)) {
        writeLog("Json file name truncated. Name is too long.", 1, 0);
        pthread_mutex_unlock(&update_mtx);
        return;
    }

    /* build temp template in same directory; mkstemp requires XXXXXX */
    written = snprintf(tmpname, sizeof(tmpname), "%s/.%s.tmpXXXXXX", dataDir, jsonFileName);
    if (written < 0 || (size_t)written >= sizeof(tmpname)) {
        writeLog("Temp file name truncated. Name is too long.", 1, 0);
        pthread_mutex_unlock(&update_mtx);
        return;
    }

    /* create temp file securely */
    tmpfd = mkstemp(tmpname);
    if (tmpfd == -1) {
        writeLog("Failed to create temp file for JSON output", 2, 0);
        pthread_mutex_unlock(&update_mtx);
        return;
    }

    /* optionally set desired permissions (e.g., 0644) */
    if (fchmod(tmpfd, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == -1) {
        /* non-fatal, but log */
        writeLog("Warning: fchmod on temp file failed", 1, 0);
    }

    /* get FILE* for convenience */
    tf = fdopen(tmpfd, "w");
    if (tf == NULL) {
        writeLog("fdopen failed for temp file", 2, 0);
        close(tmpfd);
        unlink(tmpname);
        pthread_mutex_unlock(&update_mtx);
        return;
    }

    /* write JSON to temp file (same content as before) */
    snprintf(infostr, infostr_size, "Collecting data to temp file: %s", tmpname);
    writeLog(trim(infostr), 0, 0);

    t = clock();
    // Create JSON objects using json-c
    struct json_object *root = json_object_new_object();
    struct json_object *host_obj = json_object_new_object();
    struct json_object *monitoring_array = json_object_new_array();
    // Host object
    json_object_object_add(host_obj, "name", safe_json_string(hostName));
    sprintf(plts, "%ld", tPluginFile);
    json_object_object_add(host_obj, "pluginfileupdatetime", safe_json_string(plts));
    if (enableCollector) {
        struct json_object *info = get_system_info(collector_verbose);
        if (info) {
                json_object_object_add(host_obj, "system", info);
        }
    }
    json_object_object_add(root, "host", host_obj);
    json_object_object_add(root, "monitoring", monitoring_array);

    // Monitoring array
    for (int i = 0; i < decLen; i++) {
        struct json_object *plugin_obj = json_object_new_object();

        pluginName = strdup(g_plugins[i]->name);
        if (pluginName == NULL) {
            fprintf(stderr, "Memory allocation failed.\n");
            writeLog("Failed to allocate memory [collectJsonData:pluginName]", 2, 0);
            // Cleanup
            json_object_put(root); // This frees all nested objects
            fclose(tf);
            unlink(tmpname);
            pthread_mutex_unlock(&update_mtx);
            return;
        }
        removeChar(pluginName, '[');
        removeChar(pluginName, ']');

        json_object_object_add(plugin_obj, "name", safe_json_string(pluginName));;
        free(pluginName);
        pluginName = NULL;

        json_object_object_add(plugin_obj, "pluginName", safe_json_string(g_plugins[i]->description));

        const char *status_str;
        switch(g_plugins[i]->output.retCode) {
            case 0: status_str = "OK"; break;
            case 1: status_str = "WARNING"; break;
            case 2: status_str = "CRITICAL"; break;
            default: status_str = "UNKNOWN"; break;
        }
        json_object_object_add(plugin_obj, "pluginStatus", safe_json_string(status_str));
        json_object_object_add(plugin_obj, "pluginStatusCode", json_object_new_int(g_plugins[i]->output.retCode));
        const char *safe_ret_string = g_plugins[i]->output.retString ? trim(g_plugins[i]->output.retString) : "";
        json_object_object_add(plugin_obj, "pluginOutput", safe_json_string(safe_ret_string));
        json_object_object_add(plugin_obj, "pluginStatusChanged", safe_json_string(g_plugins[i]->statusChanged));
        add_plugin_status_metadata_json_minimal(plugin_obj, g_plugins[i]);
        json_object_object_add(plugin_obj, "maintenance", safe_json_string(g_plugins[i]->active > 0 ? "false" : "true"));
        json_object_object_add(plugin_obj, "lastChange", safe_json_string(g_plugins[i]->lastChangeTimestamp));
        json_object_object_add(plugin_obj, "lastRun", safe_json_string(g_plugins[i]->lastRunTimestamp));
        json_object_object_add(plugin_obj, "nextRun", safe_json_string(g_plugins[i]->nextRunTimestamp));
        if (enableCollector) {
                if (collector_metadata) {
                        struct json_object *labels = get_labels_by_id(i);
                        if (labels) {
                                json_object_get(labels);
                                json_object_object_add(plugin_obj, "labels", labels);
                        }
                }
                if (collector_metrics && g_plugins[i]->output.retString != NULL) {
                        struct json_object *perf = parse_perfdata(g_plugins[i]->output.retString);
                        if (perf) {
                                json_object_object_add(plugin_obj, "metrics", perf);
                        }
                }
        }
        json_object_array_add(monitoring_array, plugin_obj);
    }

    // Write JSON to temp file
    bool json_ok = true;
    const char *json =
    json_object_to_json_string_ext(
        root,
        JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_NOSLASHESCAPE
    );
    // Write JSON to the temp file
    if (fputs(json, tf) < 0) {
        writeLog("Failed to write JSON to temp file", 2, 0);
        json_ok = false;
    }
    // Free the JSON object
    json_object_put(root);
    /* close FILE* (this also closes the underlying fd) */
    if (fclose(tf) != 0) {
        writeLog("fclose failed on temp file", 2, 0);
        unlink(tmpname);
        pthread_mutex_unlock(&update_mtx);
        return;
    }
    tf = NULL;

    /* atomically replace target with temp file */
    if (json_ok) {
        if (rename(tmpname, targetname) != 0) {
            snprintf(infostr, infostr_size, "[Collect data] Rename failed: %s", strerror(errno));
            writeLog(trim(infostr), 2, 0);
            unlink(tmpname);
            pthread_mutex_unlock(&update_mtx);
            return;
        }
    }
    else {
        unlink(tmpname);
        pthread_mutex_unlock(&update_mtx);
        return;
    }
    t = clock() - t;
    snprintf(infostr, infostr_size, "Data collection took %.0f miliseconds to execute.", (double)t);
    writeLog(trim(infostr), 0, 0);

    pthread_mutex_unlock(&update_mtx);
}

void collectMetrics(int decLen, int style)
{
    pthread_mutex_lock(&update_mtx);
    char *path = NULL;
    char *temporary = NULL;
    bool ok = false;

    if (asprintf(&path, "%s/%s", storeDir, metricsFileName) < 0 ||
        asprintf(&temporary, "%s.tmp.XXXXXX", path) < 0)
        goto done;
    int fd = mkstemp(temporary);
    if (fd < 0)
        goto done;
    FILE *file = fdopen(fd, "w");
    if (!file) {
        close(fd);
        unlink(temporary);
        goto done;
    }

    struct stat existing;
    mode_t mode = stat(path, &existing) == 0 ? existing.st_mode & 0777 : 0644;
    ok = fchmod(fd, mode) == 0;
    for (int i = 0; ok && i < decLen; ++i) {
        PluginItem *item = g_plugins[i];
        ok = write_plugin_metrics(file, metricsOutputPrefix ? metricsOutputPrefix : "",
                                  hostName ? hostName : "", item->name, item->description,
                                  item->output.retString ? item->output.retString : "",
                                  item->output.retCode, style != 0) == 0;
    }
    if (fclose(file) != 0)
        ok = false;
    ok = ok && rename(temporary, path) == 0;
    if (!ok)
        unlink(temporary);

done:
    if (!ok)
        writeLog("Could not publish plugin metrics.", 1, 0);
    free(temporary);
    free(path);
    pthread_mutex_unlock(&update_mtx);
}


static void publish_plugin_results(void)
{
    if (standalone)
        return;

    switch (output_type) {
    case METRICS_OUTPUT:
        collectMetrics(decCount, 0);
        break;
    case JSON_AND_METRICS_OUTPUT:
        collectJsonData(decCount);
        collectMetrics(decCount, 0);
        break;
    case PROMETHEUS_OUTPUT:
        collectMetrics(decCount, 1);
        break;
    case JSON_AND_PROMETHEUS_OUTPUT:
        collectJsonData(decCount);
        collectMetrics(decCount, 1);
        break;
    default:
        collectJsonData(decCount);
        break;
    }
}

void timeTune(int seconds) {
	int i;
	size_t dest_size = 20;
	snprintf(infostr, infostr_size, "Tuning up run times %d seconds", seconds);
	writeLog(trim(infostr), 0, 0);
	// Loop through and change nextTimeValue
	for (i = 0; i < decCount; i++) {
		if (i != timeTunerMaster) {
			time_t nextTime = g_plugins[i]->nextRun + seconds;
                	struct tm tNextTime;
                	memset(&tNextTime, '\0', sizeof(struct tm));
               	 	localtime_r(&nextTime, &tNextTime);
                	int len = snprintf(g_plugins[i]->nextRunTimestamp, dest_size, "%04d-%02d-%02d %02d:%02d:%02d", tNextTime.tm_year + 1900, tNextTime.tm_mon +1, tNextTime.tm_mday, tNextTime.tm_hour, tNextTime.tm_min, tNextTime.tm_sec);
			if (len >= dest_size) {
				writeLog("Truncation of timestamp possible in funtion 'timeTune'", 1, 0);
			}
                	g_plugins[i]->nextRun = nextTime;
		}
	}
	if (timeScheduler)
		rescheduleChecks();
}

void writePluginResultToFile(int storeIndex, int update) {
	FILE *fp = NULL;
	char* checkName;
	char timestr[35];
	char ch = '/';
	if (update == 0)
		checkName = strdup(g_plugins[storeIndex]->name);
	else
		checkName = strdup(update_g_plugins[storeIndex].name);
	char *dot = strchr(hostName, '.');
	int prefix_len = dot ? (dot - hostName) : strlen(hostName);
	snprintf(fileName, filename_size, "%s%c%.*s_%s", storeDir, ch, prefix_len, hostName, checkName);
	//snprintf(fileName, filename_size, "%s%c%s", storeDir, ch, checkName);
	free(checkName);
	checkName = NULL;
	time_t rawtime;
	struct tm * timeinfo;
	time(&rawtime);
	timeinfo = localtime(&rawtime);
	strcpy(timestr, asctime(timeinfo));
	timestr[strlen(timestr)-1] = '\0';
	if (fileExists(fileName) == 0) {
		fp = fopen(fileName, "a");
	}
	else {
		fp = fopen(fileName, "w+");
	}
	if (update == 0) {
		if (g_plugins[storeIndex]->name && pluginReturnString) {
			if (fp != NULL)
				fprintf(fp, "%s, %s, %s\n", timestr, g_plugins[storeIndex]->name, g_plugins[storeIndex]->output.retString);
			else {
				printf("DEBUG: Could not find file stream. Error.\n");
				writeLog("Could not find file stream [writePluginResultToFile]", 1, 0);
				return;
			}
		}
		fflush(fp);
	}
	else
		fprintf(fp, "%s, %s, %s\n", timestr, update_g_plugins[storeIndex].name, pluginReturnString);
	fclose(fp);
	fp = NULL;
}

static void runPluginCommand(int id, const char *command)
{
    PluginItem *item = getPluginItem((size_t)id);
    if (!item)
        return;
    PluginAttempt attempt = almond_prepare_plugin_attempt(command, false);
    almond_execute_plugin_attempt(&attempt);
    record_plugin_attempt(item, &attempt, true);
}


static void runGardener(const char *command)
{
    char output[1024];
    int result = almond_run_command(command, output, sizeof output);
    char message[96];
    snprintf(message, sizeof message, "Gardener script executed with return code %d.", result);
    writeLog(message, result > 1 ? 2 : result, 0);
}

static void runClearDataCache(void)
{
    DIR *directory = opendir(dataDir);
    if (!directory)
        return;

    int fd = dirfd(directory);
    time_t now = time(NULL);
    struct dirent *entry;
    while (!almond_stop_requested() && (entry = readdir(directory)) != NULL) {
        struct stat status;
        if (fstatat(fd, entry->d_name, &status, AT_SYMLINK_NOFOLLOW) == 0 &&
            S_ISREG(status.st_mode) && difftime(now, status.st_ctime) > dataCacheTimeFrame)
            unlinkat(fd, entry->d_name, 0);
    }
    closedir(directory);
}

typedef struct {
    size_t count;
    bool ordered;
    int ids[MAX_PLUGINS];
} PluginBatch;

static void *pluginExeThread(void *data)
{
    PluginBatch *batch = data;
    for (size_t i = 0; i < batch->count; ++i) {
        int id = batch->ids[i];
        pthread_mutex_lock(&mtx);
        PluginItem *item = getPluginItem((size_t)id);
        if (item && item->active && !almond_stop_requested()) {
            PluginAttempt attempt = almond_prepare_plugin_attempt(item->command, true);
            pthread_mutex_unlock(&mtx);
            almond_execute_plugin_attempt(&attempt);
            pthread_mutex_lock(&mtx);
            if (!almond_stop_requested()) {
                record_plugin_attempt(item, &attempt, true);
                if (batch->ordered) {
                    rescheduleChecks();
                    ++tspr;
                }
            } else {
                free(attempt.output);
            }
        }
        threadIds[id] = 0;
        pthread_mutex_unlock(&mtx);
    }
    free(batch);
    pthread_mutex_lock(&mtx);
    --thread_counter;
    --plugin_workers;
    pthread_cond_broadcast(&plugin_workers_idle);
    pthread_mutex_unlock(&mtx);
    return NULL;
}

static void *gardenerExeThread(void *data)
{
    runGardener(data);
    free(data);
    pthread_mutex_lock(&mtx);
    --thread_counter;
    pthread_mutex_unlock(&mtx);
    return NULL;
}

static void *clearDataCacheThread(void *data)
{
    (void)data;
    runClearDataCache();
    pthread_mutex_lock(&mtx);
    --thread_counter;
    pthread_mutex_unlock(&mtx);
    return NULL;
}

int countDeclarations(char *file_name)
{
    int count = 0;
    return validate_plugin_declarations(file_name, &count) == 0 ? count : -1;
}

/*int loadPluginDeclarations(const char *configFile, int reload) {
	FILE *fp = fopen(configFile, "r");
    	if (!fp) {
        	writeLog("Cannot open plugin g_plugins file", 2, 0);
        	return -1;
    	}

    	char *line = NULL;
    	size_t len = 0;
    	ssize_t read;
    	int count = 0;
    	int lineno = 0;

    	while ((read = getline(&line, &len, fp)) != -1) {
        	lineno++;
        	char *trimmed = trim_line(line);
        	if (*trimmed == '\0' || *trimmed == '#')
            		continue;  

        	if (count >= MAX_DECLS) {
            		writeLog("Too many g_plugins, skipping rest", LOG_LEVEL_WARN, 0);
            		break;
        	}

        	if (parseLine(trimmed, &g_plugins[count], count, lineno)) {
            		snprintf(infostr, sizeof(infostr),"Loaded declaration [%s] (id=%d)",g_plugins[count].name, count);
            		writeLog(infostr, 0, 0);
            		count++;
        	}
    	}

    	free(line);
    	fclose(fp);

	return count;
}*/

/*int loadPluginDeclarations(const char *pluginDeclarationsFile, int reload) {
    	int counter      = 0;
    	int i, index     = 0;
    	int ret          = 0;     // return code, 0 on success, <0 on error
    	char *line       = NULL;
    	char *linecopy   = NULL;
    	size_t len       = 0;
    	ssize_t read;
    	FILE *fp         = NULL;

    	fp = fopen(pluginDeclarationsFile, "r");
    	if (!fp) {
        	writeLog("Error opening plugin g_plugins file.", 2, 0);
        	ret = -1;
        	goto cleanup;
    	}

    	while ((read = getline(&line, &len, fp)) != -1) {
        	index++;
        	if (strchr(line, '#')) {
            		// comment or empty → skip
            		continue;
        	}

        	linecopy = strdup(line);
        	if (!linecopy) {
            		writeLog("Failed to duplicate line", 2, 0);
            		ret = -2;
            		goto cleanup;
        	}

        	{
           		char *token      = NULL;
            		char *name       = NULL;
            		char *saveptr    = NULL;
            		int   parsingErr = 0;

            		for (i = 1; ; i++) {
                		token = strtok_r(i == 1 ? linecopy : NULL, ";", &saveptr);
                		if (!token) 
                    			break;

                		switch (i) {
                  			case 1:
                    				name = strtok(token, " ");
                    				if (!name) {
                        				parsingErr = 1;
                        				break;
                    				}
                    				{
                        				char *desc = strtok(NULL, "?");
                        				if (!reload) {
                            					free(g_plugins[counter].name);
                            					g_plugins[counter].name = strdup(name);
                            					free(g_plugins[counter].description);
                            					g_plugins[counter].description = desc 
                                					? strdup(desc) 
                                					: NULL;
                        				} else {
                            					free(update_g_plugins[counter].name);
                            					update_g_plugins[counter].name = strdup(name);
                            					if (desc) {
                                					free(update_g_plugins[counter].description);
                                					update_g_plugins[counter].description = strdup(desc);
                            					} else {
                                					parsingErr = 1;
                            					}
                        				}
                    				}
                    				break;
                  			case 2:
                    				if (strlen(token) < 5) {
                        				parsingErr = 1;
                        				break;
                    				}
                    				if (!reload) {
                        				free(g_plugins[counter].command);
                        				g_plugins[counter].command = strdup(token);
                    				} else {
                        				free(update_g_plugins[counter].command);
                        				update_g_plugins[counter].command = strdup(token);
                    				}
                    				break;
                  			case 3:
                    				if (!reload)
                        				g_plugins[counter].active = atoi(token);
                    				else
                        				update_g_plugins[counter].active = atoi(token);
                    				break;
                  			case 4:
                    				if (!reload) {
                        				g_plugins[counter].interval = atoi(token);
                        				g_plugins[counter].id = index - 1;
                    				} else {
                        				update_g_plugins[counter].interval = atoi(token);
                        				update_g_plugins[counter].id = index - 1;
                    				}
                    				break;
                  			default:
                    				break;
                		}

                		if (parsingErr)
                    			break;
            		}  // end for‐token loop
            		free(linecopy);
            		linecopy = NULL;
            		if (parsingErr) {
                		continue;
            		}
        	}
        	if (!reload) {
            		g_plugins[counter].lastRunTimestamp[0]     = '\0';
            		g_plugins[counter].nextRunTimestamp[0]    = '\0';
            		g_plugins[counter].lastChangeTimestamp[0] = '\0';
            		g_plugins[counter].statusChanged[0]       = '\0';
        	} else {
            		update_g_plugins[counter].lastRunTimestamp[0]     = '\0';
            		update_g_plugins[counter].nextRunTimestamp[0]    = '\0';
            		update_g_plugins[counter].lastChangeTimestamp[0] = '\0';
            		update_g_plugins[counter].statusChanged[0]       = '\0';
        	}
        	snprintf(infostr, infostr_size,"Declaration with index %d is created.\n", counter);
        	writeLog(trim(infostr), 0, 0);
        	counter++;
    	}

	cleanup:
    		if (linecopy) free(linecopy);
    		if (line) free(line);
    		if (fp) {
        		fclose(fp);
        		fp = NULL;
    		}

   	return (ret == 0 ? counter : ret);
}*/

void copyPluginItem(PluginItem *dest, const PluginItem *src, int mode) {
    if (!dest || !src) return;  // Defensive check

    if (mode == 0) {
        if (src->name != NULL) {
            snprintf(dest->lastRunTimestamp, max_timestamp_size, "%s", src->lastRunTimestamp);
            snprintf(dest->nextRunTimestamp, max_timestamp_size, "%s", src->nextRunTimestamp);
            snprintf(dest->lastChangeTimestamp, max_timestamp_size, "%s", src->lastChangeTimestamp);
            snprintf(dest->statusChanged, 2, "%s", src->statusChanged);
            dest->active = src->active;
            dest->interval = src->interval;
            dest->nextRun = src->nextRun;
        } else {
            writeLog("copyPluginItem[src->name] is empty. Do not copy.", 0, 0);
        }
    } else if (mode == 2) {
        snprintf(dest->lastRunTimestamp, max_timestamp_size, "%s", src->lastRunTimestamp);
        snprintf(dest->nextRunTimestamp, max_timestamp_size, "%s", src->nextRunTimestamp);
        snprintf(dest->statusChanged, 2, "%s", src->statusChanged);
        dest->nextRun = src->nextRun;
    } else {
        snprintf(dest->name, pluginitemname_size + 1, "%s", src->name);
        snprintf(dest->description, pluginitemdesc_size + 1, "%s", src->description);
        snprintf(dest->command, pluginitemcmd_size + 1, "%s", src->command);
        snprintf(dest->lastRunTimestamp, max_timestamp_size, "%s", src->lastRunTimestamp);
        snprintf(dest->nextRunTimestamp, max_timestamp_size, "%s", src->nextRunTimestamp);
        snprintf(dest->lastChangeTimestamp, max_timestamp_size, "%s", src->lastChangeTimestamp);
        snprintf(dest->statusChanged, 2, "%s", src->statusChanged);
        dest->active = src->active;
        dest->interval = src->interval;
        dest->nextRun = src->nextRun;
    }
}

/*void copyPluginItem(PluginItem *dest, const PluginItem *src, int mode) {
	if (mode == 0) {
		if (src->name != NULL) {
			strncpy(dest->lastRunTimestamp, src->lastRunTimestamp, 20);
			strncpy(dest->nextRunTimestamp, src->nextRunTimestamp, 20);
			strncpy(dest->lastChangeTimestamp, src->lastChangeTimestamp, 20);
			strncpy(dest->statusChanged, src->statusChanged, 1);
			dest->active = src->active;
			dest->interval = src->interval;
			dest->nextRun = src->nextRun;
		}
		else {
			//printf("Source is empty, do not copy\n");
			writeLog("copyPluginItem[src->name] is empty. Do not copy.", 0, 0);
		}
	}
	else if (mode == 2) {
		strncpy(dest->lastRunTimestamp, src->lastRunTimestamp,20);
		strncpy(dest->nextRunTimestamp, src->nextRunTimestamp, 20);
		strncpy(dest->statusChanged, src->statusChanged, 1);
		dest->nextRun = src->nextRun;
	}
	else {
		strncpy(dest->name, src->name, pluginitemname_size + 1);
        	strncpy(dest->description, src->description, pluginitemdesc_size + 1);
        	strncpy(dest->command, src->command, pluginitemcmd_size + 1);
		strncpy(dest->lastRunTimestamp, src->lastRunTimestamp, 20);
                strncpy(dest->nextRunTimestamp, src->nextRunTimestamp, 20);
		strncpy(dest->lastChangeTimestamp, src->lastChangeTimestamp, 20);
                strncpy(dest->statusChanged, src->statusChanged, 1);
                dest->active = src->active;
                dest->interval = src->interval;
                dest->nextRun = src->nextRun;
	}
}*/

/*void copyOutputItem(PluginOutput *dest, const PluginOutput *src) {
	dest->retCode = src->retCode;
	dest->prevRetCode = src->prevRetCode;
	if (src->retString != NULL) {
		if (dest->retString == NULL) {
			dest->retString = malloc(pluginoutput_size);
			if (dest->retString == NULL) {
				writeLog("[copyOutputItem] Failed to allocate memory for dest->retString.", 1, 0);
				return;
			}
		}
		if (dest->retString && src->retString) {
			strncpy(dest->retString, src->retString, pluginoutput_size-1);
			dest->retString[pluginoutput_size -1] = '\0';
		}
		else {
			writeLog("[copyOutputItem] Source or destination is non existing.", 1, 0);
		}
	}
	else {
		writeLog("copyOutputItem source->retString is NULL", 1, 0);
		if (dest->retString != NULL) {
			dest->retString[0] = '\0';
		}
	}
}*/

/*int copyOutputItem(PluginOutput *dest, const PluginOutput *src) {
    	size_t maxSize;
    	size_t srcLen;

    	if (dest == NULL || src == NULL) {
        	writeLog("[copyOutputItem] NULL parameter", 1, 0);
        	return EINVAL;
    	}

    	dest->retCode     = src->retCode;
    	dest->prevRetCode = src->prevRetCode;

    	free(dest->retString);
    	dest->retString = NULL;

    	if (src->retString == NULL) {
        	return 0;
    	}

    	maxSize = pluginoutput_size;
    	if (maxSize == 0) {
        	writeLog("[copyOutputItem] pluginoutput_size is zero", 1, 0);
        	return EINVAL;
    	}

    	srcLen = strnlen(src->retString, maxSize - 1);

    	dest->retString = malloc(srcLen + 1);
    	if (dest->retString == NULL) {
        	writeLog("[copyOutputItem] malloc failed", 1, 0);
        	return ENOMEM;
    	}

    	memcpy(dest->retString, src->retString, srcLen);
    	dest->retString[srcLen] = '\0';

    	return 0;
}*/

void plugin_output_init(PluginOutput *o) {
	if (!o) return;
    	o->retCode     = 0;
    	o->prevRetCode = 0;
    	o->retString   = NULL;
}

void plugin_output_destroy(PluginOutput *o) {
    	if (!o) return;
    	free(o->retString);
    	o->retString = NULL;
}

int plugin_output_set(PluginOutput *dest, const PluginOutput *src) {
	size_t len;
	char *dup;

    	if (!dest || !src) return EINVAL;

    	dest->retCode     = src->retCode;
    	dest->prevRetCode = src->prevRetCode;

    	plugin_output_destroy(dest);

    	if (!src->retString) {
        	return 0;
    	}

    	//dest->retString = strdup(src->retString);
    	/*if (!dest->retString) {
        	writeLog("[plugin_output_set] strdup failed", 1, 0);
        	return ENOMEM;
    	}*/
	len = strlen(src->retString);
	dup = malloc(len +1);
	if (!dup) {
		writeLog("[plugin_output_set] malloc failed", 1, 0);
        	return ENOMEM;
	}
	memcpy(dup, src->retString, len + 1);
	dest->retString = dup;

    	return 0;
}

void destroy_g_plugins(PluginItem *decls, size_t count) {
	if (!decls) return;
	for (size_t i = 0; i < count; i++) {
		free(decls[i].name);
		free(decls[i].description);
		free(decls[i].command);
	}
	free(decls);
	decls = NULL;
}

int redeclarePluginDeclarations(int mode, int count)
{
    (void)mode;
    (void)count;
    pthread_mutex_lock(&plugin_cycle_mutex);
    int result = reload_plugin_configuration(true);
    pthread_mutex_unlock(&plugin_cycle_mutex);
    return result == 0 ? 0 : 2;
}


int hardReloadPlugins(int count)
{
    (void)count;
    pthread_mutex_lock(&plugin_cycle_mutex);
    int result = reload_plugin_configuration(false);
    pthread_mutex_unlock(&plugin_cycle_mutex);
    return result == 0 ? 0 : 2;
}

/*int hardReloadPlugins(int cnt) {
	int qsv = quick_start;

    	if (quick_start != 1) quick_start = 1;

    	if (g_plugins != NULL) {
        	for (size_t i = 0; i < cnt; ++i) {
            		if (g_plugins[i]) {
                		free(g_plugins[i]->name);
                		free(g_plugins[i]->description);
               	 		free(g_plugins[i]->command);
                		free(g_plugins[i]->output.retString);
                		free(g_plugins[i]);
            		}
        	}
        	free(g_plugins);
        	g_plugins = NULL;
    	}

	decCount = countDeclarations(pluginDeclarationFile);
    	g_plugins = calloc((size_t)decCount, sizeof(PluginItem *));
    	if (!g_plugins) {
        	perror("Error allocating memory for g_plugins array");
        	writeLog("Error allocating memory [g_plugins array]", 2, 0);
        	abort();
        	return 2;
    	}

    	declaration_size = (size_t)decCount;

    	for (int i = 0; i < decCount; ++i) {
        	g_plugins[i] = calloc(1, sizeof(PluginItem));
        	if (!g_plugins[i]) {
            		fprintf(stderr, "Error allocating PluginItem %d\n", i);
            		writeLog("Error allocating PluginItem", 2, 0);
            		for (int j = 0; j < i; ++j) {
                		free(g_plugins[j]->name);
                		free(g_plugins[j]->description);
                		free(g_plugins[j]->command);
                		free(g_plugins[j]->output.retString);
                		free(g_plugins[j]);
            		}
            		free(g_plugins);
            		g_plugins = NULL;
            		abort();
            		return 2;
        	}
        	g_plugins[i]->name = calloc(pluginitemname_size + 1, 1);
        	g_plugins[i]->description = calloc(pluginitemdesc_size + 1, 1);
        	g_plugins[i]->command = calloc(pluginitemcmd_size + 1, 1);
        	g_plugins[i]->output.retString = calloc(pluginoutput_size + 1, 1);

        	if (!g_plugins[i]->name || !g_plugins[i]->description || !g_plugins[i]->command || !g_plugins[i]->output.retString) {
            		fprintf(stderr, "Error allocating memory while redeclaring plugins (item %d).\n", i);
            		writeLog("Error allocating memory [update_g_plugins::items].", 2, 0);

            		for (int j = 0; j <= i; ++j) {
                		if (g_plugins[j]) {
                    			free(g_plugins[j]->name);
                    			free(g_plugins[j]->description);
                    			free(g_plugins[j]->command);
                    			free(g_plugins[j]->output.retString);
                    			free(g_plugins[j]);
                		}
            		}
            		free(g_plugins);
            		g_plugins = NULL;
            		abort();
            		return 2;
        	}
    	}

	if (check_plugin_conf_file(pluginDeclarationFile) != 0) {
                writeLog("plugins.conf file seems to be corrupt. Program will shut down.", 2, 0);
                return 2;
        }
	if (threadIds != NULL) {
		free(threadIds);
		threadIds = NULL;
	}
 	threadIds = (unsigned short*)malloc((size_t)MAX_PLUGINS * sizeof(unsigned short));
        memset(threadIds, 0, MAX_PLUGINS * sizeof(unsigned short));
        for (int i = 0; i < decCount; i++) {
                threadIds[i] = 0;
        }
	g_current_scheduler_cnt = decCount;
	checkPluginFileStat(pluginDeclarationFile, tPluginFile, 0);
        writeLog("No errors found in plugins.conf", 0, 0);
	if (init_plugins() != 0) {
                logError("Failed to initiate plugins", 2, 0);
                flushLog();
                return 2;
        }
        flushLog();
	// Remove schededuler?
    	initScheduler(cnt, 1000, true);
    	quick_start = qsv;
    	return 0;
}*/

void apiReloadConfigHard()
{
    int result = reload_plugin_configuration(false);
    constructSocketMessage("reloadpluginshard", result == 0 ? "success" : "failed");
}

int checkNewConfig(const char *file_name) {
	FILE *file = NULL;
	char line[512];
        int count = 0;
	char identifier[256];
	char identifiers[150][256] = {0};
	int identifierCount = 0;
	int copies;
	//char c;
	int ch;	

        file = fopen(file_name, "r");
        if (file == NULL)
        {
                perror("Error while opening the file.[checkNewConfig]\n");
                writeLog("Error opening and counting g_plugins file.", 2, 0);
		return -1;
        }

	while (fgets(line, sizeof(line), file)) {
		if (sscanf(line,"[%[^]]]", identifier) == 1) {
			strncpy(identifiers[identifierCount], identifier, sizeof(line));
            		identifierCount++;
        	}
    	}
  	for (int i = 0; i < identifierCount; ++i) {
		copies = 0;
		for (int j = 0; j < identifierCount; j++) {
                    if (strcmp(identifiers[i], identifiers[j]) == 0)
                            copies++;
            	}
		if (copies > 1) {
			writeLog("There are duplicates in plugins.conf. Will abort reloading.", 1, 0);
			writeLog("The plugin file contains duplicates.", 2, 0);
			return -1;
		}
	}
	rewind(file);
	/*for (c = getc(file); c != EOF; c = getc(file)){
                if (c == '\n')
                        count++;
        }*/
	while ((ch = fgetc(file)) != EOF) {
                if (ch == '\n')
                        count++;
        }
        fclose(file);
	file = NULL;
        return count-1;
}

void initNewPlugin(int index) {
	//char currTime[80];
	/*char currTime[TIME_BUF_LEN];
	snprintf(infostr, infostr_size, "Initiating new plugin: %s\n", update_g_plugins[index].name);
	writeLog(trim(infostr), 0, 0);
	printf("Initiating new plugin with id %d\n", index);
	if (update_g_plugins[index].active == 1) {
		snprintf(infostr, infostr_size, "%s is now active. Id %d\n", update_g_plugins[index].name, update_g_plugins[index].id-1);
		writeLog(trim(infostr), 0, 0);
		update_outputs[index].prevRetCode = -1;
		//strcpy(update_g_plugins[index].statusChanged, "0");
		snprintf(update_g_plugins[index].statusChanged, 2, "%s", "0");
		//runPlugin(index, 1);
		PluginItem *item = g_plugins[index];
        	if (item && item->active) {
            		run_plugin(item);
        	}
		if (timeScheduler)
			rescheduleChecks();
		size_t dest_size = 20;
                time_t t = time(NULL);
                struct tm tm = *localtime(&t);
                int plen = snprintf(currTime, dest_size, "%04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon +1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		if (plen >= dest_size) {
			writeLog("Possible truncation of timestamp while init new plugin.", 1, 0);
		}
                strcpy(update_g_plugins[index].lastRunTimestamp, currTime);
                strcpy(update_g_plugins[index].lastChangeTimestamp, currTime);
                time_t nextTime = t + (update_g_plugins[index].interval *60);
                struct tm tNextTime;
                memset(&tNextTime, '\0', sizeof(struct tm));
                localtime_r(&nextTime, &tNextTime);
                int len = snprintf(update_g_plugins[index].nextRunTimestamp, dest_size, "%04d-%02d-%02d %02d:%02d:%02d", tNextTime.tm_year + 1900, tNextTime.tm_mon +1, tNextTime.tm_mday, tNextTime.tm_hour, tNextTime.tm_min, tNextTime.tm_sec);
		if (len >= dest_size) {
			writeLog("[initNewPlugin] possible truncation of timestamp.", 1, 0);
		}
                update_g_plugins[index].nextRun = nextTime;
		usleep(500);
	}
	else
        {
        	snprintf(infostr, infostr_size, "%s is not active. Id: %d\n", update_g_plugins[index].name, update_g_plugins[index].id);
        	writeLog(trim(infostr), 0, 0);
        }*/
        flushLog();
}

int initTimeScheduler(bool reinit)
{
    (void)reinit;
    if (!scheduler) {
        scheduler = calloc(MAX_PLUGINS, sizeof *scheduler);
        if (!scheduler) {
            writeLog("Could not allocate time scheduler.", 2, 0);
            return 2;
        }
    }
    g_current_scheduler_cnt = g_plugin_count;
    for (int i = 0; i < g_plugin_count; ++i) {
        scheduler[i].id = i;
        scheduler[i].timestamp = g_plugins[i]->nextRun;
    }
    return 0;
}

void initScheduler(int numOfP, int msSleep, bool reinit) {
	if (almond_stop_requested())
		return;
	char currTime[TIME_BUF_LEN];
	time_t nextTime;
		if (reinit)
		writeLog("Reinitate scheduler to run checks att given intervals", 0, 0);
	else
		logInfo("Initiating scheduler to run checks att given intervals.", 0, 0);
	if (almond_stop_requested())
		return;
	flushLog();
	for (int i = 0; i < numOfP; i++)
	{
		if (almond_stop_requested())
			return;
		if (g_plugins[i]->active == 1)
		{
			snprintf(infostr, infostr_size, "%s is active. Id %d\n", g_plugins[i]->name, g_plugins[i]->id);
			writeLog(trim(infostr), 0, 0);
			//outputs[i].prevRetCode = -1;
			g_plugins[i]->output.prevRetCode = -1;
			snprintf(g_plugins[i]->statusChanged, 2, "%s", "0");
                        PluginItem *item = g_plugins[i];
        		if (item) {
            			run_plugin(item);
        		}
			if (almond_stop_requested())
				return;
			//runPlugin(i, 0);
			size_t dest_size = 20;
			time_t t = time(NULL);
  			struct tm tm = *localtime(&t);
			int len = snprintf(currTime, dest_size, "%04d-%02d-%02d %02d:%02d:%02d", tm.tm_year + 1900, tm.tm_mon +1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
			if (len >= dest_size) {
				writeLog("[InitScheduler] possible truncation of timestamp.", 1, 0);
			}
			strcpy(g_plugins[i]->lastRunTimestamp, currTime);
			strcpy(g_plugins[i]->lastChangeTimestamp, currTime);
			if (quick_start) {
				time_t time_to_add = (time_t)((uint64_t)msSleep * i / 1000) + 1;
				nextTime = t + (g_plugins[i]->interval * 60) + time_to_add;
			}
			else {
				nextTime = t + (g_plugins[i]->interval *60);
			}
			struct tm tNextTime;
			memset(&tNextTime, '\0', sizeof(struct tm));
			localtime_r(&nextTime, &tNextTime);
			len = snprintf(g_plugins[i]->nextRunTimestamp, dest_size, "%04d-%02d-%02d %02d:%02d:%02d", tNextTime.tm_year + 1900, tNextTime.tm_mon +1, tNextTime.tm_mday, tNextTime.tm_hour, tNextTime.tm_min, tNextTime.tm_sec);
			if (len >= dest_size) {
				writeLog("[Init scheduler] Possible truncation at nextTimeRuntimestamp", 1, 0);
			}
			g_plugins[i]->nextRun = nextTime;
			if (!quick_start)
				almond_sleep_ms(msSleep);
		}
		else
		{
			snprintf(infostr, infostr_size, "%s is not active. Id: %d\n", g_plugins[i]->name, g_plugins[i]->id);
			writeLog(trim(infostr), 0, 0);
		}
		flushLog();
	}
	if (almond_stop_requested())
		return;
	rescheduleChecks();
	publish_plugin_results();
        tnextGardener = time(0) + gardenerInterval;	
	tnextClearDataCache = time(0) + clearDataCacheInterval;
	if (almond_stop_requested())
		return;
	if (local_api && !reinit) {
		if (use_ssl)
			 SSL_library_init();
		if (socket_is_ready == 1) {
			writeLog("Socket is already happy.", 0, 0);
			return;
		}
		if (initSocket() == SOCKET_READY) {
			startApiSocket();
		}
		else {
			writeLog("Continue without local api.", 0, 0);
		}
	}
	if (runGardenerAtStart && !reinit) {
		writeLog("Running gardener cleanup job", 0, 0);
		runGardener(gardenerScript);
	}
	if (reinit) 
		writeLog("Scheduler reinitialized.", 0, 0);
	else
		logInfo("Scheduler initialized.", 0, 0);
    	flushLog();
}


void runPluginThreads(int loopVal)
{
    (void)loopVal;
    pthread_mutex_lock(&mtx);
    if (plugin_workers || almond_stop_requested()) {
        pthread_mutex_unlock(&mtx);
        return;
    }

    bool ordered = timeScheduler && scheduler;
    if (ordered)
        rescheduleChecks();
    time_t now = time(NULL);
    PluginBatch *batch = NULL;
    for (int i = 0; i < g_plugin_count; ++i) {
        int id = ordered ? scheduler[i].id : i;
        PluginItem *item = g_plugins[id];
        if (ordered && item->nextRun > now)
            break;
        if (item->active && item->nextRun <= now) {
            if (!batch) {
                batch = calloc(1, sizeof *batch);
                if (!batch) {
                    pthread_mutex_unlock(&mtx);
                    writeLog("Could not allocate plugin worker batch.", 2, 0);
                    return;
                }
                batch->ordered = ordered;
            }
            threadIds[id] = 1;
            batch->ids[batch->count++] = id;
        }
    }
    if (!batch) {
        pthread_mutex_unlock(&mtx);
        return;
    }

    pthread_t thread;
    ++thread_counter;
    ++plugin_workers;
    int error = almond_thread_create(&thread, NULL, pluginExeThread, batch);
    if (error) {
        for (size_t i = 0; i < batch->count; ++i)
            threadIds[batch->ids[i]] = 0;
        --thread_counter;
        --plugin_workers;
        free(batch);
    }
    pthread_mutex_unlock(&mtx);
    if (error)
        writeLog("Could not start plugin worker.", 2, 0);
    else if (ordered)
        pthread_join(thread, NULL);
    else
        pthread_detach(thread);
}

static int start_maintenance_worker(void *(*routine)(void *), void *data, bool wait)
{
    pthread_t thread;
    pthread_mutex_lock(&mtx);
    if (almond_stop_requested()) {
        pthread_mutex_unlock(&mtx);
        return -1;
    }
    ++thread_counter;
    int error = almond_thread_create(&thread, NULL, routine, data);
    if (error)
        --thread_counter;
    pthread_mutex_unlock(&mtx);
    if (error)
        writeLog("Could not start daemon maintenance worker.", 2, 0);
    else if (wait)
        pthread_join(thread, NULL);
    else
        pthread_detach(thread);
    return error ? -1 : 0;
}

void executeGardener(void)
{
    char *command = strdup(gardenerScript);
    if (!command) {
        writeLog("Could not allocate gardener command.", 2, 0);
        return;
    }
    if (start_maintenance_worker(gardenerExeThread, command, false) != 0)
        free(command);
}

static void clearDataCache(void)
{
    start_maintenance_worker(clearDataCacheThread, NULL, true);
}

void apiReloadConfigSoft()
{
    int result = reload_plugin_configuration(true);
    constructSocketMessage("softreloadplugins", result == 0 ? "success" : "failed");
}

static int push_progress(void *data, curl_off_t download_total, curl_off_t downloaded,
                         curl_off_t upload_total, curl_off_t uploaded)
{
    (void)data;
    (void)download_total;
    (void)downloaded;
    (void)upload_total;
    (void)uploaded;
    return almond_stop_requested() ? 1 : 0;
}

int post_json_file_stream(const char *url, const char *filepath) {
    char message[512];
        CURL *c = NULL;
        struct curl_slist *hdrs = NULL;
        FILE *f = NULL;
        struct stat st;
        struct resp_buf rb = { .data = NULL, .len = 0 };
        int rc = -1;

        f = fopen(filepath, "rb");
        if (!f) {
                snprintf(message, sizeof message, "[push_json] Can not open file '%s'.", filepath);
                writeLog(message, 1, 0);
                fprintf(stderr, "ERROR: cannot open file '%s'\n", filepath);
                return -1;
        }
        if (fstat(fileno(f), &st) != 0) {
                snprintf(message, sizeof message, "[push_json] fstat failed for '%s'.", filepath);
                writeLog(message, 1, 0);
                fprintf(stderr, "ERROR: fstat failed for '%s'\n", filepath);
                fclose(f);
                return -1;
        }

        curl_global_init(CURL_GLOBAL_DEFAULT);
        c = curl_easy_init();
        if (!c) {
                fclose(f);
                curl_global_cleanup();
                return -1;
        }

        hdrs = curl_slist_append(NULL, "Content-Type: application/json");
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(c, CURLOPT_URL, url);
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_READFUNCTION, file_read_cb);
        curl_easy_setopt(c, CURLOPT_READDATA, f);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)st.st_size);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &rb);

        /* DEBUG: verbose output to stderr */
        curl_easy_setopt(c, CURLOPT_VERBOSE, 1L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);

        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, push_progress);
        CURLcode res = curl_easy_perform(c);
        if (res != CURLE_OK) {
                snprintf(message, sizeof message, "[push_json] curl_easy_perform failed: %s.", curl_easy_strerror(res));
                writeLog(message, 1, 0);
                fprintf(stderr, "curl_easy_perform failed: %s\n", curl_easy_strerror(res));
        } else {
                long http_code = 0;
                curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http_code);
                snprintf(message, sizeof message, "[push_json] HTTP status: '%ld'.", http_code);
                writeLog(message, 0, 0);
                fprintf(stderr, "HTTP status: %ld\n", http_code);
                if (rb.len)
                        fprintf(stderr, "Response body: %s\n", rb.data);
                rc = (http_code >= 200 && http_code < 300) ? 0 : -1;
        }

        free(rb.data);
        curl_slist_free_all(hdrs);
        curl_easy_cleanup(c);
        curl_global_cleanup();
        fclose(f);
        return rc;
}

int post_metrics_file_stream(const char *url, const char *filepath) {
    char message[512];
        CURL *c = NULL;
        struct curl_slist *hdrs = NULL;
        FILE *f = NULL;
        struct stat st;
        struct resp_buf rb = { .data = NULL, .len = 0 };
        int rc = -1;

        f = fopen(filepath, "rb");
        if (!f) {
                snprintf(message, sizeof message, "[push_metrics] Can not open file '%s'.", filepath);
                writeLog(message, 1, 0);
                fprintf(stderr, "ERROR: cannot open file '%s'\n", filepath);
                return -1;
        }
        if (fstat(fileno(f), &st) != 0) {
                snprintf(message, sizeof message, "[push_metrics] fstat failed for '%s'.", filepath);
                writeLog(message, 1, 0);
                fprintf(stderr, "ERROR: fstat failed for '%s'\n", filepath);
                fclose(f);
                return -1;
        }

        curl_global_init(CURL_GLOBAL_DEFAULT);
        c = curl_easy_init();
        if (!c) {
                fclose(f);
                curl_global_cleanup();
                return -1;
        }
        hdrs = curl_slist_append(NULL, "Content-Type: text/plain; version=0.0.4; charset=utf-8");
        // If you want to use the newer OpenMetrics format
        // hdrs = curl_slist_append(NULL, "Content-Type: application/openmetrics-text; version=1.0.0; charset=utf-8");
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(c, CURLOPT_URL, url);
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_READFUNCTION, file_read_cb);
        curl_easy_setopt(c, CURLOPT_READDATA, f);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)st.st_size);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &rb);

        /* DEBUG: verbose output to stderr */
        curl_easy_setopt(c, CURLOPT_VERBOSE, 1L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);

        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, push_progress);
        CURLcode res = curl_easy_perform(c);
        if (res != CURLE_OK) {
                snprintf(message, sizeof message, "[push_metrics] curl_easy_perform failed: %s.", curl_easy_strerror(res));
                writeLog(message, 1, 0);
                fprintf(stderr, "curl_easy_perform failed: %s\n", curl_easy_strerror(res));
        } else {
                long http_code = 0;
                curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http_code);
                snprintf(message, sizeof message, "[push_metrics] HTTP status: '%ld'.", http_code);
                writeLog(message, 1, 0);
                fprintf(stderr, "HTTP status: %ld\n", http_code);
                if (rb.len)
                        fprintf(stderr, "Response body: %s\n", rb.data);
                rc = (http_code >= 200 && http_code < 300) ? 0 : -1;
        }

        free(rb.data);
        curl_slist_free_all(hdrs);
        curl_easy_cleanup(c);
        curl_global_cleanup();
        fclose(f);
        return rc;
}


int post_file_stream(const char *url, const char *filepath, const char *hostname) {
    char message[512];
        CURL *c = NULL;
        struct curl_slist *hdrs = NULL;
        FILE *f = NULL;
        struct stat st;
        struct resp_buf rb = { .data = NULL, .len = 0 };
        int rc = -1;
        char hostname_header[strlen(hostname) + sizeof("X-Hostname: ")];

        snprintf(hostname_header, sizeof(hostname_header), "X-Hostname: %s", hostname);
        f = fopen(filepath, "rb");
        if (!f) {
                snprintf(message, sizeof message,
                         "[push_file] Cannot open file '%s'.", filepath);
                writeLog(message, 1, 0);
                fprintf(stderr, "ERROR: cannot open file '%s'\n", filepath);
                return -1;
        }

        if (fstat(fileno(f), &st) != 0 || !S_ISREG(st.st_mode)) {
                snprintf(message, sizeof message,
                         "[push_file] Invalid file or fstat failed for '%s'.",
                         filepath);
                writeLog(message, 1, 0);
                fclose(f);
                return -1;
        }

        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
                fclose(f);
                return -1;
        }

        c = curl_easy_init();
        if (!c) {
                curl_global_cleanup();
                fclose(f);
                return -1;
        }

        hdrs = curl_slist_append(NULL, "Content-Type: application/gzip");
        if (!hdrs)
                goto cleanup;
        struct curl_slist *new_hdrs = curl_slist_append(hdrs, hostname_header);
        if (!new_hdrs)
                goto cleanup;
        
        hdrs = new_hdrs;

        if (!hdrs) {
                writeLog("[push_file] Failed to create HTTP headers.", 1, 0);
                goto cleanup;
        }

        curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(c, CURLOPT_URL, url);
        curl_easy_setopt(c, CURLOPT_POST, 1L);

        /* Stream file directly from disk */
        curl_easy_setopt(c, CURLOPT_READFUNCTION, file_read_cb);
        curl_easy_setopt(c, CURLOPT_READDATA, f);
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE,
                         (curl_off_t)st.st_size);

        /* Capture HTTP response */
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &rb);

        /* Debug and timeout */
        curl_easy_setopt(c, CURLOPT_VERBOSE, 1L);
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 300L);

        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, push_progress);
        CURLcode res = curl_easy_perform(c);

        if (res != CURLE_OK) {
                snprintf(message, sizeof message,
                         "[push_file] curl_easy_perform failed: %s.",
                         curl_easy_strerror(res));
                writeLog(message, 1, 0);
                fprintf(stderr, "curl_easy_perform failed: %s\n",
                        curl_easy_strerror(res));
        } else {
                long http_code = 0;
                curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http_code);

                snprintf(message, sizeof message,
                         "[push_file] HTTP status: '%ld'.", http_code);
                writeLog(message, 1, 0);

                fprintf(stderr, "HTTP status: %ld\n", http_code);

                if (rb.len && rb.data)
                        fprintf(stderr, "Response body: %s\n", rb.data);

                rc = (http_code >= 200 && http_code < 300) ? 0 : -1;
        }

cleanup:
        free(rb.data);
        curl_slist_free_all(hdrs);
        curl_easy_cleanup(c);
        curl_global_cleanup();
        fclose(f);

        return rc;
}

static void run_heal_rechecks(void)
{
    for (unsigned int i = 0; i < 16 && !almond_stop_requested(); ++i) {
        if (pthread_mutex_trylock(&mtx) != 0)
            return;
        if (plugin_workers) {
            pthread_mutex_unlock(&mtx);
            return;
        }
        int id;
        char *name;
        if (!heal_take_recheck(&id, &name)) {
            pthread_mutex_unlock(&mtx);
            return;
        }

        PluginItem *item = g_plugins && id >= 0 && id < g_plugin_count
            ? g_plugins[id] : NULL;
        if (item && item->active && item->name && strcmp(item->name, name) == 0) {
            run_plugin_check(item, false);
            if (timeScheduler) {
                for (int j = 0; scheduler && j < decCount; ++j) {
                    if (scheduler[j].id == id) {
                        scheduler[j].timestamp = item->nextRun;
                        break;
                    }
                }
                rescheduleChecks();
                ++tspr;
            }
        }
        free(name);
        pthread_mutex_unlock(&mtx);
    }
}

static void push_exports_if_due(uint64_t *last_push)
{
    char url[1024] = {0};
    char *json_path = NULL, *metrics_path = NULL, *tar_path = NULL;
    char *hostname = NULL, *store = NULL, *excluded_metrics = NULL;

    pthread_mutex_lock(&plugin_cycle_mutex);
    uint64_t now = almond_monotonic_ms();
    if (almond_stop_requested() || !(use_push || use_metrics_push || use_file_push) ||
        now - *last_push < (uint64_t)push_interval * 1000) {
        pthread_mutex_unlock(&plugin_cycle_mutex);
        flushLog();
        return;
    }
    build_push_url(url, sizeof url, push_url, push_port, "/receive");
    if (url[0] && use_push && asprintf(&json_path, "%s/%s", dataDir, jsonFileName) < 0)
        writeLog("Could not allocate the JSON push path.", 2, 0);
    if (url[0] && use_metrics_push && asprintf(&metrics_path, "%s/%s", storeDir, metricsFileName) < 0)
        writeLog("Could not allocate the metrics push path.", 2, 0);
    if (url[0] && use_file_push) {
        store = strdup(storeDir);
        excluded_metrics = strdup(metricsFileName);
        hostname = strdup(hostName);
        if (!store || !excluded_metrics || !hostname ||
            asprintf(&tar_path, "%s/store_files.tar.gz", dataDir) < 0)
            writeLog("Could not allocate the store archive push paths.", 2, 0);
    }
    pthread_mutex_unlock(&plugin_cycle_mutex);

    if (!url[0])
        writeLog("Failed to build push URL.", 1, 0);
    if (json_path && !almond_stop_requested()) {
        int result = post_json_file_stream(url, json_path);
        writeLog(result == 0 ? "Data pushed successfully." : "Failed to push data.", result == 0 ? 0 : 2, 0);
    }
    if (metrics_path && !almond_stop_requested()) {
        int result = post_metrics_file_stream(url, metrics_path);
        writeLog(result == 0 ? "Metrics pushed successfully." : "Failed to push metrics.", result == 0 ? 0 : 2, 0);
    }
    if (tar_path && !almond_stop_requested()) {
        if (create_tar_archive(tar_path, store, excluded_metrics) != 0)
            writeLog("Failed to create tar archive for store directory.", 2, 0);
        else {
            int result = post_file_stream(url, tar_path, hostname);
            writeLog(result == 0 ? "Store files archive pushed successfully." :
                                  "Failed to push store files archive.", result == 0 ? 0 : 2, 0);
            if (unlink(tar_path) != 0)
                writeLog("Failed to delete temporary tar file.", 1, 0);
        }
    }
    free(json_path);
    free(metrics_path);
    free(tar_path);
    free(hostname);
    free(store);
    free(excluded_metrics);
    *last_push = almond_monotonic_ms();
    flushLog();
}

void scheduleChecks(void)
{
    uint64_t last_push = almond_monotonic_ms();

    if (almond_stop_requested())
        return;
    pthread_mutex_lock(&plugin_cycle_mutex);
    logInfo("Almond started successfully. Ready to schedule checks.", 0, 0);
    writeLog(timeScheduler ? "Start time based scheduler..." :
                             "Start classic scheduler timer...", 0, 0);
    flushLog();
    pthread_mutex_unlock(&plugin_cycle_mutex);

    while (!almond_stop_requested()) {
        pthread_mutex_lock(&plugin_cycle_mutex);
        pthread_mutex_lock(&mtx);
        if (!plugin_workers)
            checkApiCmds();
        pthread_mutex_unlock(&mtx);
        if (!almond_stop_requested())
            run_heal_rechecks();
        if (!almond_stop_requested() && !external_scheduler)
            runPluginThreads(decCount);
        int wait_ms = timeScheduler ? 1000 : schedulerSleep;
        pthread_mutex_unlock(&plugin_cycle_mutex);
        if (almond_stop_requested())
            break;
        almond_sleep_ms(wait_ms);
        if (almond_stop_requested())
            break;
        pthread_mutex_lock(&plugin_cycle_mutex);
        bool published = false;
        if (checkPluginFileStat(pluginDeclarationFile, tPluginFile, 0)) {
            writeLog("Detected change of plugins file.", 0, 0);
            published = reload_plugin_configuration(true) == 0;
            if (!published)
                writeLog("Plugin reload failed. Keeping the current checks.", 1, 0);
        }
        pthread_mutex_lock(&mtx);
        if (!almond_stop_requested() && (!timeScheduler || tspr > 0)) {
            tspr = 0;
            if (!published)
                publish_plugin_results();
        }
        pthread_mutex_unlock(&mtx);
        time_t now = time(NULL);
        if (!almond_stop_requested() && enableGardener && now >= tnextGardener) {
            executeGardener();
            tnextGardener = now + gardenerInterval;
        }
        if (!almond_stop_requested() && enableClearDataCache && now >= tnextClearDataCache) {
            clearDataCache();
            tnextClearDataCache = now + clearDataCacheInterval;
        }
        pthread_mutex_unlock(&plugin_cycle_mutex);
        push_exports_if_due(&last_push);
        pthread_mutex_lock(&plugin_cycle_mutex);
        pthread_mutex_lock(&mtx);
        if (!almond_stop_requested() && truncateLog) {
            if (trunc_time == 0)
                check_file_truncation();
            trunc_time = (trunc_time + 1) % 10;
        }
        pthread_mutex_unlock(&mtx);
        pthread_mutex_unlock(&plugin_cycle_mutex);
    }
}

int isConstantsEnabled () {
	FILE *file = NULL;
	char line[10];
	char *searchString = "enable";

	file = fopen("/etc/almond/memalloc.conf", "r");
	if (file == NULL) {
		printf("No constants file will be used.\n");
		writeLog("No memalloc.conf file was found.", 1, 1);
		return 0;
	}
	while (fgets(line, sizeof(line), file)) {
		if (strstr(line, searchString)) {
			writeLog("Constants file is enabled.", 0, 1);
			fclose(file);
			return 1;
			break;
		}
	}
	fclose(file);
	return 0;
}

void initLogMessages() {
	for (int i = 0; i < 5; i++) {
		logmessage_id[i] = 0;
	}
}

void initialLogging() {
	openLog("/var/log/almond");
        printf("Starting almond version %s.\n", VERSION);
        initConstants();
        writeLog("Almond constants initialized.", 0, 1);
        writeLog("Starting almond (" VERSION ")...", 0, 1);
}


int loadConfiguration() {
	heal_set_reload_in_progress(true);
	int retVal = getConfigurationValues();
        if (retVal == 0) {
                logInfo("Configuration read ok.", 0, 1);
        }
        else {
                logError("Could not load configuration, due to corruption or memory allocation failure.", 1, 1);
			heal_set_reload_in_progress(false);
				return 1;
        }
        int heal_result = heal_reload_config();
	heal_set_reload_in_progress(false);
        return heal_result == 0 ? 0 : 2;
}

void initLoggerThread(void)
{
    logInfo("Initiate plugins.", 0, 0);
    flushLog();
}

int loadPlugins() {
	decCount = countDeclarations(pluginDeclarationFile);
        //threadIds = (unsigned short*)malloc((size_t)decCount * sizeof(unsigned short));
        for (int i = 0; i < decCount; i++) {
                threadIds[i] = 0;
        }
        /*g_plugins = (PluginItem *)malloc((size_t)sizeof(PluginItem) * decCount);
        declaration_size = (size_t)decCount;
        if (!g_plugins) {
                perror ("Error allocating memory");
                writeLog("Error allocating memory - PluginItem.", 2, 0);
                abort();
        }
        printf("Declarations initiated.\n");
        for (int i = 0; i < decCount; i++) {
                g_plugins[i].name = malloc((size_t)pluginitemname_size + 1);
                if (g_plugins[i].name == NULL) {
                        logError("Failed to allocate g_plugins.", 2, 0);
                        exit(2);
                }
                else
                        g_plugins[i].name[0] = '\0';
                g_plugins[i].description = malloc((size_t)pluginitemdesc_size + 1);
                if (g_plugins[i].description == NULL){
                        logError("Failed to allocate g_plugins.", 2, 0);
                        exit(2);
                }
                else
                        g_plugins[i].description[0] = '\0';
                g_plugins[i].command = malloc((size_t)pluginitemcmd_size + 1);
                if (g_plugins[i].command == NULL) {
                        logError("Failed to allocate g_plugins.", 2, 0);
                        exit(2);
                }
                else
                        g_plugins[i].command[0] = '\0';
        }*/
	//init_plugins(pluginDeclarationFile, &declaration_size);
	init_plugins();
        logInfo("Declarations read.", 0, 0);
        /*outputs = malloc((size_t)sizeof(PluginOutput)*decCount);
        if (!outputs){
                perror("Error allocating memory");
                writeLog("Error allocating memory - PluginOutput.", 2, 0);
                abort();
        }*/
        for (size_t i = 0; i < decCount; ++i) {
    		//plugin_output_init(&outputs[i]);
	}
        /*for (int i = 0; i < decCount; i++) {
                outputs[i].retString = malloc((size_t)pluginoutput_size);
                if (outputs[i].retString == NULL) {
                        logError("Failed to allocate outputs.", 2, 0);
                        exit(2);
                }
                else
                        outputs[i].retString[0] = '\0';
        }*/
        output_size = (size_t)decCount;
        //int pluginDeclarationResult = loadPluginDeclarations(pluginDeclarationFile, 0);
	// This should be deprecated
	int pluginDeclarationResult = 9;
        time_t dummy = time(NULL);
        checkPluginFileStat(pluginDeclarationFile, dummy, 1);
        if (pluginDeclarationResult <= 0){
                logInfo("Problem reading from plugin declaration file.", 1, 0);
        }
        else {
                logInfo("Plugin g_plugins file loaded.", 0, 0);
        }
	//printf("DEBUG: pluginDeclarationResult = %d\n", pluginDeclarationResult);
	return 0;
}

void apiReload() {
        // Reinitiate all Almond vars, copy needed if failed?
        writeLog("Received API call to reload Almond configuration.", 0, 0);
        if (loadConfiguration() != 0) {
                constructSocketMessage("almond_reload", "failed");
                writeLog("Failed to reload Almond configuration from API call.", 1, 0);
        }
        else {
                constructSocketMessage("almond_reload", "true");
                writeLog("Almond configuration reloaded from API call.", 0, 0);
        }
}


static int init_system(void) {
        initialLogging();
        int configResult = loadConfiguration();
        if (configResult == 2) {
                logInfo("Starting monitoring with no valid heal.conf.", 1, 1);
        }
        else if (configResult != 0) {
                logError("Failed to load configuration", 1, 1);
                return 1;
        }
        else
                printf("Configuration read.\n");

        if (strcmp(hostName, "None") == 0) {
                char *tempHost = almond_hostname();
                snprintf(hostName, 255, "%s", tempHost ? tempHost : "unknown");
                free(tempHost);
        }
        writeLog("Initiate logger thread.", 0, 1);
        initLoggerThread();
	if (autoDetectPlugins) {
                writeLog("Running plugin autodetection script.", 0, 0);
                if (autodetect_plugins() > 0) {
                        writeLog("Autodetect plugins failed.", 1, 0);
                }
                else {
                        writeLog("Autodetect plugins script ran successfully,", 0, 0);
                }
        }
	if (autoMemoryOptimization) {
                writeLog("Running memory optimization script.", 0, 0);
                if (auto_memory_optimization(passiveMemoryOptimization) > 0) {
                        writeLog("Auto memory optimization script failed.", 1, 0);
                }
                else {
                        writeLog("Auto memory optimization script ran successfully.", 0, 0);
                }
        }
        threadIds = calloc(MAX_PLUGINS, sizeof *threadIds);
        if (!threadIds || initTimeScheduler(false) != 0) {
                logError("Could not allocate plugin scheduler state.", 2, 0);
                return 2;
        }
        writeLog("Initiate alerter", 0, 0);
        alert_config_init(&alert_config);
        if (alert_config_load(NULL, &alert_config) != 0)
                writeLog("Alerting configuration was not loaded; alerts remain disabled until configured.", 1, 0);
        if (!send_alerts_to_slack)
                send_alerts_to_slack = alert_config.send_alerts_to_slack;
        if (!send_alerts_to_email)
                send_alerts_to_email = alert_config.send_alerts_to_email;
        checkPluginFileStat(pluginDeclarationFile, 0, 1);
        if (init_plugins() != 0) {
                logError("Failed to initiate plugins", 2, 0);
                flushLog();
                return 2;
        }
        declaration_size = output_size = getPluginCount();
        flushLog();
	if (enableCollector && save_inventory) {
                char now_str[32];
                get_iso_timestamp(now_str, sizeof(now_str));
                struct json_object *inventory_obj = json_object_new_object();
                json_object_object_add(inventory_obj, "name", json_object_new_string(hostName));
                json_object_object_add(inventory_obj, "timestamp", json_object_new_string(now_str));
                struct json_object *info = get_system_info(collector_verbose);
                if (info && inventoryFileName != 0) {
                        json_object_object_add(inventory_obj, "system", info);
                        struct json_object *changes_array = NULL;
                        struct json_object *old_obj = json_object_from_file(inventoryFileName);
                        if (old_obj == NULL && errno != ENOENT) {
                                writeLog("Could not read existing inventory file (permissions or syntax error)", 1, 0);
                        }
                        if (old_obj != NULL) {
                                struct json_object *existing_changes = NULL;
                                if (json_object_object_get_ex(old_obj, "changes", &existing_changes)) {
                                        changes_array = json_tokener_parse(json_object_to_json_string(existing_changes));
                                } else {
                                        changes_array = json_object_new_array();
                                }

                                struct json_object *old_sys = NULL;
                                if (json_object_object_get_ex(old_obj, "system", &old_sys)) {
                                        compare_json_nodes(old_sys, info, "system", changes_array, now_str);
                                }
                                json_object_put(old_obj);
                        }
                        else {
                                changes_array = json_object_new_array();
                        }
                        json_object_object_add(inventory_obj, "changes", changes_array);
                        if (json_object_to_file_ext(inventoryFileName, inventory_obj, JSON_C_TO_STRING_PRETTY) != 0) {
                                snprintf(infostr, infostr_size, "Failed to write to inventory file '%s'.", inventoryFileName);
                                writeLog(trim(infostr), 1, 0);
                        }
                        else {
                                snprintf(infostr, infostr_size, "Inventory file written to '%s'.", inventoryFileName);
                                writeLog(trim(infostr), 0, 0);
                        }
                }
                else {
                        writeLog("Inventory could not be collected", 1, 0);
                }
                json_object_put(inventory_obj);
		flushLog();
        }
        if (!almond_stop_requested())
                initScheduler(decCount, initSleep, false);
        return 0;
}

static void run_check_loop(void) {
    while (!almond_stop_requested()) {
        scheduleChecks();
    }
}

static void shutdown_system(void) {
        switch (shutdown_reason) {
                case SR_SIGINT:
                        writeLog("Caught SIGINT, exiting program.", 0, 0);
                        break;
                case SR_SIGKILL:
                        writeLog("Caught SIGKILL, exiting program.", 0, 0);
                        break;
                default:
                        writeLog("Normal program termination.", 0, 0);
                        break;
        }
        sig_exit_app();
        alert_config_free(&alert_config);
        if (threadIds) {
                free(threadIds);
                threadIds = NULL;
        }

}

int main(void)
{
    almond_metrics_started();
    int error = almond_start_signal_waiter();
    if (error) {
        fprintf(stderr, "Cannot start shutdown signal waiter: %s\n", strerror(error));
        return EXIT_FAILURE;
    }
    int result = init_system();
    if (result != 0)
        return result;

    run_check_loop();
    int received = almond_join_signal_waiter();
    is_stopping = 1;
    shutdown_reason = received == SIGINT ? SR_SIGINT :
                      received == SIGTERM ? SR_SIGTERM : SR_NORMAL;
    shutdown_system();
    return EXIT_SUCCESS;
}
