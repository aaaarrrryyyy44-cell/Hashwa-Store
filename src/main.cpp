#include <SDL2/SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <orbis/libkernel.h>
#include <orbis/Net.h>
#include <orbis/Http.h>
#include <orbis/Sysmodule.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/AppInstUtil.h>
#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <pthread.h>
#include <sys/stat.h>
#include <dirent.h>
#include "json.hpp"
#include "config.h"
#include "lang.h"
#include "ui.h"
#include "settings.h"

// تعريف الدالة الموجودة في ui.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps, Language lang, const DownloadProgress& download_progress, const std::vector<std::string>& downloaded_packages);


extern "C" {
struct BgftInitParams { void* heap; size_t heapSize; };
struct BgftDownloadParam {
    int userId;
    int entitlementType;
    const char* id;
    const char* contentUrl;
    const char* contentExUrl;
    const char* contentName;
    const char* iconPath;
    const char* skuId;
    int option;
    const char* playgoScenarioId;
    const char* releaseDate;
    const char* packageType;
    const char* packageSubType;
    unsigned long packageSize;
};
struct BgftDownloadParamEx { BgftDownloadParam param; unsigned int slot; };
int sceBgftServiceInit(BgftInitParams* params);
int sceBgftServiceIntDownloadRegisterTaskByStorageEx(BgftDownloadParamEx* params, int* taskId);
int sceBgftServiceDownloadStartTask(int taskId);
}

// اتصال شبكة موحد للمكتبة: تحميل وحدات النظام ثم تهيئة Net و HTTP مرة واحدة.
static SDL_AudioDeviceID g_ui_audio = 0;
static void PlayUiTone(int frequency = 720, int duration_ms = 38) {
    if (!g_ui_audio) return;
    const int sample_rate = 22050;
    const int samples = sample_rate * duration_ms / 1000;
    std::vector<Sint16> pcm(samples);
    for (int i = 0; i < samples; ++i) {
        const float envelope = 1.0f - (static_cast<float>(i) / samples);
        pcm[i] = static_cast<Sint16>(std::sin(6.2831853f * frequency * i / sample_rate) * 5000.0f * envelope);
    }
    SDL_QueueAudio(g_ui_audio, pcm.data(), static_cast<Uint32>(pcm.size() * sizeof(Sint16)));
}

static std::string LowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

static std::vector<GameItem> FilterCatalog(const std::vector<GameItem>& source, const std::string& query) {
    if (query.empty()) return source;
    const std::string needle = LowerAscii(query);
    std::vector<GameItem> filtered;
    for (const auto& item : source) {
        const std::string haystack = LowerAscii(item.id + " " + item.title_en + " " + item.title_ar + " " + item.category);
        if (haystack.find(needle) != std::string::npos) filtered.push_back(item);
    }
    return filtered;
}

static char SearchKeyValue(int index) {
    static const char keys[] = "0123456789QWERTYUIOPASDFGHJKL ZXCVBNM";
    if (index >= 0 && index < 37) return keys[index];
    return 0;
}

static std::string SafeFileToken(const std::string& value) {
    std::string token;
    token.reserve(value.size());
    for (unsigned char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '_' || ch == '-') token.push_back(static_cast<char>(ch));
    }
    return token;
}

static int ModalOptionCount(const std::vector<GameItem>& items, int selected_index) {
    if (items.empty() || selected_index < 0 || selected_index >= static_cast<int>(items.size())) return 1;
    const GameItem& item = items[selected_index];
    if (item.item_type == "app") return 1;
    return 2 + static_cast<int>(item.dlcs.size());
}

static int g_net_pool = -1;
static bool g_net_initialized = false;
static int g_http_ctx = -1;
static int g_http_template = -1;

static pthread_mutex_t g_download_mutex = PTHREAD_MUTEX_INITIALIZER;
static bool g_download_active = false;
static pthread_t g_download_thread;
static bool g_download_thread_valid = false;
static uint64_t g_download_received = 0;
static uint64_t g_download_total = 0;
static double g_download_speed = 0.0;
static std::string g_download_status = "Ready";

static void SetDownloadProgress(uint64_t received, uint64_t total, double speed = 0.0) {
    pthread_mutex_lock(&g_download_mutex);
    g_download_received = received;
    g_download_total = total;
    g_download_speed = speed;
    pthread_mutex_unlock(&g_download_mutex);
}

