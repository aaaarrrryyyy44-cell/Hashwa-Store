#include <SDL2/SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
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
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps, Language lang, const std::string& download_status, const std::vector<std::string>& downloaded_packages);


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
    // Do not accumulate delayed sounds during held-direction repeats.
    if (SDL_GetQueuedAudioSize(g_ui_audio) > 2205) SDL_ClearQueuedAudio(g_ui_audio);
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

static std::vector<GameItem> FilterCatalog(const std::vector<GameItem>& source,
                                               const std::string& query,
                                               bool downloadable_only) {
    const std::string needle = LowerAscii(query);
    std::vector<GameItem> filtered;
    for (const auto& item : source) {
        bool has_package = !item.base_pkg.empty() || !item.update_pkg.empty();
        for (const auto& dlc : item.dlcs) has_package = has_package || !dlc.url.empty();
        if (downloadable_only && !has_package) continue;
        if (!needle.empty()) {
            const std::string haystack = LowerAscii(item.id + " " + item.title_en + " " + item.title_ar + " " + item.category);
            if (haystack.find(needle) == std::string::npos) continue;
        }
        filtered.push_back(item);
    }
    return filtered;
}

static char SearchKeyValue(int index) {
    static const char keys[] = "0123456789QWERTYUIOPASDFGHJKL ZXCVBNM";
    if (index >= 0 && index < 37) return keys[index];
    return 0;
}

static int ModalOptionCount(const std::vector<GameItem>& items, int selected_index) {
    if (items.empty() || selected_index < 0 || selected_index >= static_cast<int>(items.size())) return 1;
    const GameItem& item = items[selected_index];
    if (item.item_type == "app") return 1;
    return 2 + static_cast<int>(item.dlcs.size());
}

static int g_net_pool = -1;
static int g_http_ctx = -1;
static int g_http_template = -1;
static void UpdateDownloadProgress(const std::string& title, long long received, long long total);

static bool InitializeNetwork() {
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0) return false;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) return false;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0) return false;
    if (sceNetInit() < 0) return false;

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
    // The OpenOrbis header leaves this export unprototyped; bind its documented ABI explicitly.
    using HttpSetRecvTimeOutFn = int32_t (*)(int32_t, uint32_t);
    const auto set_recv_timeout = reinterpret_cast<HttpSetRecvTimeOutFn>(&sceHttpSetRecvTimeOut);
    set_recv_timeout(g_http_template, 30000000);
    return true;
}

static void ShutdownNetwork() {
    if (g_http_template >= 0) sceHttpDeleteTemplate(g_http_template);
    if (g_http_ctx >= 0) sceHttpTerm(g_http_ctx);
    if (g_net_pool >= 0) sceNetPoolDestroy(g_net_pool);
    g_http_template = g_http_ctx = g_net_pool = -1;
    sceNetTerm();
}

