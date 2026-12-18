#include <SDL2/SDL.h>
#include <curl/curl.h>
#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include "config.h"
#include "lang.h"
#include "ui.h"
#include "settings.h"

// تعريف الدالة الموجودة في ui.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size);

// دالة كتابة البيانات المحملة من السيرفر إلى القرص الصلب للبلاي ستيشن
size_t WriteDataCallback(void* ptr, size_t size, size_t nmemb, FILE* stream) {
    return fwrite(ptr, size, nmemb, stream);
}

// دالة التحميل المباشر لملفات PKG (الألعاب، التحديثات، DLC، أو تحديث المكتبة)
bool DownloadPkgFile(const std::string& url, const std::string& output_path) {
    CURL* curl = curl_easy_init();
    if (!curl) return false;

    FILE* fp = fopen(output_path.c_str(), "wb");
    if (!fp) {
        curl_easy_cleanup(curl);
        return false;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteDataCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);

    CURLcode res = curl_easy_perform(curl);
    fclose(fp);
    curl_easy_cleanup(curl);
    return (res == CURLE_OK);
}

// دالة تثبيت ملف PKG داخل نظام البلاي ستيشن بعد اكتمال التحميل
void InstallPkgOnPS4(const std::string& pkg_path) {
    std::cout << "Installing PKG: " << pkg_path << std::endl;
}

int main(int argc, char* argv[]) {
    // 1. تهيئة الشبكة والواجهة الرسومية بأبعاد التلفاز 1920x1080
    curl_global_init(CURL_GLOBAL_ALL);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) {
        return -1;
    }

    SDL_Window* window = SDL_CreateWindow(
        APP_NAME_EN,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_WIDTH, SCREEN_HEIGHT,
        SDL_WINDOW_FULLSCREEN
    );
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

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
    curl_global_cleanup();
    return 0;
}
