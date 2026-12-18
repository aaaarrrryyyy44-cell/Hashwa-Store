#include "ui.h"
#include "config.h"
#include <SDL2/SDL.h>
#include <map>
#include <algorithm>
#include <array>
#include <string>


// Tiny built-in 5x7 font keeps the UI readable without adding an external SDL_ttf dependency.
static void DrawText(SDL_Renderer* renderer, int x, int y, const std::string& value, int scale, SDL_Color color) {
    static const std::map<char, std::array<const char*,7>> font = {
        {'A',{"01110","10001","10001","11111","10001","10001","10001"}},
        {'B',{"11110","10001","10001","11110","10001","10001","11110"}},
        {'C',{"01111","10000","10000","10000","10000","10000","01111"}},
        {'D',{"11110","10001","10001","10001","10001","10001","11110"}},
        {'E',{"11111","10000","10000","11110","10000","10000","11111"}},
        {'F',{"11111","10000","10000","11110","10000","10000","10000"}},
        {'G',{"01111","10000","10000","10111","10001","10001","01111"}},
        {'H',{"10001","10001","10001","11111","10001","10001","10001"}},
        {'I',{"11111","00100","00100","00100","00100","00100","11111"}},
        {'J',{"00111","00010","00010","00010","10010","10010","01100"}},
        {'K',{"10001","10010","10100","11000","10100","10010","10001"}},
        {'L',{"10000","10000","10000","10000","10000","10000","11111"}},
        {'M',{"10001","11011","10101","10101","10001","10001","10001"}},
        {'N',{"10001","11001","10101","10011","10001","10001","10001"}},
        {'O',{"01110","10001","10001","10001","10001","10001","01110"}},
        {'P',{"11110","10001","10001","11110","10000","10000","10000"}},
        {'Q',{"01110","10001","10001","10001","10101","10010","01101"}},
        {'R',{"11110","10001","10001","11110","10100","10010","10001"}},
        {'S',{"01111","10000","10000","01110","00001","00001","11110"}},
        {'T',{"11111","00100","00100","00100","00100","00100","00100"}},
        {'U',{"10001","10001","10001","10001","10001","10001","01110"}},
        {'V',{"10001","10001","10001","10001","10001","01010","00100"}},
        {'W',{"10001","10001","10001","10101","10101","10101","01010"}},
        {'X',{"10001","10001","01010","00100","01010","10001","10001"}},
        {'Y',{"10001","10001","01010","00100","00100","00100","00100"}},
        {'Z',{"11111","00001","00010","00100","01000","10000","11111"}},
        {'0',{"01110","10001","10011","10101","11001","10001","01110"}},
        {'1',{"00100","01100","00100","00100","00100","00100","01110"}},
        {'2',{"01110","10001","00001","00010","00100","01000","11111"}},
        {'3',{"11110","00001","00001","01110","00001","00001","11110"}},
        {'4',{"00010","00110","01010","10010","11111","00010","00010"}},
        {'5',{"11111","10000","10000","11110","00001","00001","11110"}},
        {'6',{"01110","10000","10000","11110","10001","10001","01110"}},
        {'7',{"11111","00001","00010","00100","01000","01000","01000"}},
        {'8',{"01110","10001","10001","01110","10001","10001","01110"}},
        {'9',{"01110","10001","10001","01111","00001","00001","01110"}},
        {'-',{"00000","00000","00000","11111","00000","00000","00000"}},
        {'.',{"00000","00000","00000","00000","00000","00110","00110"}},
        {':',{"00000","00110","00110","00000","00110","00110","00000"}},
        {'/',{"00001","00010","00010","00100","01000","01000","10000"}},
        {' ',{"00000","00000","00000","00000","00000","00000","00000"}}
    };
    SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,color.a);
    int cursor=x;
    for(char raw:value) {
        char ch=(raw>='a'&&raw<='z') ? char(raw-'a'+'A') : raw;
        auto it=font.find(ch);
        if(it==font.end()) { cursor += 6*scale; continue; }
        for(int row=0;row<7;row++) for(int col=0;col<5;col++) {
            if(it->second[row][col]=='1') {
                SDL_Rect px={cursor+col*scale,y+row*scale,scale,scale};
                SDL_RenderFillRect(renderer,&px);
            }
        }
        cursor += 6*scale;
    }
}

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
void RenderOrbisBackground(SDL_Renderer* renderer, const GameItem* selected_game) {
    // Use the selected game's cover as a cinematic backdrop, darkened for readable UI.
    if (selected_game && !selected_game->id.empty()) {
        static std::string cached_id;
        static SDL_Texture* backdrop = nullptr;
        if (cached_id != selected_game->id) {
            if (backdrop) SDL_DestroyTexture(backdrop);
            backdrop = nullptr;
            cached_id = selected_game->id;
            const std::string path = std::string("/app0/assets/") + selected_game->id + ".bmp";
            SDL_Surface* surface = SDL_LoadBMP(path.c_str());
            if (surface) {
                backdrop = SDL_CreateTextureFromSurface(renderer, surface);
                SDL_FreeSurface(surface);
                if (backdrop) SDL_SetTextureBlendMode(backdrop, SDL_BLENDMODE_BLEND);
            }
        }
        if (backdrop) {
            SDL_SetTextureAlphaMod(backdrop, 92);
            SDL_Rect full = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
            SDL_RenderCopy(renderer, backdrop, nullptr, &full);
        }
    }
    // Dark cinematic overlay keeps text legible over each game's changing artwork.
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {4, 6, 12, 225}, true);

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
    int tab_w = 210;
    int tab_h = 54;
    int gap = 18;

    SDL_Color cyan = {0, 242, 254, 255};
    SDL_Color purple = {139, 92, 246, 255};

    for (int i = 0; i < 4; i++) {
        int x = start_x + i * (tab_w + gap);
        int y = 31;
        bool is_active = (ui.current_tab == i);

        SDL_Color bg = is_active ? SDL_Color{0, 114, 255, 220} : SDL_Color{255, 255, 255, 16};
        DrawRect(renderer, x, y, tab_w, tab_h, bg, true);
        const char* labels[4] = {"GAMES", "APPS", "DOWNLOADS", "SETTINGS"};
        DrawText(renderer, x + 22, y + 20, labels[i], 3, {255,255,255,255});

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
    // عرض عشرة عناصر في الصفحة الواحدة: خمسة أعمدة وصفّان.
    const int gap_x = 24, gap_y = 24, start_x = 162, start_y = 176;
    const int columns = 5, page_size = 10;
    card_w = 300; card_h = 370;
    SDL_Color cyan = {0, 242, 254, 255}, purple = {139, 92, 246, 255};
    static std::map<std::string, SDL_Texture*> cache;
    static SDL_Renderer* cache_renderer = nullptr;
    if (cache_renderer != renderer) {
        for (auto& entry : cache) SDL_DestroyTexture(entry.second);
        cache.clear(); cache_renderer = renderer;
    }
    int first = (ui.selected_game_idx / page_size) * page_size;
    const int page_count = std::min(page_size, static_cast<int>(games.size()) - first);
    for (int slot = 0; slot < page_count; ++slot) {
        int index = first + slot;
        const GameItem& game = games[index];
        int x = start_x + (slot % columns) * (card_w + gap_x);
        int y = start_y + (slot / columns) * (card_h + gap_y);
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
        DrawText(renderer, x + 20, y + card_h - 88, game.title_en.substr(0, 18), 2, {245,248,255,255});
        DrawText(renderer, x + 20, y + card_h - 52, game.size + "  V" + game.version, 2, {150,190,220,255});
        DrawRect(renderer, x + 20, y + card_h - 96, card_w - 40, 2, {255, 255, 255, 45}, true);
        DrawRect(renderer, x + 20, y + card_h - 70, card_w - 40, 12, {8, 12, 22, 255}, true);
        DrawRect(renderer, x + 20, y + card_h - 70, game.base_pkg.empty() ? 20 : card_w - 40, 12,
                 game.base_pkg.empty() ? SDL_Color{120,120,120,220} : SDL_Color{16,185,129,220}, true);
        if (selected) DrawNeonGlow(renderer, x, y, card_w, card_h, cyan, purple);
        else DrawRect(renderer, x, y, card_w, card_h, {255,255,255,32}, false);
    }
}

