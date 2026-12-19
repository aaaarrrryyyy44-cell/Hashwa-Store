#include <SDL2/SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <orbis/libkernel.h>
#include <orbis/Net.h>
#include <orbis/Http.h>
#include <orbis/Ssl.h>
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
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps, Language lang, const std::string& download_status, const std::vector<std::string>& downloaded_packages, bool network_online, bool modal_showing_links, int selected_package_idx, const std::vector<PackageLink>& modal_links, bool swap_confirm_buttons, bool sound_enabled, float dt);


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
static bool g_ui_sound_enabled = true;
static void PlayUiTone(int frequency = 720, int duration_ms = 38) {
    if (!g_ui_audio || !g_ui_sound_enabled) return;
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

static const std::vector<std::string>& CatalogCategories() {
    static const std::vector<std::string> values = {"ALL","ACTION","ADVENTURE","RPG","SHOOTER","HORROR","SPORTS","RACING","STRATEGY","SURVIVAL","PLATFORMER","OTHER"};
    return values;
}

static bool MatchesCategory(const GameItem& item, int category_index) {
    const auto& categories = CatalogCategories();
    if (category_index <= 0 || category_index >= static_cast<int>(categories.size())) return true;
    const std::string category = LowerAscii(item.category);
    const std::string wanted = LowerAscii(categories[category_index]);
    if (wanted == "other") {
        for (int i=1; i<static_cast<int>(categories.size())-1; ++i)
            if (category.find(LowerAscii(categories[i])) != std::string::npos) return false;
        return true;
    }
    return category.find(wanted) != std::string::npos;
}

static std::vector<GameItem> FilterCatalog(const std::vector<GameItem>& source,
                                               const std::string& query,
                                               bool downloadable_only,
                                               int category_index) {
    const std::string needle = LowerAscii(query);
    std::vector<GameItem> filtered;
    for (const auto& item : source) {
        bool has_package = !item.base_pkg.empty() || !item.update_pkg.empty();
        for (const auto& dlc : item.dlcs) has_package = has_package || !dlc.url.empty();
        if (downloadable_only && !has_package) continue;
        if (!MatchesCategory(item, category_index)) continue;
        if (!needle.empty()) {
            const std::string haystack = LowerAscii(item.id + " " + item.title_en + " " + item.title_ar + " " + item.category);
            if (haystack.find(needle) == std::string::npos) continue;
        }
        filtered.push_back(item);
    }
    return filtered;
}

static std::string SearchKeyValue(int index, Language language) {
    static const char* english[] = {"0","1","2","3","4","5","6","7","8","9",
        "Q","W","E","R","T","Y","U","I","O","P","A","S","D","F","G","H","J","K","L"," ",
        "Z","X","C","V","B","N","M"};
    static const char* arabic[] = {"0","1","2","3","4","5","6","7","8","9",
        "ض","ص","ث","ق","ف","غ","ع","ه","خ","ح","ج","د","ش","س","ي","ب","ل","ا","ت","ن",
        "م","ك","ة","و","ز","ظ","ط"};
    if (index < 0 || index >= 37) return std::string();
    return language == LANG_AR ? arabic[index] : english[index];
}

static void RemoveLastUtf8Codepoint(std::string& value) {
    if (value.empty()) return;
    size_t pos = value.size() - 1;
    while (pos > 0 && (static_cast<unsigned char>(value[pos]) & 0xC0) == 0x80) --pos;
    value.erase(pos);
}

static int ModalOptionCount(const std::vector<GameItem>& items, int selected_index) {
    if (items.empty() || selected_index < 0 || selected_index >= static_cast<int>(items.size())) return 1;
    return items[selected_index].item_type == "app" ? 1 : 3;
}

static const std::vector<PackageLink>& GetPackageLinks(const GameItem& game, int category) {
    static const std::vector<PackageLink> empty;
    if (category == 0) return game.base_packages;
    if (category == 1) return game.update_packages;
    if (category == 2) {
        static std::vector<PackageLink> dlc_links;
        dlc_links.clear();
        for (const auto& dlc : game.dlcs)
            if (!dlc.url.empty()) dlc_links.push_back({dlc.name_en.empty() ? dlc.name_ar : dlc.name_en, dlc.url, dlc.size});
        return dlc_links;
    }
    return empty;
}

static void ParsePackageLinks(const nlohmann::json& item, const char* array_key,
                              const char* legacy_key, std::vector<PackageLink>& output) {
    output.clear();
    if (item.contains(array_key) && item[array_key].is_array()) {
        for (const auto& entry : item[array_key]) {
            PackageLink link;
            if (entry.is_string()) {
                link.name = "Package " + std::to_string(output.size() + 1);
                link.url = entry.get<std::string>();
            } else if (entry.is_object()) {
                link.name = entry.value("name", std::string());
                if (link.name.empty()) link.name = entry.value("name_en", std::string());
                if (link.name.empty()) link.name = entry.value("title", std::string("Package ") + std::to_string(output.size() + 1));
                link.url = entry.value("url", entry.value("download_url", std::string()));
                link.size = entry.value("size", std::string());
            }
            if (link.url.compare(0, 8, "https://") == 0 || link.url.compare(0, 7, "http://") == 0)
                output.push_back(link);
        }
    }
    if (output.empty()) {
        const std::string legacy = item.value(legacy_key, std::string());
        if (legacy.compare(0, 8, "https://") == 0 || legacy.compare(0, 7, "http://") == 0)
            output.push_back({legacy_key == std::string("base_pkg_url") ? "Base game" : "Update", legacy, std::string()});
    }
}

static int g_net_pool = -1;
static int g_ssl_ctx = -1;
static int g_http_ctx = -1;
static int g_http_template = -1;
static void UpdateDownloadProgress(const std::string& title, long long received, long long total);

static bool InitializeNetwork() {
    // The internal loader is declared as uint32_t in OpenOrbis; cast its
    // result before checking errors, otherwise a negative error looks positive.
    int32_t rc = static_cast<int32_t>(sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET));
    if (rc < 0) return false;
    rc = static_cast<int32_t>(sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL));
    if (rc < 0) return false;
    rc = static_cast<int32_t>(sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP));
    if (rc < 0) return false;
    rc = sceNetInit();
    if (rc < 0) return false;

    g_net_pool = sceNetPoolCreate("HashwaStoreNet", 256 * 1024, 0);
    if (g_net_pool < 0) return false;

    // HTTPS requires a real SSL context. Passing zero here left TLS without
    // an initialized SSL pool and caused HTTPS catalogue/download requests to fail.
    g_ssl_ctx = sceSslInit(512 * 1024);
    if (g_ssl_ctx < 0) {
        sceNetPoolDestroy(g_net_pool);
        g_net_pool = -1;
        return false;
    }

    g_http_ctx = sceHttpInit(g_net_pool, g_ssl_ctx, 512 * 1024);
    if (g_http_ctx < 0) {
        sceSslTerm();
        g_ssl_ctx = -1;
        sceNetPoolDestroy(g_net_pool);
        g_net_pool = -1;
        return false;
    }

    g_http_template = sceHttpCreateTemplate(
        g_http_ctx, "HashwaStore/1.1", ORBIS_HTTP_VERSION_1_1, 1
    );
    if (g_http_template < 0) {
        sceHttpTerm(g_http_ctx);
        sceSslTerm();
        g_ssl_ctx = -1;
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
    return true;
}

