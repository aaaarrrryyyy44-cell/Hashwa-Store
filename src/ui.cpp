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
    // A single cached glyph atlas replaces hundreds of tiny SDL rectangle calls per frame.
    static SDL_Texture* atlas = nullptr;
    static SDL_Renderer* atlas_renderer = nullptr;
    if (atlas_renderer != renderer) {
        if (atlas) SDL_DestroyTexture(atlas);
        atlas = nullptr;
        atlas_renderer = renderer;
    }
    if (!atlas) {
        SDL_Surface* surface = SDL_LoadBMP("/app0/assets/font_atlas.bmp");
        if (surface) {
            SDL_SetColorKey(surface, SDL_TRUE, SDL_MapRGB(surface->format, 0, 0, 0));
            atlas = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_FreeSurface(surface);
            if (atlas) SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
        }
    }
    if (atlas) {
        SDL_SetTextureColorMod(atlas, color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(atlas, color.a);
        int cursor = x;
        for (unsigned char ch : value) {
            if (ch < 32 || ch > 126) { cursor += 8 * scale; continue; }
            const int index = static_cast<int>(ch) - 32;
            SDL_Rect source = {(index % 16) * 24, (index / 16) * 32, 24, 32};
            SDL_Rect target = {cursor, y, 8 * scale, 10 * scale};
            SDL_RenderCopy(renderer, atlas, &source, &target);
            cursor += 6 * scale;
        }
        return;
    }

    // Safe fallback if the generated atlas is missing from an older package.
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
        if(it==font.end()) { cursor += 8*scale; continue; }
        for(int row=0;row<7;row++) for(int col=0;col<5;col++) {
            if(it->second[row][col]=='1') {
                SDL_Rect px={cursor+col*scale,y+row*scale,scale,scale};
                SDL_RenderFillRect(renderer,&px);
            }
        }
        cursor += 6*scale;
    }
}


// Draw single-line labels at the largest scale that fits the available pixel width.
static void DrawTextFit(SDL_Renderer* renderer, int x, int y, int max_width,
                        const std::string& value, int max_scale, SDL_Color color) {
    if (max_width <= 0 || value.empty()) return;
    int scale = std::max(1, max_scale);
    while (scale > 1 && static_cast<int>(value.size()) * 8 * scale > max_width) --scale;
    const int max_chars = max_width / (8 * scale);
    std::string visible = value;
    if (static_cast<int>(visible.size()) > max_chars) {
        if (max_chars > 3) visible = visible.substr(0, max_chars - 3) + "...";
        else visible = visible.substr(0, max_chars);
    }
    DrawText(renderer, x, y, visible, scale, color);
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
    SDL_Rect target = {x, y, width, height};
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
    // Use the selected game's cover as a cinematic backdrop, darkened for readable UI.
    if (selected_game && !selected_game->id.empty()) {
        static std::string cached_id;
        static SDL_Texture* backdrop = nullptr;
        if (cached_id != selected_game->id) {
            if (backdrop) SDL_DestroyTexture(backdrop);
            backdrop = nullptr;
            cached_id = selected_game->id;
            const std::string background_path = std::string("/app0/assets/BG_") + selected_game->id + ".bmp";
            const std::string cover_path = std::string("/app0/assets/") + selected_game->id + ".bmp";
            SDL_Surface* surface = SDL_LoadBMP(background_path.c_str());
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
            SDL_RenderCopy(renderer, backdrop, nullptr, &full);
        }
    }
    // Dark cinematic overlay keeps text legible over each game's changing artwork.
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {4, 6, 12, 170}, true);

    // هالة زرقاء كهربائية في أعلى اليمين
    DrawRect(renderer, SCREEN_WIDTH - 680, 0, 680, 420, {0, 114, 255, 26}, true);
    // هالة بنفسجية ملكية (Orbis Purple) في أعلى اليسار
    DrawRect(renderer, 0, 0, 620, 380, {139, 92, 246, 24}, true);
    // خط ضوئي سماوي خفيف في أسفل الشاشة
    DrawRect(renderer, 0, SCREEN_HEIGHT - 8, SCREEN_WIDTH, 8, {0, 242, 254, 160}, true);

    // Subtle moving light ribbons keep the selected artwork backdrop alive without video decoding.
    const Uint32 tick = SDL_GetTicks();
    for (int i = 0; i < 4; ++i) {
        const int x = static_cast<int>((tick / 22 + i * 510) % (SCREEN_WIDTH + 300)) - 300;
        DrawRect(renderer, x, 170 + i * 185, 250, 3, {0, 210, 255, 24}, true);
        DrawRect(renderer, x + 90, 172 + i * 185, 90, 2, {150, 110, 255, 22}, true);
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
    DrawRect(renderer, SCREEN_WIDTH - 118, 40, 36, 36, {139, 92, 246, 220}, true);

    // Main navigation.
    int start_x = 120;
    int tab_w = 210;
    int tab_h = 50;
    int gap = 18;

    SDL_Color cyan = theme.primary;
    SDL_Color purple = {139, 92, 246, 255};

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
    if (lang == LANG_AR && !ui.search_query.empty())
        DrawText(renderer, x + 1010, y + 15, ui.search_query, 2, {255,255,255,255});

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

static void RenderCategoryBar(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme) {
    static const char* labels[] = {"ALL","ACTION","ADVENTURE","RPG","SHOOTER","HORROR","SPORTS","RACING","STRATEGY","SURVIVAL","PLATFORMER","OTHER"};
    const int count=12, x0=120, y=180, w=132, h=34, gap=8;
    for(int i=0;i<count;++i){
        const int x=x0+i*(w+gap);
        const bool active=(ui.selected_category==i);
        DrawRect(renderer,x,y,w,h,active?SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,225}:SDL_Color{255,255,255,14},true);
        DrawRect(renderer,x,y,w,h,active?SDL_Color{0,230,255,180}:SDL_Color{255,255,255,38},false);
        DrawText(renderer,x+10,y+12,labels[i],1,active?SDL_Color{255,255,255,255}:SDL_Color{165,190,220,255});
    }
    DrawText(renderer,SCREEN_WIDTH-360,y+12,"R3 NEXT",1,{135,185,220,255});
}

