#ifndef SETTINGS_H
#define SETTINGS_H

#include <fstream>
#include <vector>
#include <string>
#include <sys/stat.h>
#include "config.h"
#include "ui.h"

// مسار حفظ الإعدادات داخل قرص البلاي ستيشن
#define SETTINGS_FILE_PATH "/data/HashwaStore/settings.cfg"

class StoreSettings {
public:
    Language current_lang = LANG_EN;        // English-only release until Arabic shaping and RTL are validated.
    int theme_index = 0;                    // اللون الافتراضي: أزرق بلاي ستيشن
    CoverSize cover_size = COVER_MEDIUM;    // Default cover size.
    bool swap_confirm_buttons = false;      // false: Cross confirms; true: Circle confirms.
    bool sound_enabled = true;
    std::vector<ThemeColor> themes;

    StoreSettings() {
        // قائمة الألوان العصرية المتاحة في الإعدادات
        themes = {
            { "أزرق بلاي ستيشن", "PS Blue",      {0, 112, 209, 255},  {12, 16, 26, 255}, {22, 28, 42, 255} },
            { "أحمر ناري",       "Crimson Red",  {220, 38, 38, 255},  {20, 12, 14, 255}, {36, 20, 24, 255} },
            { "بنفسجي ملكي",     "Royal Purple", {147, 51, 234, 255}, {18, 12, 28, 255}, {30, 22, 46, 255} },
            { "أخضر زمردي",      "Emerald Green",{16, 185, 129, 255}, {10, 22, 18, 255}, {18, 36, 30, 255} },
            { "ذهبي فاخر",       "Luxury Gold",  {234, 179, 8, 255},   {20, 18, 12, 255}, {36, 32, 20, 255} }
        };
    }

    // الحصول على اللون النشط حالياً
    ThemeColor GetActiveTheme() const {
        if (theme_index >= 0 && theme_index < (int)themes.size()) {
            return themes[theme_index];
        }
        return themes[0];
    }

    // حفظ الإعدادات في ذاكرة الجهاز
    void Save() {
        mkdir("/data/HashwaStore", 0777);
        std::ofstream file(SETTINGS_FILE_PATH);
        if (file.is_open()) {
            file << 5 << "\n"; // Settings format version.
            file << (int)current_lang << "\n";
            file << theme_index << "\n";
            file << (int)cover_size << "\n";
            file << (swap_confirm_buttons ? 1 : 0) << "\n";
            file << (sound_enabled ? 1 : 0) << "\n";
            file.close();
        }
    }

    // استرجاع الإعدادات المحفوظة عند تشغيل المكتبة
    void Load() {
        std::ifstream file(SETTINGS_FILE_PATH);
        if (file.is_open()) {
            int format_or_legacy_lang = 0;
            int lang_val = (int)LANG_EN, t_idx = 0, c_size = 1;
            file >> format_or_legacy_lang;
            if (format_or_legacy_lang == 5) {
                int swap_buttons = 0, sound = 1;
                file >> lang_val >> t_idx >> c_size >> swap_buttons >> sound;
                current_lang = (lang_val == (int)LANG_AR) ? LANG_AR : LANG_EN;
                swap_confirm_buttons = (swap_buttons != 0);
                sound_enabled = (sound != 0);
            } else if (format_or_legacy_lang == 4) {
                int swap_buttons = 0, sound = 1;
                file >> lang_val >> t_idx >> c_size >> swap_buttons >> sound;
                current_lang = LANG_EN;
                swap_confirm_buttons = (swap_buttons != 0);
                sound_enabled = (sound != 0);
            } else if (format_or_legacy_lang == 3) {
                file >> lang_val >> t_idx >> c_size;
                current_lang = LANG_EN;
            } else if (format_or_legacy_lang == 2) {
                // Version 2 was written by builds that forcibly saved English at startup.
                file >> lang_val >> t_idx >> c_size;
                current_lang = LANG_EN;
            } else {
                // Migrate the old three-line format. Earlier builds forced English
                // on every launch, so the legacy language value is not trustworthy.
                file >> t_idx >> c_size;
                current_lang = LANG_AR;
            }
            if (t_idx >= 0 && t_idx < (int)themes.size()) theme_index = t_idx;
            if (c_size >= 0 && c_size <= 2) cover_size = (CoverSize)c_size;
            file.close();
        }
    }
};

#endif // SETTINGS_H
