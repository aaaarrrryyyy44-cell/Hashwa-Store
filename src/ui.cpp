#include "ui.h"
#include "config.h"
#include <SDL2/SDL.h>
#include <map>

// تفعيل الشفافية (Alpha Blending) لتأثير الزجاج والتوهج (Glassmorphism & Neon Glow)
static void EnableBlending(SDL_Renderer* renderer) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
}

// رسم مستطيل مع دعم الشفافية
static void DrawRect(SDL_Renderer* renderer, int x, int y, int w, int h, SDL_Color color, bool filled = true) {
    SDL_Rect rect = { x, y, w, h };
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    if (filled) {
        SDL_RenderFillRect(renderer, &rect);
    } else {
        SDL_RenderDrawRect(renderer, &rect);
    }
}

// رسم توهج نيون متدرج حول البطاقات أو الأزرار النشطة
static void DrawNeonGlow(SDL_Renderer* renderer, int x, int y, int w, int h, SDL_Color primary, SDL_Color secondary) {
    for (int i = 1; i <= 6; i++) {
        Uint8 alpha = (Uint8)(140 - i * 20);
        SDL_Color glow = (i <= 3) ? SDL_Color{primary.r, primary.g, primary.b, alpha}
                                  : SDL_Color{secondary.r, secondary.g, secondary.b, alpha};
        DrawRect(renderer, x - i, y - i, w + i * 2, h + i * 2, glow, false);
    }
    SDL_Color bright = {255, 255, 255, 230};
    DrawRect(renderer, x, y, w, h, bright, false);
}

// رسم الخلفية الفضائية المتدرجة (Dark Mode Orbis Edition)
void RenderOrbisBackground(SDL_Renderer* renderer) {
    // خلفية داكنة عميقة (#04060c)
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {4, 6, 12, 255}, true);

    // هالة زرقاء كهربائية في أعلى اليمين
    DrawRect(renderer, SCREEN_WIDTH - 680, 0, 680, 420, {0, 114, 255, 26}, true);
    // هالة بنفسجية ملكية (Orbis Purple) في أعلى اليسار
    DrawRect(renderer, 0, 0, 620, 380, {139, 92, 246, 24}, true);
    // خط ضوئي سماوي خفيف في أسفل الشاشة
    DrawRect(renderer, 0, SCREEN_HEIGHT - 8, SCREEN_WIDTH, 8, {0, 242, 254, 160}, true);
}

// رسم الشريط العلوي الزجاجي (Glassmorphism Navbar)
void RenderTopBar(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme) {
    // لوح زجاجي شبه شفاف
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, 116, {10, 14, 26, 210}, true);
    // خط نيون فاصل أسفل الشريط العلوي
    DrawRect(renderer, 0, 113, SCREEN_WIDTH, 3, {0, 242, 254, 190}, true);

    // شعار مكتبة حشوه (مربع متدرج أزرق/بنفسجي في اليمين)
    DrawRect(renderer, SCREEN_WIDTH - 130, 28, 60, 60, {0, 114, 255, 255}, true);
    DrawRect(renderer, SCREEN_WIDTH - 118, 40, 36, 36, {139, 92, 246, 220}, true);

    // التبويبات الرئيسية (الألعاب، التنزيلات، الإعدادات)
    int start_x = 120;
    int tab_w = 240;
    int tab_h = 54;
    int gap = 24;

    SDL_Color cyan = {0, 242, 254, 255};
    SDL_Color purple = {139, 92, 246, 255};

    for (int i = 0; i < 3; i++) {
        int x = start_x + i * (tab_w + gap);
        int y = 31;
        bool is_active = (ui.current_tab == i);

        SDL_Color bg = is_active ? SDL_Color{0, 114, 255, 220} : SDL_Color{255, 255, 255, 16};
        DrawRect(renderer, x, y, tab_w, tab_h, bg, true);

        if (is_active) {
            DrawNeonGlow(renderer, x, y, tab_w, tab_h, cyan, purple);
        } else {
            DrawRect(renderer, x, y, tab_w, tab_h, {255, 255, 255, 40}, false);
        }
    }
}

