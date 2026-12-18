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
    Language current_lang = LANG_EN;        // English is the default language.
    int theme_index = 0;                    // اللون الافتراضي: أزرق بلاي ستيشن
    CoverSize cover_size = COVER_MEDIUM;    // الحجم الافتراضي للأغلفة: متوسط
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
            file << (int)current_lang << "\n";
            file << theme_index << "\n";
            file << (int)cover_size << "\n";
            file.close();
        }
    }

    // استرجاع الإعدادات المحفوظة عند تشغيل المكتبة
    void Load() {
        std::ifstream file(SETTINGS_FILE_PATH);
        if (file.is_open()) {
            int lang_val = 0, t_idx = 0, c_size = 1;
            file >> lang_val >> t_idx >> c_size;
            // Ignore legacy saved Arabic preference: English is the product default.
            current_lang = LANG_EN;
            if (t_idx >= 0 && t_idx < (int)themes.size()) theme_index = t_idx;
            if (c_size >= 0 && c_size <= 2) cover_size = (CoverSize)c_size;
            file.close();
        }
    }
};

#endif // SETTINGS_H