// لا نعتبر الطلب ناجحاً إلا بعد HTTP 200 وقراءة بيانات فعلية دون خطأ.
static bool HttpDownloadFile(const std::string& url, const std::string& output_path,
                             const std::string& display_name = std::string()) {
    if (g_http_template < 0) return false;

    int connId = sceHttpCreateConnectionWithURL(g_http_template, url.c_str(), 1);
    if (connId < 0) return false;

    int reqId = sceHttpCreateRequestWithURL(connId, ORBIS_METHOD_GET, url.c_str(), 0);
    if (reqId < 0) {
        sceHttpDeleteConnection(connId);
        return false;
    }

    bool success = false;
    int statusCode = 0;
    if (sceHttpSendRequest(reqId, NULL, 0) >= 0 &&
        sceHttpGetStatusCode(reqId, &statusCode) >= 0 && statusCode == 200) {
        int32_t length_result = -1;
        size_t content_length = 0;
        if (sceHttpGetResponseContentLength(reqId, &length_result, &content_length) < 0 ||
            length_result != 0) content_length = 0;
        std::ofstream file(output_path.c_str(), std::ios::binary | std::ios::trunc);
        if (file.is_open()) {
            unsigned char buffer[32768];
            long long totalBytes = 0;
            long long last_reported_bytes = 0;
            bool readError = false;
            int readBytes = 0;
            const std::string progress_name = display_name;
            if (!progress_name.empty())
                UpdateDownloadProgress(progress_name, 0, static_cast<long long>(content_length));
            while ((readBytes = sceHttpReadData(reqId, buffer, sizeof(buffer))) > 0) {
                file.write(reinterpret_cast<const char*>(buffer), readBytes);
                if (!file.good()) { readError = true; break; }
                totalBytes += readBytes;
                if (!progress_name.empty() && totalBytes - last_reported_bytes >= 1024 * 1024) {
                    UpdateDownloadProgress(progress_name, totalBytes, static_cast<long long>(content_length));
                    last_reported_bytes = totalBytes;
                }
            }
            file.close();
            if (content_length > 0 && totalBytes != static_cast<long long>(content_length))
                readError = true;
            if (!progress_name.empty())
                UpdateDownloadProgress(progress_name, totalBytes, static_cast<long long>(content_length));
            success = !readError && readBytes == 0 && totalBytes > 0;
            if (!success) remove(output_path.c_str());
        }
    }

    sceHttpDeleteRequest(reqId);
    sceHttpDeleteConnection(connId);
    return success;
}

static std::string ExtractHtmlAttribute(const std::string& tag, const std::string& attribute) {
    const std::string lower = LowerAscii(tag);
    size_t pos = 0;
    while ((pos = lower.find(attribute, pos)) != std::string::npos) {
        size_t cursor = pos + attribute.size();
        while (cursor < tag.size() && std::isspace(static_cast<unsigned char>(tag[cursor]))) ++cursor;
        if (cursor >= tag.size() || tag[cursor] != '=') { pos = cursor; continue; }
        ++cursor;
        while (cursor < tag.size() && std::isspace(static_cast<unsigned char>(tag[cursor]))) ++cursor;
        if (cursor >= tag.size() || (tag[cursor] != 34 && tag[cursor] != 39)) return std::string();
        const char quote = tag[cursor++];
        const size_t end = tag.find(quote, cursor);
        return end == std::string::npos ? std::string() : tag.substr(cursor, end - cursor);
    }
    return std::string();
}

static std::string ExtractHtmlInputValue(const std::string& html, const std::string& name) {
    size_t pos = 0;
    while ((pos = html.find("<input", pos)) != std::string::npos) {
        const size_t end = html.find('>', pos);
        if (end == std::string::npos) break;
        const std::string tag = html.substr(pos, end - pos + 1);
        if (LowerAscii(ExtractHtmlAttribute(tag, "name")) == LowerAscii(name))
            return ExtractHtmlAttribute(tag, "value");
        pos = end + 1;
    }
    return std::string();
}

static std::string GetUrlQueryValue(const std::string& url, const std::string& name) {
    const size_t query_start = url.find('?');
    if (query_start == std::string::npos) return std::string();
    size_t pos = query_start + 1;
    while (pos <= url.size()) {
        const size_t end = url.find('&', pos);
        const std::string pair = url.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        const size_t equals = pair.find('=');
        if (equals != std::string::npos && pair.substr(0, equals) == name)
            return pair.substr(equals + 1);
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    return std::string();
}

static std::string EncodeUrlQueryValue(const std::string& value) {
    static const char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (unsigned char ch : value) {
        if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            encoded.push_back(static_cast<char>(ch));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[ch >> 4]);
            encoded.push_back(hex[ch & 0x0f]);
        }
    }
    return encoded;
}

