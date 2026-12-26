#include "ui.h"
#include "config.h"
#include <SDL2/SDL.h>
#include <map>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>


// Tiny built-in 5x7 font keeps the UI readable without adding an external SDL_ttf dependency.
static void DrawText(SDL_Renderer* renderer, int x, int y, const std::string& value, int scale, SDL_Color color) {
    // Smooth antialiased Latin glyphs, generated at build time.
    static SDL_Texture* latin = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        SDL_Surface* surface = SDL_LoadBMP("/app0/assets/UI_latin.bmp");
        if (surface) {
            SDL_SetColorKey(surface, SDL_TRUE, SDL_MapRGB(surface->format, 0, 0, 0));
            latin = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_FreeSurface(surface);
            if (latin) SDL_SetTextureBlendMode(latin, SDL_BLENDMODE_BLEND);
        }
    }
    if (latin) {
        SDL_SetTextureColorMod(latin, color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(latin, color.a);
        int cursor = x;
        for (unsigned char ch : value) {
            if (ch < 32 || ch > 127) ch = '?';
            const int idx = ch - 32;
            SDL_Rect src = {(idx % 16) * 32, (idx / 16) * 48, 32, 48};
            SDL_Rect dst = {cursor, y - scale, 6 * scale, 9 * scale};
            SDL_RenderCopy(renderer, latin, &src, &dst);
            cursor += 6 * scale;
        }
        return;
    }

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


static bool DrawArabicAsset(SDL_Renderer* renderer, const std::string& name, int x, int y, int width, int height) {
    static std::map<std::string, SDL_Texture*> cache;
    static SDL_Renderer* cache_renderer = nullptr;
    if (cache_renderer != renderer) {
        for (auto& entry : cache) SDL_DestroyTexture(entry.second);
        cache.clear(); cache_renderer = renderer;
    }
    auto it = cache.find(name);
    SDL_Texture* texture = (it == cache.end()) ? nullptr : it->second;
    if (!texture) {
        const std::string path = std::string("/app0/assets/AR_") + name + ".bmp";
        SDL_Surface* surface = SDL_LoadBMP(path.c_str());
        if (!surface) return false;
        SDL_SetColorKey(surface, SDL_TRUE, SDL_MapRGB(surface->format, 0, 0, 0));
        texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_FreeSurface(surface);
        if (!texture) return false;
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        cache[name] = texture;
    }
    // Preserve the bitmap's original glyph proportions; stretching Arabic
    // horizontally or vertically makes dots and diacritics look inconsistent.
    int source_w = 0, source_h = 0;
    if (SDL_QueryTexture(texture, nullptr, nullptr, &source_w, &source_h) != 0 ||
        source_w <= 0 || source_h <= 0 || width <= 0 || height <= 0) return false;
    const float scale = std::min(static_cast<float>(width) / source_w,
                                 static_cast<float>(height) / source_h);
    const int fitted_w = std::max(1, static_cast<int>(std::lround(source_w * scale)));
    const int fitted_h = std::max(1, static_cast<int>(std::lround(source_h * scale)));
    SDL_Rect target = {x + (width - fitted_w) / 2, y + (height - fitted_h) / 2,
                       fitted_w, fitted_h};
    SDL_RenderCopy(renderer, texture, nullptr, &target);
    return true;
}

static void DrawCoverFit(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect& bounds) {
    if (!texture) return;
    int source_w = 0, source_h = 0;
    if (SDL_QueryTexture(texture, nullptr, nullptr, &source_w, &source_h) != 0 || source_w <= 0 || source_h <= 0) return;
    const float scale = std::min(static_cast<float>(bounds.w) / source_w, static_cast<float>(bounds.h) / source_h);
    const int w = static_cast<int>(source_w * scale), h = static_cast<int>(source_h * scale);
    SDL_Rect target = {bounds.x + (bounds.w - w) / 2, bounds.y + (bounds.h - h) / 2, w, h};
    SDL_RenderCopy(renderer, texture, nullptr, &target);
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
    // Base gradient is always visible, including when no artwork is available.
    for (int y = 0; y < SCREEN_HEIGHT; y += 12) {
        const int t = y * 20 / SCREEN_HEIGHT;
        DrawRect(renderer, 0, y, SCREEN_WIDTH, 12, {static_cast<Uint8>(5+t/4), static_cast<Uint8>(13+t/2), static_cast<Uint8>(30+t), 255}, true);
    }
    // Use the selected game's artwork as a cinematic backdrop.
    if (selected_game && !selected_game->id.empty()) {
        static std::string cached_id;
        static SDL_Texture* backdrop = nullptr;
        static bool cover_fallback = false;
        if (cached_id != selected_game->id) {
            if (backdrop) SDL_DestroyTexture(backdrop);
            backdrop = nullptr;
            cached_id = selected_game->id;
            const std::string background_path = std::string("/app0/assets/BG_") + selected_game->id + ".bmp";
            const std::string cover_path = std::string("/app0/assets/") + selected_game->id + ".bmp";
            SDL_Surface* surface = SDL_LoadBMP(background_path.c_str());
            cover_fallback = !surface;
            if (!surface) surface = SDL_LoadBMP(cover_path.c_str());
            if (surface) {
                backdrop = SDL_CreateTextureFromSurface(renderer, surface);
                SDL_FreeSurface(surface);
                if (backdrop) SDL_SetTextureBlendMode(backdrop, SDL_BLENDMODE_BLEND);
            }
        }
        if (backdrop) {
            SDL_SetTextureAlphaMod(backdrop, 255);
            SDL_Rect full = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
            if (cover_fallback) {
                SDL_Rect art = {SCREEN_WIDTH - 720, 100, 720, 900};
                DrawCoverFit(renderer, backdrop, art);
            } else {
                int bw = 0, bh = 0;
                SDL_QueryTexture(backdrop, nullptr, nullptr, &bw, &bh);
                if (bw > 0 && bh > 0) {
                    const double scale = std::max(double(SCREEN_WIDTH)/bw, double(SCREEN_HEIGHT)/bh);
                    const int w = static_cast<int>(bw*scale), h = static_cast<int>(bh*scale);
                    SDL_Rect crop = {(w-SCREEN_WIDTH)/2, (h-SCREEN_HEIGHT)/2, SCREEN_WIDTH, SCREEN_HEIGHT};
                    // Crop in source coordinates rather than stretching the image.
                    crop.x = (bw-static_cast<int>(SCREEN_WIDTH/scale))/2;
                    crop.y = (bh-static_cast<int>(SCREEN_HEIGHT/scale))/2;
                    crop.w = static_cast<int>(SCREEN_WIDTH/scale);
                    crop.h = static_cast<int>(SCREEN_HEIGHT/scale);
                    SDL_RenderCopy(renderer, backdrop, &crop, &full);
                }
            }
        }
    }
    // Dark cinematic overlay keeps text legible over each game's changing artwork.
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {4, 6, 12, 170}, true);

    // هالة زرقاء كهربائية في أعلى اليمين
    DrawRect(renderer, SCREEN_WIDTH - 680, 0, 680, 420, {0, 114, 255, 26}, true);
    // Blue ambient light in the upper left
    DrawRect(renderer, 0, 0, 620, 380, {0, 76, 210, 24}, true);
    // خط ضوئي سماوي خفيف في أسفل الشاشة
    DrawRect(renderer, 0, SCREEN_HEIGHT - 8, SCREEN_WIDTH, 8, {0, 242, 254, 160}, true);

    // Subtle moving light ribbons keep the selected artwork backdrop alive without video decoding.
    const Uint32 tick = SDL_GetTicks();
    for (int i = 0; i < 4; ++i) {
        const int x = static_cast<int>((tick / 22 + i * 510) % (SCREEN_WIDTH + 300)) - 300;
        DrawRect(renderer, x, 170 + i * 185, 250, 3, {0, 210, 255, 24}, true);
        DrawRect(renderer, x + 90, 172 + i * 185, 90, 2, {0, 130, 255, 22}, true);
    }
}

