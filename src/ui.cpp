#include "ui.h"
#include "config.h"
#include "arabic_shaper.h"
#include <SDL2/SDL.h>
#include <map>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <deque>
#include <set>
#include <pthread.h>
#include <stdint.h>


// Runtime text renderer: UTF-8 Arabic is shaped and visually reordered
// before lookup in the bundled Unicode glyph atlas. Static UI labels use
// pre-shaped Arabic bitmap assets generated during the package build.

struct AssetSurfaceResult { std::string path; SDL_Surface* surface; };
static std::map<std::string, SDL_Texture*> g_asset_textures;
static std::map<std::string, uint64_t> g_asset_last_used;
static std::set<std::string> g_asset_queued;
static std::set<std::string> g_asset_failed;
static std::deque<std::string> g_asset_requests;
static std::deque<AssetSurfaceResult> g_asset_completed;
static pthread_mutex_t g_asset_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_asset_cond = PTHREAD_COND_INITIALIZER;
static pthread_t g_asset_thread;
static bool g_asset_thread_started = false;
static bool g_asset_stop = false;
static SDL_Renderer* g_asset_renderer = nullptr;
static uint64_t g_asset_frame = 0;
static uint64_t g_asset_touch_clock = 0;
static SDL_Texture* g_font_atlas = nullptr;
static SDL_Renderer* g_font_renderer = nullptr;
static const size_t kTextureCacheLimit = 64;
static const size_t kAssetRequestLimit = 96;
static const size_t kAssetCompletedLimit = 24;
static const size_t kAssetFailureLimit = 256;

static void RememberAssetFailure(const std::string& path) {
    if (g_asset_failed.size() >= kAssetFailureLimit) g_asset_failed.erase(g_asset_failed.begin());
    g_asset_failed.insert(path);
}

static void* AssetLoaderThread(void*) {
    for (;;) {
        pthread_mutex_lock(&g_asset_mutex);
        while (g_asset_requests.empty() && !g_asset_stop)
            pthread_cond_wait(&g_asset_cond, &g_asset_mutex);
        if (g_asset_stop && g_asset_requests.empty()) {
            pthread_mutex_unlock(&g_asset_mutex);
            break;
        }
        const std::string path = g_asset_requests.front();
        g_asset_requests.pop_front();
        pthread_mutex_unlock(&g_asset_mutex);
        SDL_Surface* surface = SDL_LoadBMP(path.c_str());
        pthread_mutex_lock(&g_asset_mutex);
        if (g_asset_stop || g_asset_completed.size() >= kAssetCompletedLimit) {
            pthread_mutex_unlock(&g_asset_mutex);
            if (surface) SDL_FreeSurface(surface);
            pthread_mutex_lock(&g_asset_mutex);
            g_asset_queued.erase(path);
            pthread_mutex_unlock(&g_asset_mutex);
        } else {
            g_asset_completed.push_back({path, surface});
            pthread_mutex_unlock(&g_asset_mutex);
        }
    }
    return nullptr;
}

static bool EnsureAssetLoader() {
    if (g_asset_thread_started) return true;
    g_asset_stop = false;
    if (pthread_create(&g_asset_thread, nullptr, AssetLoaderThread, nullptr) != 0) return false;
    g_asset_thread_started = true;
    return true;
}