// رسم شبكة الألعاب الاحترافية ببطاقات زجاجية وتوهج نيون
void RenderGamesGrid(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, Language lang) {
    // Poster-first horizontal shelves: large artwork, title underneath, two rows per page.
    const int card_w = 330, card_h = 322, gap_x = 18, gap_y = 18, columns = 5, page_size = 10;
    const int start_x = (SCREEN_WIDTH - (columns * card_w + (columns - 1) * gap_x)) / 2;
    const int start_y = 224;
    static std::map<std::string, SDL_Texture*> cache;
    static SDL_Renderer* cache_renderer = nullptr;
    if (cache_renderer != renderer) { for (auto& entry : cache) SDL_DestroyTexture(entry.second); cache.clear(); cache_renderer = renderer; }
    if (games.empty()) {
        DrawRect(renderer,300,330,SCREEN_WIDTH-600,260,{12,20,36,225},true);
        DrawRect(renderer,300,330,SCREEN_WIDTH-600,260,{0,190,255,110},false);
        if (ui.current_tab == 1) {
            DrawText(renderer,360,405,"NO VERIFIED APPS AVAILABLE",4,{245,248,255,255});
            DrawText(renderer,360,490,"ONLY APPS VERIFIED FOR FIRMWARE 13.50 ARE SHOWN",2,{145,190,225,255});
        } else {
            DrawText(renderer,430,405,"NO TITLES FOUND",5,{245,248,255,255});
            DrawText(renderer,430,490,"CHECK YOUR SEARCH OR CONNECTION",2,{145,190,225,255});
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
        const int lift=selected ? 4+static_cast<int>(std::sin(tick*0.004)*2.0) : 0;
        const int y=base_y-lift;
        DrawRect(renderer,x+5,y+8,card_w,card_h,{0,0,0,125},true);
        DrawRect(renderer,x,y,card_w,card_h,selected?SDL_Color{16,30,52,250}:SDL_Color{10,17,31,242},true);
        DrawRect(renderer,x+1,y+1,card_w-2,card_h-2,{255,255,255,selected?Uint8(62):Uint8(24)},false);
        const int art_w = cover_size == COVER_SMALL ? 145 : (cover_size == COVER_LARGE ? 178 : 162);
        const int art_h = cover_size == COVER_SMALL ? 194 : (cover_size == COVER_LARGE ? 238 : 216);
        const SDL_Rect art={x+(card_w-art_w)/2,y+10,art_w,art_h};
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
        else {DrawRect(renderer,art.x,art.y,art.w,art.h,{22,35,58,255},true);DrawText(renderer,art.x+12,art.y+84,"HASHWA",2,{110,190,230,255});}
        DrawRect(renderer,art.x,art.y,art.w,art.h,{255,255,255,45},false);
        const int title_y=y+art_h+20;
        if(lang==LANG_AR) DrawArabicAsset(renderer,game.id+"_cardtitle",x+12,title_y,card_w-24,34);
        else DrawText(renderer,x+12,title_y+4,game.title_en.substr(0,26),2,{250,252,255,255});
        const bool available=!game.base_pkg.empty() || !game.update_pkg.empty();
        DrawText(renderer,x+14,y+card_h-30,available?"PKG LINK / SOURCE UNVERIFIED":"CATALOGUE ENTRY ONLY",1,
                 available?SDL_Color{120,235,190,255}:SDL_Color{155,165,180,255});
        if(selected){
            const Uint8 pulse=static_cast<Uint8>(185+(std::sin(tick*0.006)+1.0)*35.0);
            DrawNeonGlow(renderer,x,y,card_w,card_h,SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,pulse},SDL_Color{115,90,245,230});
            DrawRect(renderer,x+7,y+8,3,card_h-16,{0,220,255,230},true);
        }
    }
    const int pages=(static_cast<int>(games.size())+page_size-1)/page_size;
    DrawText(renderer,SCREEN_WIDTH-260,SCREEN_HEIGHT-96,"PAGE "+std::to_string(first/page_size+1)+" / "+std::to_string(pages),2,{150,190,220,255});
}
// رسم نافذة التفاصيل السينمائية (Cinematic Modal) عند الضغط على X
void RenderCinematicModal(SDL_Renderer* renderer, const ThemeColor& theme, const GameItem& game, int selected_option, bool showing_links, int selected_link, const std::vector<PackageLink>& links, Language lang) {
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
    const char* labels[3] = {"BASE GAME", "GAME UPDATE", "DLC / ADD-ONS"};
    const char* arabic_actions[3] = {"ui_action_base", "ui_action_update", "ui_action_dlc"};
    const int action_count = is_app ? 1 : 3;

    if (!showing_links) {
        DrawText(renderer,mx+70,my+320,"SELECT PACKAGE TYPE",2,{120,210,245,255});
        for (int i=0;i<action_count;i++) {
            const int ry=my+365+i*112;
            const bool selected=i==selected_option;
            DrawRect(renderer,mx+60,ry,mw-500,88,selected?SDL_Color{20,55,92,235}:SDL_Color{255,255,255,16},true);
            DrawRect(renderer,mx+60,ry,mw-500,88,selected?SDL_Color{0,242,254,230}:SDL_Color{255,255,255,35},false);
            if(lang==LANG_AR) DrawArabicAsset(renderer,is_app?"ui_action_app":arabic_actions[i],mx+90,ry+10,mw-690,64);
            else DrawText(renderer,mx+90,ry+28,is_app?"DOWNLOAD APP":labels[i],3,{255,255,255,255});
            bool has_dlc_links=false;
            for(const auto& dlc:game.dlcs) has_dlc_links=has_dlc_links||!dlc.url.empty();
            const bool available=i==0?!game.base_packages.empty():(i==1?!game.update_packages.empty():has_dlc_links);
            if(lang==LANG_AR) DrawArabicAsset(renderer,available?"ui_available":"ui_not_listed",mx+mw-620,ry+14,260,58);
            else DrawText(renderer,mx+mw-650,ry+32,available?"UNVERIFIED LINK":"NO LINKS",2,available?SDL_Color{80,230,170,255}:SDL_Color{150,155,170,255});
            if(selected) DrawRect(renderer,mx+80,ry+18,8,52,{0,242,254,255},true);
        }
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_footer_select",mx+70,my+mh-92,300,54);
        else DrawText(renderer,mx+70,my+mh-65,"CROSS: OPEN LINKS     CIRCLE: BACK",2,{170,205,235,255});
    } else {
        const char* type_label=selected_option==0?"BASE GAME LINKS":(selected_option==1?"UPDATE LINKS":"DLC LINKS");
        if(lang==LANG_AR) DrawArabicAsset(renderer,selected_option==0?"ui_action_base":(selected_option==1?"ui_action_update":"ui_action_dlc"),mx+70,my+320,720,60);
        else DrawText(renderer,mx+70,my+320,type_label,3,{120,210,245,255});
        if(links.empty()) {
            DrawRect(renderer,mx+60,my+370,mw-500,112,{255,255,255,12},true);
            if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_not_listed",mx+95,my+392,520,64);
            else DrawText(renderer,mx+95,my+410,"NO PACKAGE LINKS AVAILABLE",3,{165,180,200,255});
        } else {
            const int visible=std::min(4,static_cast<int>(links.size()));
            const int first=std::max(0,std::min(selected_link-3,static_cast<int>(links.size())-visible));
            for(int row=0;row<visible;row++) {
                const int index=first+row;
                const int ry=my+365+row*92;
                const bool selected=index==selected_link;
                DrawRect(renderer,mx+60,ry,mw-500,76,selected?SDL_Color{20,55,92,235}:SDL_Color{255,255,255,14},true);
                DrawRect(renderer,mx+60,ry,mw-500,76,selected?SDL_Color{0,242,254,220}:SDL_Color{255,255,255,30},false);
                const std::string name=links[index].name.empty()?"Package "+std::to_string(index+1):links[index].name;
                DrawText(renderer,mx+92,ry+15,name.substr(0,54),3,{245,248,255,255});
                DrawText(renderer,mx+92,ry+49,links[index].url.substr(0,78),1,{150,190,220,255});
                DrawText(renderer,mx+mw-650,ry+27,"CROSS: DOWNLOAD",1,selected?SDL_Color{90,225,255,255}:SDL_Color{150,175,200,255});
            }
            if(links.size()>4) DrawText(renderer,mx+70,my+mh-105,"UP / DOWN TO SCROLL  "+std::to_string(selected_link+1)+"/"+std::to_string(links.size()),2,{155,190,220,255});
        }
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_footer_back",mx+70,my+mh-82,340,58);
        else DrawText(renderer,mx+70,my+mh-65,"CIRCLE: BACK TO PACKAGE TYPES",2,{170,205,235,255});
    }
}