// رسم الشريط العلوي الزجاجي (Glassmorphism Navbar)
void RenderTopBar(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, Language lang) {
    // لوح زجاجي شبه شفاف
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, 116, {10, 14, 26, 210}, true);
    // خط نيون فاصل أسفل الشريط العلوي
    DrawRect(renderer, 0, 113, SCREEN_WIDTH, 3, {0, 242, 254, 190}, true);

    // Personal store identity, kept clear of the navigation row.
    DrawText(renderer, 120, 10, "ABDALMJEED ABUKLIFAH", 2, {210,225,245,255});

    // Store mark.
    DrawRect(renderer, SCREEN_WIDTH - 130, 28, 60, 60, {0, 114, 255, 255}, true);
    DrawRect(renderer, SCREEN_WIDTH - 118, 40, 36, 36, {0, 120, 255, 220}, true);

    // Main navigation.
    int start_x = 120;
    int tab_w = 210;
    int tab_h = 50;
    int gap = 18;

    SDL_Color cyan = theme.primary;
    SDL_Color purple = {0, 120, 255, 255};

    for (int i = 0; i < 4; i++) {
        int x = start_x + i * (tab_w + gap);
        int y = 42;
        bool is_active = (ui.current_tab == i);

        SDL_Color bg = is_active ? SDL_Color{theme.primary.r, theme.primary.g, theme.primary.b, 220} : SDL_Color{255, 255, 255, 16};
        DrawRect(renderer, x, y, tab_w, tab_h, bg, true);
        const char* labels[4] = {"GAMES", "APPS", "DOWNLOADS", "SETTINGS"};
        const char* arabic_assets[4] = {"ui_tab_games", "ui_tab_apps", "ui_tab_downloads", "ui_tab_settings"};
        if (lang == LANG_AR) DrawArabicAsset(renderer, arabic_assets[i], x + 8, y + 7, tab_w - 16, tab_h - 14);
        else DrawText(renderer, x + 22, y + 20, labels[i], 3, {255,255,255,255});

        if (is_active) {
            DrawNeonGlow(renderer, x, y, tab_w, tab_h, cyan, purple);
        } else {
            DrawRect(renderer, x, y, tab_w, tab_h, {255, 255, 255, 40}, false);
        }
    }
}