// رسم نافذة التفاصيل السينمائية (Cinematic Modal) عند الضغط على X
void RenderCinematicModal(SDL_Renderer* renderer, const ThemeColor& theme, const GameItem& game, int selected_option) {
    // تعتيم الخلفية
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {3, 5, 12, 220}, true);

    int mx = 220, my = 140, mw = SCREEN_WIDTH - 440, mh = SCREEN_HEIGHT - 280;
    // جسم النافذة السينمائية
    DrawRect(renderer, mx, my, mw, mh, {9, 13, 26, 245}, true);
    DrawNeonGlow(renderer, mx, my, mw, mh, {0, 242, 254, 255}, {139, 92, 246, 255});

    // Large game artwork on the details panel.
    DrawRect(renderer, mx + mw - 380, my + 50, 320, 440, {15, 22, 40, 255}, true);
    static std::map<std::string, SDL_Texture*> detail_covers;
    SDL_Texture* detail_cover = nullptr;
    auto cover_it = detail_covers.find(game.id);
    if (cover_it != detail_covers.end()) detail_cover = cover_it->second;
    else {
        const std::string path = std::string("/app0/assets/") + game.id + ".bmp";
        SDL_Surface* surface = SDL_LoadBMP(path.c_str());
        if (surface) {
            detail_cover = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_FreeSurface(surface);
            if (detail_cover) detail_covers[game.id] = detail_cover;
        }
    }
    if (detail_cover) {
        SDL_Rect art = {mx + mw - 370, my + 60, 300, 420};
        SDL_RenderCopy(renderer, detail_cover, nullptr, &art);
    }
    DrawRect(renderer, mx + mw - 380, my + 50, 320, 440, {0, 242, 254, 150}, false);

    DrawText(renderer, mx + 70, my + 55, game.title_en.substr(0, 32), 4, {255,255,255,255});
    DrawText(renderer, mx + 70, my + 112, "SIZE " + game.size + "  VERSION " + game.version, 2, {120,210,245,255});
    DrawText(renderer, mx + 70, my + 150, "RATING " + game.rating + "  PLAYERS " + game.players, 2, {230,230,245,255});
    DrawText(renderer, mx + 70, my + 188, "AGE " + game.age_rating + "  CATEGORY " + game.category.substr(0, 20), 2, {190,195,215,255});
    DrawText(renderer, mx + 70, my + 232, game.description.substr(0, 68), 2, {205,215,230,255});
    DrawText(renderer, mx + 70, my + 264, game.description.size() > 68 ? game.description.substr(68, 68) : std::string(), 2, {205,215,230,255});

    const char* labels[3] = {"BASE GAME", "GAME UPDATE", "DLC / ADD-ONS"};
    for (int i = 0; i < 3; i++) {
        int ry = my + 335 + i * 105;
        const bool selected = (i == selected_option) || (i == 2 && selected_option >= 2);
        DrawRect(renderer, mx + 60, ry, mw - 500, 82, selected ? SDL_Color{20,55,92,220} : SDL_Color{255,255,255,16}, true);
        DrawRect(renderer, mx + 60, ry, mw - 500, 82, selected ? SDL_Color{0,242,254,220} : SDL_Color{255,255,255,35}, false);
        DrawText(renderer, mx + 90, ry + 25, labels[i], 3, {255,255,255,255});
        if (i == 2 && !game.dlcs.empty()) {
            const int dlc_index = std::max(0, std::min(selected_option - 2, static_cast<int>(game.dlcs.size()) - 1));
            const std::string dlc_name = game.dlcs[dlc_index].name_en.empty() ? game.dlcs[dlc_index].name_ar : game.dlcs[dlc_index].name_en;
            DrawText(renderer, mx + 90, ry + 54, dlc_name.substr(0, 28), 2, {170,205,235,255});
        }
        const bool available = (i == 0) ? !game.base_pkg.empty() :
                               (i == 1) ? !game.update_pkg.empty() : !game.dlcs.empty();
        DrawText(renderer, mx + mw - 650, ry + 30, available ? "AVAILABLE" : "NOT LISTED", 2,
                 available ? SDL_Color{80,230,170,255} : SDL_Color{150,155,170,255});
        DrawRect(renderer, mx + 80, ry + 16, 8, 50, selected ? SDL_Color{0,242,254,255} : SDL_Color{100,110,130,180}, true);
    }
}