// رسم شبكة الألعاب الاحترافية ببطاقات زجاجية وتوهج نيون
void RenderGamesGrid(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games) {
    int card_w = 320, card_h = 460;
    if (cover_size == COVER_SMALL) { card_w = 250; card_h = 360; }
    if (cover_size == COVER_LARGE) { card_w = 390; card_h = 550; }
    const int gap = 42, start_x = 120, start_y = 210, visible_cards = 4;
    SDL_Color cyan = {0, 242, 254, 255}, purple = {139, 92, 246, 255};
    static std::map<std::string, SDL_Texture*> cache;
    static SDL_Renderer* cache_renderer = nullptr;
    if (cache_renderer != renderer) {
        for (auto& entry : cache) SDL_DestroyTexture(entry.second);
        cache.clear(); cache_renderer = renderer;
    }
    int first = (ui.selected_game_idx / visible_cards) * visible_cards;
    for (int slot = 0; slot < visible_cards; ++slot) {
        int index = first + slot;
        if (index >= (int)games.size()) break;
        const GameItem& game = games[index];
        int x = start_x + slot * (card_w + gap), y = start_y;
        bool selected = index == ui.selected_game_idx;
        if (selected) y -= 14;
        DrawRect(renderer, x, y, card_w, card_h, {15, 21, 38, 230}, true);
        SDL_Rect cover_rect = {x + 14, y + 14, card_w - 28, card_h - 125};
        DrawRect(renderer, cover_rect.x, cover_rect.y, cover_rect.w, cover_rect.h, {8, 12, 22, 255}, true);
        SDL_Texture* cover = nullptr;
        auto it = cache.find(game.id);
        if (it != cache.end()) cover = it->second;
        else {
            std::string path = std::string("/app0/assets/") + game.id + ".bmp";
            SDL_Surface* surface = SDL_LoadBMP(path.c_str());
            if (surface) {
                cover = SDL_CreateTextureFromSurface(renderer, surface);
                SDL_FreeSurface(surface);
                if (cover) cache[game.id] = cover;
            }
        }
        if (cover) SDL_RenderCopy(renderer, cover, nullptr, &cover_rect);
        DrawRect(renderer, x + 20, y + card_h - 96, card_w - 40, 2, {255, 255, 255, 45}, true);
        DrawRect(renderer, x + 20, y + card_h - 70, card_w - 40, 12, {8, 12, 22, 255}, true);
        DrawRect(renderer, x + 20, y + card_h - 70, game.base_pkg.empty() ? 20 : card_w - 40, 12,
                 game.base_pkg.empty() ? SDL_Color{120,120,120,220} : SDL_Color{16,185,129,220}, true);
        if (selected) DrawNeonGlow(renderer, x, y, card_w, card_h, cyan, purple);
        else DrawRect(renderer, x, y, card_w, card_h, {255,255,255,32}, false);
    }
}

// رسم نافذة التفاصيل السينمائية (Cinematic Modal) عند الضغط على X
void RenderCinematicModal(SDL_Renderer* renderer, const ThemeColor& theme) {
    // تعتيم الخلفية
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {3, 5, 12, 220}, true);

    int mx = 220, my = 140, mw = SCREEN_WIDTH - 440, mh = SCREEN_HEIGHT - 280;
    // جسم النافذة السينمائية
    DrawRect(renderer, mx, my, mw, mh, {9, 13, 26, 245}, true);
    DrawNeonGlow(renderer, mx, my, mw, mh, {0, 242, 254, 255}, {139, 92, 246, 255});

    // غلاف اللعبة الكبير
    DrawRect(renderer, mx + mw - 380, my + 50, 320, 440, {15, 22, 40, 255}, true);
    DrawRect(renderer, mx + mw - 380, my + 50, 320, 440, {0, 242, 254, 150}, false);

    // صفوف حزم التحميل (Base PKG / Update / Orbis Arabic Patch)
    for (int i = 0; i < 3; i++) {
        int ry = my + 280 + i * 95;
        DrawRect(renderer, mx + 60, ry, mw - 500, 74, {255, 255, 255, 16}, true);
        DrawRect(renderer, mx + 60, ry, mw - 500, 74, (i == 2) ? SDL_Color{139, 92, 246, 180} : SDL_Color{255, 255, 255, 35}, false);
        // زر التحميل المباشر
        DrawRect(renderer, mx + 80, ry + 17, 160, 40, {0, 114, 255, 235}, true);
    }
}

// شريط أزرار التحكم السفلي بأسلوب PlayStation
void RenderFooterBar(SDL_Renderer* renderer) {
    DrawRect(renderer, 0, SCREEN_HEIGHT - 64, SCREEN_WIDTH, 64, {5, 8, 18, 220}, true);
    DrawRect(renderer, 0, SCREEN_HEIGHT - 65, SCREEN_WIDTH, 1, {255, 255, 255, 35}, true);
}

// دالة الرسم الرئيسية التي تُستدعى داخل حلقة main.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games) {
    EnableBlending(renderer);
    RenderOrbisBackground(renderer);
    RenderTopBar(renderer, ui, theme);

    if (ui.current_tab == 0) {
        RenderGamesGrid(renderer, ui, theme, cover_size, games);
    } else if (ui.current_tab == 1) {
        // شاشة التنزيلات بتصميم Glassmorphism
        DrawRect(renderer, 120, 200, SCREEN_WIDTH - 240, 150, {15, 21, 38, 200}, true);
        DrawNeonGlow(renderer, 120, 200, SCREEN_WIDTH - 240, 150, {0, 242, 254, 255}, {0, 114, 255, 255});
        DrawRect(renderer, 160, 290, SCREEN_WIDTH - 320, 22, {8, 12, 22, 255}, true);
        DrawRect(renderer, 160, 290, (SCREEN_WIDTH - 320) * 65 / 100, 22, {0, 242, 254, 255}, true);
    } else if (ui.current_tab == 2) {
        // شاشة الإعدادات
        for (int i = 0; i < 3; i++) {
            DrawRect(renderer, 120, 200 + i * 115, SCREEN_WIDTH - 240, 88, {15, 21, 38, 200}, true);
            DrawRect(renderer, 120, 200 + i * 115, SCREEN_WIDTH - 240, 88, {255, 255, 255, 35}, false);
        }
    }

    if (ui.show_game_modal) {
        RenderCinematicModal(renderer, theme);
    }

    RenderFooterBar(renderer);
}