static void RenderSearchPanel(SDL_Renderer* renderer, const StoreUI& ui, Language lang) {
    const int x = 120, y = 128, w = SCREEN_WIDTH - 240, h = 48;
    DrawRect(renderer, x, y, w, h, {8, 14, 28, 225}, true);
    DrawRect(renderer, x, y, w, h, ui.search_active ? SDL_Color{0, 242, 254, 230} : SDL_Color{255,255,255,55}, false);
    if (lang == LANG_AR) {
        DrawArabicAsset(renderer, "ui_search_title", x + 12, y + 4, 500, 40);
        DrawArabicAsset(renderer, "ui_search_hint", x + 540, y + 4, 420, 40);
    } else {
        DrawText(renderer, x + 18, y + 17, "SEARCH / TITLE / APP / ID:", 2, {125,210,245,255});
        DrawText(renderer, x + 590, y + 15, ui.search_query.empty() ? "TRIANGLE: SEARCH" : ui.search_query, 2, {255,255,255,255});
        DrawText(renderer, x + 1320, y + 17, ui.downloadable_only ? "SQUARE: PKG ONLY" : "SQUARE: ALL TITLES", 1,
                 ui.downloadable_only ? SDL_Color{100,235,185,255} : SDL_Color{145,175,205,255});
    }
    if (lang == LANG_AR && !ui.search_query.empty()) {
        const bool ascii_query = std::all_of(ui.search_query.begin(), ui.search_query.end(),
            [](unsigned char ch) { return ch < 0x80; });
        if (ascii_query) DrawText(renderer, x + 1010, y + 15, ui.search_query, 2, {255,255,255,255});
        else DrawArabicAsset(renderer, "ui_search_query_active", x + 1010, y + 8, 420, 38);
    }

    if (!ui.search_active) return;
    DrawRect(renderer, 130, 690, SCREEN_WIDTH - 260, 310, {3, 7, 16, 245}, true);
    DrawRect(renderer, 130, 690, SCREEN_WIDTH - 260, 310, {0, 242, 254, 120}, false);
    static const char* keys[40] = {
        "0","1","2","3","4","5","6","7","8","9",
        "Q","W","E","R","T","Y","U","I","O","P",
        "A","S","D","F","G","H","J","K","L","SPACE",
        "Z","X","C","V","B","N","M","BACK","CLEAR","DONE"
    };
    const int key_w = 145, key_h = 52, gap = 14, start_x = 190, start_y = 720;
    for (int i = 0; i < 40; ++i) {
        const int col = i % 10, row = i / 10;
        const int kx = start_x + col * (key_w + gap);
        const int ky = start_y + row * (key_h + 10);
        const bool selected = i == ui.search_key_idx;
        DrawRect(renderer, kx, ky, key_w, key_h,
                 selected ? SDL_Color{0, 114, 255, 235} : SDL_Color{28, 38, 58, 235}, true);
        DrawRect(renderer, kx, ky, key_w, key_h,
                 selected ? SDL_Color{0, 242, 254, 255} : SDL_Color{255,255,255,55}, false);
        DrawText(renderer, kx + 18, ky + 18, keys[i], 2, {255,255,255,255});
    }
    if (lang == LANG_AR) DrawArabicAsset(renderer, "ui_search_note", 190, 965, 1100, 38);
    else DrawText(renderer, 190, 970, "CROSS: TYPE   CIRCLE: BACKSPACE   OPTIONS: DONE", 2, {155,205,235,255});
}

