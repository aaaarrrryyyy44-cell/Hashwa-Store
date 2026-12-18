#ifndef LANG_H
#define LANG_H

#include <string>
#include "config.h"

struct StoreStrings {
    std::string store_title;
    std::string tab_games;
    std::string tab_apps;
    std::string tab_downloads;
    std::string tab_settings;
    std::string btn_download_base;
    std::string btn_download_update;
    std::string btn_download_dlc;
    std::string btn_update_store;
    std::string set_language;
    std::string set_theme_color;
    std::string set_cover_size;
    std::string size_small;
    std::string size_medium;
    std::string size_large;
    std::string status_downloading;
    std::string status_installing;
    std::string status_completed;
};

inline StoreStrings GetStrings(Language lang) {
    StoreStrings s;
    if (lang == LANG_AR) {
        s.store_title         = "مكتبة حشوه";
        s.tab_games           = "الألعاب";
        s.tab_apps            = "التطبيقات";
        s.tab_downloads       = "التنزيلات";
        s.tab_settings        = "الإعدادات";
        s.btn_download_base   = "تحميل اللعبة الأساسية";
        s.btn_download_update = "تحميل التحديث";
        s.btn_download_dlc    = "تحميل الإضافات (DLC)";
        s.btn_update_store    = "تحديث المكتبة";
        s.set_language        = "لغة الواجهة: العربية";
        s.set_theme_color     = "لون الواجهة";
        s.set_cover_size      = "حجم أغلفة الألعاب";
        s.size_small          = "صغير";
        s.size_medium         = "متوسط";
        s.size_large          = "كبير";
        s.status_downloading  = "جاري التحميل...";
        s.status_installing   = "جاري التثبيت...";
        s.status_completed    = "اكتمل التثبيت";
    } else {
        s.store_title         = "Hashwa Store";
        s.tab_games           = "Games";
        s.tab_apps            = "Apps";
        s.tab_downloads       = "Downloads";
        s.tab_settings        = "Settings";
        s.btn_download_base   = "Download Base Game";
        s.btn_download_update = "Download Update";
        s.btn_download_dlc    = "Download DLC";
        s.btn_update_store    = "Update Store";
        s.set_language        = "Language: English";
        s.set_theme_color     = "Theme Color";
        s.set_cover_size      = "Cover Size";
        s.size_small          = "Small";
        s.size_medium         = "Medium";
        s.size_large          = "Large";
        s.status_downloading  = "Downloading...";
        s.status_installing   = "Installing...";
        s.status_completed    = "Installed";
    }
    return s;
}

#endif // LANG_H