static void PumpAssetUploads(SDL_Renderer* renderer) {
    if (g_asset_renderer != renderer) {
        for (auto& item : g_asset_textures) SDL_DestroyTexture(item.second);
        g_asset_textures.clear();
        g_asset_last_used.clear();
        g_asset_failed.clear();
        g_asset_renderer = renderer;
    }
    ++g_asset_frame;
    std::deque<AssetSurfaceResult> ready;
    pthread_mutex_lock(&g_asset_mutex);
    ready.swap(g_asset_completed);
    pthread_mutex_unlock(&g_asset_mutex);
    size_t uploaded = 0;
    size_t processed = 0;
    for (auto& item : ready) {
        if (processed >= 4 || uploaded >= 2) {
            pthread_mutex_lock(&g_asset_mutex);
            g_asset_completed.push_back(item);
            pthread_mutex_unlock(&g_asset_mutex);
            continue;
        }
        ++processed;
        pthread_mutex_lock(&g_asset_mutex);
        g_asset_queued.erase(item.path);
        pthread_mutex_unlock(&g_asset_mutex);
        if (!item.surface) {
            RememberAssetFailure(item.path);
            continue;
        }
        SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, item.surface);
        SDL_FreeSurface(item.surface);
        if (!texture) { RememberAssetFailure(item.path); continue; }
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        auto old = g_asset_textures.find(item.path);
        if (old != g_asset_textures.end()) SDL_DestroyTexture(old->second);
        g_asset_textures[item.path] = texture;
        g_asset_last_used[item.path] = ++g_asset_touch_clock;
        ++uploaded;
    }
    while (g_asset_textures.size() > kTextureCacheLimit) {
        auto victim = g_asset_last_used.end();
        for (auto it = g_asset_last_used.begin(); it != g_asset_last_used.end(); ++it)
            if (victim == g_asset_last_used.end() || it->second < victim->second) victim = it;
        if (victim == g_asset_last_used.end()) break;
        auto texture = g_asset_textures.find(victim->first);
        if (texture != g_asset_textures.end()) { SDL_DestroyTexture(texture->second); g_asset_textures.erase(texture); }
        g_asset_last_used.erase(victim);
    }
}

static SDL_Texture* GetCachedTexture(SDL_Renderer* renderer, const std::string& path) {
    auto it = g_asset_textures.find(path);
    if (it != g_asset_textures.end()) {
        g_asset_last_used[path] = ++g_asset_touch_clock;
        return it->second;
    }
    if (g_asset_failed.find(path) != g_asset_failed.end()) return nullptr;
    if (!EnsureAssetLoader()) {
        SDL_Surface* surface = SDL_LoadBMP(path.c_str());
        if (!surface) { RememberAssetFailure(path); return nullptr; }
        SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_FreeSurface(surface);
        if (texture) {
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
            g_asset_textures[path] = texture;
            g_asset_last_used[path] = g_asset_frame;
        }
        return texture;
    }
    pthread_mutex_lock(&g_asset_mutex);
    if (g_asset_queued.find(path) == g_asset_queued.end()) {
        // Keep the most recently focused assets ahead of stale carousel requests.
        if (g_asset_requests.size() >= kAssetRequestLimit) {
            g_asset_queued.erase(g_asset_requests.back());
            g_asset_requests.pop_back();
        }
        g_asset_queued.insert(path);
        g_asset_requests.push_front(path);
        pthread_cond_signal(&g_asset_cond);
    }
    pthread_mutex_unlock(&g_asset_mutex);
    return nullptr;
}

void ShutdownStoreUIResources(SDL_Renderer* renderer) {
    if (g_asset_thread_started) {
        pthread_mutex_lock(&g_asset_mutex);
        g_asset_stop = true;
        g_asset_requests.clear();
        pthread_cond_broadcast(&g_asset_cond);
        pthread_mutex_unlock(&g_asset_mutex);
        pthread_join(g_asset_thread, nullptr);
        g_asset_thread_started = false;
    }
    pthread_mutex_lock(&g_asset_mutex);
    for (auto& item : g_asset_completed) if (item.surface) SDL_FreeSurface(item.surface);
    g_asset_completed.clear();
    g_asset_queued.clear();
    pthread_mutex_unlock(&g_asset_mutex);
    for (auto& item : g_asset_textures) SDL_DestroyTexture(item.second);
    g_asset_textures.clear();
    g_asset_last_used.clear();
    g_asset_failed.clear();
    g_asset_renderer = nullptr;
    if(g_font_atlas) SDL_DestroyTexture(g_font_atlas);
    g_font_atlas=nullptr;
    g_font_renderer=nullptr;
    (void)renderer;
}