// رسم شبكة الألعاب الاحترافية ببطاقات زجاجية وتوهج نيون
void RenderGamesGrid(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, Language lang) {
    // Wide horizontal catalogue shelves: two rows of landscape cards spanning the screen.
    const int card_w = 330, card_h = 322, gap_x = 18, gap_y = 18, columns = 5, page_size = 10;
    const int start_x = (SCREEN_WIDTH - (columns * card_w + (columns - 1) * gap_x)) / 2;
    const int start_y = 194;
    static std::map<std::string, SDL_Texture*> cache;
    static SDL_Renderer* cache_renderer = nullptr;
    if (cache_renderer != renderer) { for (auto& entry : cache) SDL_DestroyTexture(entry.second); cache.clear(); cache_renderer = renderer; }
    if (games.empty()) {
        DrawRect(renderer,300,330,SCREEN_WIDTH-600,260,{12,20,36,225},true);
        DrawRect(renderer,300,330,SCREEN_WIDTH-600,260,{0,190,255,110},false);
        if (ui.current_tab == 1) {
            if (lang == LANG_AR) {
                DrawArabicAsset(renderer,"ui_no_verified_apps",360,405,1200,72);
                DrawArabicAsset(renderer,"ui_apps_firmware_note",360,490,1200,58);
            } else {
                DrawText(renderer,360,405,"NO VERIFIED APPS AVAILABLE",4,{245,248,255,255});
                DrawText(renderer,360,490,"ONLY APPS VERIFIED FOR FIRMWARE 13.50 ARE SHOWN",2,{145,190,225,255});
            }
        } else {
            if (lang == LANG_AR) {
                DrawArabicAsset(renderer,"ui_no_titles_found",430,405,1050,72);
                DrawArabicAsset(renderer,"ui_search_or_connection_note",430,490,1050,58);
            } else {
                DrawText(renderer,430,405,"NO TITLES FOUND",5,{245,248,255,255});
                DrawText(renderer,430,490,"CHECK YOUR SEARCH OR CONNECTION",2,{145,190,225,255});
            }
        }
        return;
    }
    const int first = (ui.selected_game_idx / page_size) * page_size;
    const int visible = std::min(page_size, static_cast<int>(games.size()) - first);
    const Uint32 tick = SDL_GetTicks();
    for (int slot=0; slot<visible; ++slot) {
        const int index=first+slot;
        const GameItem& game=games[index];
        const int x=start_x+(slot%columns)*(card_w+gap_x);
        const int base_y=start_y+(slot/columns)*(card_h+gap_y);
        const bool selected=index==ui.selected_game_idx;
        const int lift=selected ? 5+static_cast<int>(std::sin(tick*0.004)*2.0) : 0;
        const int y=base_y-lift;
        DrawRect(renderer,x+5,y+8,card_w,card_h,{0,0,0,125},true);
        DrawRect(renderer,x,y,card_w,card_h,selected?SDL_Color{16,30,52,250}:SDL_Color{10,17,31,242},true);
        DrawRect(renderer,x+1,y+1,card_w-2,card_h-2,{255,255,255,selected?Uint8(62):Uint8(24)},false);
        // Center the complete cover above its title.
        const int art_w = cover_size == COVER_SMALL ? 126 : (cover_size == COVER_LARGE ? 176 : 150);
        const int art_h = cover_size == COVER_SMALL ? 164 : (cover_size == COVER_LARGE ? 202 : 184);
        const SDL_Rect art={x+(card_w-art_w)/2,y+10+(202-art_h)/2,art_w,art_h};
        DrawRect(renderer,art.x-3,art.y-3,art.w+6,art.h+6,{3,7,14,255},true);
        SDL_Texture* cover=nullptr;
        auto it=cache.find(game.id);
        if(it!=cache.end()) cover=it->second;
        else {
            const std::string path=std::string("/app0/assets/")+game.id+".bmp";
            SDL_Surface* surface=SDL_LoadBMP(path.c_str());
            if(surface){cover=SDL_CreateTextureFromSurface(renderer,surface);SDL_FreeSurface(surface);if(cover)cache[game.id]=cover;}
        }
        if(cover) DrawCoverFit(renderer,cover,art);
        else {DrawRect(renderer,art.x,art.y,art.w,art.h,{22,35,58,255},true);DrawText(renderer,art.x+12,art.y+art.h/2,"HASHWA",2,{110,190,230,255});}
        DrawRect(renderer,art.x,art.y,art.w,art.h,{255,255,255,45},false);
        if(lang==LANG_AR) DrawArabicAsset(renderer,game.id+"_cardtitle",x+12,y+218,card_w-24,42);
        else {
            const std::string title=game.title_en.substr(0,23);
            DrawText(renderer,x+std::max(12,(card_w-static_cast<int>(title.size())*12)/2),y+230,title,2,{250,252,255,255});
        }
        const bool available=!game.base_pkg.empty() || !game.update_pkg.empty() ||
            std::any_of(game.dlcs.begin(),game.dlcs.end(),[](const DlcItem& dlc){return !dlc.url.empty();});
        DrawRect(renderer,x+14,y+263,card_w-28,1,{255,255,255,32},true);
        DrawRect(renderer,x+16,y+278,9,9,available?SDL_Color{16,185,129,245}:SDL_Color{110,120,140,200},true);
        if(lang==LANG_AR) DrawArabicAsset(renderer,available?"ui_available":"ui_not_listed",x+34,y+268,card_w-58,28);
        else DrawText(renderer,x+34,y+276,available?"PACKAGE AVAILABLE":"INFO ONLY",1,available?SDL_Color{120,235,190,255}:SDL_Color{155,165,180,255});
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_card_details",x+16,y+294,card_w-32,24);
        else DrawText(renderer,x+16,y+300,"CROSS  VIEW DETAILS",1,{135,175,210,255});
        if(selected){
            const Uint8 pulse=static_cast<Uint8>(185+(std::sin(tick*0.006)+1.0)*35.0);
            DrawNeonGlow(renderer,x,y,card_w,card_h,SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,pulse},SDL_Color{115,90,245,230});
            DrawRect(renderer,x+7,y+8,3,card_h-16,{0,220,255,230},true);
        }
    }
    const int pages=(static_cast<int>(games.size())+page_size-1)/page_size;
    if (lang == LANG_AR) {
        DrawArabicAsset(renderer,"ui_page_label",SCREEN_WIDTH-470,SCREEN_HEIGHT-100,180,42);
        DrawText(renderer,SCREEN_WIDTH-275,SCREEN_HEIGHT-96,
                 std::to_string(first/page_size+1)+" / "+std::to_string(pages),2,{150,190,220,255});
    } else {
        DrawText(renderer,SCREEN_WIDTH-260,SCREEN_HEIGHT-96,"PAGE "+std::to_string(first/page_size+1)+" / "+std::to_string(pages),2,{150,190,220,255});
    }
}
// رسم نافذة التفاصيل السينمائية (Cinematic Modal) عند الضغط على X
void RenderCinematicModal(SDL_Renderer* renderer, const ThemeColor& theme, const GameItem& game, int selected_option, Language lang, const std::string& download_status) {
    // تعتيم الخلفية
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {3, 5, 12, 220}, true);

    int mx = 220, my = 140, mw = SCREEN_WIDTH - 440, mh = SCREEN_HEIGHT - 280;
    // جسم النافذة السينمائية
    DrawRect(renderer, mx, my, mw, mh, {9, 13, 26, 245}, true);
    DrawNeonGlow(renderer, mx, my, mw, mh, {0, 242, 254, 255}, {0, 120, 255, 255});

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
        DrawCoverFit(renderer, detail_cover, art);
    }
    DrawRect(renderer, mx + mw - 380, my + 50, 320, 440, {0, 242, 254, 150}, false);

    if (lang == LANG_AR) {
        DrawArabicAsset(renderer, game.id + "_title", mx + 70, my + 48, 820, 72);
        DrawArabicAsset(renderer, game.id + "_info", mx + 70, my + 122, 820, 138);
        DrawArabicAsset(renderer, game.id + "_description", mx + 70, my + 260, 820, 142);
    } else {
        DrawText(renderer, mx + 70, my + 55, game.title_en.substr(0, 32), 4, {255,255,255,255});
        DrawText(renderer, mx + 70, my + 112, "SIZE " + game.size + "  VERSION " + game.version, 2, {120,210,245,255});
        DrawText(renderer, mx + 70, my + 150, "RATING " + game.rating + "  PLAYERS " + game.players, 2, {230,230,245,255});
        DrawText(renderer, mx + 70, my + 188, "AGE " + game.age_rating + "  CATEGORY " + game.category.substr(0, 20), 2, {190,195,215,255});
        DrawText(renderer, mx + 70, my + 232, game.description.substr(0, 68), 2, {205,215,230,255});
        DrawText(renderer, mx + 70, my + 264, game.description.size() > 68 ? game.description.substr(68, 68) : std::string(), 2, {205,215,230,255});
    }

    const bool is_app = game.item_type == "app";
    const int count = is_app ? 1 : 2 + static_cast<int>(game.dlcs.size());
    // Keep the focused row visible; every DLC has its own selectable row.
    const int first = std::max(0, std::min(selected_option - 2, count - 3));
    for (int row = 0; row < 3 && first + row < count; ++row) {
        const int i = first + row;
        const int ry = my + 425 + row * 92;
        const bool selected = i == selected_option;
        const bool available = i == 0 ? !game.base_pkg.empty() :
            i == 1 ? !game.update_pkg.empty() : !game.dlcs[i - 2].url.empty();
        DrawRect(renderer, mx + 60, ry, mw - 500, 78, selected ? SDL_Color{20,55,92,245} : SDL_Color{19,28,47,235}, true);
        DrawRect(renderer, mx + 60, ry, mw - 500, 78, selected ? SDL_Color{0,205,255,255} : SDL_Color{75,95,125,140}, false);
        DrawRect(renderer, mx + 70, ry + 12, 5, 54, selected ? SDL_Color{0,205,255,255} : SDL_Color{65,80,105,180}, true);
        if (lang == LANG_AR) {
            const char* asset = is_app ? "ui_action_app" : i == 0 ? "ui_action_base" : i == 1 ? "ui_action_update" : "ui_action_dlc";
            DrawArabicAsset(renderer, asset, mx + 90, ry + 5, 460, 62);
        } else {
            const std::string label = is_app ? "DOWNLOAD APP" : i == 0 ? "BASE GAME" : i == 1 ? "GAME UPDATE" : "DLC " + std::to_string(i - 1);
            DrawText(renderer, mx + 90, ry + 22, label, 3, {245,250,255,255});
        }
        if (i >= 2) {
            const std::string number = std::to_string(i - 1);
            DrawText(renderer, mx + 550, ry + 24, number, 2, {160,220,255,255});
        }
        if (lang == LANG_AR) DrawArabicAsset(renderer, available ? "ui_available" : "ui_not_listed", mx + mw - 620, ry + 10, 260, 58);
        else DrawText(renderer, mx + mw - 650, ry + 25, available ? "AVAILABLE" : "NOT LISTED", 2,
                      available ? SDL_Color{80,230,170,255} : SDL_Color{150,155,170,255});
    }
    // Give immediate feedback inside the modal when a title has no package URL.
    // The full status remains visible on the Downloads tab as well.
    const bool selected_package_available =
        selected_option >= 0 && selected_option < count &&
        (is_app ? !game.base_pkg.empty() :
         selected_option == 0 ? !game.base_pkg.empty() :
         selected_option == 1 ? !game.update_pkg.empty() :
         !game.dlcs[selected_option - 2].url.empty());
    if (!selected_package_available &&
        download_status.find("not available") != std::string::npos) {
        if (lang == LANG_AR)
            DrawArabicAsset(renderer, "ui_status_unavailable", mx + 80, my + 710, 900, 58);
        else
            DrawText(renderer, mx + 80, my + 720,
                     "PACKAGE LINK NOT AVAILABLE - CATALOGUE ENTRY ONLY", 2,
                     {255, 190, 105, 255});
    }

}

