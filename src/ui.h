#ifndef UI_H
#define UI_H

#include <SDL2/SDL.h>
#include <vector>
#include <string>
#include "config.h"
#include "lang.h"

// هيكل بيانات الإضافة (DLC)
struct DlcItem {
    std::string name_ar;
    std::string name_en;
    std::string size;
    std::string url;
};

// رابط حزمة منفصل يمكن عرضه واختياره من قائمة التنزيلات.
struct PackageLink {
    std::string name;
    std::string url;
    std::string size;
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
    std::vector<PackageLink> base_packages;
    std::vector<PackageLink> update_packages;
    std::vector<DlcItem> dlcs;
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
    int selected_game_idx = 0;   // Selected catalogue item
    int selected_setting_idx = 0; // Focused settings row
    bool show_game_modal = false;// نافذة خيارات التحميل (Base / Update / DLC)
    int modal_option_idx = 0;    // selected package type
    bool modal_showing_links = false; // second-level package link list
    int selected_package_idx = 0; // focused package URL in the list
    std::string search_query;    // نص البحث عن لعبة أو تطبيق أو رقم تعريف
    bool search_active = false;  // لوحة البحث الافتراضية
    bool downloadable_only = false; // Square toggles entries that have at least one package URL
    int search_key_idx = 0;      // موضع الاختيار في لوحة البحث
    float animation_time = 0.0f;

    void RenderHeader(SDL_Renderer* renderer, const StoreStrings& str, const ThemeColor& theme, Language lang, bool update_available);
    void RenderHorizontalGames(SDL_Renderer* renderer, const std::vector<GameItem>& games, CoverSize c_size, const ThemeColor& theme, Language lang);
    void RenderGameDetailsModal(SDL_Renderer* renderer, const GameItem& game, const StoreStrings& str, const ThemeColor& theme, Language lang);
};

void ShutdownStoreUIResources(SDL_Renderer* renderer);

#endif // UI_H