static void ShutdownNetwork() {
    if (g_http_template >= 0) sceHttpDeleteTemplate(g_http_template);
    if (g_http_ctx >= 0) sceHttpTerm(g_http_ctx);
    if (g_ssl_ctx >= 0) sceSslTerm();
    if (g_net_pool >= 0) sceNetPoolDestroy(g_net_pool);
    g_http_template = g_http_ctx = g_ssl_ctx = g_net_pool = -1;
    sceNetTerm();
}

// لا نعتبر الطلب ناجحاً إلا بعد HTTP 200 وقراءة بيانات فعلية دون خطأ.
static bool HttpDownloadFile(const std::string& url, const std::string& output_path,
                             const std::string& display_name, std::string& failure_reason,
                             bool require_pkg = true) {
    failure_reason = "Network setup is unavailable";
    if (g_http_template < 0) return false;

    int connId = sceHttpCreateConnectionWithURL(g_http_template, url.c_str(), 1);
    if (connId < 0) {
        failure_reason = "Could not open the download connection";
        return false;
    }

    int reqId = sceHttpCreateRequestWithURL(connId, ORBIS_METHOD_GET, url.c_str(), 0);
    if (reqId < 0) {
        failure_reason = "Could not create the download request";
        sceHttpDeleteConnection(connId);
        return false;
    }

    bool success = false;
    int statusCode = 0;
    const int send_result = sceHttpSendRequest(reqId, NULL, 0);
    if (send_result < 0) {
        failure_reason = "Connection failed. Check the PS4 network settings";
    } else if (sceHttpGetStatusCode(reqId, &statusCode) < 0) {
        failure_reason = "The server did not return an HTTP status";
    } else if (statusCode != 200 && statusCode != 206) {
        failure_reason = "Server response: HTTP " + std::to_string(statusCode);
    } else {
        int32_t length_result = -1;
        size_t content_length = 0;
        if (sceHttpGetResponseContentLength(reqId, &length_result, &content_length) < 0 ||
            length_result != 0) content_length = 0;

        std::ofstream file(output_path.c_str(), std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            failure_reason = "Cannot save the file. Check free storage";
        } else {
            unsigned char buffer[32768];
            long long totalBytes = 0;
            long long last_reported_bytes = 0;
            bool readError = false;
            int readBytes = 0;
            if (!display_name.empty())
                UpdateDownloadProgress(display_name, 0, static_cast<long long>(content_length));
            while ((readBytes = sceHttpReadData(reqId, buffer, sizeof(buffer))) > 0) {
                file.write(reinterpret_cast<const char*>(buffer), readBytes);
                if (!file.good()) { readError = true; break; }
                totalBytes += readBytes;
                if (!display_name.empty() && totalBytes - last_reported_bytes >= 1024 * 1024) {
                    UpdateDownloadProgress(display_name, totalBytes, static_cast<long long>(content_length));
                    last_reported_bytes = totalBytes;
                }
            }
            file.close();
            if (readBytes < 0) readError = true;
            if (content_length > 0 && totalBytes != static_cast<long long>(content_length))
                readError = true;

            if (!readError && readBytes == 0 && totalBytes > 0) {
                success = !require_pkg;
                if (require_pkg && totalBytes >= 4) {
                    std::ifstream header_file(output_path.c_str(), std::ios::binary);
                    unsigned char magic[4] = {};
                    header_file.read(reinterpret_cast<char*>(magic), sizeof(magic));
                    success = header_file.gcount() == 4 && magic[0] == 0x7f &&
                              magic[1] == 0x43 && magic[2] == 0x4e && magic[3] == 0x54;
                    if (!success) failure_reason = "Source did not return a PS4 PKG file";
                } else if (require_pkg) {
                    failure_reason = "The downloaded file is too small to be a PS4 PKG";
                }
            } else if (readError || readBytes != 0) {
                failure_reason = "Transfer interrupted. Check connection and retry";
            } else {
                failure_reason = "The downloaded file is empty";
            }

            if (!success) remove(output_path.c_str());
            if (!display_name.empty())
                UpdateDownloadProgress(display_name, totalBytes, static_cast<long long>(content_length));
        }
    }

    sceHttpDeleteRequest(reqId);
    sceHttpDeleteConnection(connId);
    return success;
}

