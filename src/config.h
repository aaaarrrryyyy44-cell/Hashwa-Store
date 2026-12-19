#ifndef CONFIG_H
#define CONFIG_H

// معلومات التطبيق الأساسية
#define APP_TITLE_ID    "HSHW00001"
#define APP_NAME_EN     "Hashwa Store"
#define APP_NAME_AR     "مكتبة حشوه"
#define APP_VERSION     "1.2.0"
#define APP_VER_CODE    4

// روابط السيرفر السحابي الخاصة بحسابك
#define URL_GAMES_JSON   "https://raw.githubusercontent.com/aaaarrrryyyy44-cell/Hashwa-Store/fix/download-ui-performance/server/games.json"
#define URL_VERSION_JSON "https://raw.githubusercontent.com/aaaarrrryyyy44-cell/Hashwa-Store/main/server/version.json"

// أبعاد الشاشة القياسية للتلفاز (Full HD 1080p)
#define SCREEN_WIDTH    1920
#define SCREEN_HEIGHT   1080

// اللغات المدعومة
enum Language {
    LANG_AR = 0, // العربية (من اليمين لليسار RTL)
    LANG_EN = 1  // الإنجليزية (من اليسار لليمين LTR)
};

#endif // CONFIG_H