static bool ContainsArabic(const std::string& value) {
    for(size_t i=0;i+1<value.size();++i){
        const unsigned char a=static_cast<unsigned char>(value[i]);
        const unsigned char b=static_cast<unsigned char>(value[i+1]);
        if((a==0xD8||a==0xD9||a==0xDB||a==0xEF)&&(b&0xC0)==0x80)return true;
    }
    return false;
}
static void DrawText(SDL_Renderer* renderer,int x,int y,const std::string& value,int scale,SDL_Color color){
    if(g_font_renderer!=renderer){if(g_font_atlas)SDL_DestroyTexture(g_font_atlas);g_font_atlas=nullptr;g_font_renderer=renderer;}
    if(!g_font_atlas){SDL_Surface* s=SDL_LoadBMP("/app0/assets/font_atlas.bmp");if(s){SDL_SetColorKey(s,SDL_TRUE,SDL_MapRGB(s->format,0,0,0));g_font_atlas=SDL_CreateTextureFromSurface(renderer,s);SDL_FreeSurface(s);if(g_font_atlas)SDL_SetTextureBlendMode(g_font_atlas,SDL_BLENDMODE_BLEND);}}
    if(!g_font_atlas)return;
    const std::string display=ContainsArabic(value)?ShapeArabicText(value):value;
    const std::vector<uint32_t> cps=hashwa_arabic::decode(display);
    SDL_SetTextureColorMod(g_font_atlas,color.r,color.g,color.b);SDL_SetTextureAlphaMod(g_font_atlas,color.a);
    int cursor=x, cursor_y=y;
    for(uint32_t cp:cps){
        if (cp=='\\n') { cursor=x; cursor_y += 20*scale; continue; }
        if (cp=='\\r') continue;
        if (cp=='\\t') { cursor += 4*8*scale; continue; }
        int index=-1,advance=8*scale,w=8*scale,h=10*scale;
        if(cp>=32&&cp<=126)index=int(cp)-32;
        else if(cp>=0x0621&&cp<=0x064A){index=95+int(cp-0x0621);advance=13*scale;w=13*scale;h=16*scale;}
        else if(cp>=0x064B&&cp<=0x065F){index=95+42+int(cp-0x064B);advance=0;w=9*scale;h=8*scale;}
        else if(cp>=0xFE70&&cp<=0xFEFF){index=95+42+21+int(cp-0xFE70);advance=13*scale;w=13*scale;h=16*scale;}
        else {cursor+=8*scale;continue;}
        if(index>=0){
            SDL_Rect src={(index%16)*24,(index/16)*32,24,32};
            SDL_Rect dst={cursor,cursor_y,w,h};
            SDL_RenderCopy(renderer,g_font_atlas,&src,&dst);
        }
        cursor+=advance;
    }
}
// Draw single-line labels at the largest scale that fits the available pixel width.
static void DrawTextFit(SDL_Renderer* renderer, int x, int y, int max_width,
                        const std::string& value, int max_scale, SDL_Color color) {
    if (max_width <= 0 || value.empty()) return;
    int scale = std::max(1, max_scale);
    const std::vector<uint32_t> decoded = hashwa_arabic::decode(value);
    const auto measured_width = [](const std::vector<uint32_t>& cps) {
        int width = 0;
        for (uint32_t cp : cps) {
            if (cp == '\\n' || cp == '\\r') break;
            if ((cp >= 0x064B && cp <= 0x065F) || cp == 0x640) continue;
            width += (cp >= 0x0621 && cp <= 0x064A) ||
                     (cp >= 0xFE70 && cp <= 0xFEFF) ? 13 : 8;
        }
        return width;
    };
    while (scale > 1 && measured_width(decoded) * scale > max_width) --scale;
    std::vector<uint32_t> visible;
    visible.reserve(decoded.size());
    for (uint32_t cp : decoded) {
        if (cp == '\\n' || cp == '\\r') break;
        visible.push_back(cp);
    }
    if (measured_width(visible) * scale > max_width) {
        while (!visible.empty() && measured_width(visible) * scale > max_width - 24*scale)
            visible.pop_back();
        visible.push_back('.');
        visible.push_back('.');
        visible.push_back('.');
    }
    DrawText(renderer, x, y, hashwa_arabic::encode(visible), scale, color);
}