static bool InitializeNetwork() {
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0) return false;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) return false;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0) return false;
    if (sceNetInit() < 0) return false;
    g_net_initialized = true;

    g_net_pool = sceNetPoolCreate("HashwaStoreNet", 256 * 1024, 0);
    if (g_net_pool < 0) return false;

    g_http_ctx = sceHttpInit(g_net_pool, 0, 512 * 1024);
    if (g_http_ctx < 0) {
        sceNetPoolDestroy(g_net_pool);
        g_net_pool = -1;
        return false;
    }

    g_http_template = sceHttpCreateTemplate(
        g_http_ctx, "HashwaStore/1.1", ORBIS_HTTP_VERSION_1_1, 1
    );
    if (g_http_template < 0) {
        sceHttpTerm(g_http_ctx);
        sceNetPoolDestroy(g_net_pool);
        g_http_ctx = -1;
        g_net_pool = -1;
        return false;
    }
    // Brewology package links may redirect to their file host; follow redirects before checking HTTP 200.
    using HttpSetAutoRedirectFn = int32_t (*)(int32_t, int32_t);
    const auto set_auto_redirect = reinterpret_cast<HttpSetAutoRedirectFn>(&sceHttpSetAutoRedirect);
    set_auto_redirect(g_http_template, 1);
    sceHttpSetConnectTimeOut(g_http_template, 20000000);
    sceHttpSetSendTimeOut(g_http_template, 30000000);
    using HttpSetRecvTimeoutFn = int32_t (*)(int32_t, uint32_t);
    const auto set_recv_timeout = reinterpret_cast<HttpSetRecvTimeoutFn>(&sceHttpSetRecvTimeOut);
    set_recv_timeout(g_http_template, 30000000);
    return true;
}

static void ShutdownNetwork() {
    if (g_http_template >= 0) sceHttpDeleteTemplate(g_http_template);
    if (g_http_ctx >= 0) sceHttpTerm(g_http_ctx);
    if (g_net_pool >= 0) sceNetPoolDestroy(g_net_pool);
    g_http_template = g_http_ctx = g_net_pool = -1;
    if (g_net_initialized) { sceNetTerm(); g_net_initialized = false; }
}

// لا نعتبر الطلب ناجحاً إلا بعد HTTP 200 وقراءة بيانات فعلية دون خطأ.
static bool HttpDownloadFile(const std::string& url, const std::string& output_path, bool report_progress = false) {
    if (g_http_template < 0 ||
        (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0)) return false;

    int connId = sceHttpCreateConnectionWithURL(g_http_template, url.c_str(), 1);
    if (connId < 0) return false;

    int reqId = sceHttpCreateRequestWithURL(connId, ORBIS_METHOD_GET, url.c_str(), 0);
    if (reqId < 0) {
        sceHttpDeleteConnection(connId);
        return false;
    }

    bool success = false;
    int statusCode = 0;
    const std::string temp_path = output_path + ".tmp";
    remove(temp_path.c_str());
    if (sceHttpSendRequest(reqId, NULL, 0) >= 0 &&
        sceHttpGetStatusCode(reqId, &statusCode) >= 0 && statusCode == 200) {
        int32_t has_content_length = 0;
        size_t content_length = 0;
        const bool length_known =
            sceHttpGetResponseContentLength(reqId, &has_content_length, &content_length) >= 0 &&
            has_content_length != 0 && content_length > 0;
        auto speed_window_start = std::chrono::steady_clock::now();
        uint64_t speed_window_bytes = 0;
        double current_speed = 0.0;
        if (report_progress) SetDownloadProgress(0, length_known ? static_cast<uint64_t>(content_length) : 0, 0.0);
        std::ofstream file(temp_path.c_str(), std::ios::binary | std::ios::trunc);
        if (file.is_open()) {
            unsigned char buffer[32768];
            uint64_t totalBytes = 0;
            bool readError = false;
            int readBytes = 0;
            while ((readBytes = sceHttpReadData(reqId, buffer, sizeof(buffer))) > 0) {
                file.write(reinterpret_cast<const char*>(buffer), readBytes);
                if (!file.good()) { readError = true; break; }
                totalBytes += static_cast<uint64_t>(readBytes);
                if (report_progress) {
                    speed_window_bytes += static_cast<uint64_t>(readBytes);
                    const auto now = std::chrono::steady_clock::now();
                    const double elapsed = std::chrono::duration<double>(now - speed_window_start).count();
                    if (elapsed >= 0.5) {
                        current_speed = speed_window_bytes / elapsed;
                        SetDownloadProgress(totalBytes, length_known ? static_cast<uint64_t>(content_length) : 0,
                                            current_speed);
                        speed_window_start = now;
                        speed_window_bytes = 0;
                    } else {
                        SetDownloadProgress(totalBytes, length_known ? static_cast<uint64_t>(content_length) : 0, current_speed);
                    }
                }
            }
            file.flush();
            const bool flush_ok = file.good();
            file.close();
            const bool length_ok = !length_known || totalBytes == static_cast<uint64_t>(content_length);
            success = !readError && readBytes == 0 && flush_ok && length_ok && totalBytes > 0;
        }
    }

    sceHttpDeleteRequest(reqId);
    sceHttpDeleteConnection(connId);
    if (success) {
        if (std::rename(temp_path.c_str(), output_path.c_str()) != 0) {
            remove(temp_path.c_str());
            success = false;
        }
    } else {
        remove(temp_path.c_str());
    }
    return success;
}