// شريط أزرار التحكم السفلي بأسلوب PlayStation
void RenderFooterBar(SDL_Renderer* renderer, Language lang) {
    DrawRect(renderer, 0, SCREEN_HEIGHT - 64, SCREEN_WIDTH, 64, {5, 8, 18, 220}, true);
    DrawRect(renderer, 0, SCREEN_HEIGHT - 65, SCREEN_WIDTH, 1, {255, 255, 255, 35}, true);
    if (lang == LANG_AR) {
        DrawArabicAsset(renderer, "ui_footer_select", 100, SCREEN_HEIGHT - 60, 280, 54);
        DrawArabicAsset(renderer, "ui_footer_back", 430, SCREEN_HEIGHT - 60, 280, 54);
        DrawArabicAsset(renderer, "ui_footer_tabs", 760, SCREEN_HEIGHT - 60, 420, 54);
    } else {
        DrawText(renderer, 80, SCREEN_HEIGHT - 44, "CROSS: OPEN / SELECT", 2, {210,220,235,255});
        DrawText(renderer, 430, SCREEN_HEIGHT - 44, "CIRCLE: BACK", 2, {210,220,235,255});
        DrawText(renderer, 720, SCREEN_HEIGHT - 44, "TRIANGLE: SEARCH", 2, {210,220,235,255});
        DrawText(renderer, 1040, SCREEN_HEIGHT - 44, "SQUARE: PKG FILTER", 2, {210,220,235,255});
        DrawText(renderer, 1430, SCREEN_HEIGHT - 44, "L1 / R1: TABS", 2, {210,220,235,255});
    }
}