// شريط أزرار التحكم السفلي بأسلوب PlayStation
void RenderFooterBar(SDL_Renderer* renderer) {
    DrawRect(renderer, 0, SCREEN_HEIGHT - 64, SCREEN_WIDTH, 64, {5, 8, 18, 220}, true);
    DrawRect(renderer, 0, SCREEN_HEIGHT - 65, SCREEN_WIDTH, 1, {255, 255, 255, 35}, true);
}

// دالة الرسم الرئيسية التي تُستدعى داخل حلقة main.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps) {
    EnableBlending(renderer);
    const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? apps : games;
    const GameItem* selected_game = (!active_items.empty() && ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size()))
        ? &active_items[ui.selected_game_idx] : nullptr;
    RenderOrbisBackground(renderer, selected_game);
    RenderTopBar(renderer, ui, theme);

    if (ui.current_tab == 0 || ui.current_tab == 1) {
        RenderGamesGrid(renderer, ui, theme, cover_size, active_items);
    } else if (ui.current_tab == 2) {
        DrawRect(renderer, 120, 200, SCREEN_WIDTH - 240, 230, {15, 21, 38, 200}, true);
        DrawNeonGlow(renderer, 120, 200, SCREEN_WIDTH - 240, 230, {0, 242, 254, 255}, {0, 114, 255, 255});
        DrawText(renderer, 170, 255, "DOWNLOADED PKG FILES ARE SAVED TO", 4, {255,255,255,255});
        DrawText(renderer, 170, 330, "/DATA/HASHWASTORE/DOWNLOADS", 4, {120,210,245,255});
        DrawText(renderer, 170, 385, "INSTALL THE PKG WITH GOLDHEN PACKAGE INSTALLER", 2, {190,195,215,255});
    } else if (ui.current_tab == 3) {
        DrawRect(renderer, 120, 200, SCREEN_WIDTH - 240, 390, {15, 21, 38, 200}, true);
        DrawNeonGlow(renderer, 120, 200, SCREEN_WIDTH - 240, 390, {0, 242, 254, 255}, {139, 92, 246, 255});
        DrawText(renderer, 170, 250, "SETTINGS", 4, {255,255,255,255});
        DrawText(renderer, 170, 330, "DPAD LEFT / RIGHT : COVER SIZE", 3, {220,225,240,255});
        DrawText(renderer, 170, 405, "Y BUTTON : SWITCH LANGUAGE", 3, {220,225,240,255});
        DrawText(renderer, 170, 480, "X BUTTON : CHANGE THEME COLOR", 3, {220,225,240,255});
    }

    if (ui.show_game_modal) {
        if (!active_items.empty() && ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size()))
            RenderCinematicModal(renderer, theme, active_items[ui.selected_game_idx], ui.modal_option_idx);
    }

    RenderFooterBar(renderer);
}