// شريط أزرار التحكم السفلي بأسلوب PlayStation
void RenderFooterBar(SDL_Renderer* renderer, Language lang) {
    DrawRect(renderer, 0, SCREEN_HEIGHT - 64, SCREEN_WIDTH, 64, {5, 8, 18, 220}, true);
    DrawRect(renderer, 0, SCREEN_HEIGHT - 65, SCREEN_WIDTH, 1, {255, 255, 255, 35}, true);
    if (lang == LANG_AR) {
        DrawArabicAsset(renderer, "ui_footer_select", 80, SCREEN_HEIGHT - 60, 250, 54);
        DrawArabicAsset(renderer, "ui_footer_back", 350, SCREEN_HEIGHT - 60, 250, 54);
        DrawArabicAsset(renderer, "ui_footer_search", 620, SCREEN_HEIGHT - 60, 230, 54);
        DrawArabicAsset(renderer, "ui_footer_filter", 870, SCREEN_HEIGHT - 60, 430, 54);
        DrawArabicAsset(renderer, "ui_footer_tabs", 1320, SCREEN_HEIGHT - 60, 420, 54);
    } else {
        DrawText(renderer, 80, SCREEN_HEIGHT - 44, "CROSS: OPEN / SELECT", 2, {210,220,235,255});
        DrawText(renderer, 430, SCREEN_HEIGHT - 44, "CIRCLE: BACK", 2, {210,220,235,255});
        DrawText(renderer, 720, SCREEN_HEIGHT - 44, "TRIANGLE: SEARCH", 2, {210,220,235,255});
        DrawText(renderer, 1040, SCREEN_HEIGHT - 44, "SQUARE: PKG FILTER", 2, {210,220,235,255});
        DrawText(renderer, 1430, SCREEN_HEIGHT - 44, "L1 / R1: TABS", 2, {210,220,235,255});
    }
}