// Download only a verified PS4 PKG; HTML confirmation pages and error pages are rejected.
bool DownloadPkgFile(const std::string& url, const std::string& output_path,
                     const std::string& display_name, std::string& failure_reason) {
    return HttpDownloadFile(url, output_path, display_name, failure_reason);
}

// تثبيت PKG عبر خدمة النظام BGFT مثل مثبت GoldHEN؛ لا يحذف أي تطبيق موجود.
bool InstallPkgOnPS4(const std::string& pkg_path, const std::string& display_name, std::string& error) {
    // Reject truncated downloads and non-PKG files before asking system services to parse them.
    struct stat pkg_info = {};
    if (stat(pkg_path.c_str(), &pkg_info) != 0 || pkg_info.st_size < 0x1000) {
        error = "PKG file is missing or too small";
        return false;
    }
    std::ifstream pkg_header(pkg_path.c_str(), std::ios::binary);
    unsigned char magic[4] = {};
    pkg_header.read(reinterpret_cast<char*>(magic), sizeof(magic));
    if (pkg_header.gcount() != 4 || magic[0] != 0x7f || magic[1] != 0x43 ||
        magic[2] != 0x4e || magic[3] != 0x54) {
        error = "Downloaded file does not have a valid PS4 PKG header";
        return false;
    }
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
static pthread_mutex_t g_download_mutex = PTHREAD_MUTEX_INITIALIZER;
static bool g_download_active = false;
static std::string g_download_status = "Ready";

static void SetDownloadStatus(const std::string& status) {
    pthread_mutex_lock(&g_download_mutex);
    g_download_status = status;
    pthread_mutex_unlock(&g_download_mutex);
}

static std::string GetDownloadStatus() {
    pthread_mutex_lock(&g_download_mutex);
    std::string status = g_download_status;
    pthread_mutex_unlock(&g_download_mutex);
    return status;
}

static void UpdateDownloadProgress(const std::string& title, long long received, long long total) {
    char status[256];
    const double received_mb = static_cast<double>(received) / (1024.0 * 1024.0);
    if (total > 0) {
        const double total_mb = static_cast<double>(total) / (1024.0 * 1024.0);
        const int percent = static_cast<int>((received * 100) / total);
        std::snprintf(status, sizeof(status), "Downloading: %.52s - %d%% (%.1f/%.1f MB)",
                      title.c_str(), std::min(100, percent), received_mb, total_mb);
    } else {
        std::snprintf(status, sizeof(status), "Downloading: %.52s - %.1f MB received",
                      title.c_str(), received_mb);
    }
    SetDownloadStatus(status);
}

static void* DownloadInstallWorker(void* opaque) {
    DownloadTaskData* task = static_cast<DownloadTaskData*>(opaque);
    SetDownloadStatus("Downloading: " + task->title);
    std::string download_error;
    if (DownloadPkgFile(task->url, task->path, task->title, download_error)) {
        std::string install_error;
        if (InstallPkgOnPS4(task->path, task->title, install_error))
            SetDownloadStatus("Install queued: " + task->title);
        else
            SetDownloadStatus("Install blocked: " + install_error);
    } else {
        remove(task->path.c_str());
        SetDownloadStatus("Download stopped: " + download_error);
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
    g_download_active = true;
    g_download_status = "DOWNLOAD STARTED: " + title;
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
    pthread_detach(thread);
    return true;
}



static std::vector<std::string> ListDownloadedPackages() {
    std::vector<std::string> packages;
    DIR* directory = opendir("/data/HashwaStore/downloads");
    if (!directory) return packages;
    struct dirent* entry = nullptr;
    while ((entry = readdir(directory)) != nullptr && packages.size() < 4) {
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
    bool network_online = false;
    if (startup_log.is_open()) {
        startup_log << "Network initialization: " << (network_ready ? "OK" : "FAILED") << std::endl;
        startup_log.flush();
    }
    std::vector<GameItem> games, apps;
    if (network_ready) {
        std::string catalog_error;
        network_online = HttpDownloadFile(
            URL_GAMES_JSON, "/data/HashwaStore/games.json", "", catalog_error, false
        );
        if (startup_log.is_open()) {
            startup_log << "Catalog HTTP fetch: " << (network_online ? "OK" : "FAILED") << std::endl;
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
                const std::string target_firmware = catalog.value("target_firmware", std::string());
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
                                if (!entry.url.empty()) game.dlcs.push_back(entry);
                                if (dlc.contains("urls") && dlc["urls"].is_array()) {
                                    int link_number = 0;
                                    for (const auto& package : dlc["urls"]) {
                                        std::string url;
                                        std::string package_name;
                                        std::string package_size = entry.size;
                                        if (package.is_string()) url = package.get<std::string>();
                                        else if (package.is_object()) {
                                            url = package.value("url", package.value("download_url", std::string()));
                                            package_name = package.value("name", package.value("name_en", std::string()));
                                            package_size = package.value("size", package_size);
                                        }
                                        if (url.compare(0, 8, "https://") == 0 || url.compare(0, 7, "http://") == 0) {
                                            DlcItem linked = entry;
                                            linked.url = url;
                                            if (!package_name.empty()) linked.name_en = package_name;
                                            else if (dlc["urls"].size() > 1) linked.name_en += " " + std::to_string(++link_number);
                                            linked.size = package_size;
                                            game.dlcs.push_back(linked);
                                        }
                                    }
                                } else if (entry.url.empty()) {
                                    game.dlcs.push_back(entry);
                                }
                            }
                        }
                        game.cover_url = item.value("cover_url", std::string());
                        game.bg_url = item.value("bg_url", std::string());
                        ParsePackageLinks(item, "base_pkg_urls", "base_pkg_url", game.base_packages);
                        ParsePackageLinks(item, "update_pkg_urls", "update_pkg_url", game.update_packages);
                        game.base_pkg = game.base_packages.empty() ? std::string() : game.base_packages.front().url;
                        game.update_pkg = game.update_packages.empty() ? std::string() : game.update_packages.front().url;
                        if (game.item_type == "app") {
                            // Never show an app unless the catalog explicitly verifies support
                            // for this console firmware. Unknown compatibility is treated as unsafe.
                            bool firmware_verified = false;
                            if (!target_firmware.empty() &&
                                item.contains("supported_firmware") && item["supported_firmware"].is_array()) {
                                for (const auto& firmware : item["supported_firmware"]) {
                                    if (firmware.is_string() && firmware.get<std::string>() == target_firmware) {
                                        firmware_verified = true;
                                        break;
                                    }
                                }
                            }
                            const bool app_metadata_verified =
                                !game.title_en.empty() && !game.title_ar.empty() &&
                                !game.version.empty() && game.version != "—" &&
                                game.cover_url.compare(0, 8, "https://") == 0 &&
                                game.base_pkg.compare(0, 8, "https://") == 0;
                            if (firmware_verified && app_metadata_verified) apps.push_back(game);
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
    bool pad_direction_was_pressed[4] = {};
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
    // English remains the first-run default; preserve the user's saved language.
    g_ui_sound_enabled = settings.sound_enabled;

    StoreUI ui;
    std::string cached_search_query;
    bool cached_downloadable_only = ui.downloadable_only;
    int cached_category = ui.selected_category;
    std::vector<GameItem> filtered_games = FilterCatalog(games, ui.search_query, ui.downloadable_only, ui.selected_category);
    std::vector<GameItem> filtered_apps = FilterCatalog(apps, ui.search_query, ui.downloadable_only, ui.selected_category);
    bool running = true;
    SDL_Event event;
    const Uint64 performance_frequency = SDL_GetPerformanceFrequency();
    Uint64 previous_frame_counter = SDL_GetPerformanceCounter();
    float delta_time = 1.0f / 60.0f;

    // حالة عملية التنزيل الحالية؛ التنزيل يحفظ PKG ولا يدّعي تثبيته تلقائياً.
    // 3. حلقة التشغيل الرئيسية واستقبال أوامر يد التحكم (DualShock / DualSense)
    while (running) {
        const Uint64 frame_counter = SDL_GetPerformanceCounter();
        if (performance_frequency > 0 && frame_counter >= previous_frame_counter)
            delta_time = std::min(0.05f, static_cast<float>(frame_counter - previous_frame_counter) / static_cast<float>(performance_frequency));
        previous_frame_counter = frame_counter;
        ui.animation_time += delta_time;
        // حوّل ضغطات ScePad الأصلية إلى أحداث SDL حتى تستخدمها أوامر الواجهة الحالية.
        if (native_pad >= 0) {
            OrbisPadData pad_data = {};
            if (scePadReadState(native_pad, &pad_data) == 0) {
                struct PadButtonMap { uint32_t mask; Uint8 sdl_button; };
                const PadButtonMap mappings[] = {
                    {ORBIS_PAD_BUTTON_CROSS, static_cast<Uint8>(settings.swap_confirm_buttons ? SDL_CONTROLLER_BUTTON_B : SDL_CONTROLLER_BUTTON_A)},
                    {ORBIS_PAD_BUTTON_CIRCLE, static_cast<Uint8>(settings.swap_confirm_buttons ? SDL_CONTROLLER_BUTTON_A : SDL_CONTROLLER_BUTTON_B)},
                    {ORBIS_PAD_BUTTON_SQUARE, SDL_CONTROLLER_BUTTON_X},
                    {ORBIS_PAD_BUTTON_TRIANGLE, SDL_CONTROLLER_BUTTON_Y},
                    {ORBIS_PAD_BUTTON_L1, SDL_CONTROLLER_BUTTON_LEFTSHOULDER},
                    {ORBIS_PAD_BUTTON_R1, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
                    {ORBIS_PAD_BUTTON_UP, SDL_CONTROLLER_BUTTON_DPAD_UP},
                    {ORBIS_PAD_BUTTON_DOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN},
                    {ORBIS_PAD_BUTTON_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT},
                    {ORBIS_PAD_BUTTON_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT},
                    {ORBIS_PAD_BUTTON_OPTIONS, SDL_CONTROLLER_BUTTON_START},
                    {ORBIS_PAD_BUTTON_R3, SDL_CONTROLLER_BUTTON_BACK}
                };
                for (const auto& mapping : mappings) {
                    bool pressed = (pad_data.buttons & mapping.mask) != 0;
                    bool was_pressed = (previous_pad_buttons & mapping.mask) != 0;
                    int direction_slot = -1;
                    if (mapping.mask == ORBIS_PAD_BUTTON_UP) direction_slot = 0;
                    else if (mapping.mask == ORBIS_PAD_BUTTON_DOWN) direction_slot = 1;
                    else if (mapping.mask == ORBIS_PAD_BUTTON_LEFT) direction_slot = 2;
                    else if (mapping.mask == ORBIS_PAD_BUTTON_RIGHT) direction_slot = 3;
                    bool emit = pressed && !was_pressed;
                    if (direction_slot >= 0) {
                        // Combine D-pad and left-stick input. A 62-point dead zone
                        // around the 128 centre prevents drift on worn controllers.
                        const int stick_x = static_cast<int>(pad_data.leftStick.x);
                        const int stick_y = static_cast<int>(pad_data.leftStick.y);
                        if (direction_slot == 0) pressed = pressed || stick_y <= 66;
                        else if (direction_slot == 1) pressed = pressed || stick_y >= 190;
                        else if (direction_slot == 2) pressed = pressed || stick_x <= 66;
                        else if (direction_slot == 3) pressed = pressed || stick_x >= 190;
                        was_pressed = pad_direction_was_pressed[direction_slot];
                        const uint32_t now = SDL_GetTicks();
                        if (pressed && !was_pressed) {
                            pad_direction_started[direction_slot] = now;
                            pad_direction_last_repeat[direction_slot] = now;
                            emit = true;
                        } else if (pressed && pad_direction_started[direction_slot] &&
                                   now - pad_direction_started[direction_slot] >= 230 &&
                                   now - pad_direction_last_repeat[direction_slot] >= 85) {
                            emit = true;
                            pad_direction_last_repeat[direction_slot] = now;
                        } else if (!pressed) {
                            pad_direction_started[direction_slot] = 0;
                            pad_direction_last_repeat[direction_slot] = 0;
                        }
                        pad_direction_was_pressed[direction_slot] = pressed;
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
        if (cached_search_query != ui.search_query || cached_downloadable_only != ui.downloadable_only || cached_category != ui.selected_category) {
            filtered_games = FilterCatalog(games, ui.search_query, ui.downloadable_only, ui.selected_category);
            filtered_apps = FilterCatalog(apps, ui.search_query, ui.downloadable_only, ui.selected_category);
            cached_search_query = ui.search_query;
            cached_downloadable_only = ui.downloadable_only;
            cached_category = ui.selected_category;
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
                                RemoveLastUtf8Codepoint(ui.search_query);
                            } else if (ui.search_key_idx == 38) {
                                ui.search_query.clear();
                            } else if (ui.search_key_idx == 39) {
                                ui.search_active = false;
                            } else {
                                const std::string key = SearchKeyValue(ui.search_key_idx, settings.current_lang);
                                ui.search_query += key;
                            }
                            break;
                        }
                        case SDL_CONTROLLER_BUTTON_B:
                            if (!ui.search_query.empty()) RemoveLastUtf8Codepoint(ui.search_query);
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
                        if (ui.show_game_modal) {
                            if (ui.modal_showing_links) {
                                const auto& links = GetPackageLinks(active_items[ui.selected_game_idx], ui.modal_option_idx);
                                if (!links.empty()) ui.selected_package_idx = (ui.selected_package_idx + 1) % static_cast<int>(links.size());
                            } else ui.modal_option_idx = (ui.modal_option_idx + 1) % ModalOptionCount(active_items, ui.selected_game_idx);
                        }
                        else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0 && (ui.selected_game_idx % 5) < 4 && ui.selected_game_idx + 1 < game_count) ++ui.selected_game_idx;
                        else if (ui.current_tab == 3) {
                            if (ui.selected_setting_idx == 0) settings.cover_size = (settings.cover_size == COVER_LARGE) ? COVER_SMALL : static_cast<CoverSize>(static_cast<int>(settings.cover_size) + 1);
                            else if (ui.selected_setting_idx == 1) settings.theme_index = (settings.theme_index + 1) % static_cast<int>(settings.themes.size());
                            else if (ui.selected_setting_idx == 2) settings.swap_confirm_buttons = !settings.swap_confirm_buttons;
                            else if (ui.selected_setting_idx == 3) settings.sound_enabled = !settings.sound_enabled;
                            else settings.current_lang = settings.current_lang == LANG_EN ? LANG_AR : LANG_EN;
                            g_ui_sound_enabled = settings.sound_enabled; settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                        if (ui.show_game_modal) {
                            if (ui.modal_showing_links) {
                                const auto& links = GetPackageLinks(active_items[ui.selected_game_idx], ui.modal_option_idx);
                                if (!links.empty()) ui.selected_package_idx = std::min(static_cast<int>(links.size()) - 1, ui.selected_package_idx + 1);
                            } else ui.modal_option_idx = std::min(ModalOptionCount(active_items, ui.selected_game_idx) - 1, ui.modal_option_idx + 1);
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 5 && ui.selected_game_idx + 5 < game_count)
                            ui.selected_game_idx += 5;
                        else if (ui.current_tab == 3) ui.selected_setting_idx = std::min(4, ui.selected_setting_idx + 1);
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_UP:
                        if (ui.show_game_modal) {
                            if (ui.modal_showing_links) ui.selected_package_idx = std::max(0, ui.selected_package_idx - 1);
                            else ui.modal_option_idx = std::max(0, ui.modal_option_idx - 1);
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && ui.selected_game_idx >= 5)
                            ui.selected_game_idx -= 5;
                        else if (ui.current_tab == 3) ui.selected_setting_idx = std::max(0, ui.selected_setting_idx - 1);
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                        if (ui.show_game_modal) {
                            if (ui.modal_showing_links) ui.selected_package_idx = std::max(0, ui.selected_package_idx - 1);
                            else ui.modal_option_idx = std::max(0, ui.modal_option_idx - 1);
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0 && (ui.selected_game_idx % 5) > 0) --ui.selected_game_idx;
                        else if (ui.current_tab == 3) {
                            if (ui.selected_setting_idx == 0) settings.cover_size = (settings.cover_size == COVER_SMALL) ? COVER_LARGE : static_cast<CoverSize>(static_cast<int>(settings.cover_size) - 1);
                            else if (ui.selected_setting_idx == 1) settings.theme_index = (settings.theme_index + static_cast<int>(settings.themes.size()) - 1) % static_cast<int>(settings.themes.size());
                            else if (ui.selected_setting_idx == 2) settings.swap_confirm_buttons = !settings.swap_confirm_buttons;
                            else if (ui.selected_setting_idx == 3) settings.sound_enabled = !settings.sound_enabled;
                            else settings.current_lang = settings.current_lang == LANG_EN ? LANG_AR : LANG_EN;
                            g_ui_sound_enabled = settings.sound_enabled; settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_START:
                        ui.current_tab = 2;
                        ui.show_game_modal = false;
                        break;
                    case SDL_CONTROLLER_BUTTON_X:
                        // Square: restrict the catalogue to entries with a real package URL.
                        if (!ui.show_game_modal && (ui.current_tab == 0 || ui.current_tab == 1)) {
                            ui.downloadable_only = !ui.downloadable_only;
                            ui.selected_game_idx = 0;
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_A:
                        if (ui.show_game_modal && game_count > 0 && ui.selected_game_idx < game_count) {
                            const GameItem& selected = active_items[ui.selected_game_idx];
                            if (!ui.modal_showing_links) {
                                ui.modal_showing_links = true;
                                ui.selected_package_idx = 0;
                                const auto& links = GetPackageLinks(selected, ui.modal_option_idx);
                                if (links.empty()) SetDownloadStatus("NO PKG LINK: No files listed for this package type");
                            } else {
                                const auto& links = GetPackageLinks(selected, ui.modal_option_idx);
                                if (ui.selected_package_idx < 0 || ui.selected_package_idx >= static_cast<int>(links.size())) {
                                    SetDownloadStatus("NO PKG LINK: No files listed for this package type");
                                } else {
                                    const PackageLink& link = links[ui.selected_package_idx];
                                    const std::string suffix = ui.modal_option_idx == 0 ? "_base_" :
                                                               (ui.modal_option_idx == 1 ? "_update_" : "_dlc_");
                                    const std::string filename = std::string("/data/HashwaStore/downloads/") +
                                        selected.id + suffix + std::to_string(ui.selected_package_idx + 1) + ".pkg";
                                    mkdir("/data/HashwaStore/downloads", 0777);
                                    if (StartDownloadAndInstall(link.url, filename, link.name.empty() ? selected.title_en : link.name)) {
                                        ui.show_game_modal = false;
                                        ui.modal_showing_links = false;
                                        ui.current_tab = 2;
                                    } else ui.current_tab = 2;
                                }
                            }
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0) {
                            ui.show_game_modal = true;
                            ui.modal_option_idx = 0;
                            ui.modal_showing_links = false;
                            ui.selected_package_idx = 0;
                        } else if (ui.current_tab == 3) {
                            if (ui.selected_setting_idx == 0)
                                settings.cover_size = (settings.cover_size == COVER_LARGE) ? COVER_SMALL : static_cast<CoverSize>(static_cast<int>(settings.cover_size) + 1);
                            else if (ui.selected_setting_idx == 1)
                                settings.theme_index = (settings.theme_index + 1) % static_cast<int>(settings.themes.size());
                            else if (ui.selected_setting_idx == 2)
                                settings.swap_confirm_buttons = !settings.swap_confirm_buttons;
                            else
                                settings.sound_enabled = !settings.sound_enabled;
                            g_ui_sound_enabled = settings.sound_enabled;
                            settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_BACK:
                        if (ui.current_tab == 0 || ui.current_tab == 1) {
                            ui.selected_category = (ui.selected_category + 1) % static_cast<int>(CatalogCategories().size());
                            ui.selected_game_idx = 0;
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_Y:
                        // Triangle opens the on-screen keyboard search.
                        if (ui.current_tab == 0 || ui.current_tab == 1) {
                            ui.search_active = true;
                            ui.search_key_idx = 0;
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_B:
                        if (ui.show_game_modal) {
                            if (ui.modal_showing_links) ui.modal_showing_links = false;
                            else ui.show_game_modal = false;
                        }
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
        std::vector<PackageLink> modal_links;
        if (ui.show_game_modal && !active_items.empty() && ui.selected_game_idx < static_cast<int>(active_items.size()))
            modal_links = GetPackageLinks(active_items[ui.selected_game_idx], ui.modal_option_idx);
        RenderStoreUI(renderer, ui, active_theme, settings.cover_size, filtered_games, filtered_apps, settings.current_lang, GetDownloadStatus(), downloaded_packages, network_online, ui.modal_showing_links, ui.selected_package_idx, modal_links, settings.swap_confirm_buttons, settings.sound_enabled, delta_time);

        // VSYNC is used by the accelerated renderer; this fallback cap keeps
        // the software renderer near 60 Hz without busy-waiting.
        SDL_RenderPresent(renderer);
        if (performance_frequency > 0) {
            const Uint64 frame_end = SDL_GetPerformanceCounter();
            const double elapsed = static_cast<double>(frame_end - frame_counter) /
                                   static_cast<double>(performance_frequency);
            const double remaining = (1.0 / 60.0) - elapsed;
            if (remaining > 0.002) SDL_Delay(static_cast<Uint32>(remaining * 1000.0));
        }
    }

    // تنظيف الموارد عند الإغلاق
    settings.Save();
    if (g_ui_audio) { SDL_ClearQueuedAudio(g_ui_audio); SDL_CloseAudioDevice(g_ui_audio); g_ui_audio = 0; }
    if (native_pad >= 0) scePadClose(native_pad);
    if (user_service_ready) sceUserServiceTerminate();
    ShutdownStoreUIResources(renderer);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    ShutdownNetwork();
    return 0;
}