// Google Drive may return an HTML virus-scan confirmation page before the real PKG.
// Extract its hidden confirm/uuid fields and retry the same download as a direct file.
static std::string BuildGoogleDriveConfirmationUrl(const std::string& original_url,
                                                    const std::string& html) {
    if (original_url.find("drive.google.com") == std::string::npos &&
        original_url.find("drive.usercontent.google.com") == std::string::npos)
        return std::string();
    const std::string file_id = GetUrlQueryValue(original_url, "id");
    std::string confirm = ExtractHtmlInputValue(html, "confirm");
    std::string uuid = ExtractHtmlInputValue(html, "uuid");
    if (confirm.empty()) {
        const size_t marker = html.find("confirm=");
        if (marker != std::string::npos) {
            const size_t start = marker + 8;
            size_t end = start;
            while (end < html.size() && html[end] != '&' && html[end] != 34 &&
                   html[end] != 39 && html[end] != '<') ++end;
            confirm = html.substr(start, end - start);
            const std::string amp = "&amp;";
            if (confirm.size() >= 4 && confirm.compare(confirm.size() - 4, 4, amp) == 0)
                confirm.resize(confirm.size() - 4);
        }
    }
    if (file_id.empty() || confirm.empty()) return std::string();
    std::string confirmed = "https://drive.usercontent.google.com/download?id=" +
        EncodeUrlQueryValue(file_id) + "&export=download&confirm=" + EncodeUrlQueryValue(confirm);
    if (!uuid.empty()) confirmed += "&uuid=" + EncodeUrlQueryValue(uuid);
    return confirmed;
}

static bool IsValidPkgFile(const std::string& path) {
    struct stat info = {};
    if (stat(path.c_str(), &info) != 0 || info.st_size < 0x438) return false;
    std::ifstream file(path.c_str(), std::ios::binary);
    unsigned char magic[4] = {};
    file.read(reinterpret_cast<char*>(magic), sizeof(magic));
    return file.gcount() == 4 && magic[0] == 0x7f && magic[1] == 0x43 &&
           magic[2] == 0x4e && magic[3] == 0x54;
}

// Download to a temporary path, validate the PS4 PKG signature, then atomically publish it.
// A failed or interrupted transfer must never leave a partial .pkg that looks installable.
bool DownloadPkgFile(const std::string& url, const std::string& output_path, const std::string& display_name) {
    const std::string temporary_path = output_path + ".part";
    remove(temporary_path.c_str());
    if (!HttpDownloadFile(url, temporary_path, display_name)) {
        remove(temporary_path.c_str());
        return false;
    }

    if (!IsValidPkgFile(temporary_path)) {
        std::ifstream response_file(temporary_path.c_str(), std::ios::binary);
        std::string response_html;
        if (response_file.is_open()) {
            response_html.resize(2 * 1024 * 1024);
            response_file.read(&response_html[0], static_cast<std::streamsize>(response_html.size()));
            response_html.resize(static_cast<size_t>(response_file.gcount()));
        }
        const std::string confirmed_url = BuildGoogleDriveConfirmationUrl(url, response_html);
        remove(temporary_path.c_str());
        if (confirmed_url.empty() || !HttpDownloadFile(confirmed_url, temporary_path, display_name)) {
            remove(temporary_path.c_str());
            return false;
        }
    }

    if (!IsValidPkgFile(temporary_path)) {
        remove(temporary_path.c_str());
        return false;
    }
    if (std::rename(temporary_path.c_str(), output_path.c_str()) != 0) {
        remove(temporary_path.c_str());
        return false;
    }
    return true;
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
    // BGFT requires the package content ID from the PKG header, not an empty placeholder.
    // PS4 PKG header stores the fixed-width content ID at byte offset 0x40 (length 0x24).
    char package_content_id[0x25] = {};
    std::ifstream content_id_file(pkg_path.c_str(), std::ios::binary);
    content_id_file.seekg(0x40, std::ios::beg);
    content_id_file.read(package_content_id, 0x24);
    if (content_id_file.gcount() != 0x24) {
        error = "Could not read package content ID";
        return false;
    }
    package_content_id[0x24] = '\0';
    std::string content_id(package_content_id, 0x24);
    while (!content_id.empty() && (content_id.back() == '\0' || content_id.back() == ' '))
        content_id.pop_back();
    if (content_id.empty()) {
        error = "Package content ID is empty";
        return false;
    }
    for (unsigned char ch : content_id) {
        if (ch < 0x20 || ch > 0x7e) {
            error = "Package content ID contains invalid characters";
            return false;
        }
    }

    BgftDownloadParamEx params = {};
    params.slot = 0;
    params.param.entitlementType = 5;
    params.param.id = content_id.c_str();
    params.param.contentUrl = system_path.c_str();
    params.param.contentName = display_name.c_str();
    params.param.iconPath = "";
    params.param.playgoScenarioId = "0";
    params.param.option = 0x8; // ORBIS_BGFT_TASK_OPT_FORCE_UPDATE for local package installation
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
static pthread_t g_download_thread;
static bool g_download_thread_valid = false;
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
    if (DownloadPkgFile(task->url, task->path, task->title)) {
        std::string error;
        if (InstallPkgOnPS4(task->path, task->title, error))
            SetDownloadStatus("Installation started: " + task->title);
        else
            SetDownloadStatus("Downloaded, install not started: " + error);
    } else {
        // DownloadPkgFile uses a .part file and atomic rename; preserve any previous valid PKG.
        SetDownloadStatus("Download failed or incomplete - check source and internet");
    }
    pthread_mutex_lock(&g_download_mutex);
    g_download_active = false;
    pthread_mutex_unlock(&g_download_mutex);
    delete task;
    return nullptr;
}