// دالة الرسم الرئيسية التي تُستدعى داخل حلقة main.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps, Language lang, const std::string& download_status, const std::vector<std::string>& downloaded_packages) {
    EnableBlending(renderer);
    const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? apps : games;
    const GameItem* selected_game = (!active_items.empty() && ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size()))
        ? &active_items[ui.selected_game_idx] : nullptr;
    RenderOrbisBackground(renderer, selected_game);
    RenderTopBar(renderer, ui, theme, lang);

    if (ui.current_tab == 0 || ui.current_tab == 1) {
        RenderGamesGrid(renderer, ui, theme, cover_size, active_items, lang);
        // Draw the keyboard last so catalogue cards cannot cover its keys.
        RenderSearchPanel(renderer, ui, lang);
    } else if (ui.current_tab == 2) {
        // Layered download workspace with a distinct header and file area.
        DrawRect(renderer, 120, 200, SCREEN_WIDTH - 240, 680, {8, 16, 32, 242}, true);
        DrawRect(renderer, 120, 200, SCREEN_WIDTH - 240, 5, {0, 185, 255, 255}, true);
        DrawRect(renderer, 145, 610, SCREEN_WIDTH - 290, 235, {16, 30, 52, 230}, true);
        DrawRect(renderer, 145, 610, 5, 235, {0, 185, 255, 255}, true);
        DrawNeonGlow(renderer, 120, 200, SCREEN_WIDTH - 240, 680, {0, 242, 254, 255}, {0, 114, 255, 255});
        if (lang == LANG_AR) {
            DrawArabicAsset(renderer, "ui_downloads_title", 170, 240, 1120, 76);
            DrawArabicAsset(renderer, "ui_downloads_path", 170, 320, 1120, 76);
            DrawArabicAsset(renderer, "ui_downloads_note", 170, 390, 1120, 76);
        } else {
            DrawText(renderer, 170, 255, "DOWNLOADED PKG FILES ARE SAVED TO", 4, {255,255,255,255});
            DrawText(renderer, 170, 330, "/DATA/HASHWASTORE/DOWNLOADS", 4, {120,210,245,255});
            DrawText(renderer, 170, 385, "VALIDATED PKG FILES ARE HANDED TO THE PS4 SYSTEM INSTALLER", 2, {190,195,215,255});
        }
        if (lang == LANG_AR) {
            const char* status_asset = "ui_status_ready";
            if (download_status.find("Downloading") != std::string::npos) status_asset = "ui_status_downloading";
            else if (download_status.find("already running") != std::string::npos) status_asset = "ui_status_busy";
            else if (download_status.find("Installation started") != std::string::npos) status_asset = "ui_status_installing";
            else if (download_status.find("not available") != std::string::npos) status_asset = "ui_status_unavailable";
            else if (download_status.find("not started") != std::string::npos || download_status.find("already installed") != std::string::npos || download_status.find("Could not start") != std::string::npos ||
                     download_status.find("failed") != std::string::npos || download_status.find("Failed") != std::string::npos) status_asset = "ui_status_failed";
            else if (download_status.find("Downloaded") != std::string::npos) status_asset = "ui_status_downloaded";
            DrawArabicAsset(renderer, status_asset, 170, 485, 900, 72);
        } else {
            DrawText(renderer, 170, 485, download_status.substr(0, 90), 2, {160,210,240,255});
        }
        // Show saved files without implying that they are installed.
        if (lang == LANG_EN) DrawText(renderer, 175, 630, "SAVED FILES", 3, {160,220,255,255});
        for (size_t i = 0; i < downloaded_packages.size() && i < 3; ++i) {
            const std::string name = downloaded_packages[i];
            DrawText(renderer, 175, 675 + static_cast<int>(i) * 48, name.substr(0, 85), 2, {220,232,245,255});
        }
        // Draw a real percentage bar only when the HTTP response supplied a known content length.
        const size_t percent_pos = download_status.find('%');
        if (download_status.find("Downloading:") != std::string::npos && percent_pos != std::string::npos) {
            size_t digits_begin = percent_pos;
            while (digits_begin > 0 && download_status[digits_begin - 1] >= '0' &&
                   download_status[digits_begin - 1] <= '9') --digits_begin;
            int percent = 0;
            for (size_t i = digits_begin; i < percent_pos; ++i)
                percent = percent * 10 + (download_status[i] - '0');
            percent = std::max(0, std::min(100, percent));
            DrawRect(renderer, 170, 575, 1000, 18, {45, 55, 75, 230}, true);
            if (percent > 0)
                DrawRect(renderer, 170, 575, percent * 10, 18, {0, 190, 255, 255}, true);
            DrawText(renderer, 1185, 570, std::to_string(percent) + "%", 2, {255,255,255,255});
        }
    } else if (ui.current_tab == 3) {
        DrawRect(renderer,120,178,SCREEN_WIDTH-240,650,{8,14,27,238},true);
        DrawRect(renderer,120,178,SCREEN_WIDTH-240,650,{0,190,255,95},false);
        if (lang == LANG_AR) {
            DrawArabicAsset(renderer,"ui_settings_title",170,205,650,64);
        } else {
            DrawText(renderer,170,220,"SYSTEM SETTINGS",4,{250,252,255,255});
            DrawText(renderer,170,282,"Use the D-pad to select and adjust each option.",2,{145,185,220,255});
        }
        // Three equally sized horizontal cards: cover size, accent theme, and language.
        const int card_y=390, card_h=230, card_gap=24, card_start=150;
        const int card_w=(SCREEN_WIDTH-300-card_gap*2)/3;
        const int card_x[3]={card_start,card_start+card_w+card_gap,card_start+2*(card_w+card_gap)};
        const char* labels_en[3]={"GAME COVER SIZE","ACCENT COLOR THEME","INTERFACE LANGUAGE"};
        const std::string cover_value=cover_size==COVER_SMALL?"SMALL":(cover_size==COVER_LARGE?"LARGE":"MEDIUM");
        const std::string theme_value=theme.name_en;
        const std::string language_value=lang==LANG_AR?"ARABIC":"ENGLISH";
        const std::string values_en[3]={cover_value,theme_value,language_value};
        const char* labels_ar[3]={"ui_settings_cover","ui_settings_theme","ui_settings_language"};
        const char* values_ar[3]={
            cover_size==COVER_SMALL?"ui_value_cover_small":(cover_size==COVER_LARGE?"ui_value_cover_large":"ui_value_cover_medium"),
            theme.name_ar=="أزرق بلايستيشن"?"ui_value_theme_0":(theme.name_ar=="أحمر ناري"?"ui_value_theme_1":(theme.name_ar=="بنفسجي ملكي"?"ui_value_theme_2":(theme.name_ar=="أخضر زمردي"?"ui_value_theme_3":"ui_value_theme_4"))),
            lang==LANG_AR?"ui_value_language_ar":"ui_value_language_en"
        };
        for(int i=0;i<3;++i){
            const bool active=ui.selected_setting_idx==i;
            DrawRect(renderer,card_x[i],card_y,card_w,card_h,active?SDL_Color{18,55,88,245}:SDL_Color{255,255,255,12},true);
            DrawRect(renderer,card_x[i],card_y,card_w,card_h,active?SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,220}:SDL_Color{255,255,255,38},false);
            if(lang==LANG_AR) {
                DrawArabicAsset(renderer,labels_ar[i],card_x[i]+24,card_y+28,card_w-48,60);
                DrawArabicAsset(renderer,values_ar[i],card_x[i]+24,card_y+126,card_w-48,68);
            } else {
                DrawText(renderer,card_x[i]+24,card_y+34,labels_en[i],2,{235,242,252,255});
                DrawText(renderer,card_x[i]+24,card_y+88,"UP / DOWN TO CHANGE",1,{135,185,220,255});
                DrawText(renderer,card_x[i]+24,card_y+150,"< "+values_en[i]+" >",3,active?SDL_Color{90,225,255,255}:SDL_Color{220,230,245,255});
            }
            if(active) DrawNeonGlow(renderer,card_x[i],card_y,card_w,card_h,SDL_Color{0,205,255,220},SDL_Color{120,90,245,180});
        }
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_settings_controls",170,680,1450,72);
        else {
            DrawText(renderer,170,680,"LEFT / RIGHT: FOCUS CARD     UP / DOWN: CHANGE VALUE",2,{160,195,225,255});
            DrawText(renderer,170,730,"L1 / R1: SWITCH PAGE     SETTINGS ARE SAVED AUTOMATICALLY",2,{160,195,225,255});
        }
    }

    if (ui.show_game_modal) {
        if (!active_items.empty() && ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size()))
            RenderCinematicModal(renderer, theme, active_items[ui.selected_game_idx], ui.modal_option_idx, lang, download_status);
    }

    RenderFooterBar(renderer, lang);
}