// تحميل ملفات PKG يستخدم اتصال المكتبة نفسه بعد تهيئته.
bool DownloadPkgFile(const std::string& url, const std::string& output_path) {
    return HttpDownloadFile(url, output_path, true);
}

// تثبيت PKG عبر خدمة النظام BGFT مثل مثبت GoldHEN؛ لا يحذف أي تطبيق موجود.
bool InstallPkgOnPS4(const std::string& pkg_path, const std::string& display_name, std::string& error) {
    static bool modules_ready = false;
    static bool appinst_ready = false;
    static bool bgft_ready = false;
    static void* bgft_heap = nullptr;
    if (!modules_ready) {
        int rc = static_cast<int>(sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_APP_INST_UTIL));
        if (rc != 0) { error = "AppInstUtil module failed: " + std::to_string(rc); return false; }
        rc = static_cast<int>(sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_BGFT));
        if (rc != 0) { error = "BGFT module failed: " + std::to_string(rc); return false; }
        modules_ready = true;
    }
    if (!appinst_ready) {
        const int rc = sceAppInstUtilInitialize();
        if (rc != 0) { error = "AppInstUtil initialization failed: " + std::to_string(rc); return false; }
        appinst_ready = true;
    }
    char title_id[16] = {};
    int is_app = 0;
    int rc = sceAppInstUtilGetTitleIdFromPkg(pkg_path.c_str(), title_id, &is_app);
    if (rc != 0 || title_id[0] == '\0') {
        error = "The downloaded file is not a valid PS4 PKG";
        return false;
    }
    if (std::strcmp(title_id, APP_TITLE_ID) == 0) {
        error = "The store cannot replace itself while running";
        return false;
    }
    if (!bgft_ready) {
        bgft_heap = std::calloc(1, 1024 * 1024);
        if (!bgft_heap) { error = "Not enough memory for the installer"; return false; }
        BgftInitParams init = {};
        init.heap = bgft_heap;
        init.heapSize = 1024 * 1024;
        rc = sceBgftServiceInit(&init);
        if (rc != 0) { error = "BGFT initialization failed: " + std::to_string(rc); return false; }
        bgft_ready = true;
    }
    // BGFT runs outside the app sandbox: /data maps to /user/data for the system service.
    std::string system_path = pkg_path;
    if (system_path.compare(0, 6, "/data/") == 0) system_path = "/user" + system_path;
    BgftDownloadParamEx params = {};
    params.slot = 0;
    params.param.entitlementType = 5;
    params.param.id = "";
    params.param.contentUrl = system_path.c_str();
    params.param.contentName = display_name.c_str();
    params.param.option = 0x2; // invisible local-copy task; system install notification remains visible
    params.param.playgoScenarioId = "0";
    int task_id = -1;
    rc = sceBgftServiceIntDownloadRegisterTaskByStorageEx(&params, &task_id);
    if (static_cast<unsigned int>(rc) == 0x80990088u || static_cast<unsigned int>(rc) == 0x80990015u) {
        error = "This title is already installed; the store will not remove it automatically";
        return false;
    }
    if (rc != 0) {
        char message[96];
        std::snprintf(message, sizeof(message), "Could not register install (0x%08X)", static_cast<unsigned int>(rc));
        error = message;
        return false;
    }
    rc = sceBgftServiceDownloadStartTask(task_id);
    if (rc != 0) {
        char message[96];
        std::snprintf(message, sizeof(message), "Could not start install (0x%08X)", static_cast<unsigned int>(rc));
        error = message;
        return false;
    }
    std::cout << "BGFT install started: " << title_id << " task " << task_id << std::endl;
    return true;
}


struct DownloadTaskData {
    std::string url;
    std::string path;
    std::string title;
};
static void SetDownloadStatus(const std::string& status) {
    pthread_mutex_lock(&g_download_mutex);
    g_download_status = status;
    pthread_mutex_unlock(&g_download_mutex);
}

static DownloadProgress GetDownloadProgress() {
    DownloadProgress info;
    pthread_mutex_lock(&g_download_mutex);
    info.status = g_download_status;
    info.received_bytes = g_download_received;
    info.total_bytes = g_download_total;
    info.speed_bytes_per_second = g_download_speed;
    info.active = g_download_active;
    pthread_mutex_unlock(&g_download_mutex);
    return info;
}

static void* DownloadInstallWorker(void* opaque) {
    DownloadTaskData* task = static_cast<DownloadTaskData*>(opaque);
    if (DownloadPkgFile(task->url, task->path)) {
        std::string error;
        if (InstallPkgOnPS4(task->path, task->title, error))
            SetDownloadStatus("Install task submitted to PS4: " + task->title);
        else
            SetDownloadStatus("Downloaded, install not started: " + error);
    } else {
        SetDownloadStatus("Download failed - network, server, or incomplete file");
    }
    pthread_mutex_lock(&g_download_mutex);
    g_download_active = false;
    pthread_mutex_unlock(&g_download_mutex);
    delete task;
    return nullptr;
}