static bool StartDownloadAndInstall(const std::string& url, const std::string& path, const std::string& title) {
    // Reap the previous completed worker before replacing its pthread handle.
    pthread_t previous_thread;
    bool join_previous = false;
    pthread_mutex_lock(&g_download_mutex);
    if (g_download_active) {
        g_download_status = "A download is already running";
        pthread_mutex_unlock(&g_download_mutex);
        return false;
    }
    if (g_download_thread_valid) {
        previous_thread = g_download_thread;
        g_download_thread_valid = false;
        join_previous = true;
    }
    pthread_mutex_unlock(&g_download_mutex);
    if (join_previous) pthread_join(previous_thread, nullptr);

    pthread_mutex_lock(&g_download_mutex);
    if (g_download_active) {
        g_download_status = "A download is already running";
        pthread_mutex_unlock(&g_download_mutex);
        return false;
    }
    g_download_active = true;
    g_download_status = "Downloading: " + title;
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
    if (startup_log.is_open()) {
        startup_log << "Network initialization: " << (network_ready ? "OK" : "FAILED") << std::endl;
        startup_log.flush();
    }
    std::vector<GameItem> games, apps;
    if (network_ready) {
        // Download to a temporary file and atomically replace the cache only after
        // a complete successful response. A failed refresh must never destroy the
        // last known-good catalogue used for offline startup.
        const std::string catalog_cache = "/data/HashwaStore/games.json";
        const std::string catalog_temp = catalog_cache + ".download.tmp";
        remove(catalog_temp.c_str());
        bool catalog_reachable = HttpDownloadFile(URL_GAMES_JSON, catalog_temp);
        if (catalog_reachable) {
            // A successful HTTP response can still be an HTML error page or
            // malformed JSON. Never replace the offline cache with it.
            try {
                std::ifstream candidate(catalog_temp.c_str());
                nlohmann::json parsed;
                candidate >> parsed;
                catalog_reachable = parsed.is_object() &&
                    parsed.contains("games") && parsed["games"].is_array() &&
                    !parsed["games"].empty();
                if (catalog_reachable) {
                    for (const auto& item : parsed["games"]) {
                        if (!item.is_object()) { catalog_reachable = false; break; }
                    }
                }
            } catch (const std::exception&) {
                catalog_reachable = false;
            }
            if (!catalog_reachable) remove(catalog_temp.c_str());
        }
        if (catalog_reachable) {
            if (std::rename(catalog_temp.c_str(), catalog_cache.c_str()) != 0) {
                remove(catalog_temp.c_str());
                catalog_reachable = false;
            }
        }
        if (startup_log.is_open()) {
            startup_log << "Catalog HTTP fetch: " << (catalog_reachable ? "OK" : "FAILED; keeping previous cache") << std::endl;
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
                                game.dlcs.push_back(entry);
                            }
                        }
                        game.cover_url = item.value("cover_url", std::string());
                        game.bg_url = item.value("bg_url", std::string());
                        game.base_pkg = item.value("base_pkg_url", std::string());
                        game.update_pkg = item.value("update_pkg_url", std::string());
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
    // Keep the language loaded from persistent settings; never overwrite it on startup.

    StoreUI ui;
    std::string cached_search_query;
    bool cached_downloadable_only = ui.downloadable_only;
    std::vector<GameItem> filtered_games = FilterCatalog(games, ui.search_query, ui.downloadable_only);
    std::vector<GameItem> filtered_apps = FilterCatalog(apps, ui.search_query, ui.downloadable_only);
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
                                   now - pad_direction_started[direction_slot] >= 180 &&
                                   now - pad_direction_last_repeat[direction_slot] >= 65) {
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
        if (cached_search_query != ui.search_query || cached_downloadable_only != ui.downloadable_only) {
            filtered_games = FilterCatalog(games, ui.search_query, ui.downloadable_only);
            filtered_apps = FilterCatalog(apps, ui.search_query, ui.downloadable_only);
            cached_search_query = ui.search_query;
            cached_downloadable_only = ui.downloadable_only;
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
                // A details dialog owns input until dismissed. Do not let tab,
                // search or filter shortcuts change the item behind the dialog.
                if (ui.show_game_modal &&
                    event.cbutton.button != SDL_CONTROLLER_BUTTON_A &&
                    event.cbutton.button != SDL_CONTROLLER_BUTTON_B &&
                    event.cbutton.button != SDL_CONTROLLER_BUTTON_DPAD_LEFT &&
                    event.cbutton.button != SDL_CONTROLLER_BUTTON_DPAD_RIGHT &&
                    event.cbutton.button != SDL_CONTROLLER_BUTTON_DPAD_UP &&
                    event.cbutton.button != SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                    continue;
                }
                const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? filtered_apps : filtered_games;
                const int game_count = static_cast<int>(active_items.size());
                switch (event.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                        ui.current_tab = (ui.current_tab > 0) ? ui.current_tab - 1 : 3;
                        ui.selected_game_idx = 0;
                        ui.show_game_modal = false;
                        break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                        ui.current_tab = (ui.current_tab < 3) ? ui.current_tab + 1 : 0;
                        ui.selected_game_idx = 0;
                        ui.show_game_modal = false;
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
                        if (ui.show_game_modal) {
                            ui.modal_option_idx = std::min(ui.modal_option_idx + 1, ModalOptionCount(active_items, ui.selected_game_idx) - 1);
                        }
                        else if ((ui.current_tab == 0 || ui.current_tab == 1) && ui.selected_game_idx % 5 < 4 && ui.selected_game_idx + 1 < game_count) ++ui.selected_game_idx;
                        else if (ui.current_tab == 3) ui.selected_setting_idx = std::min(2, ui.selected_setting_idx + 1);
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                        if (ui.show_game_modal) {
                            const int count = ModalOptionCount(active_items, ui.selected_game_idx);
                            ui.modal_option_idx = std::min(ui.modal_option_idx + 1, count - 1);
                        } else if (!ui.show_game_modal && (ui.current_tab == 0 || ui.current_tab == 1) &&
                            ui.selected_game_idx / 5 < (game_count - 1) / 5)
                            ui.selected_game_idx = std::min(ui.selected_game_idx + 5, game_count - 1);
                        else if (!ui.show_game_modal && ui.current_tab == 3) {
                            if (ui.selected_setting_idx == 0) settings.cover_size = (settings.cover_size == COVER_LARGE) ? COVER_SMALL : static_cast<CoverSize>(static_cast<int>(settings.cover_size) + 1);
                            else if (ui.selected_setting_idx == 1) settings.theme_index = (settings.theme_index + 1) % static_cast<int>(settings.themes.size());
                            else settings.current_lang = (settings.current_lang == LANG_AR) ? LANG_EN : LANG_AR;
                            settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_UP:
                        if (ui.show_game_modal) {
                            ui.modal_option_idx = std::max(0, ui.modal_option_idx - 1);
                        } else if (!ui.show_game_modal && (ui.current_tab == 0 || ui.current_tab == 1) && ui.selected_game_idx >= 5)
                            ui.selected_game_idx -= 5;
                        else if (!ui.show_game_modal && ui.current_tab == 3) {
                            if (ui.selected_setting_idx == 0) settings.cover_size = (settings.cover_size == COVER_SMALL) ? COVER_LARGE : static_cast<CoverSize>(static_cast<int>(settings.cover_size) - 1);
                            else if (ui.selected_setting_idx == 1) settings.theme_index = (settings.theme_index + static_cast<int>(settings.themes.size()) - 1) % static_cast<int>(settings.themes.size());
                            else settings.current_lang = (settings.current_lang == LANG_AR) ? LANG_EN : LANG_AR;
                            settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                        if (ui.show_game_modal) {
                            const int option_count = ModalOptionCount(active_items, ui.selected_game_idx);
                            ui.modal_option_idx = std::max(0, ui.modal_option_idx - 1);
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && ui.selected_game_idx > 0 && ui.selected_game_idx % 5 != 0) --ui.selected_game_idx;
                        else if (ui.current_tab == 3) ui.selected_setting_idx = std::max(0, ui.selected_setting_idx - 1);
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
                                const std::string filename = std::string("/data/HashwaStore/downloads/") +
                                    selected.id + package_suffix;
                                StartDownloadAndInstall(url, filename, selected.title_en);
                            }
                        } else if (ui.current_tab == 3) {
                            if (ui.selected_setting_idx == 0) settings.cover_size = (settings.cover_size == COVER_LARGE) ? COVER_SMALL : static_cast<CoverSize>(static_cast<int>(settings.cover_size) + 1);
                            else if (ui.selected_setting_idx == 1) settings.theme_index = (settings.theme_index + 1) % static_cast<int>(settings.themes.size());
                            else settings.current_lang = (settings.current_lang == LANG_AR) ? LANG_EN : LANG_AR;
                            settings.Save();
                        } else if ((ui.current_tab == 0 || ui.current_tab == 1) && game_count > 0) {
                            ui.show_game_modal = true;
                            ui.modal_option_idx = 0;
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
        RenderStoreUI(renderer, ui, active_theme, settings.cover_size, filtered_games, filtered_apps, settings.current_lang, GetDownloadStatus(), downloaded_packages);

        // تحديث الشاشة
        SDL_RenderPresent(renderer);
        SDL_Delay(1); // Yield a tiny slice to the system without adding visible input latency.
    }

    // Wait for the background transfer/installer hand-off before tearing down
    // the shared HTTP and network services it may still be using.
    pthread_t download_thread_to_join;
    bool join_download_thread = false;
    pthread_mutex_lock(&g_download_mutex);
    if (g_download_thread_valid) {
        download_thread_to_join = g_download_thread;
        g_download_thread_valid = false;
        join_download_thread = true;
    }
    pthread_mutex_unlock(&g_download_mutex);
    if (join_download_thread) pthread_join(download_thread_to_join, nullptr);

    // تنظيف الموارد عند الإغلاق
    settings.Save();
    if (g_ui_audio) { SDL_ClearQueuedAudio(g_ui_audio); SDL_CloseAudioDevice(g_ui_audio); g_ui_audio = 0; }
    if (native_pad >= 0) scePadClose(native_pad);
    if (user_service_ready) sceUserServiceTerminate();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    ShutdownNetwork();
    return 0;
}
