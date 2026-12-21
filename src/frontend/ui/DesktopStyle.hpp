// Adapted from CipherSMS / CipherNES DesktopStyle.hpp
#pragma once
#include <dlfcn.h>
#include <map>
#include <tuple>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cctype>
#include <cstring>

namespace modern {
struct Color { uint8_t r, g, b; };
struct Theme { Color surface, panel, field, border, text, secondary, disabled, accent, selected, hover, success, danger, warning; };

inline const Theme light{{245,245,245},{255,255,255},{250,250,250},{209,211,214},{37,37,37},{85,90,96},{115,118,122},{53,108,173},{220,232,245},{233,237,242},{34,112,70},{165,47,47},{139,92,25}};
inline const Theme dark{{32,32,32},{41,41,41},{35,35,35},{65,65,65},{238,238,238},{178,183,189},{145,150,155},{124,169,222},{49,68,88},{52,52,52},{126,198,155},{240,125,125},{224,185,111}};

inline int appearance = 0; // 0=System, 1=Light, 2=Dark
inline bool statusBar = true;

inline bool systemDark() {
    for (auto name : {"GTK_THEME", "QT_STYLE_OVERRIDE", "COLOR_SCHEME"}) {
        const char* v = std::getenv(name);
        if (v && *v) {
            std::string s(v);
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            return s.find("dark") != std::string::npos;
        }
    }
    void* gio = dlopen("libgio-2.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!gio) return false;
    auto getDefault = reinterpret_cast<void*(*)()>(dlsym(gio, "g_settings_schema_source_get_default"));
    auto lookup = reinterpret_cast<void*(*)(void*, const char*, int)>(dlsym(gio, "g_settings_schema_source_lookup"));
    auto hasKey = reinterpret_cast<int(*)(void*, const char*)>(dlsym(gio, "g_settings_schema_has_key"));
    auto create = reinterpret_cast<void*(*)(void*, void*, const char*)>(dlsym(gio, "g_settings_new_full"));
    auto read = reinterpret_cast<char*(*)(void*, const char*)>(dlsym(gio, "g_settings_get_string"));
    auto releaseSchema = reinterpret_cast<void(*)(void*)>(dlsym(gio, "g_settings_schema_unref"));
    auto unref = reinterpret_cast<void(*)(void*)>(dlsym(gio, "g_object_unref"));
    auto freeValue = reinterpret_cast<void(*)(void*)>(dlsym(gio, "g_free"));
    bool result = false;
    if (getDefault && lookup && hasKey && create && read && releaseSchema && unref && freeValue) {
        if (void* source = getDefault())
            if (void* schema = lookup(source, "org.gnome.desktop.interface", 1)) {
                if (hasKey(schema, "color-scheme"))
                    if (void* settings = create(schema, nullptr, nullptr)) {
                        if (char* value = read(settings, "color-scheme")) {
                            result = std::string(value) == "prefer-dark";
                            freeValue(value);
                        }
                        unref(settings);
                    }
                releaseSchema(schema);
            }
    }
    return result;
}

inline const Theme& theme() {
    static const bool detected = systemDark();
    return (appearance == 2 || (appearance == 0 && detected)) ? dark : light;
}

inline Color ink(int r, int g, int b) {
    const auto& t = theme();
    if (r < 165 && g < 165 && b < 170) return t.disabled;
    if (r > 230 && g < 150) return t.danger;
    if (r > 230 && g > 165 && b < 185) return t.warning;
    if (g > 200 && r < 160 && b < 190) return t.success;
    if (r < 170 && g > 155 && b > 200) return t.accent;
    if (r >= 210 && g >= 220 && b >= 220) return t.text;
    return t.secondary;
}

inline Color panelColor(int r, int, int) {
    const auto& t = theme();
    return r <= 10 ? t.surface : r >= 20 ? t.field : t.panel;
}

inline int fontSize(int scale) {
    return scale <= 1 ? 11 : scale == 2 ? 14 : scale == 3 ? 21 : 28;
}

inline std::string labelCase(std::string s) {
    for (unsigned char c : s) if (std::islower(c)) return s;
    if (s.size() < 4) return s;
    bool initial = true;
    for (size_t i = 0; i < s.size();) {
        if (!std::isalpha(static_cast<unsigned char>(s[i]))) { ++i; continue; }
        size_t j = i;
        while (j < s.size() && std::isalpha(static_cast<unsigned char>(s[j]))) ++j;
        std::string word = s.substr(i, j - i);
        bool acronym = false;
        for (const char* a : {"NGP","NGPC","K2GE","BIOS","PSG","DAC","CPU","TAS","PPM","ROM","ZIP","ESC","RAM","SRAM","PC","UI","FPS","Z80"})
            if (word == a) acronym = true;
        if (!acronym) {
            for (size_t k = i; k < j; ++k) s[k] = char(std::tolower(static_cast<unsigned char>(s[k])));
            if (initial) s[i] = char(std::toupper(static_cast<unsigned char>(s[i])));
        }
        initial = false;
        i = j;
    }
    return s;
}

// Optional Cairo sans-serif renderer loaded via dlopen with bounded texture cache
class TextCache {
    struct Extents { double x_bearing, y_bearing, width, height, x_advance, y_advance; };
    struct Entry { SDL_Texture* texture = nullptr; int w = 0, h = 0; uint64_t last = 0; };
    using Key = std::tuple<std::string, int, uint32_t>;
    std::map<std::pair<std::string, int>, int> widths;
    std::map<Key, Entry> entries;
    void* lib = nullptr;
    bool tried = false;
    size_t bytes = 0;
    uint64_t tick = 0;
    void* (*imageCreate)(int,int,int) = nullptr;
    void* (*create)(void*) = nullptr;
    void (*destroy)(void*) = nullptr;
    void (*surfaceDestroy)(void*) = nullptr;
    void (*flush)(void*) = nullptr;
    unsigned char* (*data)(void*) = nullptr;
    int (*stride)(void*) = nullptr;
    int (*status)(void*) = nullptr;
    void (*selectFont)(void*, const char*, int, int) = nullptr;
    void (*size)(void*, double) = nullptr;
    void (*extents)(void*, const char*, Extents*) = nullptr;
    void (*source)(void*, double, double, double, double) = nullptr;
    void (*move)(void*, double, double) = nullptr;
    void (*show)(void*, const char*) = nullptr;

    bool load() {
        if (tried) return lib != nullptr;
        tried = true;
        if (std::getenv("CIPHERNGP_BITMAP_FONT")) return false;
        lib = dlopen("libcairo.so.2", RTLD_LAZY | RTLD_LOCAL);
        if (!lib) return false;
#define LOAD(member, symbol) member = reinterpret_cast<decltype(member)>(dlsym(lib, symbol)); if (!member) { dlclose(lib); lib = nullptr; return false; }
        LOAD(imageCreate, "cairo_image_surface_create");
        LOAD(create, "cairo_create");
        LOAD(destroy, "cairo_destroy");
        LOAD(surfaceDestroy, "cairo_surface_destroy");
        LOAD(flush, "cairo_surface_flush");
        LOAD(data, "cairo_image_surface_get_data");
        LOAD(stride, "cairo_image_surface_get_stride");
        LOAD(status, "cairo_status");
        LOAD(selectFont, "cairo_select_font_face");
        LOAD(size, "cairo_set_font_size");
        LOAD(extents, "cairo_text_extents");
        LOAD(source, "cairo_set_source_rgba");
        LOAD(move, "cairo_move_to");
        LOAD(show, "cairo_show_text");
#undef LOAD
        return true;
    }
    void font(void* cr, int scale) { selectFont(cr, "sans-serif", 0, scale >= 3 ? 1 : 0); size(cr, fontSize(scale)); }
public:
    int width(const std::string& text, int scale) {
        if (text.empty()) return 0;
        if (!load()) return int(text.size()) * 6 * scale;
        auto key = std::make_pair(text, scale);
        auto found = widths.find(key);
        if (found != widths.end()) return found->second;
        void* surf = imageCreate(0, 1, 1);
        void* cr = create(surf);
        font(cr, scale);
        Extents e{};
        extents(cr, text.c_str(), &e);
        int w = status(cr) == 0 ? int(std::ceil(std::max(e.x_advance, e.width + std::max(0.0, e.x_bearing)) - std::min(0.0, e.x_bearing))) + 2
                                : int(text.size()) * 6 * scale;
        destroy(cr);
        surfaceDestroy(surf);
        if (widths.size() >= 1024) widths.clear();
        widths.emplace(std::move(key), w);
        return w;
    }
    ~TextCache() { if (lib) dlclose(lib); }
    template<class Sdl> void clear(Sdl& sdl) {
        for (auto& item : entries) if (item.second.texture) sdl.DestroyTexture(item.second.texture);
        entries.clear();
        bytes = 0;
        tick = 0;
    }
    template<class Sdl> bool draw(Sdl& sdl, SDL_Renderer* renderer, int x, int y, const std::string& text, int scale, Color color, uint8_t alpha = 255, bool centered = false) {
        if (text.empty()) return true;
        if (!load() || !sdl.SetTextureBlendMode || text.size() > 2048) return false;
        uint32_t rgb = (uint32_t(color.r) << 24) | (uint32_t(color.g) << 16) | (uint32_t(color.b) << 8) | alpha;
        Key key{text, scale, rgb};
        auto it = entries.find(key);
        if (it == entries.end()) {
            void* scratch = imageCreate(0, 1, 1);
            void* cr = create(scratch);
            font(cr, scale);
            Extents e{};
            extents(cr, text.c_str(), &e);
            bool ok = status(cr) == 0;
            destroy(cr);
            surfaceDestroy(scratch);
            if (!ok) return false;
            int w = std::max(1, int(std::ceil(std::max(e.x_advance, e.width + std::max(0.0, e.x_bearing)) - std::min(0.0, e.x_bearing)))) + 2;
            int h = fontSize(scale) + 6;
            if (w > 4096) return false;
            void* surf = imageCreate(0, w, h);
            cr = create(surf);
            font(cr, scale);
            source(cr, 1, 1, 1, 1);
            move(cr, 1 - std::min(0.0, e.x_bearing), fontSize(scale));
            show(cr, text.c_str());
            ok = status(cr) == 0;
            destroy(cr);
            flush(surf);
            std::vector<uint32_t> pixels(size_t(w) * h);
            if (ok) {
                auto* b = data(surf);
                int pitch = stride(surf);
                for (int yy = 0; yy < h; ++yy)
                    for (int xx = 0; xx < w; ++xx) {
                        uint32_t p;
                        std::memcpy(&p, b + yy * pitch + xx * 4, 4);
                        pixels[size_t(yy) * w + xx] = (((p >> 24) * uint32_t(alpha) / 255) << 24) | (rgb >> 8);
                    }
            }
            surfaceDestroy(surf);
            if (!ok) return false;
            SDL_Texture* t = sdl.CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            if (!t) return false;
            if (sdl.UpdateTexture(t, nullptr, pixels.data(), w * 4) != 0 || sdl.SetTextureBlendMode(t, SDL_BLENDMODE_BLEND) != 0) {
                sdl.DestroyTexture(t);
                return false;
            }
            const size_t cost = size_t(w) * h * 4;
            while (!entries.empty() && (entries.size() >= 512 || bytes + cost > 8 * 1024 * 1024)) {
                auto oldest = std::min_element(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.second.last < b.second.last; });
                bytes -= size_t(oldest->second.w) * oldest->second.h * 4;
                sdl.DestroyTexture(oldest->second.texture);
                entries.erase(oldest);
            }
            bytes += cost;
            it = entries.emplace(std::move(key), Entry{t, w, h, ++tick}).first;
        }
        auto& e = it->second;
        e.last = ++tick;
        SDL_Rect dst{centered ? x - e.w / 2 : x, y - 3, e.w, e.h};
        sdl.RenderCopy(renderer, e.texture, nullptr, &dst);
        return true;
    }
};
inline TextCache textCache;
} // namespace modern
