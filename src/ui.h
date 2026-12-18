#ifndef UI_H
#define UI_H

#include <SDL2/SDL.h>
#include <vector>
#include <string>
#include <cstdint>
#include "config.h"
#include "lang.h"

// هيكل بيانات الإضافة (DLC)
struct DlcItem {
    std::string name_ar;
    std::string name_en;
    std::string size;
    std::string url;
};

// هيكل بيانات اللعبة الكاملة
struct GameItem {
    std::string id;
    std::string item_type;
    std::string title_ar;
    std::string title_en;
    std::string category;
    std::string version;
    std::string size;
    std::string rating;
    std::string players;
    std::string age_rating;
    std::string description;
    std::string cover_url;
    std::string bg_url;
    std::string base_pkg;
    std::string update_pkg;
    std::vector<DlcItem> dlcs;
};

struct DownloadProgress {
    std::string status;
    uint64_t received_bytes = 0;
    uint64_t total_bytes = 0;
    double speed_bytes_per_second = 0.0;
    bool active = false;
};

// ألوان الواجهة المتاحة للتخصيص
struct ThemeColor {
    std::string name_ar;
    std::string name_en;
    SDL_Color primary;    // اللون الرئيسي المميز
    SDL_Color bg_dark;    // خلفية الشاشة الداكنة
    SDL_Color card_bg;    // خلفية البطاقات
};

// أحجام أغلفة الألعاب
enum CoverSize {
    COVER_SMALL  = 0, // 220x300
    COVER_MEDIUM = 1, // 280x380 (الافتراضي)
    COVER_LARGE  = 2  // 340x460
};

// دوال رسم الواجهة العصرية
class StoreUI {
public:
    int current_tab = 0;         // 0: الألعاب، 1: التطبيقات، 2: التنزيلات، 3: الإعدادات
    int selected_category = 0;   // التصنيف المختار (الكل، أكشن، إلخ)
    int selected_game_idx = 0;   // اللعبة المختارة في الشريط الأفقي
    bool show_game_modal = false;// نافذة خيارات التحميل (Base / Update / DLC)
    int modal_option_idx = 0;    // الخيار المحدد داخل نافذة اللعبة
    std::string search_query;    // نص البحث عن لعبة أو تطبيق أو رقم تعريف
    bool search_active = false;  // لوحة البحث الافتراضية
    int search_key_idx = 0;
    int settings_index = 0;      // موضع الاختيار في لوحة البحث

    void RenderHeader(SDL_Renderer* renderer, const StoreStrings& str, const ThemeColor& theme, Language lang, bool update_available);
    void RenderHorizontalGames(SDL_Renderer* renderer, const std::vector<GameItem>& games, CoverSize c_size, const ThemeColor& theme, Language lang);
    void RenderGameDetailsModal(SDL_Renderer* renderer, const GameItem& game, const StoreStrings& str, const ThemeColor& theme, Language lang);
};

#endif // UI_H