static bool DrawArabicAsset(SDL_Renderer* renderer, const std::string& name, int x, int y, int width, int height) {
    const std::string path = std::string("/app0/assets/AR_") + name + ".bmp";
    SDL_Texture* texture = GetCachedTexture(renderer, path);
    if (!texture) return false;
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

static void DrawSoftOrb(SDL_Renderer* renderer, int cx, int cy, int radius, SDL_Color color) {
    for (int y = -radius; y <= radius; y += 3) {
        const float ratio = 1.0f - (static_cast<float>(y*y) / static_cast<float>(radius*radius));
        if (ratio <= 0.0f) continue;
        const int half = static_cast<int>(radius * std::sqrt(ratio));
        const Uint8 alpha = static_cast<Uint8>(static_cast<float>(color.a) * ratio * 0.22f);
        SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,alpha);
        SDL_RenderDrawLine(renderer,cx-half,cy+y,cx+half,cy+y);
    }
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
void RenderOrbisBackground(SDL_Renderer* renderer, const GameItem* selected_game, float dt) {
    struct BackdropState {
        std::string selected_id;
        std::string from_path;
        std::string target_path;
        float blend = 1.0f;
    };
    static BackdropState state;
    std::string desired_id = selected_game ? selected_game->id : std::string();
    if (desired_id != state.selected_id) {
        state.selected_id = desired_id;
        state.from_path = state.target_path;
        state.target_path.clear();
        state.blend = 0.0f;
    }
    SDL_Texture* target = nullptr;
    std::string target_path;
    if (selected_game && !selected_game->id.empty()) {
        const std::string bg = std::string("/app0/assets/BG_") + selected_game->id + ".bmp";
        const std::string cover = std::string("/app0/assets/") + selected_game->id + ".bmp";
        target = GetCachedTexture(renderer, bg);
        if (target) target_path = bg;
        else {
            target = GetCachedTexture(renderer, cover);
            if (target) target_path = cover;
        }
    }
    if (target && target_path != state.target_path) {
        if (!state.target_path.empty()) state.from_path = state.target_path;
        state.target_path = target_path;
        state.blend = 0.0f;
    }
    const float step = std::max(0.0f, std::min(dt, 0.05f));
    if (target || desired_id.empty()) state.blend = std::min(1.0f, state.blend + step / 0.35f);

    // Low-cost ambient fallback: slow drifting glow orbs behind the darkened art.
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {7, 10, 22, 255}, true);
    const float t = static_cast<float>(SDL_GetTicks()) * 0.00018f;
    for (int i = 0; i < 5; ++i) {
        const float phase = t + i * 1.2566f;
        const int cx = static_cast<int>(SCREEN_WIDTH * (0.5f + 0.42f * std::sin(phase * 0.72f + i)));
        const int cy = static_cast<int>(SCREEN_HEIGHT * (0.5f + 0.34f * std::cos(phase * 0.53f + i * 0.7f)));
        const int radius = 48 + (i % 3) * 12;
        DrawSoftOrb(renderer,cx,cy,radius,i%2?SDL_Color{105,75,220,42}:SDL_Color{0,175,235,48});
    }
    if (!state.from_path.empty() && state.blend < 1.0f) {
        SDL_Texture* previous = GetCachedTexture(renderer, state.from_path);
        if (previous) {
            SDL_SetTextureAlphaMod(previous, static_cast<Uint8>(255.0f * (1.0f - state.blend)));
            SDL_Rect full = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
            SDL_RenderCopy(renderer, previous, nullptr, &full);
            SDL_SetTextureAlphaMod(previous, 255);
        }
    }
    if (target) {
        SDL_SetTextureAlphaMod(target, static_cast<Uint8>(255.0f * state.blend));
        SDL_Rect full = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
        SDL_RenderCopy(renderer, target, nullptr, &full);
        SDL_SetTextureAlphaMod(target, 255);
    }
    // Requested cinematic dark overlay: rgba(10, 14, 23, 0.78).
    DrawRect(renderer, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, {10, 14, 23, 199}, true);
    DrawRect(renderer, SCREEN_WIDTH - 680, 0, 680, 420, {0, 114, 255, 22}, true);
    DrawRect(renderer, 0, 0, 620, 380, {139, 92, 246, 20}, true);
    DrawRect(renderer, 0, SCREEN_HEIGHT - 5, SCREEN_WIDTH, 5, {0, 220, 255, 120}, true);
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
    static const char* keys_en[40] = {
        "0","1","2","3","4","5","6","7","8","9",
        "Q","W","E","R","T","Y","U","I","O","P",
        "A","S","D","F","G","H","J","K","L","SPACE",
        "Z","X","C","V","B","N","M","BACK","CLEAR","DONE"
    };
    static const char* keys_ar[40] = {
        "0","1","2","3","4","5","6","7","8","9",
        "ض","ص","ث","ق","ف","غ","ع","ه","خ","ح",
        "ج","د","ش","س","ي","ب","ل","ا","ت","ن",
        "م","ك","ة","و","ز","ظ","مسافة","حذف","مسح","تم"
    };
    const char* const* keys = lang == LANG_AR ? keys_ar : keys_en;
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

static void RenderCategoryBar(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, Language lang) {
    static const char* labels[] = {"ALL","ACTION","ADVENTURE","RPG","SHOOTER","HORROR","SPORTS","RACING","STRATEGY","SURVIVAL","PLATFORMER","OTHER"};
    const int count=12, x0=120, y=180, w=132, h=34, gap=8;
    for(int i=0;i<count;++i){
        const int x=x0+i*(w+gap);
        const bool active=(ui.selected_category==i);
        DrawRect(renderer,x,y,w,h,active?SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,225}:SDL_Color{255,255,255,14},true);
        DrawRect(renderer,x,y,w,h,active?SDL_Color{0,230,255,180}:SDL_Color{255,255,255,38},false);
        if(lang==LANG_AR){ static const char* keys[12]={"cat_all","cat_action","cat_adventure","cat_rpg","cat_shooter","cat_horror","cat_sports","cat_racing","cat_strategy","cat_survival","cat_platformer","cat_other"}; DrawArabicAsset(renderer,std::string("ui_")+keys[i],x+4,y+3,w-8,h-6); } else DrawText(renderer,x+10,y+12,labels[i],1,active?SDL_Color{255,255,255,255}:SDL_Color{165,190,220,255});
    }
    if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_r3_next",SCREEN_WIDTH-360,y+2,110,30); else DrawText(renderer,SCREEN_WIDTH-360,y+12,"R3 NEXT",1,{135,185,220,255});
}