// دالة الرسم الرئيسية التي تُستدعى داخل حلقة main.cpp
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps, Language lang, const std::string& download_status, const std::vector<std::string>& downloaded_packages, bool network_online, bool modal_showing_links, int selected_package_idx, const std::vector<PackageLink>& modal_links, bool swap_confirm_buttons, bool sound_enabled) {
    EnableBlending(renderer);
    const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? apps : games;
    const GameItem* selected_game = (!active_items.empty() && ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size()))
        ? &active_items[ui.selected_game_idx] : nullptr;
    RenderOrbisBackground(renderer, selected_game);
    RenderTopBar(renderer, ui, theme, lang);
    DrawRect(renderer, SCREEN_WIDTH-390, 82, 10, 10, network_online ? SDL_Color{16,220,150,255} : SDL_Color{235,95,95,255}, true);
    DrawText(renderer, SCREEN_WIDTH-365, 80, network_online ? "SERVER ONLINE" : "OFFLINE / CACHE", 1,
             network_online ? SDL_Color{120,235,190,255} : SDL_Color{245,155,155,255});

    if (ui.current_tab == 0 || ui.current_tab == 1) {
        RenderSearchPanel(renderer, ui, lang);
        RenderCategoryBar(renderer, ui, theme);
        RenderGamesGrid(renderer, ui, theme, cover_size, active_items, lang);
    } else if (ui.current_tab == 2) {
        DrawRect(renderer,100,176,SCREEN_WIDTH-200,690,{8,14,27,238},true);
        DrawRect(renderer,100,176,SCREEN_WIDTH-200,690,{0,190,255,90},false);
        if (lang == LANG_AR) {
            DrawArabicAsset(renderer,"ui_downloads_title",150,195,1000,76);
            DrawArabicAsset(renderer,"ui_downloads_path",150,258,1000,68);
        } else {
            DrawText(renderer,150,205,"DOWNLOAD MANAGER",4,{250,252,255,255});
            DrawText(renderer,150,265,"PKG TRANSFER STATUS  /  HEADER CHECK",2,{135,190,225,255});
        }
        DrawRect(renderer,140,320,SCREEN_WIDTH-280,150,{18,28,46,245},true);
        DrawRect(renderer,140,320,SCREEN_WIDTH-280,150,{theme.primary.r,theme.primary.g,theme.primary.b,170},false);
        const bool busy=download_status.find("Downloading")!=std::string::npos || download_status.find("DOWNLOAD STARTED")!=std::string::npos;
        const bool unavailable=download_status.find("NO PKG LINK")!=std::string::npos;
        DrawRect(renderer,170,355,12,12,busy?SDL_Color{16,220,150,255}:SDL_Color{120,145,175,255},true);
        if (lang == LANG_AR) {
            DrawArabicAsset(renderer,unavailable?"ui_status_unavailable":(busy?"ui_status_downloading":"ui_status_ready"),200,338,700,60);
            DrawTextFit(renderer,170,395,SCREEN_WIDTH-360,download_status,3,{245,248,255,255});
        } else {
            DrawText(renderer,200,350,busy?"TRANSFER IN PROGRESS":"LATEST ACTIVITY",2,{125,210,245,255});
            DrawTextFit(renderer,170,395,SCREEN_WIDTH-360,download_status,3,{245,248,255,255});
        }
        const size_t percent_pos=download_status.find('%');
        if(busy && percent_pos!=std::string::npos){
            size_t digits_begin=percent_pos;
            while(digits_begin>0 && download_status[digits_begin-1]>='0' && download_status[digits_begin-1]<='9') --digits_begin;
            int percent=0;
            for(size_t i=digits_begin;i<percent_pos;++i) percent=percent*10+(download_status[i]-'0');
            percent=std::max(0,std::min(100,percent));
            DrawRect(renderer,170,445,SCREEN_WIDTH-520,12,{45,55,75,230},true);
            if(percent>0) DrawRect(renderer,170,445,(SCREEN_WIDTH-520)*percent/100,12,{0,190,255,255},true);
            DrawText(renderer,SCREEN_WIDTH-300,438,std::to_string(percent)+"%",2,{255,255,255,255});
        }
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_downloads_title",150,492,720,52);
        else DrawText(renderer,150,510,"DOWNLOADED PACKAGES",2,{135,190,225,255});
        if(downloaded_packages.empty()){
            DrawRect(renderer,140,550,SCREEN_WIDTH-280,110,{255,255,255,10},true);
            if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_downloads_empty",175,568,900,72);
            else DrawText(renderer,175,590,"NO COMPLETED PKG FILES YET",3,{175,190,210,255});
        } else {
            const int row_h=58;
            for(size_t i=0;i<downloaded_packages.size() && i<6;++i){
                const int ry=545+static_cast<int>(i)*row_h;
                DrawRect(renderer,140,ry,SCREEN_WIDTH-280,row_h-7,{255,255,255,12},true);
                DrawRect(renderer,158,ry+14,8,24,{16,185,129,255},true);
                DrawText(renderer,185,ry+18,downloaded_packages[i].substr(0,88),2,{225,235,248,255});
            }
        }
        DrawText(renderer,150,SCREEN_HEIGHT-94,"FILES: /DATA/HASHWASTORE/DOWNLOADS    |    INSTALLATION IS HANDED TO PS4 SYSTEM",1,{125,160,195,255});
    } else if (ui.current_tab == 3) {
        DrawRect(renderer,120,178,SCREEN_WIDTH-240,650,{8,14,27,238},true);
        DrawRect(renderer,120,178,SCREEN_WIDTH-240,650,{0,190,255,95},false);
        if(lang==LANG_AR) {
            DrawArabicAsset(renderer,"ui_settings_title",170,205,900,76);
            DrawArabicAsset(renderer,"ui_settings_controls",170,278,1120,62);
        } else {
            DrawText(renderer,170,220,"SYSTEM SETTINGS",4,{250,252,255,255});
            DrawText(renderer,170,282,"Use the D-pad to select and adjust each option.",2,{145,185,220,255});
        }
        // Five persistent settings: cover scale, accent, confirm mapping, sound and language.
        const int card_w=760, card_h=132, card_gap=34, card_x[2]={170, 170+card_w+card_gap};
        const int card_y[3]={350, 500, 650};
        const std::string values[5]={
            cover_size==COVER_SMALL?"SMALL":(cover_size==COVER_LARGE?"LARGE":"MEDIUM"),
            theme.name_en,
            swap_confirm_buttons ? "CIRCLE CONFIRMS" : "CROSS CONFIRMS",
            sound_enabled ? "ON" : "OFF",
            lang == LANG_AR ? "ARABIC / RTL" : "ENGLISH / LTR"
        };
        const char* labels[5]={"GAME COVER SIZE","ACCENT COLOR THEME","CONFIRM BUTTON","UI SOUND","INTERFACE LANGUAGE"};
        for(int i=0;i<5;++i){
            const int x=(i==4)?card_x[0]+card_w/2:card_x[i%2];
            const int y=card_y[i/2];
            const bool active=ui.selected_setting_idx==i;
            DrawRect(renderer,x,y,card_w,card_h,active?SDL_Color{18,55,88,245}:SDL_Color{255,255,255,12},true);
            DrawRect(renderer,x,y,card_w,card_h,active?SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,220}:SDL_Color{255,255,255,38},false);
            DrawText(renderer,x+28,y+22,labels[i],3,{235,242,252,255});
            DrawText(renderer,x+28,y+72,values[i],3,active?SDL_Color{90,225,255,255}:SDL_Color{220,230,245,255});
            if(active) DrawNeonGlow(renderer,x,y,card_w,card_h,SDL_Color{0,205,255,220},SDL_Color{120,90,245,180});
        }
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_settings_controls",170,830,1120,54);
        else {
            DrawText(renderer,170,830,"UP / DOWN: FOCUS     LEFT / RIGHT: CHANGE     SETTINGS AUTO-SAVE",2,{160,195,225,255});
            DrawText(renderer,170,865,"LANGUAGE: ENGLISH / ARABIC     CONFIRM: CROSS / CIRCLE     SOUND: ON / OFF",2,{160,195,225,255});
        }
    }

    if (ui.show_game_modal) {
        if (!active_items.empty() && ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size()))
            RenderCinematicModal(renderer, theme, active_items[ui.selected_game_idx], ui.modal_option_idx, modal_showing_links, selected_package_idx, modal_links, lang);
    }

    RenderFooterBar(renderer, lang);
}