static bool StartDownloadAndInstall(const std::string& url, const std::string& path, const std::string& title) {
    pthread_mutex_lock(&g_download_mutex);
    if (g_download_active) {
        g_download_status = "A download is already running";
        pthread_mutex_unlock(&g_download_mutex);
        return false;
    }
    const bool reap_previous = g_download_thread_valid;
    const pthread_t previous_thread = g_download_thread;
    g_download_thread_valid = false;
    pthread_mutex_unlock(&g_download_mutex);
    if (reap_previous) pthread_join(previous_thread, nullptr);

    pthread_mutex_lock(&g_download_mutex);
    g_download_active = true;
    g_download_status = "Downloading: " + title;
    g_download_received = 0;
    g_download_total = 0;
    g_download_speed = 0.0;
    pthread_mutex_unlock(&g_download_mutex);

    DownloadTaskData* task = new DownloadTaskData{url, path, title};
    pthread_t thread;
    const int rc = pthread_create(&thread, nullptr, DownloadInstallWorker, task);
    if (rc != 0) {
        delete task;
        pthread_mutex_lock(&g_download_mutex);
        g_download_active = false;
        g_download_status = "Could not start download worker";
        pthread_mutex_unlock(&g_download_mutex);
        return false;
    }
    pthread_mutex_lock(&g_download_mutex);
    g_download_thread = thread;
    g_download_thread_valid = true;
    pthread_mutex_unlock(&g_download_mutex);
    return true;
}



static std::vector<std::string> ListDownloadedPackages() {
    std::vector<std::string> packages;
    DIR* directory = opendir("/data/HashwaStore/downloads");
    if (!directory) return packages;
    struct dirent* entry = nullptr;
    while ((entry = readdir(directory)) != nullptr && packages.size() < 8) {
        const std::string name = entry->d_name;
        if (name.size() < 5 || name.substr(name.size() - 4) != ".pkg") continue;
        const std::string path = std::string("/data/HashwaStore/downloads/") + name;
        struct stat info = {};
        if (stat(path.c_str(), &info) != 0 || info.st_size <= 0) continue;
        char line[220];
        std::snprintf(line, sizeof(line), "%s  |  %.1f MB", name.c_str(),
                      static_cast<double>(info.st_size) / (1024.0 * 1024.0));
        packages.push_back(line);
    }
    closedir(directory);
    return packages;
}