// رسم شبكة الألعاب الاحترافية ببطاقات زجاجية وتوهج نيون
void RenderGamesGrid(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, Language lang, float dt) {
    // Poster-first horizontal shelves: large artwork, title underneath, two rows per page.
    const int card_w = 330, card_h = 322, gap_x = 18, gap_y = 18, columns = 5, page_size = 10;
    const int start_x = (SCREEN_WIDTH - (columns * card_w + (columns - 1) * gap_x)) / 2;
    const int start_y = 224;
    static std::map<std::string, float> card_scales;
    PumpAssetUploads(renderer);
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
    static int previous_page=-1;
    static int previous_category=-1;
    static float page_slide=0.0f;
    if(previous_page!=first/page_size || previous_category!=ui.selected_category){
        if(previous_page>=0) page_slide=(first/page_size>previous_page/page_size || ui.selected_category!=previous_category)?95.0f:-95.0f;
        previous_page=first;
        previous_category=ui.selected_category;
    }
    page_slide += (0.0f-page_slide)*(1.0f-std::exp(-std::max(0.0f,std::min(dt,0.05f))*10.0f));
    const int slide_x=static_cast<int>(page_slide);
    const Uint32 tick = SDL_GetTicks();
    const float frame_dt = std::max(0.0f, std::min(dt, 0.05f));
    for (int slot=0; slot<visible; ++slot) {
        const int index=first+slot;
        const GameItem& game=games[index];
        const int base_x=start_x+(slot%columns)*(card_w+gap_x)+slide_x;
        const int base_y=start_y+(slot/columns)*(card_h+gap_y);
        const bool selected=index==ui.selected_game_idx;
        auto scale_it = card_scales.find(game.id);
        if (scale_it == card_scales.end() && card_scales.size() >= 128)
            card_scales.erase(card_scales.begin());
        float& scale=card_scales[game.id];
        const float target_scale=selected?1.08f:1.0f;
        scale += (target_scale-scale) * (1.0f-std::exp(-frame_dt*13.0f));
        const int card_w_anim=static_cast<int>(card_w*scale), card_h_anim=static_cast<int>(card_h*scale);
        const int x=base_x-(card_w_anim-card_w)/2;
        const int y=base_y-(card_h_anim-card_h)/2-(selected?static_cast<int>(3.0f+std::sin(tick*0.003f)*1.5f):0);
        DrawRect(renderer,x+5,y+8,card_w_anim,card_h_anim,{0,0,0,125},true);
        DrawRect(renderer,x,y,card_w_anim,card_h_anim,selected?SDL_Color{16,30,52,250}:SDL_Color{10,17,31,242},true);
        DrawRect(renderer,x+1,y+1,card_w_anim-2,card_h_anim-2,{255,255,255,selected?Uint8(62):Uint8(24)},false);
        const int art_w = static_cast<int>((cover_size == COVER_SMALL ? 145 : (cover_size == COVER_LARGE ? 178 : 162))*scale);
        const int art_h = static_cast<int>((cover_size == COVER_SMALL ? 194 : (cover_size == COVER_LARGE ? 238 : 216))*scale);
        const SDL_Rect art={x+(card_w_anim-art_w)/2,y+10,art_w,art_h};
        DrawRect(renderer,art.x-3,art.y-3,art.w+6,art.h+6,{3,7,14,255},true);
        const std::string cover_path=std::string("/app0/assets/")+game.id+".bmp";
        SDL_Texture* cover=GetCachedTexture(renderer,cover_path);
        if(cover) DrawCoverFit(renderer,cover,art);
        else {
            DrawRect(renderer,art.x,art.y,art.w,art.h,{13,24,43,255},true);
            DrawRect(renderer,art.x+12,art.y+28,art.w-24,8,{55,75,105,180},true);
            DrawRect(renderer,art.x+12,art.y+art.h-44,art.w-24,7,{45,65,95,170},true);
            const int shimmer_x=art.x+static_cast<int>((tick/7)%(art.w+70))-70;
            DrawRect(renderer,shimmer_x,art.y,42,art.h,{95,165,220,34},true);
            DrawText(renderer,art.x+12,art.y+art.h/2-8,"HASHWA",2,{110,190,230,255});
        }
        DrawRect(renderer,art.x,art.y,art.w,art.h,{255,255,255,45},false);
        const int title_y=y+art_h+static_cast<int>(20*scale);
        if(lang==LANG_AR) DrawArabicAsset(renderer,game.id+"_cardtitle",x+12,title_y,card_w-24,34);
        else DrawText(renderer,x+12,title_y+4,game.title_en.substr(0,26),2,{250,252,255,255});
        const bool available=!game.base_pkg.empty() || !game.update_pkg.empty();
        DrawText(renderer,x+14,y+card_h-30,available?"PKG LINK / SOURCE UNVERIFIED":"CATALOGUE ENTRY ONLY",1,
                 available?SDL_Color{120,235,190,255}:SDL_Color{155,165,180,255});
        if(selected){
            const Uint8 pulse=static_cast<Uint8>(185+(std::sin(tick*0.006)+1.0)*35.0);
            DrawNeonGlow(renderer,x,y,card_w_anim,card_h_anim,SDL_Color{theme.primary.r,theme.primary.g,theme.primary.b,pulse},SDL_Color{115,90,245,230});
            DrawRect(renderer,x+7,y+8,3,card_h_anim-16,{0,220,255,230},true);
        }
    }
    const int pages=(static_cast<int>(games.size())+page_size-1)/page_size;
    DrawText(renderer,SCREEN_WIDTH-260,SCREEN_HEIGHT-96,"PAGE "+std::to_string(first/page_size+1)+" / "+std::to_string(pages),2,{150,190,220,255});
}
// رسم نافذة التفاصيل السينمائية (Cinematic Modal) عند الضغط على X
void RenderCinematicModal(SDL_Renderer* renderer, const ThemeColor& theme, const GameItem& game, int selected_option, bool showing_links, int selected_link, const std::vector<PackageLink>& links, Language lang, float dt, float animation_progress) {
    (void)dt;
    const float modal_alpha=std::max(0.0f,std::min(1.0f,animation_progress));
    DrawRect(renderer,0,0,SCREEN_WIDTH,SCREEN_HEIGHT,{3,5,12,static_cast<Uint8>(220.0f*modal_alpha)},true);
    const float modal_scale=0.92f+0.08f*modal_alpha;
    const int base_mw=SCREEN_WIDTH-440, base_mh=SCREEN_HEIGHT-280;
    const int mw=static_cast<int>(base_mw*modal_scale), mh=static_cast<int>(base_mh*modal_scale);
    const int mx=(SCREEN_WIDTH-mw)/2, my=(SCREEN_HEIGHT-mh)/2;
    // جسم النافذة السينمائية
    DrawRect(renderer, mx, my, mw, mh, {9, 13, 26, 245}, true);
    DrawNeonGlow(renderer, mx, my, mw, mh, {0, 242, 254, 255}, {139, 92, 246, 255});

    // Large game artwork on the details panel.
    DrawRect(renderer, mx + mw - 380, my + 50, 320, 440, {15, 22, 40, 255}, true);
    const std::string detail_path=std::string("/app0/assets/")+game.id+".bmp";
    SDL_Texture* detail_cover=GetCachedTexture(renderer,detail_path);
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
void RenderStoreUI(SDL_Renderer* renderer, const StoreUI& ui, const ThemeColor& theme, CoverSize cover_size, const std::vector<GameItem>& games, const std::vector<GameItem>& apps, Language lang, const std::string& download_status, const std::vector<std::string>& downloaded_packages, bool network_online, bool modal_showing_links, int selected_package_idx, const std::vector<PackageLink>& modal_links, bool swap_confirm_buttons, bool sound_enabled, float dt) {
    EnableBlending(renderer);
    PumpAssetUploads(renderer);
    const std::vector<GameItem>& active_items = (ui.current_tab == 1) ? apps : games;
    const GameItem* selected_game = ((ui.current_tab == 0 || ui.current_tab == 1) &&
        !active_items.empty() && ui.selected_game_idx >= 0 &&
        ui.selected_game_idx < static_cast<int>(active_items.size()))
        ? &active_items[ui.selected_game_idx] : nullptr;
    RenderOrbisBackground(renderer, selected_game, dt);
    RenderTopBar(renderer, ui, theme, lang);
    DrawRect(renderer, SCREEN_WIDTH-390, 82, 10, 10, network_online ? SDL_Color{16,220,150,255} : SDL_Color{235,95,95,255}, true);
    DrawText(renderer, SCREEN_WIDTH-365, 80, network_online ? "SERVER ONLINE" : "OFFLINE / CACHE", 1,
             network_online ? SDL_Color{120,235,190,255} : SDL_Color{245,155,155,255});

    if (ui.current_tab == 0 || ui.current_tab == 1) {
        RenderSearchPanel(renderer, ui, lang);
        RenderCategoryBar(renderer, ui, theme, lang);
        RenderGamesGrid(renderer, ui, theme, cover_size, active_items, lang, dt);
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
            if(lang==LANG_AR){
                static const char* label_keys[5]={"settings_label_cover","settings_label_theme","settings_label_confirm","settings_label_sound","settings_label_language"};
                const char* value_key = i==0 ? (cover_size==COVER_SMALL?"settings_cover_value_small":(cover_size==COVER_LARGE?"settings_cover_value_large":"settings_cover_value_medium")) :
                    (i==2 ? (swap_confirm_buttons?"settings_confirm_circle":"settings_confirm_cross") :
                    (i==3 ? (sound_enabled?"settings_sound_on":"settings_sound_off") :
                    (i==4 ? "settings_language_ar" : nullptr)));
                DrawArabicAsset(renderer,std::string("ui_")+label_keys[i],x+28,y+18,card_w-56,48);
                if(i==1) DrawText(renderer,x+28,y+72,values[i],3,active?SDL_Color{90,225,255,255}:SDL_Color{220,230,245,255});
                else if(value_key) DrawArabicAsset(renderer,std::string("ui_")+value_key,x+28,y+68,card_w-56,52);
            } else {
                DrawText(renderer,x+28,y+22,labels[i],3,{235,242,252,255});
                DrawText(renderer,x+28,y+72,values[i],3,active?SDL_Color{90,225,255,255}:SDL_Color{220,230,245,255});
            }
            if(active) DrawNeonGlow(renderer,x,y,card_w,card_h,SDL_Color{0,205,255,220},SDL_Color{120,90,245,180});
        }
        if(lang==LANG_AR) DrawArabicAsset(renderer,"ui_settings_controls",170,830,1120,54);
        else {
            DrawText(renderer,170,830,"UP / DOWN: FOCUS     LEFT / RIGHT: CHANGE     SETTINGS AUTO-SAVE",2,{160,195,225,255});
            DrawText(renderer,170,865,"LANGUAGE: ENGLISH / ARABIC     CONFIRM: CROSS / CIRCLE     SOUND: ON / OFF",2,{160,195,225,255});
        }
    }

    static float modal_transition=0.0f;
    const float modal_target=ui.show_game_modal?1.0f:0.0f;
    modal_transition += (modal_target-modal_transition) * (1.0f-std::exp(-std::max(0.0f,std::min(dt,0.05f))*14.0f));
    if (modal_transition < 0.001f) modal_transition=0.0f;
    if (modal_transition > 0.0f && !active_items.empty() &&
        ui.selected_game_idx >= 0 && ui.selected_game_idx < static_cast<int>(active_items.size())) {
        RenderCinematicModal(renderer, theme, active_items[ui.selected_game_idx], ui.modal_option_idx,
            modal_showing_links, selected_package_idx, modal_links, lang, dt, modal_transition);
    }

        static std::string toast_message;
    static std::string previous_status;
    static float toast_time=0.0f;
    if(download_status!=previous_status && download_status!="Ready") {
        previous_status=download_status;
        toast_message=download_status;
        toast_time=2.8f;
    } else if(download_status==previous_status) {
        toast_time=std::max(0.0f,toast_time-std::max(0.0f,std::min(dt,0.05f)));
    }
    if(toast_time>0.0f && !toast_message.empty()) {
        const float progress=std::min(1.0f,(2.8f-toast_time)/0.22f);
        const int offset=static_cast<int>((1.0f-progress)*420.0f);
        const Uint8 alpha=static_cast<Uint8>(255.0f*std::min(1.0f,toast_time/0.35f));
        DrawRect(renderer,SCREEN_WIDTH-690+offset,132,570,72,{8,17,32,static_cast<Uint8>(225.0f*alpha/255)},true);
        DrawRect(renderer,SCREEN_WIDTH-690+offset,132,570,72,{0,220,255,alpha},false);
        DrawTextFit(renderer,SCREEN_WIDTH-665+offset,158,520,toast_message,2,{245,250,255,alpha});
    }

    RenderFooterBar(renderer, lang);
}
