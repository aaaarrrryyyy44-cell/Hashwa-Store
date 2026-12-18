#include "ui.h"
#include "config.h"
#include <SDL2/SDL.h>

// دالة مساعدة لرسم مستطيل بحواف واضحة
static void DrawRect(SDL_Renderer* renderer, int x, int y, int w, int h, SDL_Color color, bool filled = true) {
    SDL_Rect rect = { x, y, w, h };
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    if (filled) {
        SDL_RenderFillRect(renderer, &rect);
    } else {
        SDL_RenderDrawRect(renderer, &rect);
    }
}

// رسم الشريط العلوي (اسم المكتبة + التبويبات: الألعاب، التنزيلات، الإعدادات)
void RenderTopBar(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme) {
    // خلفية الشريط العلوي
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, 110, theme.card_bg, true);
    // خط سفلي بلون الثيم النشط
    DrawRect(renderer, 0, 106, SCREEN_WIDTH, 4, theme.accent, true);

    // مربعات التبويبات الثلاثة (0: الألعاب، 1: التنزيلات، 2: الإعدادات)
    int start_x = 120;
    int tab_w = 240;
    int tab_h = 56;
    int gap = 24;

    for (int i = 0; i < 3; i++) {
        int x = start_x + i * (tab_w + gap);
        int y = 27;
        bool is_active = (ui.current_tab == i);

        SDL_Color bg = is_active ? theme.accent : theme.bg_dark;
        DrawRect(renderer, x, y, tab_w, tab_h, bg, true);
        if (is_active) {
            SDL_Color white = {255, 255, 255, 255};
            DrawRect(renderer, x, y, tab_w, tab_h, white, false);
        }
    }
}

// رسم بطاقات الألعاب الأفقية في التبويب الرئيسي
void RenderGamesGrid(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size) {
    int card_w = 320;
    int card_h = 440;
    if (cover_size == COVER_SMALL)  { card_w = 240; card_h = 330; }
    if (cover_size == COVER_LARGE)  { card_w = 400; card_h = 540; }

    int gap = 40;
    int start_x = 120;
    int start_y = 220;

    // رسم 4 بطاقات تجريبية/ديناميكية مع تمييز البطاقة المحددة بيد التحكم
    int total_cards = 4;
    for (int i = 0; i < total_cards; i++) {
        int x = start_x + i * (card_w + gap);
        int y = start_y;
        bool selected = (i == (ui.selected_game_idx % total_cards));

        // خلفية البطاقة
        DrawRect(renderer, x, y, card_w, card_h, theme.card_bg, true);

        // مساحة الغلاف داخل البطاقة
        DrawRect(renderer, x + 16, y + 16, card_w - 32, card_h - 110, theme.bg_dark, true);

        // إطار مضيء حول البطاقة المحددة بيد التحكم
        if (selected) {
            SDL_Color white = {255, 255, 255, 255};
            for (int b = 0; b < 4; b++) {
                DrawRect(renderer, x - b, y - b, card_w + b * 2, card_h + b * 2, (b < 2) ? theme.accent : white, false);
            }
        }
    }
}

// دالة الرسم الرئيسية التي تُستدعى داخل حلقة main.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size) {
    RenderTopBar(renderer, ui, theme);

    if (ui.current_tab == 0) {
        RenderGamesGrid(renderer, ui, theme, cover_size);
    } else if (ui.current_tab == 1) {
        // شاشة التنزيلات
        DrawRect(renderer, 120, 180, SCREEN_WIDTH - 240, 140, theme.card_bg, true);
        DrawRect(renderer, 160, 260, (SCREEN_WIDTH - 320) / 2, 24, theme.accent, true);
    } else if (ui.current_tab == 2) {
        // شاشة الإعدادات
        for (int i = 0; i < 3; i++) {
            DrawRect(renderer, 120, 180 + i * 110, SCREEN_WIDTH - 240, 84, theme.card_bg, true);
        }
    }
}