int main(int argc, char* argv[]) {
    // سجل تشخيصي لمعرفة سبب توقف التطبيق على الجهاز الحقيقي.
    std::ofstream startup_log("/data/HashwaStore_startup.log", std::ios::app);
    auto log_error = [&](const char* stage) {
        if (startup_log.is_open()) {
            startup_log << stage << ": " << SDL_GetError() << std::endl;
            startup_log.flush();
        }
    };

    // جهّز مجلد البيانات واختبر اتصال المكتبة بمصدر الكتالوج عند بدء التشغيل.
    mkdir("/data/HashwaStore", 0777);
    bool network_ready = InitializeNetwork();
    if (startup_log.is_open()) {
        startup_log << "Network initialization: " << (network_ready ? "OK" : "FAILED") << std::endl;
        startup_log.flush();
    }
    std::vector<GameItem> games, apps;
    if (network_ready) {
        const std::string pending_catalog = "/data/HashwaStore/games.json.pending";
        const bool downloaded = HttpDownloadFile(URL_GAMES_JSON, pending_catalog);
        bool catalog_valid = false;
        if (downloaded) {
            nlohmann::json pending_json;
            try {
                std::ifstream pending_file(pending_catalog.c_str());
                pending_file >> pending_json;
                catalog_valid = pending_json.is_object() &&
                    pending_json.contains("games") && pending_json["games"].is_array() &&
                    !pending_json["games"].empty();
                if (catalog_valid) {
                    nlohmann::json compatible_items = nlohmann::json::array();
                    for (const auto& item : pending_json["games"]) {
                        if (!item.is_object()) continue;
                        const std::string id = item.value("id", std::string());
                        const std::string cover_url = item.value("cover_url", std::string());
                        const std::string item_type = item.value("item_type", std::string("game"));
                        if (id.empty() || item_type == "app" || cover_url.empty()) continue;
                        struct stat cover_info = {};
                        const std::string cover_path = std::string("/app0/assets/") + id + ".bmp";
                        if (stat(cover_path.c_str(), &cover_info) == 0 && cover_info.st_size > 1000)
                            compatible_items.push_back(item);
                    }
                    catalog_valid = !compatible_items.empty();
                    if (catalog_valid) pending_json["games"] = compatible_items;
                }
            } catch (...) { catalog_valid = false; }
            if (catalog_valid) {
                std::ofstream normalized(pending_catalog.c_str(), std::ios::trunc);
                if (normalized.is_open()) {
                    normalized << pending_json.dump(2);
                    normalized.close();
                    catalog_valid = normalized.good() &&
                        (std::rename(pending_catalog.c_str(), "/data/HashwaStore/games.json") == 0);
                } else catalog_valid = false;
            }
            if (!catalog_valid) remove(pending_catalog.c_str());
        }
        if (startup_log.is_open()) {
            startup_log << "Catalog HTTP fetch: " << (catalog_valid ? "OK" : "FAILED - kept last valid cache") << std::endl;
            startup_log.flush();
        }
    }

    // Always try the last saved catalog, even when the network is offline.
    {
        std::ifstream catalog_file("/data/HashwaStore/games.json");
        if (!catalog_file.is_open()) catalog_file.open("/app0/games.json");
        if (catalog_file.is_open()) {
            try {
                nlohmann::json catalog;
                catalog_file >> catalog;
                if (catalog.contains("games") && catalog["games"].is_array()) {
                    for (const auto& item : catalog["games"]) {
                        GameItem game;
                        game.id = item.value("id", std::string());
                        game.item_type = item.value("item_type", std::string("game"));
                        game.title_ar = item.value("title_ar", std::string());
                        game.title_en = item.value("title_en", std::string());
                        game.category = item.value("category", std::string());
                        game.version = item.value("version", std::string());
                        game.size = item.value("size", std::string());
                        game.rating = item.value("rating", std::string("N/A"));
                        game.players = item.value("players", std::string("N/A"));
                        game.age_rating = item.value("age_rating", std::string("Not rated"));
                        game.description = item.value("description", std::string());
                        if (item.contains("dlc_list") && item["dlc_list"].is_array()) {
                            for (const auto& dlc : item["dlc_list"]) {
                                DlcItem entry;
                                entry.name_ar = dlc.value("name_ar", std::string());
                                entry.name_en = dlc.value("name_en", std::string());
                                entry.size = dlc.value("size", std::string());
                                entry.url = dlc.value("url", std::string());
                                game.dlcs.push_back(entry);
                            }
                        }
                        game.cover_url = item.value("cover_url", std::string());
                        struct stat cover_info = {};
                        const std::string local_cover = std::string("/app0/assets/") + game.id + ".bmp";
                        if (game.item_type != "app" &&
                            (game.cover_url.empty() || stat(local_cover.c_str(), &cover_info) != 0 || cover_info.st_size <= 1000))
                            continue;
                        game.bg_url = item.value("bg_url", std::string());
                        game.base_pkg = item.value("base_pkg_url", std::string());
                        game.update_pkg = item.value("update_pkg_url", std::string());
                        if (game.item_type == "app") {
                            // Never show an app unless the catalog explicitly verifies support
                            // for this console firmware. Unknown compatibility is treated as unsafe.
                            bool firmware_verified = false;
                            if (item.contains("supported_firmware") && item["supported_firmware"].is_array()) {
                                for (const auto& firmware : item["supported_firmware"]) {
                                    if (firmware.is_string() && firmware.get<std::string>() == "13.50") {
                                        firmware_verified = true;
                                        break;
                                    }
                                }
                            }
                            if (firmware_verified) apps.push_back(game);
                        } else {
                            games.push_back(game);
                        }
                    }
                }
                if (startup_log.is_open()) {
                    startup_log << "Catalog parsed from local cache: " << games.size() << " games, " << apps.size() << " apps" << std::endl;
                    startup_log.flush();
                }
            } catch (const std::exception& e) {
                if (startup_log.is_open()) {
                    startup_log << "Catalog JSON parse failed: " << e.what() << std::endl;
                    startup_log.flush();
                }
                games.clear();
            }
        } else if (startup_log.is_open()) {
            startup_log << "No cached catalog available" << std::endl;
            startup_log.flush();
        }
    }

    // افتح يد البلايستيشن عبر ScePad قبل SDL؛ لا نسمح لـ SDL بامتلاك
    // جهاز التحكم لأن القراءة الأصلية هي المسار المعتمد على PS4.
    int native_pad = -1;
    int native_user_id = -1;
    bool user_service_ready = false;
    const int pad_init_rc = scePadInit();
    if (startup_log.is_open()) startup_log << "scePadInit rc: " << pad_init_rc << std::endl;
    if (pad_init_rc >= 0) {
        OrbisUserServiceInitializeParams user_params = {};
        user_params.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
        const int user_init_rc = sceUserServiceInitialize(&user_params);
        if (startup_log.is_open()) startup_log << "sceUserServiceInitialize rc: " << user_init_rc << std::endl;
        if (user_init_rc >= 0) {
            user_service_ready = true;
            const int initial_user_rc = sceUserServiceGetInitialUser(&native_user_id);
            if (startup_log.is_open()) startup_log << "sceUserServiceGetInitialUser rc: " << initial_user_rc << " user: " << native_user_id << std::endl;
            if (initial_user_rc >= 0)
                native_pad = scePadOpen(native_user_id, ORBIS_PAD_PORT_TYPE_STANDARD, 0, NULL);
        }
    }
    if (startup_log.is_open()) {
        startup_log << "Native ScePad handle: " << native_pad << std::endl;
        startup_log.flush();
    }
    uint32_t previous_pad_buttons = 0;
    uint32_t pad_direction_started[4] = {};
    uint32_t pad_direction_last_repeat[4] = {};

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        log_error("SDL_Init video failed");
        if (native_pad >= 0) scePadClose(native_pad);
        if (user_service_ready) sceUserServiceTerminate();
        return -1;
    }
    SDL_EventState(SDL_CONTROLLERBUTTONDOWN, SDL_ENABLE);

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
        SDL_AudioSpec audio_spec = {};
        audio_spec.freq = 22050;
        audio_spec.format = AUDIO_S16SYS;
        audio_spec.channels = 1;
        audio_spec.samples = 512;
        g_ui_audio = SDL_OpenAudioDevice(nullptr, 0, &audio_spec, nullptr, 0);
        if (g_ui_audio) SDL_PauseAudioDevice(g_ui_audio, 0);
        else log_error("SDL audio device unavailable; continuing without UI sounds");
    } else {
        log_error("SDL audio subsystem unavailable; continuing without UI sounds");
    }

    SDL_Window* window = SDL_CreateWindow(
        APP_NAME_EN,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_WIDTH, SCREEN_HEIGHT,
        SDL_WINDOW_FULLSCREEN
    );
    if (!window) {
        log_error("SDL_CreateWindow failed");
        SDL_Quit();
        return -1;
    }

    // جرّب المسرّع أولاً، ثم استخدم الرسم البرمجي إذا لم يدعمه الجهاز.
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        log_error("Accelerated renderer failed; trying software renderer");
        SDL_ClearError();
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        log_error("Software renderer failed");
        SDL_DestroyWindow(window);
        SDL_Quit();
        return -1;
    }

    // 2. تحميل إعدادات المستخدم المحفوظة (اللغة، اللون، حجم الأغلفة)
    StoreSettings settings;
    settings.Load();

    StoreUI ui;
    std::string cached_search_query;
    std::vector<GameItem> filtered_games = games;
    std::vector<GameItem> filtered_apps = apps;
    bool running = true;
    SDL_Event event;

    // حالة عملية التنزيل الحالية؛ التنزيل يحفظ PKG ولا يدّعي تثبيته تلقائياً.
    // 3. حلقة التشغيل الرئيسية واستقبال أوامر يد التحكم (DualShock / DualSense)
    while (running) {
        // حوّل ضغطات ScePad الأصلية إلى أحداث SDL حتى تستخدمها أوامر الواجهة الحالية.
        if (native_pad >= 0) {
            OrbisPadData pad_data = {};
            if (scePadReadState(native_pad, &pad_data) == 0) {
                struct PadButtonMap { uint32_t mask; Uint8 sdl_button; };
                const PadButtonMap mappings[] = {
                    {ORBIS_PAD_BUTTON_CROSS, SDL_CONTROLLER_BUTTON_A},
                    {ORBIS_PAD_BUTTON_CIRCLE, SDL_CONTROLLER_BUTTON_B},
                    {ORBIS_PAD_BUTTON_SQUARE, SDL_CONTROLLER_BUTTON_X},
                    {ORBIS_PAD_BUTTON_TRIANGLE, SDL_CONTROLLER_BUTTON_Y},
                    {ORBIS_PAD_BUTTON_L1, SDL_CONTROLLER_BUTTON_LEFTSHOULDER},
                    {ORBIS_PAD_BUTTON_R1, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
                    {ORBIS_PAD_BUTTON_UP, SDL_CONTROLLER_BUTTON_DPAD_UP},
                    {ORBIS_PAD_BUTTON_DOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN},
                    {ORBIS_PAD_BUTTON_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT},
                    {ORBIS_PAD_BUTTON_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT},
                    {ORBIS_PAD_BUTTON_OPTIONS, SDL_CONTROLLER_BUTTON_START}
                };
                for (const auto& mapping : mappings) {
                    const bool pressed = (pad_data.buttons & mapping.mask) != 0;
                    const bool was_pressed = (previous_pad_buttons & mapping.mask) != 0;
                    int direction_slot = -1;
                    if (mapping.mask == ORBIS_PAD_BUTTON_UP) direction_slot = 0;
                    else if (mapping.mask == ORBIS_PAD_BUTTON_DOWN) direction_slot = 1;
                    else if (mapping.mask == ORBIS_PAD_BUTTON_LEFT) direction_slot = 2;
                    else if (mapping.mask == ORBIS_PAD_BUTTON_RIGHT) direction_slot = 3;
                    bool emit = pressed && !was_pressed;
                    if (direction_slot >= 0) {
                        const uint32_t now = SDL_GetTicks();
                        if (pressed && !was_pressed) {
                            pad_direction_started[direction_slot] = now;
                            pad_direction_last_repeat[direction_slot] = now;
                        } else if (pressed && pad_direction_started[direction_slot] &&
                                   now - pad_direction_started[direction_slot] >= 230 &&
                                   now - pad_direction_last_repeat[direction_slot] >= 85) {
                            emit = true;
                            pad_direction_last_repeat[direction_slot] = now;
                        } else if (!pressed) {
                            pad_direction_started[direction_slot] = 0;
                            pad_direction_last_repeat[direction_slot] = 0;
                        }
                    }
                    if (emit) {
                        SDL_Event pad_event = {};
                        pad_event.type = SDL_CONTROLLERBUTTONDOWN;
                        pad_event.cbutton.which = 0;
                        pad_event.cbutton.button = mapping.sdl_button;
                        pad_event.cbutton.state = SDL_PRESSED;
                        if (SDL_PushEvent(&pad_event) < 0 && startup_log.is_open()) { startup_log << "SDL_PushEvent failed: " << SDL_GetError() << std::endl; startup_log.flush(); }
                    }
                }
                previous_pad_buttons = pad_data.buttons;
            }
        }
        if (cached_search_query != ui.search_query) {
            filtered_games = FilterCatalog(games, ui.search_query);
            filtered_apps = FilterCatalog(apps, ui.search_query);
            cached_search_query = ui.search_query;
            ui.selected_game_idx = 0;
        }
        StoreStrings strings = GetStrings(settings.current_lang);
        ThemeColor active_theme = settings.GetActiveTheme();

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            }
            if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                PlayUiTone(event.cbutton.button == SDL_CONTROLLER_BUTTON_A ? 880 : (event.cbutton.button == SDL_CONTROLLER_BUTTON_B ? 420 : 680), 34);
                if (ui.search_active) {
                    switch (event.cbutton.button) {
                        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: ui.search_key_idx = (ui.search_key_idx + 39) % 40; break;
                        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: ui.search_key_idx = (ui.search_key_idx + 1) % 40; break;
                        case SDL_CONTROLLER_BUTTON_DPAD_UP: ui.search_key_idx = (ui.search_key_idx + 30) % 40; break;
                        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: ui.search_key_idx = (ui.search_key_idx + 10) % 40; break;
                        case SDL_CONTROLLER_BUTTON_A: {
                            if (ui.search_key_idx == 37) {
                                if (!ui.search_query.empty()) ui.search_query.pop_back();
                            } else if (ui.search_key_idx == 38) {
                                ui.search_query.clear();
                            } else if (ui.search_key_idx == 39) {
                                ui.search_active = false;
                            } else {
                                const char key = SearchKeyValue(ui.search_key_idx);
                                if (key) ui.search_query.push_back(key);
                            }
                            break;
                        }
                        case SDL_CONTROLLER_BUTTON_B:
                            if (!ui.search_query.empty()) ui.search_query.pop_back();
                            else ui.search_active = false;
                            break;
                        case SDL_CONTROLLER_BUTTON_START:
                            ui.search_active = false;
                            break;
                        default: break;
                    }
                    continue;
                }
                const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? filtered_apps : filtered_games;
                const int game_count = static_cast<int>(active_items.size());
                switch (event.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                        ui.current_tab = (ui.current_tab > 0) ? ui.current_tab - 1 : 3;
                        ui.show_game_modal = false;
                        break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                        ui.current_tab = (ui.current_tab < 3) ? ui.current_tab + 1 : 0;
                        ui.show_game_modal = false;
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
                        if (ui.show_game_modal) ui.modal_option_idx = (ui.modal_option_idx + 1) % ModalOptionCount(active_items, ui.selected_game_idx);
                        else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0) ui.selected_game_idx = (ui.selected_game_idx + 1) % game_count;
                        else if (ui.current_tab == 3) { if (ui.settings_index == 0) settings.cover_size = (settings.cover_size == COVER_LARGE) ? COVER_SMALL : static_cast<CoverSize>(static_cast<int>(settings.cover_size) + 1); else if (ui.settings_index == 1) settings.current_lang = (settings.current_lang == LANG_AR) ? LANG_EN : LANG_AR; else settings.theme_index = (settings.theme_index + 1) % settings.themes.size(); settings.Save(); }
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                        if (ui.show_game_modal) {
                            const int count = ModalOptionCount(active_items, ui.selected_game_idx);
                            if (count > 0) ui.modal_option_idx = (ui.modal_option_idx + 1) % count;
                        } else if (ui.current_tab == 3) ui.settings_index = (ui.settings_index + 1) % 3;
                        else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0)
                            ui.selected_game_idx = (ui.selected_game_idx + 5) % game_count;
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_UP:
                        if (ui.show_game_modal) {
                            const int count = ModalOptionCount(active_items, ui.selected_game_idx);
                            if (count > 0) ui.modal_option_idx = (ui.modal_option_idx + count - 1) % count;
                        } else if (ui.current_tab == 3) ui.settings_index = (ui.settings_index + 2) % 3;
                        else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0)
                            ui.selected_game_idx = (ui.selected_game_idx + game_count - (5 % game_count)) % game_count;
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                        if (ui.show_game_modal) {
                            const int option_count = ModalOptionCount(active_items, ui.selected_game_idx);
                            ui.modal_option_idx = (ui.modal_option_idx + option_count - 1) % option_count;
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0) ui.selected_game_idx = (ui.selected_game_idx + game_count - 1) % game_count;
                        else if (ui.current_tab == 3) { if (ui.settings_index == 0) settings.cover_size = (settings.cover_size == COVER_SMALL) ? COVER_LARGE : static_cast<CoverSize>(static_cast<int>(settings.cover_size) - 1); else if (ui.settings_index == 1) settings.current_lang = (settings.current_lang == LANG_AR) ? LANG_EN : LANG_AR; else settings.theme_index = (settings.theme_index + settings.themes.size() - 1) % settings.themes.size(); settings.Save(); }
                        break;
                    case SDL_CONTROLLER_BUTTON_START:
                        if (ui.current_tab == 0 || ui.current_tab == 1) {
                            ui.search_active = true;
                            ui.search_key_idx = 0;
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_X:
                        if (ui.current_tab == 3 && !settings.themes.empty()) {
                            settings.theme_index = (settings.theme_index + 1) % settings.themes.size();
                            settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_A:
                        if (ui.show_game_modal && game_count > 0 && ui.selected_game_idx < game_count) {
                            const GameItem& selected = active_items[ui.selected_game_idx];
                            std::string url;
                            std::string package_suffix;
                            if (ui.modal_option_idx == 0) {
                                url = selected.base_pkg;
                                package_suffix = "_base.pkg";
                            } else if (ui.modal_option_idx == 1) {
                                url = selected.update_pkg;
                                package_suffix = "_update.pkg";
                            } else {
                                const int dlc_index = ui.modal_option_idx - 2;
                                if (dlc_index >= 0 && dlc_index < static_cast<int>(selected.dlcs.size())) {
                                    url = selected.dlcs[dlc_index].url;
                                    package_suffix = "_dlc_" + std::to_string(dlc_index + 1) + ".pkg";
                                }
                            }
                            if (url.empty()) {
                                SetDownloadStatus("This package is not available");
                            } else {
                                mkdir("/data/HashwaStore/downloads", 0777);
                                const std::string safe_id = SafeFileToken(selected.id);
                                if (safe_id.empty()) {
                                    SetDownloadStatus("Invalid package identifier");
                                } else {
                                    const std::string filename = std::string("/data/HashwaStore/downloads/") +
                                        safe_id + package_suffix;
                                    StartDownloadAndInstall(url, filename, selected.title_en);
                                }
                            }
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0) {
                            ui.show_game_modal = true;
                            ui.modal_option_idx = 0;
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_Y:
                        if (ui.current_tab == 3) { settings.current_lang = (settings.current_lang == LANG_AR) ? LANG_EN : LANG_AR; settings.Save(); }
                        break;
                    case SDL_CONTROLLER_BUTTON_B:
                        if (ui.show_game_modal) ui.show_game_modal = false;
                        break;
                    default:
                        break;
                }
            }
        }

        // مسح الشاشة بلون الثيم المختار
        SDL_SetRenderDrawColor(renderer, active_theme.bg_dark.r, active_theme.bg_dark.g, active_theme.bg_dark.b, 255);
        SDL_RenderClear(renderer);

        // رسم الواجهة الرسومية كاملة (الشريط العلوي + بطاقات الألعاب + القوائم)
        const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? filtered_apps : filtered_games;
        if (!active_items.empty() && ui.selected_game_idx >= static_cast<int>(active_items.size())) ui.selected_game_idx = 0;
        if (active_items.empty()) ui.selected_game_idx = 0;
        const std::vector<std::string> downloaded_packages = (ui.current_tab == 2) ? ListDownloadedPackages() : std::vector<std::string>();
        RenderStoreUI(renderer, ui, active_theme, settings.cover_size, filtered_games, filtered_apps, settings.current_lang, GetDownloadProgress(), downloaded_packages);

        // تحديث الشاشة
        SDL_RenderPresent(renderer);
        SDL_Delay(1); // Yield a tiny slice to the system without adding visible input latency.
    }

    // تنظيف الموارد عند الإغلاق
    settings.Save();
    // Keep the HTTP context alive until the worker has fully stopped.
    pthread_mutex_lock(&g_download_mutex);
    const bool join_download = g_download_thread_valid;
    const pthread_t download_thread = g_download_thread;
    g_download_thread_valid = false;
    pthread_mutex_unlock(&g_download_mutex);
    if (join_download) pthread_join(download_thread, nullptr);
    if (g_ui_audio) { SDL_ClearQueuedAudio(g_ui_audio); SDL_CloseAudioDevice(g_ui_audio); g_ui_audio = 0; }
    if (native_pad >= 0) scePadClose(native_pad);
    if (user_service_ready) sceUserServiceTerminate();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    ShutdownNetwork();
    return 0;
}
