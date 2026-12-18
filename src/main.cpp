#include <SDL2/SDL.h>
#include <orbis/libkernel.h>
#include <orbis/Net.h>
#include <orbis/Http.h>
#include <orbis/Sysmodule.h>
#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <cstring>
#include "config.h"
#include "lang.h"
#include "ui.h"
#include "settings.h"

// تعريف الدالة الموجودة في ui.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size);

// دالة التحميل المباشر لملفات PKG باستخدام مكتبة Orbis HTTP المدمجة في PS4
bool DownloadPkgFile(const std::string& url, const std::string& output_path) {
    int netMemId = sceNetPoolCreate("HashwaNetPool", 16 * 1024, 0);
    if (netMemId < 0) return false;

    int libhttpCtxId = sceHttpInit(netMemId, 0, 16 * 1024);
    if (libhttpCtxId < 0) {
        sceNetPoolDestroy(netMemId);
        return false;
    }

    int tmplId = sceHttpCreateTemplate(libhttpCtxId, "HashwaStore/1.0", ORBIS_HTTP_VERSION_1_1, 1);
    int connId = sceHttpCreateConnectionWithURL(tmplId, url.c_str(), 1);
    int reqId = sceHttpCreateRequestWithURL(connId, ORBIS_METHOD_GET, url.c_str(), 0);

    bool success = false;
    if (sceHttpSendRequest(reqId, NULL, 0) >= 0) {
        FILE* fp = fopen(output_path.c_str(), "wb");
        if (fp) {
            unsigned char buf[16384];
            int readBytes = 0;
            while ((readBytes = sceHttpReadData(reqId, buf, sizeof(buf))) > 0) {
                fwrite(buf, 1, readBytes, fp);
            }
            fclose(fp);
            success = true;
        }
    }

    if (reqId >= 0) sceHttpDeleteRequest(reqId);
    if (connId >= 0) sceHttpDeleteConnection(connId);
    if (tmplId >= 0) sceHttpDeleteTemplate(tmplId);
    sceHttpTerm(libhttpCtxId);
    sceNetPoolDestroy(netMemId);

    return success;
}

// دالة تثبيت ملف PKG داخل نظام البلاي ستيشن بعد اكتمال التحميل
void InstallPkgOnPS4(const std::string& pkg_path) {
    std::cout << "Installing PKG: " << pkg_path << std::endl;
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

    // ابدأ بالفيديو فقط؛ فشل تهيئة يد التحكم لا ينبغي أن يمنع فتح المتجر.
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        log_error("SDL_Init video failed");
        return -1;
    }

    // يد التحكم اختيارية، ونكمل التشغيل حتى لو لم تتوفر.
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0) {
        log_error("SDL gamecontroller unavailable");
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
    bool running = true;
    SDL_Event event;

    // 3. حلقة التشغيل الرئيسية واستقبال أوامر يد التحكم (DualShock / DualSense)
    while (running) {
        StoreStrings strings = GetStrings(settings.current_lang);
        ThemeColor active_theme = settings.GetActiveTheme();

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            }
            if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                switch (event.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: // زر L1 للتنقل بين التبويبات
                        ui.current_tab = (ui.current_tab > 0) ? ui.current_tab - 1 : 2;
                        break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: // زر R1 للتنقل بين التبويبات
                        ui.current_tab = (ui.current_tab < 2) ? ui.current_tab + 1 : 0;
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: // التصفح الأفقي يميناً
                        if (ui.current_tab == 0) ui.selected_game_idx++;
                        break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: // التصفح الأفقي يساراً
                        if (ui.current_tab == 0 && ui.selected_game_idx > 0) ui.selected_game_idx--;
                        break;
                    case SDL_CONTROLLER_BUTTON_A: // زر X للتأكيد أو حفظ الإعدادات
                        if (ui.current_tab == 2) {
                            settings.theme_index = (settings.theme_index + 1) % settings.themes.size();
                            settings.Save();
                        }
                        break;
                    case SDL_CONTROLLER_BUTTON_B: // زر O للرجوع
                        ui.show_game_modal = false;
                        break;
                }
            }
        }

        // مسح الشاشة بلون الثيم المختار
        SDL_SetRenderDrawColor(renderer, active_theme.bg_dark.r, active_theme.bg_dark.g, active_theme.bg_dark.b, 255);
        SDL_RenderClear(renderer);

        // رسم الواجهة الرسومية كاملة (الشريط العلوي + بطاقات الألعاب + القوائم)
        RenderStoreUI(renderer, ui, active_theme, settings.cover_size);

        // تحديث الشاشة
        SDL_RenderPresent(renderer);
    }

    // تنظيف الموارد عند الإغلاق
    settings.Save();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
