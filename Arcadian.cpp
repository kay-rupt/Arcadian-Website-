// ============================================================================
//  ARCADIAN  -  six games, one very fancy Windows console
//
//  - 24-bit color, half-block "pixels" (2x vertical resolution), diff-based
//    renderer (no flicker), particles, easing, animated screen transitions
//  - Keyboard AND mouse, real-time games, themes (press T in the menu)
//  - Connect Four CPU (minimax), difficulty levels, saved per-game records
//  - Plain C++14, no libraries. Windows 10+ console (cmd, PowerShell, Terminal).
//  
//  Build: Visual Studio (any recent, default settings) or g++ -std=c++14.
//  Records are saved in %APPDATA%\Arcadian\highscores.txt
//
//  The SAME file also builds for the web (WebAssembly, via Emscripten):
//      emcc -std=c++14 -O2 Arcadian.cpp -o arcadian.js ...   (see build_web.sh)
//  Everything Windows-specific sits in the "#ifndef __EMSCRIPTEN__" blocks and
//  everything browser-specific in the "#ifdef __EMSCRIPTEN__" blocks.
//  Enhanced with AI assistance (Claude, by Anthropic).
// ============================================================================
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <sstream>
// virtual-key codes (same numbers as Windows, which is what the browser's keyCode uses)
#define VK_UP 0x26
#define VK_DOWN 0x28
#define VK_LEFT 0x25
#define VK_RIGHT 0x27
#else
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <ctime>
#include <deque>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif

using std::string;
using std::vector;
using std::function;
using std::unique_ptr;
using std::make_unique;
using std::to_string;
using std::min;
using std::max;

// ---------------------------------------------------------------------------
//  math, random, colors
// ---------------------------------------------------------------------------
static const float PI = 3.14159265f;
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float easeOutCubic(float t) { t = 1 - clampf(t, 0, 1); return 1 - t * t * t; }
inline float easeInOut(float t) { t = clampf(t, 0, 1); return t < 0.5f ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2.0f) / 2; }
inline float easeOutBack(float t) { t = clampf(t, 0, 1); const float c1 = 1.70158f, c3 = c1 + 1; return 1 + c3 * std::pow(t - 1, 3.0f) + c1 * std::pow(t - 1, 2.0f); }

static std::mt19937 rng((unsigned)time(0));
inline int rnd(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }
inline float rndf(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }

float gTime = 0;   // seconds since start, drives every animation

struct Col
{
    int r, g, b;
    Col() : r(0), g(0), b(0) {}
    Col(int R, int G, int B) : r(R), g(G), b(B) {}
    bool operator==(const Col& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Col& o) const { return !(*this == o); }
};

Col mix(Col a, Col b, float t)
{
    t = clampf(t, 0, 1);
    return Col((int)(a.r + (b.r - a.r) * t + 0.5f), (int)(a.g + (b.g - a.g) * t + 0.5f), (int)(a.b + (b.b - a.b) * t + 0.5f));
}
Col shade(Col c, float f) { return Col(clampi((int)(c.r * f), 0, 255), clampi((int)(c.g * f), 0, 255), clampi((int)(c.b * f), 0, 255)); }
Col hsv(float h, float s, float v)
{
    h = std::fmod(h, 360.0f); if (h < 0) h += 360;
    float c = v * s, x = c * (1 - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1)), m = v - c, r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    return Col((int)((r + m) * 255), (int)((g + m) * 255), (int)((b + m) * 255));
}
Col rainbow(float deg) { return hsv(deg, 0.62f, 1.0f); }

// ---------------------------------------------------------------------------
//  themes (press T on the menu)
// ---------------------------------------------------------------------------
struct Theme
{
    const char* name;
    Col top, bot, panel, panel2, text, dim, a1, a2, a3;
    bool light;
};
static const Theme THEMES[3] = {
    { "Sunset",  Col(60, 20, 110),  Col(255, 120, 110), Col(38, 18, 78),    Col(60, 32, 108),   Col(255, 246, 235), Col(206, 176, 222), Col(255, 214, 102), Col(120, 240, 214), Col(255, 132, 190), false },
    { "Candy",   Col(255, 205, 232), Col(190, 236, 255), Col(255, 255, 255), Col(244, 236, 255), Col(70, 44, 110),   Col(140, 120, 172), Col(255, 98, 160),  Col(40, 184, 166),  Col(255, 160, 50),  true },
    { "Aurora",  Col(12, 64, 96),    Col(70, 224, 176),  Col(16, 46, 70),    Col(26, 70, 100),   Col(236, 255, 250), Col(150, 208, 202), Col(255, 230, 120), Col(130, 255, 210), Col(176, 156, 255), false }
};
int gTheme = 0;
inline const Theme& TH() { return THEMES[gTheme]; }

// ---------------------------------------------------------------------------
//  sound (plays on its own thread so the game never stutters)
// ---------------------------------------------------------------------------
bool gMute = false;
struct Note { int f, d; };
#ifdef __EMSCRIPTEN__
// the browser plays the notes with the Web Audio API (see app.js)
void play(std::initializer_list<Note> notes)
{
    if (gMute) return;
    EM_ASM({ if (window.webSeq) window.webSeq(); });
    for (const Note* n = notes.begin(); n != notes.end(); ++n)
        EM_ASM({ if (window.webTone) window.webTone($0, $1); }, n->f, n->d);
}
#else
static volatile LONG gBusy = 0;
static DWORD WINAPI soundProc(LPVOID p)
{
    vector<Note>* v = (vector<Note>*)p;
    for (size_t i = 0; i < v->size(); i++)
    {
        if ((*v)[i].f > 0) Beep((*v)[i].f, (*v)[i].d); else Sleep((*v)[i].d);
    }
    delete v;
    InterlockedDecrement(&gBusy);
    return 0;
}
void play(std::initializer_list<Note> notes)
{
    if (gMute || gBusy > 3) return;
    vector<Note>* v = new vector<Note>(notes);
    InterlockedIncrement(&gBusy);
    HANDLE h = CreateThread(NULL, 0, soundProc, v, 0, NULL);
    if (h) CloseHandle(h); else { delete v; InterlockedDecrement(&gBusy); }
}
#endif
void sndTick() { play({ { 900, 18 } }); }
void sndSelect() { play({ { 1175, 35 } }); }
void sndBad() { play({ { 220, 90 } }); }
void sndWin() { play({ { 523, 80 }, { 659, 80 }, { 784, 80 }, { 1047, 220 } }); }
void sndLose() { play({ { 392, 160 }, { 330, 160 }, { 262, 160 }, { 196, 380 } }); }
void sndHigh() { play({ { 784, 80 }, { 988, 80 }, { 1175, 80 }, { 1568, 80 }, { 1175, 80 }, { 1568, 260 } }); }
void sndPop(int n) { play({ { 500 + n * 90, 25 } }); }

// ---------------------------------------------------------------------------
//  canvas: a grid of cells; every cell is a glyph + fg + bg. The half block
//  glyph gives every cell two stacked "pixels", so the canvas is W x (2*H) px.
// ---------------------------------------------------------------------------
static const char32_t HALF = U'\u2580';

struct Cell
{
    char32_t cp;
    Col fg, bg;
    Cell() : cp(U' '), fg(255, 255, 255), bg(0, 0, 0) {}
};
inline bool sameCell(const Cell& a, const Cell& b)
{
    return a.cp == b.cp && a.bg == b.bg && (a.cp == U' ' || a.fg == b.fg);
}

static void numw(std::wstring& o, int v)
{
    if (v >= 100) o += (wchar_t)(L'0' + v / 100);
    if (v >= 10) o += (wchar_t)(L'0' + (v / 10) % 10);
    o += (wchar_t)(L'0' + v % 10);
}
static void colw(std::wstring& o, bool fg, Col c)
{
    o += fg ? L"\x1b[38;2;" : L"\x1b[48;2;";
    numw(o, clampi(c.r, 0, 255)); o += L';';
    numw(o, clampi(c.g, 0, 255)); o += L';';
    numw(o, clampi(c.b, 0, 255)); o += L'm';
}

class Canvas
{
public:
    int W, H;
    int ox = 0, oy = 0;          // where the canvas sits inside the real window
    vector<Cell> cur, prev;
    bool first = true;
#ifdef __EMSCRIPTEN__
    vector<uint32_t> webBuf;      // W*H*3 words: glyph, fg (0xRRGGBB), bg (0xRRGGBB); read by app.js
    Canvas(int w, int h) : W(w), H(h), cur(w * h), prev(w * h), webBuf(w * h * 3) {}
#else
    HANDLE out;
    Canvas(int w, int h) : W(w), H(h), cur(w * h), prev(w * h) { out = GetStdHandle(STD_OUTPUT_HANDLE); }
#endif

    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }
    Cell& at(int x, int y) { return cur[y * W + x]; }
    int PH() const { return H * 2; }

    // ----- pixels (x, py) with py in 0 .. 2H-1 -----
    Col getPx(int x, int py)
    {
        if (x < 0 || py < 0 || x >= W || py >= H * 2) return Col();
        Cell& c = at(x, py / 2);
        if (c.cp == HALF) return (py & 1) ? c.bg : c.fg;
        return c.bg;
    }
    void setPx(int x, int py, Col col)
    {
        if (x < 0 || py < 0 || x >= W || py >= H * 2) return;
        Cell& c = at(x, py / 2);
        Col t = c.bg, b = c.bg;
        if (c.cp == HALF) { t = c.fg; b = c.bg; }
        if (py & 1) b = col; else t = col;
        c.cp = HALF; c.fg = t; c.bg = b;
    }
    void blendPx(int x, int py, Col col, float a) { setPx(x, py, mix(getPx(x, py), col, a)); }
    void rectPx(int x, int py, int w, int h, Col col)
    {
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) setPx(x + i, py + j, col);
    }
    void discPx(float cx, float cy, float r, Col col, float alpha = 1.0f)
    {
        for (int j = (int)(cy - r - 1); j <= (int)(cy + r + 1); j++)
            for (int i = (int)(cx - r - 1); i <= (int)(cx + r + 1); i++)
            {
                float d = std::sqrt((i + 0.5f - cx) * (i + 0.5f - cx) + (j + 0.5f - cy) * (j + 0.5f - cy));
                float cov = clampf(r - d + 0.5f, 0, 1);
                if (cov > 0) blendPx(i, j, col, cov * alpha);
            }
    }
    void linePx(float x0, float y0, float x1, float y1, Col col, float thick = 1.0f)
    {
        float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
        int n = max(1, (int)(len * 2));
        for (int i = 0; i <= n; i++) discPx(x0 + dx * i / n, y0 + dy * i / n, thick * 0.5f, col);
    }

    // ----- backgrounds -----
    void gradient(Col top, Col bot)
    {
        for (int y = 0; y < H; y++)
        {
            Col a = mix(top, bot, (float)(y * 2) / (H * 2 - 1)), b = mix(top, bot, (float)(y * 2 + 1) / (H * 2 - 1));
            for (int x = 0; x < W; x++) { Cell& c = at(x, y); c.cp = HALF; c.fg = a; c.bg = b; }
        }
    }
    void fillRect(int x, int y, int w, int h, Col bg)
    {
        for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++)
            if (inside(i, j)) { Cell& c = at(i, j); c.cp = U' '; c.bg = bg; }
    }
    // darken / tint a region (used for soft shadows and glows)
    void tint(int x, int y, int w, int h, Col col, float a)
    {
        for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++)
            if (inside(i, j)) { Cell& c = at(i, j); c.bg = mix(c.bg, col, a); c.fg = mix(c.fg, col, a); }
    }

    // ----- text -----
    void put(int x, int y, char32_t cp, Col fg)
    {
        if (!inside(x, y)) return;
        Cell& c = at(x, y);
        if (c.cp == HALF) c.bg = mix(c.fg, c.bg, 0.5f);
        c.cp = cp; c.fg = fg;
    }
    void put(int x, int y, char32_t cp, Col fg, Col bg)
    {
        if (!inside(x, y)) return;
        Cell& c = at(x, y);
        c.cp = cp; c.fg = fg; c.bg = bg;
    }
    void text(int x, int y, const string& s, Col fg) { for (size_t i = 0; i < s.size(); i++) put(x + (int)i, y, (char32_t)(unsigned char)s[i], fg); }
    void text(int x, int y, const string& s, Col fg, Col bg) { for (size_t i = 0; i < s.size(); i++) put(x + (int)i, y, (char32_t)(unsigned char)s[i], fg, bg); }
    void textC(int y, const string& s, Col fg) { text((W - (int)s.size()) / 2, y, s, fg); }
    void textR(int xr, int y, const string& s, Col fg) { text(xr - (int)s.size(), y, s, fg); }
    void rainbowText(int x, int y, const string& s, float t)
    {
        for (size_t i = 0; i < s.size(); i++) put(x + (int)i, y, (char32_t)(unsigned char)s[i], rainbow(t + i * 14));
    }
    void rainbowC(int y, const string& s, float t) { rainbowText((W - (int)s.size()) / 2, y, s, t); }

    // rounded panel with a soft shadow and a two-color border
    void panel(int x, int y, int w, int h, Col bg, Col b1, Col b2)
    {
        tint(x + 1, y + 1, w + 1, h, Col(0, 0, 0), 0.30f);
        fillRect(x, y, w, h, bg);
        for (int i = 1; i < w - 1; i++)
        {
            Col c = mix(b1, b2, (float)i / w);
            put(x + i, y, U'\u2500', c, bg); put(x + i, y + h - 1, U'\u2500', c, bg);
        }
        for (int j = 1; j < h - 1; j++)
        {
            put(x, y + j, U'\u2502', mix(b1, b2, 0.1f), bg); put(x + w - 1, y + j, U'\u2502', mix(b1, b2, 0.9f), bg);
        }
        put(x, y, U'\u256D', b1, bg); put(x + w - 1, y, U'\u256E', b2, bg);
        put(x, y + h - 1, U'\u2570', b1, bg); put(x + w - 1, y + h - 1, U'\u256F', b2, bg);
    }

#ifdef __EMSCRIPTEN__
    // ----- output: hand the whole grid to the browser, which draws only what changed -----
    void present()
    {
        for (int i = 0; i < W * H; i++)
        {
            const Cell& c = cur[i];
            webBuf[i * 3] = (uint32_t)c.cp;
            webBuf[i * 3 + 1] = ((uint32_t)clampi(c.fg.r, 0, 255) << 16) | ((uint32_t)clampi(c.fg.g, 0, 255) << 8) | (uint32_t)clampi(c.fg.b, 0, 255);
            webBuf[i * 3 + 2] = ((uint32_t)clampi(c.bg.r, 0, 255) << 16) | ((uint32_t)clampi(c.bg.g, 0, 255) << 8) | (uint32_t)clampi(c.bg.b, 0, 255);
        }
        prev = cur;
        first = false;
    }
#else
    // ----- output: only the cells that changed since the last frame -----
    void flush(std::wstring& o)
    {
        if (o.empty()) return;
        DWORD n = 0;
        WriteConsoleW(out, o.data(), (DWORD)o.size(), &n, NULL);
        o.clear();
    }
    void present()
    {
        std::wstring o;
        o.reserve(1 << 15);
        Col lf(-1, -1, -1), lb(-1, -1, -1);
        int lx = -5, ly = -5;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
            {
                Cell& c = cur[y * W + x];
                if (!first && sameCell(c, prev[y * W + x])) continue;
                if (y != ly || x != lx)
                {
                    o += L"\x1b["; numw(o, y + oy + 1); o += L';'; numw(o, x + ox + 1); o += L'H';
                }
                if (c.bg != lb) { colw(o, false, c.bg); lb = c.bg; }
                if (c.cp != U' ' && c.fg != lf) { colw(o, true, c.fg); lf = c.fg; }
                o += (wchar_t)c.cp;
                lx = x + 1; ly = y;
                if (o.size() > 12000) flush(o);
            }
        prev = cur;
        first = false;
        o += L"\x1b[0m";
        flush(o);
    }
#endif
};

// ---------------------------------------------------------------------------
//  5x5 pixel font (A-Z, 0-9 and a few symbols) for big animated text
// ---------------------------------------------------------------------------
struct GlyphDef { char c; const char* bits; };
static const GlyphDef FONT[] = {
    { 'A', "0111010001111111000110001" }, { 'B', "1111010001111101000111110" }, { 'C', "0111110000100001000001111" },
    { 'D', "1111010001100011000111110" }, { 'E', "1111110000111101000011111" }, { 'F', "1111110000111101000010000" },
    { 'G', "0111110000100111000101111" }, { 'H', "1000110001111111000110001" }, { 'I', "1111100100001000010011111" },
    { 'J', "0011100001000011000101110" }, { 'K', "1000110010111001001010001" }, { 'L', "1000010000100001000011111" },
    { 'M', "1000111011101011000110001" }, { 'N', "1000111001101011001110001" }, { 'O', "0111010001100011000101110" },
    { 'P', "1111010001111101000010000" }, { 'Q', "0111010001101011001001101" }, { 'R', "1111010001111101001010001" },
    { 'S', "0111110000011100000111110" }, { 'T', "1111100100001000010000100" }, { 'U', "1000110001100011000101110" },
    { 'V', "1000110001100010101000100" }, { 'W', "1000110001101011101110001" }, { 'X', "1000101010001000101010001" },
    { 'Y', "1000101010001000010000100" }, { 'Z', "1111100010001000100011111" },
    { '0', "0111010011101011100101110" }, { '1', "0010001100001000010001110" }, { '2', "0111010001001100100011111" },
    { '3', "1111000001011100000111110" }, { '4', "1001010010111110001000010" }, { '5', "1111110000111100000111110" },
    { '6', "0111010000111101000101110" }, { '7', "1111100001000100010000100" }, { '8', "0111010001011101000101110" },
    { '9', "0111010001011110000101110" },
    { '!', "0010000100001000000000100" }, { '-', "0000000000111110000000000" }, { ':', "0000000100000000010000000" },
    { '.', "0000000000000000000000100" }, { '?', "0111000001001100000000100" }, { '+', "0010000100111110010000100" },
    { '/', "0000100010001000100010000" }
};
static const char* glyphBits(char ch)
{
    ch = (char)toupper((unsigned char)ch);
    for (size_t i = 0; i < sizeof(FONT) / sizeof(FONT[0]); i++) if (FONT[i].c == ch) return FONT[i].bits;
    return nullptr;
}
int bigWidth(const string& s, int sx) { return s.empty() ? 0 : (int)s.size() * 6 * sx - sx; }

// draws text in the pixel font. color(px, py, charIndex) picks each pixel's color.
typedef function<Col(int, int, int)> PixColor;
void bigText(Canvas& c, int x, int py, const string& s, int sx, int sy, const PixColor& col)
{
    int cx = x;
    for (size_t i = 0; i < s.size(); i++)
    {
        const char* g = glyphBits(s[i]);
        if (g)
            for (int r = 0; r < 5; r++) for (int q = 0; q < 5; q++)
                if (g[r * 5 + q] == '1')
                    for (int a = 0; a < sx; a++) for (int b = 0; b < sy; b++)
                    {
                        int px = cx + q * sx + a, pyy = py + r * sy + b;
                        c.setPx(px, pyy, col(px, pyy, (int)i));
                    }
        cx += 6 * sx;
    }
}
void bigTextC(Canvas& c, int py, const string& s, int sx, int sy, const PixColor& col)
{
    bigText(c, (c.W - bigWidth(s, sx)) / 2, py, s, sx, sy, col);
}
// big text with a drop shadow and a rainbow that slides over time
void bigRainbowC(Canvas& c, int py, const string& s, int sx, int sy, float t)
{
    int x = (c.W - bigWidth(s, sx)) / 2;
    bigText(c, x + 1, py + 1, s, sx, sy, [](int, int, int) { return Col(20, 10, 40); });
    bigText(c, x, py, s, sx, sy, [t](int px, int pyy, int) { return rainbow(t + px * 5.0f + pyy * 9.0f); });
}

// ---------------------------------------------------------------------------
//  particles (burst, confetti, fireworks). Coordinates are canvas pixels.
// ---------------------------------------------------------------------------
struct Particle { float x, y, vx, vy, life, maxLife, grav; Col c; };
struct Fx
{
    vector<Particle> ps;
    void burst(float x, float y, int n, Col c, float speed, float life = 0.8f, float grav = 50)
    {
        for (int i = 0; i < n; i++)
        {
            float a = rndf(0, 2 * PI), s = rndf(0.25f, 1.0f) * speed;
            Particle p = { x, y, std::cos(a) * s, std::sin(a) * s * 0.7f, 0, life * rndf(0.6f, 1.2f), grav, c };
            ps.push_back(p);
        }
    }
    void rainbowBurst(float x, float y, int n, float speed)
    {
        for (int i = 0; i < n; i++)
        {
            float a = rndf(0, 2 * PI), s = rndf(0.3f, 1.0f) * speed;
            Particle p = { x, y, std::cos(a) * s, std::sin(a) * s * 0.7f, 0, rndf(0.7f, 1.4f), 40, rainbow(rndf(0, 360)) };
            ps.push_back(p);
        }
    }
    void confetti(float w, int n)
    {
        for (int i = 0; i < n; i++)
        {
            Particle p = { rndf(0, w), rndf(-30, 0), rndf(-8, 8), rndf(8, 26), 0, rndf(2.5f, 4.5f), 14, rainbow(rndf(0, 360)) };
            ps.push_back(p);
        }
    }
    void update(float dt)
    {
        for (size_t i = 0; i < ps.size(); i++)
        {
            Particle& p = ps[i];
            p.life += dt; p.vy += p.grav * dt; p.x += p.vx * dt; p.y += p.vy * dt;
            p.vx *= (1 - 0.6f * dt);
        }
        ps.erase(std::remove_if(ps.begin(), ps.end(), [](const Particle& p) { return p.life >= p.maxLife; }), ps.end());
    }
    void draw(Canvas& c)
    {
        for (size_t i = 0; i < ps.size(); i++)
        {
            const Particle& p = ps[i];
            float a = 1 - p.life / p.maxLife;
            c.blendPx((int)p.x, (int)p.y, p.c, clampf(a * 1.4f, 0, 1));
        }
    }
};
Fx fx;

#define INTRO_SUB "S I X   G A M E S   .   O N E   C O N S O L E"

// ---------------------------------------------------------------------------
//  input: keyboard events, real held-key state, and the mouse
// ---------------------------------------------------------------------------
static const int K_UP = 1000, K_DOWN = 1001, K_LEFT = 1002, K_RIGHT = 1003;
static const int K_ENTER = 13, K_ESC = 27, K_BACK = 8, K_TAB = 9, K_SPACE = 32;

#ifdef __EMSCRIPTEN__
// events from the browser (filled by the exported web_* functions, drained by Input::pump)
struct WebEvent { int type, a, b, c; };   // type 0 key (vk, char, down)  1 mouse (x, y, buttons)  2 focus lost
static std::deque<WebEvent> gWebEvents;
#endif

struct Input
{
#ifndef __EMSCRIPTEN__
    HANDLE hin = NULL;
    DWORD oldMode = 0;
#endif
    std::deque<int> keys;
    bool held[256];
    int mx = -1, my = -1;              // mouse, in canvas cells
    bool lclick = false, rclick = false, lheld = false, rheld = false;
    int offX = 0, offY = 0;            // window offset of the canvas (set by App)

    Input() { for (int i = 0; i < 256; i++) held[i] = false; }
#ifdef __EMSCRIPTEN__
    void init() {}
    void restore() {}
#else
    void init()
    {
        hin = GetStdHandle(STD_INPUT_HANDLE);
        GetConsoleMode(hin, &oldMode);
        SetConsoleMode(hin, ENABLE_EXTENDED_FLAGS | ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT | ENABLE_PROCESSED_INPUT);
    }
    void restore() { if (hin) SetConsoleMode(hin, oldMode); }
#endif

    // one key event (same rules for the console and the browser)
    void onKey(int vk, int ch, bool isDown)
    {
        if (vk >= 0 && vk < 256) held[vk] = isDown;
        if (!isDown) return;
        if (vk == VK_UP) keys.push_back(K_UP);
        else if (vk == VK_DOWN) keys.push_back(K_DOWN);
        else if (vk == VK_LEFT) keys.push_back(K_LEFT);
        else if (vk == VK_RIGHT) keys.push_back(K_RIGHT);
        else if (ch == K_ENTER || ch == K_ESC || ch == K_BACK || ch == K_TAB || ch >= 32) keys.push_back(ch);
    }
    void onMouse(int x, int y, bool l, bool rr)
    {
        mx = x - offX;
        my = y - offY;
        if (l && !lheld) lclick = true;
        if (rr && !rheld) rclick = true;
        lheld = l; rheld = rr;
    }
    void onFocusLost()
    {
        for (int q = 0; q < 256; q++) held[q] = false;
        lheld = rheld = false;
    }
    void pump()
    {
        lclick = rclick = false;
#ifdef __EMSCRIPTEN__
        while (!gWebEvents.empty())
        {
            WebEvent e = gWebEvents.front();
            gWebEvents.pop_front();
            if (e.type == 0) onKey(e.a, e.b, e.c != 0);
            else if (e.type == 1) onMouse(e.a, e.b, (e.c & 1) != 0, (e.c & 2) != 0);
            else onFocusLost();
        }
#else
        DWORD n = 0;
        GetNumberOfConsoleInputEvents(hin, &n);
        while (n > 0)
        {
            INPUT_RECORD r[64];
            DWORD got = 0;
            ReadConsoleInputW(hin, r, n < 64 ? n : 64, &got);
            if (got == 0) break;
            n -= got;
            for (DWORD i = 0; i < got; i++)
            {
                if (r[i].EventType == KEY_EVENT)
                {
                    const KEY_EVENT_RECORD& k = r[i].Event.KeyEvent;
                    onKey((int)k.wVirtualKeyCode, (int)k.uChar.UnicodeChar, k.bKeyDown != 0);
                }
                else if (r[i].EventType == MOUSE_EVENT)
                {
                    const MOUSE_EVENT_RECORD& m = r[i].Event.MouseEvent;
                    onMouse(m.dwMousePosition.X, m.dwMousePosition.Y,
                        (m.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) != 0, (m.dwButtonState & RIGHTMOST_BUTTON_PRESSED) != 0);
                }
                else if (r[i].EventType == FOCUS_EVENT && !r[i].Event.FocusEvent.bSetFocus)
                    onFocusLost();
            }
        }
#endif
    }
    bool pop(int& k)
    {
        if (keys.empty()) return false;
        k = keys.front(); keys.pop_front();
        return true;
    }
    void clear() { keys.clear(); lclick = rclick = false; }
    bool over(int x, int y, int w, int h) const { return mx >= x && mx < x + w && my >= y && my < y + h; }
    bool down(int vk) const { return held[vk & 255]; }
};
Input in;

// a small single-line text box model
struct TextField
{
    string s;
    size_t maxLen = 14;
    bool digitsOnly = false;
    int feed(int k)      // 1 = enter, 2 = escape
    {
        if (k == K_ENTER) return 1;
        if (k == K_ESC) return 2;
        if (k == K_BACK) { if (!s.empty()) s.pop_back(); return 0; }
        if (k >= 32 && k < 127 && s.size() < maxLen)
        {
            if (digitsOnly && !(k >= '0' && k <= '9')) return 0;
            s += (char)k;
            sndTick();
        }
        return 0;
    }
};

// ---------------------------------------------------------------------------
//  high scores: one record per game AND per difficulty.
//  Saved in %APPDATA%\\Arcadian\\highscores.txt so it does not matter which folder
//  the program is started from (the old version saved next to wherever the
//  current directory happened to be, which changes between Visual Studio and a
//  double-click on the .exe - that is why your record seemed to vanish).
// ---------------------------------------------------------------------------
static const int NUM_GAMES = 6;
string gameNames[NUM_GAMES] = { "Breakout", "Connect Four", "Guess the Flag", "Guess the Number", "Hangman", "Minesweeper" };
string gameTags[NUM_GAMES] = {
    "Smash bricks, chain combos, catch power-ups",
    "Drop discs, connect four - or beat the CPU",
    "Pixelated flags sharpen up as you think",
    "Hot or cold: crack the secret number",
    "Guess the word before the figure is done",
    "Clear the field. Mouse or keyboard."
};
const vector<string>& diffsOf(int g)
{
    static vector<vector<string>> d = {
        { "Easy", "Normal", "Hard" },
        { "Two Players", "CPU Easy", "CPU Normal", "CPU Hard" },
        { "Easy", "Medium", "Hard" },
        { "Easy", "Medium", "Hard" },
        { "Easy", "Medium", "Hard" },
        { "Easy", "Medium", "Hard" }
    };
    return d[g];
}
string scoreKey(int g, int d) { return gameNames[g] + " [" + diffsOf(g)[d] + "]"; }

struct ScoreEntry { string key; int best; string holder; };
vector<ScoreEntry> gScores;
string gSavePath;
bool gSaveFailed = false;

int findScore(const string& key)
{
    for (size_t i = 0; i < gScores.size(); i++) if (gScores[i].key == key) return (int)i;
    return -1;
}
int bestOf(int g, int d) { int i = findScore(scoreKey(g, d)); return i < 0 ? 0 : gScores[i].best; }
string holderOf(int g, int d) { int i = findScore(scoreKey(g, d)); return i < 0 ? "-" : gScores[i].holder; }
// best score of a game across all of its difficulties (used by the menu)
int bestAny(int g, int& diffOut)
{
    int best = 0; diffOut = 0;
    for (size_t d = 0; d < diffsOf(g).size(); d++) if (bestOf(g, (int)d) > best) { best = bestOf(g, (int)d); diffOut = (int)d; }
    return best;
}

#ifndef __EMSCRIPTEN__
static string exeDir()
{
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, buf, MAX_PATH);
    string p(buf, n);
    size_t k = p.find_last_of("\\/");
    return k == string::npos ? string(".") : p.substr(0, k);
}
static string scoreDir()
{
    char buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("APPDATA", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
    {
        string dir = string(buf) + "\\Arcadian";
        CreateDirectoryA(dir.c_str(), NULL);
        DWORD attr = GetFileAttributesA(dir.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) return dir;
    }
    return exeDir();
}
#endif
void saveScores()
{
#ifdef __EMSCRIPTEN__
    // the browser keeps the records in localStorage
    std::ostringstream o;
    for (size_t i = 0; i < gScores.size(); i++) o << gScores[i].key << ": " << gScores[i].best << " " << gScores[i].holder << "\n\n";
    string data = o.str();
    gSaveFailed = EM_ASM_INT({ try { window.localStorage.setItem("arcadian.scores", UTF8ToString($0)); return 0; } catch (e) { return 1; } }, data.c_str()) != 0;
#else
    string tmp = gSavePath + ".tmp";
    {
        std::ofstream f(tmp.c_str(), std::ios::trunc);
        for (size_t i = 0; i < gScores.size(); i++) f << gScores[i].key << ": " << gScores[i].best << " " << gScores[i].holder << "\n\n";
        f.flush();
        gSaveFailed = !f.good();
    }
    if (!gSaveFailed && !MoveFileExA(tmp.c_str(), gSavePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) gSaveFailed = true;
#endif
}
static void applyScore(const string& key, int best, const string& holder)
{
    int i = findScore(key);
    if (i >= 0 && best > gScores[i].best) { gScores[i].best = best; gScores[i].holder = holder; }
}
static void readScoreStream(std::istream& f)
{
    string line;
    while (std::getline(f, line))
    {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        size_t p = line.find(": ");
        if (p == string::npos) continue;
        string key = line.substr(0, p), rest = line.substr(p + 2);
        size_t sp = rest.find(' ');
        if (sp == string::npos) continue;
        int best = atoi(rest.substr(0, sp).c_str());
        string holder = rest.substr(sp + 1);
        if (findScore(key) < 0)
        {
            // records from the old single-difficulty version go to the matching default difficulty
            static const char* legacy[6][2] = { { "Breakout", "Normal" }, { "Connect Four", "Two Players" }, { "Guess the Flag", "Medium" }, { "Guess the Number", "Medium" }, { "Hangman", "Medium" }, { "Minesweeper", "Medium" } };
            for (int i = 0; i < 6; i++) if (key == legacy[i][0]) key = string(legacy[i][0]) + " [" + legacy[i][1] + "]";
        }
        applyScore(key, best, holder);
    }
}
#ifndef __EMSCRIPTEN__
static void readScoreFile(const string& path)
{
    std::ifstream f(path.c_str());
    readScoreStream(f);
}
#endif
void loadScores()
{
    gScores.clear();
    for (int g = 0; g < NUM_GAMES; g++)
        for (size_t d = 0; d < diffsOf(g).size(); d++) { ScoreEntry e = { scoreKey(g, (int)d), 0, "-" }; gScores.push_back(e); }
#ifdef __EMSCRIPTEN__
    gSavePath = "this browser (local storage)";
    char* stored = (char*)EM_ASM_INT({
        var v = "";
        try { v = window.localStorage.getItem("arcadian.scores") || ""; } catch (e) { v = ""; }
        var n = lengthBytesUTF8(v) + 1; var p = _malloc(n);
        stringToUTF8(v, p, n);
        return p;
    });
    if (stored) { std::istringstream is(stored); readScoreStream(is); free(stored); }
#else
    gSavePath = scoreDir() + "\\highscores.txt";
    readScoreFile(gSavePath);
    readScoreFile("highscores.txt");                 // old files from the previous versions
    readScoreFile(exeDir() + "\\highscores.txt");
#endif
    saveScores();
}
// returns true if this is a new record
bool submitScore(int g, int d, int score, const string& name)
{
    int i = findScore(scoreKey(g, d));
    if (i < 0 || score <= gScores[i].best) return false;
    gScores[i].best = score; gScores[i].holder = name;
    saveScores();
    return true;
}

// ---------------------------------------------------------------------------
//  shared backdrop: gradient + twinkling stars (+ optional retro grid)
// ---------------------------------------------------------------------------
struct Star { float x, y, sp, ph; };
vector<Star> gStars;
void initStars(int W, int PH)
{
    for (int i = 0; i < 120; i++) { Star s = { rndf(0, (float)W), rndf(0, (float)PH), rndf(1, 12), rndf(0, 6.28f) }; gStars.push_back(s); }
}
void drawBackdrop(Canvas& c, bool grid)
{
    const Theme& t = TH();
    c.gradient(t.top, t.bot);
    Col starCol = t.light ? Col(255, 255, 255) : Col(255, 245, 255);
    for (size_t i = 0; i < gStars.size(); i++)
    {
        const Star& s = gStars[i];
        float x = std::fmod(s.x + gTime * s.sp * 0.4f, (float)c.W);
        float tw = 0.5f + 0.5f * std::sin(gTime * 2.0f + s.ph);
        c.blendPx((int)x, (int)s.y, starCol, (t.light ? 0.9f : 0.2f + 0.7f * tw) * (0.35f + s.sp / 18.0f));
    }
    if (grid)
    {
        int PH = c.PH(), hz = (int)(PH * 0.66f);
        Col gc = t.light ? t.a1 : t.a3;
        for (int k = 0; k < 12; k++)
        {
            float u = std::fmod(k + gTime * 0.7f, 12.0f) / 12.0f;
            int y = hz + (int)((PH - hz) * u * u);
            for (int x = 0; x < c.W; x++) c.blendPx(x, y, gc, 0.15f + 0.55f * u);
        }
        for (int py = hz + 1; py < PH; py++)
        {
            float u = (float)(py - hz) / (PH - hz);
            for (int i = -16; i <= 16; i++) c.blendPx((int)(c.W / 2.0f + i * (c.W / 10.0f) * u), py, gc, 0.12f + 0.5f * u);
        }
    }
}

// ---------------------------------------------------------------------------
//  small UI helpers
// ---------------------------------------------------------------------------
// keycap + label, e.g.  [ESC] menu . returns the x after it
int chip(Canvas& c, int x, int y, const string& key, const string& label)
{
    const Theme& t = TH();
    c.text(x, y, " " + key + " ", t.text, t.panel2);
    x += (int)key.size() + 2;
    c.text(x + 1, y, label, t.dim);
    return x + 1 + (int)label.size() + 2;
}
void hintRow(Canvas& c, int y, const vector<std::pair<string, string>>& items)
{
    int total = 0;
    for (size_t i = 0; i < items.size(); i++) total += (int)items[i].first.size() + 2 + 1 + (int)items[i].second.size() + 2;
    int x = (c.W - total) / 2;
    for (size_t i = 0; i < items.size(); i++) x = chip(c, x, y, items[i].first, items[i].second);
}
// title strip shared by every game
void gameHeader(Canvas& c, const string& title)
{
    const Theme& t = TH();
    string spaced;
    for (size_t i = 0; i < title.size(); i++) { spaced += (char)toupper((unsigned char)title[i]); if (i + 1 < title.size()) spaced += ' '; }
    c.rainbowC(0, spaced, gTime * 60);
    (void)t;
}
// text input box with a blinking caret
void drawField(Canvas& c, int x, int y, int w, const string& label, const TextField& f)
{
    const Theme& t = TH();
    c.fillRect(x, y, w, 3, t.panel2);
    Col b1 = t.a1, b2 = t.a3;
    for (int i = 0; i < w; i++) { Col col = mix(b1, b2, (float)i / w); c.put(x + i, y, U'\u2500', col, t.panel2); c.put(x + i, y + 2, U'\u2500', col, t.panel2); }
    c.put(x, y + 1, U'\u2502', b1, t.panel2); c.put(x + w - 1, y + 1, U'\u2502', b2, t.panel2);
    c.put(x, y, U'\u256D', b1, t.panel2); c.put(x + w - 1, y, U'\u256E', b2, t.panel2);
    c.put(x, y + 2, U'\u2570', b1, t.panel2); c.put(x + w - 1, y + 2, U'\u256F', b2, t.panel2);
    c.text(x + 2, y + 1, label, t.dim, t.panel2);
    int tx = x + 3 + (int)label.size();
    c.text(tx, y + 1, f.s, t.text, t.panel2);
    if (std::fmod(gTime, 1.0f) < 0.6f) c.put(tx + (int)f.s.size(), y + 1, U'\u2588', t.a1, t.panel2);
}

// ---------------------------------------------------------------------------
//  scenes and the app loop (scene stack + animated shutter transition)
// ---------------------------------------------------------------------------
class Scene
{
public:
    virtual ~Scene() {}
    virtual void update(float dt) = 0;
    virtual void draw(Canvas& c) = 0;
};
void goPush(unique_ptr<Scene> s);
void goPop();
void goReplace(unique_ptr<Scene> s);
void goHome();   // back to the first scene (the menu)

static const int CANVAS_W = 112, CANVAS_H = 36;

class App
{
public:
    Canvas cv;
    vector<unique_ptr<Scene>> stack;
    enum Op { NONE, PUSH, POP, REPLACE, HOME };
    Op pend = NONE;
    unique_ptr<Scene> pendScene;
    int phase = 0;          // 0 idle, 1 shutters closing, 2 shutters opening
    float tt = 0;
    bool running = true, tooSmall = false, needClear = true;
    int lastW = 0, lastH = 0;
#ifdef __EMSCRIPTEN__
    App() : cv(CANVAS_W, CANVAS_H) {}
    void init()
    {
        in.init();
        initStars(CANVAS_W, CANVAS_H * 2);
        loadScores();
    }
    void shutdown() { saveScores(); }
    bool syncSize()        // the browser canvas is always exactly the size of the arcade
    {
        cv.ox = 0; cv.oy = 0; in.offX = 0; in.offY = 0;
        if (needClear) { cv.first = true; needClear = false; }
        return true;
    }
#else
    HANDLE hOut;

    App() : cv(CANVAS_W, CANVAS_H) { hOut = GetStdHandle(STD_OUTPUT_HANDLE); }

    void write(const std::wstring& s) { DWORD n; WriteConsoleW(hOut, s.data(), (DWORD)s.size(), &n, NULL); }
    void init()
    {
        DWORD mode = 0;
        GetConsoleMode(hOut, &mode);
        SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | ENABLE_PROCESSED_OUTPUT);
        SetConsoleTitleA("Arcadian");
        system("mode con cols=120 lines=40");
        write(L"\x1b[?1049h\x1b[?25l");
        in.init();
        initStars(CANVAS_W, CANVAS_H * 2);
        loadScores();
    }
    void shutdown()
    {
        saveScores();
        in.restore();
        write(L"\x1b[0m\x1b[?25h\x1b[?1049l");
    }
    void clearWindow()
    {
        Col m = mix(TH().top, TH().bot, 0.5f);
        std::wstring o;
        colw(o, false, m);
        o += L"\x1b[2J";
        write(o);
    }
    bool syncSize()
    {
        CONSOLE_SCREEN_BUFFER_INFO i;
        GetConsoleScreenBufferInfo(hOut, &i);
        int ww = i.srWindow.Right - i.srWindow.Left + 1, wh = i.srWindow.Bottom - i.srWindow.Top + 1;
        if (ww < cv.W || wh < cv.H)
        {
            std::wstring m = L"\x1b[0m\x1b[2J\x1b[1;1HPlease enlarge this window to at least " + std::to_wstring(cv.W) + L" x " + std::to_wstring(cv.H) +
                L" characters  (now " + std::to_wstring(ww) + L" x " + std::to_wstring(wh) + L")";
            write(m);
            tooSmall = true;
            return false;
        }
        int nox = (ww - cv.W) / 2, noy = (wh - cv.H) / 2;
        if (tooSmall || needClear || nox != cv.ox || noy != cv.oy || ww != lastW || wh != lastH)
        {
            cv.ox = nox; cv.oy = noy; cv.first = true; lastW = ww; lastH = wh;
            clearWindow();
            tooSmall = false; needClear = false;
        }
        in.offX = cv.ox + i.srWindow.Left;
        in.offY = cv.oy + i.srWindow.Top;
        return true;
    }
#endif
    void applyPending()
    {
        if (pend == PUSH) stack.push_back(std::move(pendScene));
        else if (pend == POP) { if (!stack.empty()) stack.pop_back(); }
        else if (pend == REPLACE) { if (!stack.empty()) stack.pop_back(); stack.push_back(std::move(pendScene)); }
        else if (pend == HOME) { while (stack.size() > 1) stack.pop_back(); }
        pend = NONE;
        if (stack.empty()) running = false;
        in.clear();
    }
    void drawShutters(Canvas& c, float cover)
    {
        for (int x = 0; x < c.W; x++)
        {
            float delay = (float)((x * 7) % 16) / 16.0f * 0.5f;
            float local = easeInOut(clampf((cover - delay) / 0.5f, 0, 1));
            int h = (int)(local * (c.H + 1));
            bool fromTop = ((x / 4) % 2) == 0;
            for (int k = 0; k < h; k++)
            {
                int y = fromTop ? k : c.H - 1 - k;
                Col col = rainbow(gTime * 80 + x * 4.0f + y * 3.0f);
                if (k == h - 1) col = Col(255, 255, 255);
                if (c.inside(x, y)) { Cell& cell = c.at(x, y); cell.cp = U' '; cell.bg = col; }
            }
        }
    }
    // one frame of the arcade: update the current scene, animate, draw, present
    void tick(float dt)
    {
        if (phase == 0)
        {
            if (!stack.empty()) stack.back()->update(dt);
            if (pend != NONE) { phase = 1; tt = 0; }
        }
        else
        {
            tt += dt / 0.32f;
            if (phase == 1 && tt >= 1) { applyPending(); phase = 2; tt = 0; }
            else if (phase == 2 && tt >= 1) phase = 0;
        }
        fx.update(dt);
        if (!stack.empty()) stack.back()->draw(cv);
        fx.draw(cv);
        if (phase == 1) drawShutters(cv, tt);
        else if (phase == 2) drawShutters(cv, 1 - tt);
        cv.present();
    }
#ifndef __EMSCRIPTEN__
    void run()
    {
        auto last = std::chrono::steady_clock::now();
        while (running)
        {
            auto frameStart = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(frameStart - last).count();
            last = frameStart;
            if (dt > 0.05f) dt = 0.05f;
            gTime += dt;
            in.pump();
            if (!syncSize()) { Sleep(100); continue; }
            tick(dt);
            auto el = std::chrono::duration<float>(std::chrono::steady_clock::now() - frameStart).count();
            int ms = (int)((1.0f / 60 - el) * 1000);
            Sleep(ms > 1 ? ms : 1);
        }
    }
#endif
};
App* gApp = nullptr;

void goPush(unique_ptr<Scene> s) { gApp->pend = App::PUSH; gApp->pendScene = std::move(s); }
void goPop() { gApp->pend = App::POP; }
void goReplace(unique_ptr<Scene> s) { gApp->pend = App::REPLACE; gApp->pendScene = std::move(s); }
void goHome() { gApp->pend = App::HOME; }

#ifndef __EMSCRIPTEN__
static BOOL WINAPI onCtrl(DWORD)
{
    DWORD n;
    const wchar_t* s = L"\x1b[0m\x1b[?25h\x1b[?1049l";
    WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)wcslen(s), &n, NULL);
    return FALSE;
}
#endif

// ===========================================================================
//  COMMON SCREENS: intro, menu, name entry, choice, results, hall of fame
// ===========================================================================
string gLastName = "";
void startGame(int idx, const string& name);   // defined after the games

// ---------------------------------------------------------------------------
//  intro: letters drop in, then the menu takes over
// ---------------------------------------------------------------------------
class IntroScene : public Scene
{
    float t = 0;
    bool landed[8];
public:
    IntroScene() { for (int i = 0; i < 8; i++) landed[i] = false; }
    void update(float dt) override;
    void draw(Canvas& c) override;
};

// ---------------------------------------------------------------------------
//  menu
// ---------------------------------------------------------------------------
class MenuScene : public Scene
{
    int sel = 0;
    float selY = 0;
    int entryCount() const { return 8; }
    void activate(int i);
public:
    void update(float dt) override
    {
        selY += (sel - selY) * clampf(dt * 14, 0, 1);
        int k;
        while (in.pop(k))
        {
            if (k == K_UP) { sel = (sel + 7) % 8; sndTick(); }
            else if (k == K_DOWN) { sel = (sel + 1) % 8; sndTick(); }
            else if (k == K_ENTER || k == K_SPACE) { activate(sel); return; }
            else if (k >= '1' && k <= '6') { sel = k - '1'; activate(sel); return; }
            else if (k == 'l' || k == 'L') { sel = 6; activate(6); return; }
            else if (k == 't' || k == 'T') { gTheme = (gTheme + 1) % 3; gApp->needClear = true; sndSelect(); }
            else if (k == 'm' || k == 'M') { gMute = !gMute; }
            else if (k == K_ESC || k == 'q' || k == 'Q') { activate(7); return; }
        }
        for (int i = 0; i < 8; i++)
        {
            if (in.over(14, 11 + i * 2, 84, 2))
            {
                if (sel != i) { sel = i; sndTick(); }
                if (in.lclick) { activate(i); return; }
            }
        }
    }
    void draw(Canvas& c) override
    {
        const Theme& t = TH();
        drawBackdrop(c, true);
        // title: each letter bobs on its own sine wave
        const string title = "ARCADIAN";
        for (int i = 0; i < 8; i++)
        {
            int off = (int)(std::sin(gTime * 2.6f + i * 0.7f) * 1.6f);
            int x = 8 + i * 12;
            string ch(1, title[i]);
            bigText(c, x + 1, 5 + off + 1, ch, 2, 2, [](int, int, int) { return Col(25, 10, 45); });
            bigText(c, x, 5 + off, ch, 2, 2, [&](int px, int py, int) { return rainbow(gTime * 70 + px * 4.0f + py * 7.0f); });
        }
        c.rainbowC(1, "C O N S O L E   E D I T I O N", gTime * 90);
        c.textC(8, "~  six games  .  one console  ~", t.dim);

        c.panel(14, 9 + 1, 84, 20, t.panel, t.a1, t.a3);
        // sliding highlight bar
        int hy = 11 + (int)(selY * 2 + 0.5f);
        for (int x = 15; x < 97; x++)
        {
            Col col = mix(t.a1, t.a3, (float)(x - 15) / 82.0f);
            col = mix(t.panel, col, 0.38f + 0.12f * std::sin(gTime * 4 + x * 0.1f));
            c.fillRect(x, hy, 1, 2, col);
        }
        c.put(15, hy, U'\u258C', t.a1, mix(t.panel, t.a1, 0.4f));
        for (int i = 0; i < 8; i++)
        {
            int y = 11 + i * 2;
            bool on = (i == sel);
            Col txt = on ? (t.light ? Col(40, 20, 80) : Col(255, 255, 255)) : t.text;
            Col dim = on ? txt : t.dim;
            string num = i < 6 ? to_string(i + 1) : (i == 6 ? "L" : "Q");
            c.text(19, y, " " + num + " ", on ? t.panel : t.text, on ? t.a1 : t.panel2);
            string name = i < 6 ? gameNames[i] : (i == 6 ? "Hall of Fame" : "Quit");
            c.text(25, y, name, txt);
            if (i < 6)
            {
                int bd = 0, bv = bestAny(i, bd);
                c.text(52, y, "BEST", dim);
                c.text(57, y, to_string(bv), on ? txt : t.a1);
                if (bv > 0) c.text(66, y, holderOf(i, bd) + " (" + diffsOf(i)[bd] + ")", dim);
            }
            if (on) c.text(21 - 3 + 1, y, ">", txt);
        }
        string tag = sel < 6 ? gameTags[sel] : (sel == 6 ? "Every record, in one place" : "See you next time");
        c.textC(31, tag, t.text);
        hintRow(c, 33, { { "UP/DOWN", "move" }, { "ENTER", "play" }, { "1-6", "launch" }, { "L", "scores" }, { "T", string("theme: ") + t.name }, { "M", gMute ? "unmute" : "mute" }, { "ESC", "quit" } });
        // scrolling marquee
        string m = "   BREAKOUT  *  CONNECT FOUR  *  GUESS THE FLAG  *  GUESS THE NUMBER  *  HANGMAN  *  MINESWEEPER  *  ";
        for (int i = 0; i < c.W; i++)
        {
            int idx = ((int)(gTime * 10) + i) % (int)m.size();
            c.put(i, 35, (char32_t)(unsigned char)m[idx], mix(t.dim, rainbow(gTime * 50 + i * 4.0f), 0.55f));
        }
    }
};

void IntroScene::draw(Canvas& c)
{
    const Theme& th = TH();
    drawBackdrop(c, false);
    const string title = "ARCADIAN";
    for (int i = 0; i < 8; i++)
    {
        float p = (t - 0.25f - i * 0.2f) / 0.5f;
        if (p <= 0) continue;
        float y = lerpf(-14.0f, 0.0f, easeOutBack(p));
        int x = 8 + i * 12;
        string ch(1, title[i]);
        bigText(c, x + 1, (int)(12 + y) + 1, ch, 2, 2, [](int, int, int) { return Col(25, 10, 45); });
        bigText(c, x, (int)(12 + y), ch, 2, 2, [&](int px, int py, int) { return rainbow(gTime * 70 + px * 4.0f + py * 7.0f); });
    }
    if (t > 1.5f) c.rainbowC(24, INTRO_SUB, gTime * 90);
    float prog = clampf(t / 3.0f, 0, 1);
    int bw = 50, bx = (c.W - bw) / 2;
    for (int i = 0; i < bw; i++)
    {
        bool on = i < (int)(prog * bw);
        c.put(bx + i, 28, on ? U'\u2501' : U'\u2500', on ? rainbow(i * 7 + gTime * 100) : th.dim);
    }
    c.textC(30, std::fmod(gTime, 1.0f) < 0.6f ? "press any key" : "", th.dim);
}

// ---------------------------------------------------------------------------
//  name entry
// ---------------------------------------------------------------------------
class NameEntryScene : public Scene
{
    string title;
    TextField tf;
    function<void(const string&)> done;
    float t = 0;
public:
    NameEntryScene(const string& ttl, function<void(const string&)> cb) : title(ttl), done(cb) { tf.s = gLastName; }
    void update(float dt) override
    {
        t += dt;
        int k;
        while (in.pop(k))
        {
            int r = tf.feed(k);
            if (r == 1 && !tf.s.empty())
            {
                gLastName = tf.s;
                sndSelect();
                fx.rainbowBurst(56, 36, 30, 40);
                done(tf.s);
                return;
            }
            if (r == 2) { goPop(); return; }
        }
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        float p = easeOutBack(clampf(t / 0.45f, 0, 1));
        int y = 10 + (int)((1 - p) * 12);
        c.panel(26, y, 60, 14, th.panel, th.a1, th.a3);
        string spaced;
        for (size_t i = 0; i < title.size(); i++) { spaced += (char)toupper((unsigned char)title[i]); if (i + 1 < title.size()) spaced += ' '; }
        c.rainbowC(y + 2, spaced, gTime * 80);
        c.textC(y + 4, "Who is playing?", th.dim);
        drawField(c, 36, y + 6, 40, "Name: ", tf);
        c.textC(y + 10, "type your name, then press ENTER", th.dim);
        hintRow(c, 31, { { "ENTER", "start" }, { "ESC", "back" } });
    }
};

// ---------------------------------------------------------------------------
//  generic "pick one of these" screen (modes, difficulties, levels)
// ---------------------------------------------------------------------------
class ChoiceScene : public Scene
{
    string title, sub;
    vector<string> opts;
    function<void(int)> pick;
    int sel = 0;
    float t = 0;
public:
    ChoiceScene(const string& ttl, const string& s, const vector<string>& o, function<void(int)> cb) : title(ttl), sub(s), opts(o), pick(cb) {}
    void update(float dt) override
    {
        t += dt;
        int n = (int)opts.size(), k;
        while (in.pop(k))
        {
            if (k == K_UP) { sel = (sel + n - 1) % n; sndTick(); }
            else if (k == K_DOWN) { sel = (sel + 1) % n; sndTick(); }
            else if (k >= '1' && k < '1' + n) { sndSelect(); pick(k - '1'); return; }
            else if (k == K_ENTER || k == K_SPACE) { sndSelect(); pick(sel); return; }
            else if (k == K_ESC) { goPop(); return; }
        }
        int top = 16 - n;
        for (int i = 0; i < n; i++)
            if (in.over(20, top + 5 + i * 3, 72, 3))
            {
                if (sel != i) { sel = i; sndTick(); }
                if (in.lclick) { sndSelect(); pick(i); return; }
            }
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        int n = (int)opts.size(), top = 16 - n;
        c.panel(16, top, 80, 8 + n * 3, th.panel, th.a1, th.a3);
        string spaced;
        for (size_t i = 0; i < title.size(); i++) { spaced += (char)toupper((unsigned char)title[i]); if (i + 1 < title.size()) spaced += ' '; }
        c.rainbowC(top + 1, spaced, gTime * 80);
        c.textC(top + 3, sub, th.dim);
        for (int i = 0; i < n; i++)
        {
            int y = top + 5 + i * 3;
            bool on = (i == sel);
            Col bg = on ? mix(th.panel2, th.a1, 0.35f + 0.1f * std::sin(gTime * 5)) : th.panel2;
            c.fillRect(20, y, 72, 2, bg);
            c.text(22, y, " " + to_string(i + 1) + " ", on ? th.panel : th.text, on ? th.a1 : th.panel);
            c.text(28, y, opts[i], on ? (th.light ? Col(40, 20, 80) : Col(255, 255, 255)) : th.text, bg);
        }
        hintRow(c, 31, { { "UP/DOWN", "move" }, { "ENTER", "choose" }, { "ESC", "back" } });
    }
};

// ---------------------------------------------------------------------------
//  result screen (also saves the high score)
// ---------------------------------------------------------------------------
class ResultScene : public Scene
{
    int game, diff, score;
    string name, headline;
    bool good, isNew = false, hasRetry;
    function<unique_ptr<Scene>()> retry;
    float t = 0, nextFw = 0.6f;
public:
    ResultScene(int g, int d, int s, const string& n, const string& head, bool win, function<unique_ptr<Scene>()> r)
        : game(g), diff(d), score(s), name(n), headline(head), good(win), retry(r)
    {
        hasRetry = (bool)r;
        isNew = submitScore(game, diff, score, name);
        if (isNew) sndHigh(); else if (good) sndWin(); else sndLose();
        if (good || isNew) fx.confetti(112, 140);
    }
    void again() { goReplace(retry()); }
    void update(float dt) override
    {
        t += dt;
        if (isNew && t > nextFw) { nextFw += 0.55f; fx.rainbowBurst(rndf(14, 98), rndf(8, 30), 44, 44); play({ { 300, 30 } }); }
        int k;
        while (in.pop(k))
        {
            if ((k == K_ENTER || k == 'y' || k == 'Y') && hasRetry) { again(); return; }
            if (k == K_ENTER || k == K_ESC || k == 'n' || k == 'N' || k == ' ') { goPop(); return; }
        }
        if (in.lclick)
        {
            if (hasRetry && in.over(32, 27, 22, 3)) { again(); return; }
            if (in.over(hasRetry ? 58 : 45, 27, 22, 3)) { goPop(); return; }
        }
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        float p = easeOutBack(clampf(t / 0.5f, 0, 1));
        int y = 4 + (int)((1 - p) * 10);
        c.panel(16, y, 80, 28, th.panel, th.a1, th.a3);
        int sx = bigWidth(headline, 2) <= 74 ? 2 : 1;
        bigRainbowC(c, (y + 2) * 2, headline, sx, sx, gTime * 90);
        c.textC(y + 9, gameNames[game] + "  -  " + diffsOf(game)[diff], th.a2);
        c.textC(y + 11, "Player: " + name, th.dim);
        int shown = (int)(score * easeOutCubic(clampf(t / 1.2f, 0, 1)));
        string num = to_string(shown);
        bigText(c, (c.W - bigWidth(num, 3)) / 2, (y + 13) * 2 + 1, num, 3, 3, [&](int px, int pyy, int) { return mix(th.a1, th.a3, (float)((pyy / 2 + px) % 20) / 20.0f); });
        c.textC(y + 19, "SCORE", th.dim);
        c.textC(y + 21, "BEST  " + to_string(bestOf(game, diff)) + "   by " + holderOf(game, diff), th.text);
        if (isNew && std::fmod(gTime, 0.8f) < 0.55f) c.rainbowC(y + 23, "*  N E W   H I G H   S C O R E  *", gTime * 140);
        if (gSaveFailed) c.textC(y + 25, "(!) could not write the scores file", Col(255, 120, 120));
        auto button = [&](int x, const string& label, const string& key, bool primary)
        {
            bool hov = in.over(x, 27, 22, 3);
            Col bg = primary ? mix(th.a1, th.a3, 0.4f) : th.panel2;
            if (hov) bg = mix(bg, Col(255, 255, 255), 0.25f);
            c.fillRect(x, 27, 22, 3, bg);
            Col fgc = primary ? Col(40, 20, 70) : th.text;
            c.text(x + (22 - (int)label.size()) / 2, 28, label, fgc, bg);
            c.text(x + (22 - (int)key.size()) / 2, 29, key, primary ? Col(90, 60, 120) : th.dim, bg);
        };
        if (hasRetry) { button(32, "PLAY AGAIN", "ENTER / Y", true); button(58, "MENU", "ESC", false); }
        else button(45, "CONTINUE", "ENTER", true);
    }
};

// ---------------------------------------------------------------------------
//  hall of fame
// ---------------------------------------------------------------------------
class LeaderboardScene : public Scene
{
    float t = 0;
public:
    void update(float dt) override
    {
        t += dt;
        int k;
        while (in.pop(k)) { if (k == K_ESC || k == K_ENTER || k == K_SPACE) { goPop(); return; } }
        if (in.lclick) goPop();
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        c.panel(5, 2, 102, 32, th.panel, th.a1, th.a3);
        bigRainbowC(c, 7, "HALL OF FAME", 1, 1, gTime * 90);
        for (int g = 0; g < NUM_GAMES; g++)
        {
            float p = easeOutCubic(clampf((t - 0.1f * g) / 0.5f, 0, 1));
            int y = 8 + g * 4, x = 9 - (int)((1 - p) * 60);
            if (x < 6) continue;
            c.text(x, y, gameNames[g], rainbow(g * 55.0f + gTime * 20));
            c.text(x, y + 1, string(gameNames[g].size(), '-'), th.panel2);
            for (size_t d = 0; d < diffsOf(g).size(); d++)
            {
                int cx = x + 25 + (int)d * 19;
                int best = bestOf(g, (int)d);
                c.text(cx, y, diffsOf(g)[d], th.dim);
                c.text(cx, y + 1, to_string(best), best > 0 ? th.a1 : th.dim);
                c.text(cx, y + 2, best > 0 ? holderOf(g, (int)d) : "-", th.text);
            }
        }
        string where = gSaveFailed ? "(!) could not write the scores file" : "records are saved in: " + gSavePath;
        c.textC(32, where, gSaveFailed ? Col(255, 120, 120) : th.dim);
        hintRow(c, 35, { { "ESC", "back" } });
    }
};

void IntroScene::update(float dt)
{
    t += dt;
    int k;
    bool skip = false;
    while (in.pop(k)) skip = true;
    if (in.lclick) skip = true;
    for (int i = 0; i < 8; i++)
        if (!landed[i] && t > 0.25f + i * 0.2f + 0.45f)
        {
            landed[i] = true;
            fx.rainbowBurst((float)(8 + i * 12 + 5), 22, 26, 36);
            sndPop(i);
        }
    if (t > 3.0f || skip) goReplace(make_unique<class MenuScene>());
}

void MenuScene::activate(int i)
{
    sndSelect();
    if (i < 6)
    {
        goPush(make_unique<class NameEntryScene>(gameNames[i], [i](const string& n) { startGame(i, n); }));
    }
    else if (i == 6) goPush(make_unique<class LeaderboardScene>());
    else goPop();
}


// ===========================================================================
//  GAME 1 : BREAKOUT  (real-time, power-ups, combos, screen shake)
// ===========================================================================
class BreakoutScene : public Scene
{
    enum { FW = 72, FH = 64, COLS = 9, ROWS = 7, BW = 8, BH = 3, TOP = 8, X0 = 20, Y0 = 2 };
    struct Ball { float x, y, vx, vy; bool stuck; };
    struct Pow { float x, y; int type; };
    string name;
    int diff, startLives, dropChance;
    float speedMul, padBase, padWideW;
    int score = 0, lives = 3, level = 1, combo = 1;
    int hp[ROWS][COLS];
    float flash[ROWS][COLS];
    vector<Ball> balls;
    vector<std::pair<float, float>> trail;
    vector<Pow> pows;
    float padX = 29, padVel = 0, padW = 14, wideT = 0, slowT = 0, shake = 0, clearT = 0, t = 0, lastMx = -1, banner = 0;
    bool paused = false;
    float padY() const { return (float)(FH - 5); }

    bool brickAt(int r, int c) const
    {
        switch (level % 4)
        {
        case 1: return (r + c) % 2 == 0;
        case 2: return std::abs(c - 4) <= 4 - r / 2;
        case 3: return c % 3 != 1;
        default: return true;
        }
    }
    void newLevel()
    {
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++)
        {
            hp[r][c] = brickAt(r, c) ? 1 : 0;
            if (hp[r][c] && ((level >= 2 && r < 2) || (level >= 4 && r < 3))) hp[r][c] = 2;
            flash[r][c] = 0;
        }
        pows.clear(); balls.clear(); trail.clear();
        Ball b = { padX + padW / 2, padY() - 2, 0, 0, true };
        balls.push_back(b);
        combo = 1;
        banner = 1.6f;
    }
    float baseSpeed() const { return min(90.0f * speedMul, (42.0f + level * 4.0f) * speedMul) * (slowT > 0 ? 0.68f : 1.0f); }
    Col brickColor(int r) const { return hsv(r * 46.0f + 335.0f, 0.62f, 1.0f); }
    int bricksLeft() const { int n = 0; for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (hp[r][c] > 0) n++; return n; }

    bool brickCell(float x, float y, int& r, int& c) const
    {
        if (x < 0 || y < TOP) return false;
        c = (int)(x / BW); r = (int)((y - TOP) / BH);
        return r >= 0 && r < ROWS && c >= 0 && c < COLS && hp[r][c] > 0;
    }
    void damage(int r, int c)
    {
        float cx = X0 + c * BW + BW / 2.0f, cy = Y0 * 2 + TOP + r * BH + BH / 2.0f;
        flash[r][c] = 1;
        hp[r][c]--;
        if (hp[r][c] <= 0)
        {
            score += 10 * combo;
            if (combo < 8) combo++;
            fx.burst(cx, cy, 26, brickColor(r), 34, 0.8f, 70);
            sndPop(r);
            if (rnd(1, 100) <= dropChance) { Pow p = { c * BW + BW / 2.0f, TOP + r * BH + 1.0f, rnd(0, 3) }; pows.push_back(p); }
        }
        else { score += 3; fx.burst(cx, cy, 8, Col(230, 235, 250), 20, 0.4f, 30); sndTick(); }
    }
    void loseBallEffects()
    {
        lives--;
        shake = 0.45f;
        combo = 1;
        play({ { 220, 120 }, { 160, 220 } });
        if (lives <= 0) { finish("GAME OVER", false); return; }
        balls.clear();
        Ball b = { padX + padW / 2, padY() - 2, 0, 0, true };
        balls.push_back(b);
        wideT = slowT = 0; padW = padBase;
    }
    void finish(const string& head, bool win)
    {
        string n = name;
        int d = diff;
        goReplace(make_unique<ResultScene>(0, d, score, n, head, win, [n, d]() { return unique_ptr<Scene>(make_unique<BreakoutScene>(n, d)); }));
    }
    void launch()
    {
        for (size_t i = 0; i < balls.size(); i++)
            if (balls[i].stuck)
            {
                balls[i].stuck = false;
                float sp = baseSpeed();
                balls[i].vx = rndf(-12, 12);
                balls[i].vy = -std::sqrt(sp * sp - balls[i].vx * balls[i].vx);
                sndSelect();
            }
    }
    void applyPower(int type)
    {
        if (type == 0) { wideT = 12; }
        else if (type == 1 && !balls.empty())
        {
            Ball a = balls[0];
            for (int k = 0; k < 2; k++)
            {
                Ball b = a; float ang = (k == 0 ? -0.5f : 0.5f);
                float cs = std::cos(ang), sn = std::sin(ang);
                b.vx = a.vx * cs - a.vy * sn; b.vy = a.vx * sn + a.vy * cs; b.stuck = false;
                if (a.stuck) { b.vx = k == 0 ? -14.0f : 14.0f; b.vy = -baseSpeed(); b.stuck = false; }
                balls.push_back(b);
            }
        }
        else if (type == 2) slowT = 8;
        else if (type == 3 && lives < 5) lives++;
        play({ { 880, 40 }, { 1320, 60 } });
    }

public:
    BreakoutScene(const string& n, int d) : name(n), diff(d)
    {
        static const int lv[3] = { 5, 3, 2 }, dc[3] = { 24, 17, 11 };
        static const float sm[3] = { 0.85f, 1.0f, 1.18f }, pb[3] = { 16, 14, 12 }, pw[3] = { 24, 22, 18 };
        startLives = lv[d]; lives = lv[d]; dropChance = dc[d]; speedMul = sm[d]; padBase = pb[d]; padWideW = pw[d]; padW = padBase;
        newLevel();
    }

    void update(float dt) override
    {
        t += dt;
        int k;
        while (in.pop(k))
        {
            if (k == 'p' || k == 'P') paused = !paused;
            else if (k == K_ESC) { finish("RUN ENDED", false); return; }
            else if (k == K_SPACE && !paused) launch();
        }
        if (in.lclick && !paused) launch();
        if (paused) return;
        if (banner > 0) banner -= dt;
        if (shake > 0) shake -= dt;
        if (clearT > 0) { clearT -= dt; if (clearT <= 0) { level++; newLevel(); } return; }
        // paddle: keyboard or mouse
        float dir = 0;
        if (in.down(VK_LEFT) || in.down('A')) dir -= 1;
        if (in.down(VK_RIGHT) || in.down('D')) dir += 1;
        padVel += (dir * 120 - padVel) * clampf(dt * 16, 0, 1);
        padX += padVel * dt;
        if (in.mx >= 0 && (float)in.mx != lastMx) { padX = (float)(in.mx - X0) - padW / 2; lastMx = (float)in.mx; }
        float targetW = wideT > 0 ? padWideW : padBase;
        padW += (targetW - padW) * clampf(dt * 10, 0, 1);
        padX = clampf(padX, 0, FW - padW);
        if (wideT > 0) wideT -= dt;
        if (slowT > 0) slowT -= dt;
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) if (flash[r][c] > 0) flash[r][c] -= dt * 4;
        // power-ups fall
        for (size_t i = 0; i < pows.size(); i++)
        {
            pows[i].y += 24 * dt;
            if (pows[i].y > padY() - 3 && pows[i].y < padY() + 3 && pows[i].x > padX - 3 && pows[i].x < padX + padW + 3) { applyPower(pows[i].type); pows[i].y = 999; }
        }
        pows.erase(std::remove_if(pows.begin(), pows.end(), [](const Pow& p) { return p.y > FH + 4; }), pows.end());
        // balls
        for (size_t i = 0; i < balls.size(); i++)
        {
            Ball& b = balls[i];
            if (b.stuck) { b.x = padX + padW / 2; b.y = padY() - 2; continue; }
            float sp = std::sqrt(b.vx * b.vx + b.vy * b.vy), want = baseSpeed();
            if (sp > 0) { b.vx *= want / sp; b.vy *= want / sp; }
            if (std::fabs(b.vy) < want * 0.25f) b.vy = (b.vy < 0 ? -1 : 1) * want * 0.25f;
            int steps = max(1, (int)std::ceil(want * dt / 0.6f));
            float h = dt / steps;
            for (int s = 0; s < steps; s++)
            {
                int r, c;
                float nx = b.x + b.vx * h;
                if (nx < 1) { nx = 1; b.vx = -b.vx; } else if (nx > FW - 1) { nx = FW - 1.0f; b.vx = -b.vx; }
                if (brickCell(nx + (b.vx > 0 ? 1.0f : -1.0f), b.y, r, c)) { damage(r, c); b.vx = -b.vx; nx = b.x; }
                b.x = nx;
                float ny = b.y + b.vy * h;
                if (ny < 1) { ny = 1; b.vy = -b.vy; }
                if (brickCell(b.x, ny + (b.vy > 0 ? 1.0f : -1.0f), r, c)) { damage(r, c); b.vy = -b.vy; ny = b.y; }
                if (b.vy > 0 && b.y + 1 <= padY() && ny + 1 >= padY() && b.x >= padX - 1 && b.x <= padX + padW + 1)
                {
                    float rel = clampf((b.x - padX) / padW, 0, 1) * 2 - 1;
                    float ang = rel * 1.05f, sp2 = baseSpeed();
                    b.vx = sp2 * std::sin(ang); b.vy = -sp2 * std::cos(ang);
                    ny = padY() - 1.5f;
                    combo = 1;
                    sndTick();
                    fx.burst((float)(X0 + b.x), Y0 * 2 + padY(), 8, TH().a2, 24, 0.35f, 20);
                }
                b.y = ny;
            }
        }
        if (!balls.empty())
        {
            trail.push_back(std::make_pair(balls[0].x, balls[0].y));
            if (trail.size() > 9) trail.erase(trail.begin());
        }
        size_t before = balls.size();
        balls.erase(std::remove_if(balls.begin(), balls.end(), [](const Ball& b) { return b.y > FH + 3; }), balls.end());
        if (balls.empty() && before > 0) { loseBallEffects(); return; }
        if (bricksLeft() == 0 && clearT <= 0)
        {
            clearT = 2.0f; score += 100 * level;
            fx.confetti(112, 120); sndWin();
        }
    }

    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        gameHeader(c, "Breakout");
        int sx = 0, sy = 0;
        if (shake > 0) { sx = rnd(-1, 1); sy = rnd(-1, 1); }
        c.panel(X0 - 1, Y0 - 1, FW + 2, 34, th.panel, th.a1, th.a3);
        for (int row = 0; row < 32; row++) c.fillRect(X0, Y0 + row, FW, 1, mix(th.panel, th.panel2, (float)row / 32));
        auto px = [&](float fx_, float fy_, Col col, float a) { c.blendPx(X0 + (int)fx_ + sx, Y0 * 2 + (int)fy_ + sy, col, a); };
        // bricks
        for (int r = 0; r < ROWS; r++) for (int cc = 0; cc < COLS; cc++)
        {
            if (hp[r][cc] <= 0) continue;
            Col base = brickColor(r);
            if (hp[r][cc] == 2) base = mix(base, Col(214, 220, 238), 0.45f);
            base = mix(base, Col(255, 255, 255), clampf(flash[r][cc], 0, 1) * 0.8f);
            for (int j = 0; j < BH; j++) for (int i = 0; i < BW; i++)
            {
                Col col = j == 0 ? mix(base, Col(255, 255, 255), 0.4f) : (j == BH - 1 ? shade(base, 0.72f) : base);
                if (i == BW - 1) col = shade(base, 0.62f);
                c.setPx(X0 + cc * BW + i + sx, Y0 * 2 + TOP + r * BH + j + sy, col);
            }
        }
        // power-ups
        const char* letters = "WMS+";
        Col pcols[4] = { Col(90, 220, 170), Col(255, 120, 180), Col(110, 170, 255), Col(255, 100, 110) };
        for (size_t i = 0; i < pows.size(); i++)
        {
            int ix = (int)pows[i].x - 3, iy = (int)pows[i].y - 2;
            for (int j = 0; j < 4; j++) for (int q = 0; q < 7; q++) c.setPx(X0 + ix + q + sx, Y0 * 2 + iy + j + sy, j == 0 ? mix(pcols[pows[i].type], Col(255, 255, 255), 0.5f) : pcols[pows[i].type]);
            c.put(X0 + ix + 3 + sx, (Y0 * 2 + iy + sy) / 2 + 0, (char32_t)letters[pows[i].type], Col(40, 20, 70));
        }
        // paddle with glow
        for (int j = 0; j < 4; j++) for (int i = -3; i < (int)padW + 3; i++) px(padX + i, padY() - 1 - j, th.a2, 0.10f);
        for (int i = 0; i < (int)padW; i++)
        {
            Col col = mix(th.a2, th.a3, (float)i / padW);
            px(padX + i, padY(), mix(col, Col(255, 255, 255), 0.5f), 1);
            px(padX + i, padY() + 1, shade(col, 0.8f), 1);
        }
        // trail + balls
        Col ballCol = th.light ? Col(80, 40, 140) : Col(255, 255, 255);
        for (size_t i = 0; i < trail.size(); i++)
            c.discPx(X0 + trail[i].first + sx, Y0 * 2 + trail[i].second + sy, 0.4f + 0.8f * i / trail.size(), th.a1, 0.08f + 0.35f * i / trail.size());
        for (size_t i = 0; i < balls.size(); i++)
        {
            c.discPx(X0 + balls[i].x + sx, Y0 * 2 + balls[i].y + sy, 3.4f, th.a1, 0.16f);
            c.discPx(X0 + balls[i].x + sx, Y0 * 2 + balls[i].y + sy, 1.3f, ballCol, 1);
        }
        // left panel
        c.panel(2, 4, 16, 16, th.panel, th.a1, th.a3);
        c.text(5, 6, "SCORE", th.dim);
        c.text(5, 7, to_string(score), th.a1);
        c.text(5, 9, "LEVEL", th.dim);
        c.text(5, 10, to_string(level), th.text);
        c.text(5, 12, "LIVES", th.dim);
        for (int i = 0; i < 5; i++) if (i < lives || i < startLives) c.put(5 + i * 2, 13, U'\u2665', i < lives ? Col(255, 90, 120) : th.panel2);
        c.text(5, 15, "COMBO", th.dim);
        float pulse = 1 + 0.2f * std::sin(gTime * 10) * (combo > 1);
        c.text(5, 16, "x" + to_string(combo), mix(th.a3, th.a1, clampf((combo - 1) / 7.0f * pulse, 0, 1)));
        c.text(5, 18, "BEST " + to_string(bestOf(0, diff)), th.dim);
        c.text(5, 19, diffsOf(0)[diff], th.a2);
        // right panel
        c.panel(94, 4, 16, 16, th.panel, th.a1, th.a3);
        c.text(97, 6, "POWER-UPS", th.dim);
        const char* pn[4] = { "Wide paddle", "Multi-ball", "Slow ball", "Extra life" };
        for (int i = 0; i < 4; i++)
        {
            c.put(97, 8 + i * 2, (char32_t)letters[i], Col(40, 20, 70), pcols[i]);
            c.text(99, 8 + i * 2, pn[i], th.text);
        }
        if (wideT > 0) c.text(97, 17, "WIDE  " + to_string((int)wideT + 1) + "s", pcols[0]);
        if (slowT > 0) c.text(97, 18, "SLOW  " + to_string((int)slowT + 1) + "s", pcols[2]);
        hintRow(c, 35, { { "<- ->", "move" }, { "MOUSE", "move" }, { "SPACE", "launch" }, { "P", "pause" }, { "ESC", "quit" } });
        // overlays
        bool stuck = !balls.empty() && balls[0].stuck;
        if (stuck && !paused && clearT <= 0 && std::fmod(gTime, 1.0f) < 0.65f) c.rainbowC(26, "SPACE or CLICK to launch", gTime * 120);
        if (banner > 0 && clearT <= 0) c.rainbowC(20, "L E V E L   " + to_string(level), gTime * 160);
        if (clearT > 0) c.rainbowC(15, "L E V E L   C L E A R E D !", gTime * 200);
        if (paused)
        {
            c.panel(40, 13, 32, 7, th.panel, th.a1, th.a3);
            c.rainbowC(15, "P A U S E D", gTime * 90);
            c.textC(17, "press P to continue", th.dim);
        }
    }
};

// ===========================================================================
//  GAME 2 : CONNECT FOUR  (sphere-shaded discs, bouncing drops, minimax CPU)
// ===========================================================================
class ConnectFourScene : public Scene
{
    enum { ROWS = 6, COLS = 7, BX0 = 28, BY0 = 20 };
    enum Phase { HOVER, DROPPING, THINK, ROUND_END };
    int b[ROWS][COLS];
    string n1, n2;
    int mode;                         // 0 = two players, 1 = CPU normal, 2 = CPU hard
    int turn = 1, firstTurn = 1, score1 = 0, score2 = 0, col = 3, winner = 0;
    float hx = 3 * 8 + 4.0f, dropY = 0, dropV = 0, targetY = 0, thinkT = 0, endT = 0;
    int dropCol = 0, dropRow = 0, bounces = 0;
    Phase phase = HOVER;
    vector<std::pair<int, int>> winCells;
    float shakeT = 0;

    static bool fourAt(const int bd[ROWS][COLS], int r, int c, int p, vector<std::pair<int, int>>* cells)
    {
        static const int dr[4] = { 0, 1, 1, 1 }, dc[4] = { 1, 0, 1, -1 };
        for (int d = 0; d < 4; d++)
        {
            vector<std::pair<int, int>> line;
            line.push_back(std::make_pair(r, c));
            for (int s = -1; s <= 1; s += 2)
            {
                int i = r + dr[d] * s, j = c + dc[d] * s;
                while (i >= 0 && i < ROWS && j >= 0 && j < COLS && bd[i][j] == p) { line.push_back(std::make_pair(i, j)); i += dr[d] * s; j += dc[d] * s; }
            }
            if (line.size() >= 4) { if (cells) *cells = line; return true; }
        }
        return false;
    }
    static int landing(const int bd[ROWS][COLS], int c) { for (int r = ROWS - 1; r >= 0; r--) if (bd[r][c] == 0) return r; return -1; }
    bool full() const { for (int c = 0; c < COLS; c++) if (b[0][c] == 0) return false; return true; }

    // ---- computer opponent: minimax with alpha-beta pruning ----
    static int scoreWindow(int a, int bb, int cc, int d, int me)
    {
        int mine = (a == me) + (bb == me) + (cc == me) + (d == me);
        int opp = (a == 3 - me) + (bb == 3 - me) + (cc == 3 - me) + (d == 3 - me);
        int emp = 4 - mine - opp;
        if (mine == 4) return 100000;
        if (mine == 3 && emp == 1) return 60;
        if (mine == 2 && emp == 2) return 8;
        if (opp == 3 && emp == 1) return -70;
        return 0;
    }
    static int evaluate(const int bd[ROWS][COLS], int me)
    {
        int s = 0;
        for (int r = 0; r < ROWS; r++) if (bd[r][3] == me) s += 6;
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++)
        {
            if (c + 3 < COLS) s += scoreWindow(bd[r][c], bd[r][c + 1], bd[r][c + 2], bd[r][c + 3], me);
            if (r + 3 < ROWS) s += scoreWindow(bd[r][c], bd[r + 1][c], bd[r + 2][c], bd[r + 3][c], me);
            if (r + 3 < ROWS && c + 3 < COLS) s += scoreWindow(bd[r][c], bd[r + 1][c + 1], bd[r + 2][c + 2], bd[r + 3][c + 3], me);
            if (r + 3 < ROWS && c - 3 >= 0) s += scoreWindow(bd[r][c], bd[r + 1][c - 1], bd[r + 2][c - 2], bd[r + 3][c - 3], me);
        }
        return s;
    }
    static int search(int bd[ROWS][COLS], int depth, int alpha, int beta, int player, int me, int lastR, int lastC)
    {
        if (lastR >= 0 && fourAt(bd, lastR, lastC, 3 - player, nullptr)) return (3 - player == me) ? 1000000 + depth : -1000000 - depth;
        bool any = false;
        for (int c = 0; c < COLS; c++) if (bd[0][c] == 0) any = true;
        if (!any) return 0;
        if (depth == 0) return evaluate(bd, me);
        static const int order[COLS] = { 3, 2, 4, 1, 5, 0, 6 };
        bool maxing = (player == me);
        int best = maxing ? -10000000 : 10000000;
        for (int k = 0; k < COLS; k++)
        {
            int c = order[k], r = landing(bd, c);
            if (r < 0) continue;
            bd[r][c] = player;
            int v = search(bd, depth - 1, alpha, beta, 3 - player, me, r, c);
            bd[r][c] = 0;
            if (maxing) { best = max(best, v); alpha = max(alpha, best); }
            else { best = min(best, v); beta = min(beta, best); }
            if (alpha >= beta) break;
        }
        return best;
    }
    int cpuMove()
    {
        int copy[ROWS][COLS];
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) copy[r][c] = b[r][c];
        int depth = (mode == 3) ? 6 : (mode == 2 ? 3 : 1);
        if (mode == 1 && rnd(1, 100) <= 30) { int rc = rnd(0, COLS - 1); while (landing(b, rc) < 0) rc = rnd(0, COLS - 1); return rc; }
        static const int order[COLS] = { 3, 2, 4, 1, 5, 0, 6 };
        int bestC = -1, bestV = -100000000;
        for (int k = 0; k < COLS; k++)
        {
            int c = order[k], r = landing(copy, c);
            if (r < 0) continue;
            copy[r][c] = 2;
            int v = search(copy, depth - 1, -100000000, 100000000, 1, 2, r, c);
            copy[r][c] = 0;
            if (mode == 2) v += rnd(0, 40);
            if (mode == 1) v += rnd(0, 120);
            if (v > bestV) { bestV = v; bestC = c; }
        }
        return bestC;
    }

    void startDrop(int c)
    {
        int r = landing(b, c);
        if (r < 0) { sndBad(); shakeT = 0.25f; return; }
        dropCol = c; dropRow = r; bounces = 0;
        dropY = (float)(BY0 - 12); dropV = 0;
        targetY = BY0 + r * 8 + 4.0f;
        phase = DROPPING;
    }
    void land()
    {
        b[dropRow][dropCol] = turn;
        if (fourAt(b, dropRow, dropCol, turn, &winCells))
        {
            winner = turn; phase = ROUND_END; endT = 0;
            if (turn == 1) score1++; else score2++;
            if (mode != 0 && turn == 2) sndLose(); else sndWin();
            fx.confetti(112, 150);
        }
        else if (full()) { winner = 3; phase = ROUND_END; endT = 0; play({ { 440, 120 }, { 392, 200 } }); }
        else { turn = 3 - turn; phase = (mode != 0 && turn == 2) ? THINK : HOVER; thinkT = 0; }
    }
    void nextRound()
    {
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) b[r][c] = 0;
        firstTurn = 3 - firstTurn; turn = firstTurn; winner = 0; winCells.clear();
        phase = (mode != 0 && turn == 2) ? THINK : HOVER; thinkT = 0;
    }
    void finish()
    {
        bool human = (mode != 0);
        int sc = human ? score1 : max(score1, score2);
        string who = (human || score1 >= score2) ? n1 : n2;
        string a = n1, bb = n2; int m = mode;
        goReplace(make_unique<ResultScene>(1, m, sc, who, "SESSION OVER", sc > 0, [a, bb, m]() { return unique_ptr<Scene>(make_unique<ConnectFourScene>(a, bb, m)); }));
    }

    // sphere-shaded disc
    static void disc(Canvas& c, float cx, float cy, float r, Col base, float alpha)
    {
        for (int j = (int)(cy - r - 1); j <= (int)(cy + r + 1); j++)
            for (int i = (int)(cx - r - 1); i <= (int)(cx + r + 1); i++)
            {
                float dx = i + 0.5f - cx, dy = j + 0.5f - cy, d = std::sqrt(dx * dx + dy * dy);
                float cov = clampf(r - d + 0.5f, 0, 1);
                if (cov <= 0) continue;
                float nz = std::sqrt(max(0.0f, 1 - (d / r) * (d / r)));
                float light = clampf(0.5f + 0.5f * (-dx * 0.4f - dy * 0.55f) / r + 0.35f * nz, 0, 1);
                Col col = mix(shade(base, 0.62f), mix(base, Col(255, 255, 255), 0.25f), light);
                float hl = std::exp(-(((dx + 0.35f * r) * (dx + 0.35f * r) + (dy + 0.4f * r) * (dy + 0.4f * r)) / (0.18f * r * r)));
                col = mix(col, Col(255, 255, 255), hl * 0.7f);
                c.blendPx(i, j, col, cov * alpha);
            }
    }
    Col discColor(int p) const { return p == 1 ? Col(255, 84, 104) : Col(255, 210, 64); }

public:
    ConnectFourScene(const string& a, const string& bb, int m) : n1(a), n2(bb), mode(m)
    {
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) b[r][c] = 0;
    }
    void update(float dt) override
    {
        if (shakeT > 0) shakeT -= dt;
        int k;
        bool drop = false;
        while (in.pop(k))
        {
            if (k == K_ESC) { finish(); return; }
            if (phase == ROUND_END && (k == K_ENTER || k == K_SPACE)) { nextRound(); continue; }
            if (phase != HOVER) continue;
            if (k == K_LEFT) { col = max(0, col - 1); sndTick(); }
            else if (k == K_RIGHT) { col = min(COLS - 1, col + 1); sndTick(); }
            else if (k == K_ENTER || k == K_SPACE || k == K_DOWN) drop = true;
            else if (k >= '1' && k <= '7') { col = k - '1'; drop = true; }
        }
        if (phase == HOVER)
        {
            if (in.mx >= BX0 && in.mx < BX0 + COLS * 8 && in.my >= 6 && in.my < 34)
            {
                col = (in.mx - BX0) / 8;
                if (in.lclick) drop = true;
            }
            if (drop) startDrop(col);
        }
        if (phase == ROUND_END && in.lclick) nextRound();
        hx += ((col * 8 + 4.0f) - hx) * clampf(dt * 18, 0, 1);
        if (phase == THINK)
        {
            thinkT += dt;
            if (thinkT > 0.7f) { int c = cpuMove(); col = c; startDrop(c); }
        }
        if (phase == DROPPING)
        {
            dropV += 330 * dt;
            dropY += dropV * dt;
            if (dropY >= targetY)
            {
                dropY = targetY;
                if (bounces == 0) { sndPop(dropRow); fx.burst((float)(BX0 + dropCol * 8 + 4), targetY + 4, 8, discColor(turn), 16, 0.4f, 20); }
                if (bounces < 2 && dropV > 40) { dropV = -dropV * 0.32f; bounces++; }
                else land();
            }
        }
        if (phase == ROUND_END) endT += dt;
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        gameHeader(c, "Connect Four");
        int sx = shakeT > 0 ? rnd(-1, 1) : 0;
        int x0 = BX0 + sx, y0 = BY0;
        // dark backing behind the holes
        c.rectPx(x0 - 2, y0 - 2, COLS * 8 + 4, ROWS * 8 + 4, Col(14, 18, 44));
        // falling disc (drawn before the board so it passes behind the front)
        if (phase == DROPPING) disc(c, (float)(x0 + dropCol * 8 + 4), dropY, 3.5f, discColor(turn), 1);
        // placed discs
        for (int r = 0; r < ROWS; r++) for (int cc = 0; cc < COLS; cc++)
            if (b[r][cc])
            {
                bool win = false;
                for (size_t i = 0; i < winCells.size(); i++) if (winCells[i].first == r && winCells[i].second == cc) win = true;
                Col base = discColor(b[r][cc]);
                if (win) base = mix(base, Col(255, 255, 255), 0.35f + 0.35f * std::sin(gTime * 9));
                disc(c, (float)(x0 + cc * 8 + 4), (float)(y0 + r * 8 + 4), 3.5f, base, 1);
            }
        // board front with round cut-outs
        for (int j = -2; j < ROWS * 8 + 2; j++) for (int i = -2; i < COLS * 8 + 2; i++)
        {
            int cc = (i >= 0 && i < COLS * 8) ? i / 8 : -1, r = (j >= 0 && j < ROWS * 8) ? j / 8 : -1;
            float d = 99;
            if (cc >= 0 && r >= 0) { float dx = i - cc * 8 - 3.5f, dy = j - r * 8 - 3.5f; d = std::sqrt(dx * dx + dy * dy); }
            if (d <= 3.4f) continue;
            Col base = mix(Col(40, 100, 240), Col(90, 160, 255), 1 - (float)(j + 2) / (ROWS * 8 + 4));
            if (d < 4.6f) base = shade(base, 0.72f + 0.1f * (d - 3.4f));
            if (i == -2 || j == -2) base = mix(base, Col(255, 255, 255), 0.35f);
            if (i == COLS * 8 + 1 || j == ROWS * 8 + 1) base = shade(base, 0.7f);
            c.setPx(x0 + i, y0 + j, base);
        }
        // column highlight and hover disc
        if (phase == HOVER)
        {
            for (int j = 0; j < ROWS * 8; j++) for (int i = 0; i < 8; i++) c.blendPx(x0 + col * 8 + i, y0 + j, Col(255, 255, 255), 0.06f);
            disc(c, x0 + hx, (float)(y0 - 8) + std::sin(gTime * 6) * 0.8f, 3.5f, discColor(turn), 0.95f);
        }
        if (phase == THINK) disc(c, x0 + hx, (float)(y0 - 8), 3.5f, discColor(turn), 0.5f + 0.4f * std::sin(gTime * 10));
        if (!winCells.empty() && phase == ROUND_END)
        {
            const std::pair<int, int>& a = winCells.front(); const std::pair<int, int>& z = winCells.back();
            c.linePx((float)(x0 + a.second * 8 + 4), (float)(y0 + a.first * 8 + 4), (float)(x0 + z.second * 8 + 4), (float)(y0 + z.first * 8 + 4), Col(255, 255, 255), 1.6f);
        }
        // numbers under the board
        for (int cc = 0; cc < COLS; cc++) c.put(BX0 + cc * 8 + 4, 34, (char32_t)('1' + cc), cc == col ? th.a1 : th.dim);
        // player panels
        for (int p = 1; p <= 2; p++)
        {
            int px = (p == 1) ? 3 : 88;
            bool active = (turn == p && phase != ROUND_END);
            Col edge = active ? discColor(p) : th.dim;
            c.panel(px, 6, 21, 14, th.panel, edge, edge);
            disc(c, (float)(px + 10), 20.0f, 4.5f, discColor(p), 1);
            string nm = p == 1 ? n1 : n2;
            c.text(px + 10 - (int)nm.size() / 2, 13, nm, th.text);
            string sc = to_string(p == 1 ? score1 : score2);
            c.text(px + 10 - (int)sc.size() / 2, 15, sc, th.a1);
            c.text(px + 8, 16, "wins", th.dim);
            if (active) c.text(px + 5, 18, std::fmod(gTime, 1.0f) < 0.6f ? "YOUR TURN" : "", edge);
        }
        // status line
        string status;
        if (phase == ROUND_END)
        {
            status = winner == 3 ? "It's a draw!" : ((winner == 1 ? n1 : n2) + " wins the round!");
            c.rainbowC(4, status, gTime * 140);
            c.textC(7, "ENTER / CLICK  next round        ESC  finish session", th.dim);
        }
        else
        {
            status = (turn == 1 ? n1 : n2) + (phase == THINK ? " is thinking..." : "'s turn");
            c.textC(4, status, mix(th.text, discColor(turn), 0.5f));
        }
        string modeName = mode == 0 ? "two players" : "versus the computer  -  " + diffsOf(1)[mode];
        c.textC(2, modeName, th.dim);
        hintRow(c, 35, { { "<- ->", "move" }, { "ENTER", "drop" }, { "1-7", "column" }, { "MOUSE", "hover+click" }, { "ESC", "finish" } });
    }
};

// ===========================================================================
//  GAME 3 : GUESS THE FLAG  (flags start pixelated and sharpen up)
// ===========================================================================
struct FlagShape { int kind; float a, b, c, d; Col col; };   // kind 0 = rect(x0,y0,x1,y1)  kind 1 = circle(cx,cy,r)
struct FlagDef { string name, h1, h2; vector<FlagShape> sh; };

static const Col F_RED(214, 40, 57), F_GREEN(0, 150, 70), F_YELLOW(255, 205, 40), F_BLUE(30, 90, 210), F_WHITE(246, 246, 246),
    F_BLACK(30, 30, 34), F_ORANGE(255, 136, 0);

static vector<FlagShape> stripes(bool vert, std::initializer_list<Col> cs)
{
    vector<FlagShape> v;
    int n = (int)cs.size(), i = 0;
    for (const Col* it = cs.begin(); it != cs.end(); ++it, ++i)
    {
        float a = (float)i / n, b = (float)(i + 1) / n;
        FlagShape s = vert ? FlagShape{ 0, a, 0, b, 1, *it } : FlagShape{ 0, 0, a, 1, b, *it };
        v.push_back(s);
    }
    return v;
}
static vector<FlagShape> nordic(Col bg, Col cross)
{
    vector<FlagShape> v;
    v.push_back(FlagShape{ 0, 0, 0, 1, 1, bg });
    v.push_back(FlagShape{ 0, 0.28f, 0, 0.40f, 1, cross });
    v.push_back(FlagShape{ 0, 0, 0.42f, 1, 0.58f, cross });
    return v;
}
static const vector<FlagDef>& flagTable()
{
    static vector<FlagDef> t;
    if (!t.empty()) return t;
    auto add = [&](const char* n, const char* h1, const char* h2, const vector<FlagShape>& s) { FlagDef f; f.name = n; f.h1 = h1; f.h2 = h2; f.sh = s; t.push_back(f); };
    add("France", "This country is in Western Europe and its capital is Paris.", "The Eiffel Tower is found here.", stripes(true, { F_BLUE, F_WHITE, F_RED }));
    add("Italy", "This country is shaped like a boot.", "Pizza and pasta come from here.", stripes(true, { F_GREEN, F_WHITE, F_RED }));
    add("Netherlands", "Much of this country is below sea level.", "It is famous for tulips, windmills, and its capital Amsterdam.", stripes(false, { F_RED, F_WHITE, F_BLUE }));
    add("Poland", "Its capital city is Warsaw.", "It borders Germany to the west.", stripes(false, { F_WHITE, F_RED }));
    add("Nigeria", "It has the largest population in Africa.", "Its capital city is Abuja.", stripes(true, { F_GREEN, F_WHITE, F_GREEN }));
    add("Hungary", "Its capital city is Budapest.", "It is famous for goulash and the Danube River.", stripes(false, { F_RED, F_WHITE, F_GREEN }));
    add("Bulgaria", "Its capital city is Sofia.", "It is in Eastern Europe and borders the Black Sea.", stripes(false, { F_WHITE, F_GREEN, F_RED }));
    add("Russia", "It is the largest country in the world by area.", "Its capital city is Moscow.", stripes(false, { F_WHITE, F_BLUE, F_RED }));
    add("Ukraine", "Its capital city is Kyiv.", "It is famous for its huge wheat fields.", stripes(false, { F_BLUE, F_YELLOW }));
    add("Romania", "Its capital city is Bucharest.", "Transylvania, the home of the Dracula legend, is here.", stripes(true, { F_BLUE, F_YELLOW, F_RED }));
    add("Mali", "This country is in West Africa.", "The ancient city of Timbuktu is found here.", stripes(true, { F_GREEN, F_YELLOW, F_RED }));
    add("Guinea", "This country is in West Africa on the Atlantic coast.", "Its capital city is Conakry.", stripes(true, { F_RED, F_YELLOW, F_GREEN }));
    add("Lithuania", "It is the largest of the three Baltic countries.", "Its capital city is Vilnius.", stripes(false, { F_YELLOW, F_GREEN, F_RED }));
    add("Austria", "Mozart was born in this country.", "Its capital city is Vienna.", stripes(false, { F_RED, F_WHITE, F_RED }));
    add("Peru", "Machu Picchu is found here.", "Its capital city is Lima.", stripes(true, { F_RED, F_WHITE, F_RED }));
    add("Bolivia", "This is a landlocked country in South America.", "La Paz here is one of the highest capital cities in the world.", stripes(false, { F_RED, F_YELLOW, F_GREEN }));
    add("Indonesia", "This country is made up of thousands of islands, including Java and Bali.", "Its capital city is Jakarta.", stripes(false, { F_RED, F_WHITE }));
    add("Finland", "It is known as the land of a thousand lakes.", "Saunas are very popular here and its capital is Helsinki.", nordic(F_WHITE, F_BLUE));
    add("Sweden", "Its capital city is Stockholm.", "IKEA comes from this country.", nordic(F_BLUE, F_YELLOW));
    add("Denmark", "Its capital city is Copenhagen.", "LEGO comes from this country.", nordic(F_RED, F_WHITE));
    add("Ireland", "It is known as the Emerald Isle.", "Its capital city is Dublin.", stripes(true, { F_GREEN, F_WHITE, F_ORANGE }));
    add("Belgium", "It is famous for waffles and chocolate.", "Its capital city is Brussels.", stripes(true, { F_BLACK, F_YELLOW, F_RED }));
    add("Germany", "Its capital city is Berlin.", "The Autobahn and Oktoberfest are famous here.", stripes(false, { F_BLACK, F_RED, F_YELLOW }));
    {
        vector<FlagShape> v;
        v.push_back(FlagShape{ 0, 0, 0, 1, 1, F_WHITE });
        v.push_back(FlagShape{ 1, 0.5f, 0.5f, 0.30f, 0, F_RED });
        add("Japan", "It is called the Land of the Rising Sun.", "Its capital city is Tokyo.", v);
    }
    {
        vector<FlagShape> v;
        v.push_back(FlagShape{ 0, 0, 0, 1, 1, F_RED });
        v.push_back(FlagShape{ 0, 0.44f, 0.20f, 0.56f, 0.80f, F_WHITE });
        v.push_back(FlagShape{ 0, 0.30f, 0.41f, 0.70f, 0.59f, F_WHITE });
        add("Switzerland", "This landlocked country is famous for chocolate and watches.", "Its capital city is Bern.", v);
    }
    {
        vector<FlagShape> v;
        v.push_back(FlagShape{ 0, 0, 0, 1, 1, F_GREEN });
        v.push_back(FlagShape{ 1, 0.45f, 0.5f, 0.28f, 0, F_RED });
        add("Bangladesh", "Its capital city is Dhaka.", "It lies on the Bay of Bengal and is a delta country.", v);
    }
    return t;
}
static Col sampleFlag(const FlagDef& f, float u, float v)
{
    Col out = F_WHITE;
    for (size_t i = 0; i < f.sh.size(); i++)
    {
        const FlagShape& s = f.sh[i];
        if (s.kind == 0) { if (u >= s.a && v >= s.b && u < s.c && v < s.d) out = s.col; }
        else { float dx = (u - s.a) * 1.5f, dy = v - s.b; if (dx * dx + dy * dy <= s.c * s.c) out = s.col; }
    }
    return out;
}
static string lowerStr(string s)
{
    string o;
    for (size_t i = 0; i < s.size(); i++) if (s[i] != ' ') o += (char)tolower((unsigned char)s[i]);
    return o;
}

class FlagScene : public Scene
{
    enum { FWD = 60, FHT = 40 };
    string name;
    int diff, rounds, maxG, hintsMax;
    float timeLimit, sharpenTime;
    int blockStart;
    vector<int> order;
    int round = 0, score = 0, streak = 0, wrong = 0, hintsUsed = 0;
    TextField tf;
    string msg;
    Col msgCol;
    float t = 0, shakeT = 0, endT = 0;
    bool revealed = false, lastOk = false;

    const FlagDef& cur() const { return flagTable()[order[round]]; }
    void finish()
    {
        string n = name; int d = diff;
        goReplace(make_unique<ResultScene>(2, d, score, n, "GAME OVER", score * 2 >= rounds, [n, d]() { return unique_ptr<Scene>(make_unique<FlagScene>(n, d)); }));
    }
    string hintText(int i) const
    {
        if (i == 0) return cur().h1;
        if (i == 1) return cur().h2;
        return string("It starts with '") + cur().name[0] + "' and has " + to_string(cur().name.size()) + " letters.";
    }
    void lose(const string& why)
    {
        streak = 0; revealed = true; lastOk = false; endT = 0;
        msg = why + "  It was " + cur().name; msgCol = Col(255, 100, 120); sndLose();
    }
    void submit()
    {
        string g = lowerStr(tf.s);
        tf.s = "";
        if (g.empty()) return;
        if (g == "?") { hint(); return; }
        if (g == lowerStr(cur().name))
        {
            score++; streak++; revealed = true; lastOk = true; endT = 0;
            msg = "CORRECT!  It's " + cur().name; msgCol = TH().a2;
            sndWin(); fx.confetti(112, 90);
        }
        else
        {
            wrong++; shakeT = 0.35f; sndBad();
            if (wrong >= maxG) lose("Out of guesses!");
            else { msg = "Not quite - " + to_string(maxG - wrong) + " guess" + (maxG - wrong == 1 ? "" : "es") + " left"; msgCol = Col(255, 130, 110); }
        }
    }
    void hint()
    {
        if (hintsUsed >= hintsMax) { msg = "No more hints for this flag!"; msgCol = Col(255, 190, 90); sndBad(); return; }
        hintsUsed++;
        sndSelect();
    }
    void next()
    {
        round++;
        if (round >= rounds) { finish(); return; }
        wrong = 0; hintsUsed = 0; revealed = false; t = 0; msg = ""; tf.s = "";
    }

public:
    FlagScene(const string& n, int d) : name(n), diff(d), msgCol(255, 255, 255)
    {
        static const int R[3] = { 5, 5, 10 }, G[3] = { 5, 3, 2 }, H[3] = { 3, 2, 1 }, B[3] = { 2, 0, 0 };
        static const float TL[3] = { 0, 0, 25 }, ST[3] = { 2.0f, 2.6f, 6.0f };
        rounds = R[d]; maxG = G[d]; hintsMax = H[d]; blockStart = B[d]; timeLimit = TL[d]; sharpenTime = ST[d];
        tf.maxLen = 20;
        const vector<FlagDef>& tb = flagTable();
        static const char* easyPool[] = { "France", "Italy", "Germany", "Japan", "Ireland", "Sweden", "Switzerland", "Netherlands", "Russia", "Denmark", "Poland", "Finland" };
        for (size_t i = 0; i < tb.size(); i++)
        {
            bool ok = (d != 0);
            for (int k = 0; k < 12; k++) if (tb[i].name == easyPool[k]) ok = true;
            if (ok) order.push_back((int)i);
        }
        std::shuffle(order.begin(), order.end(), rng);
        if ((int)order.size() < rounds) rounds = (int)order.size();
    }
    void update(float dt) override
    {
        t += dt;
        if (shakeT > 0) shakeT -= dt;
        int k;
        while (in.pop(k))
        {
            if (revealed) { if (k == K_ENTER || k == K_SPACE) next(); else if (k == K_ESC) { finish(); return; } continue; }
            if (k == K_TAB) { hint(); continue; }
            int r = tf.feed(k);
            if (r == 1) submit();
            else if (r == 2) { finish(); return; }
        }
        if (!revealed && timeLimit > 0 && t > timeLimit) lose("Time's up!");
        if (revealed) { endT += dt; if (endT > 2.4f || in.lclick) next(); }
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        gameHeader(c, "Guess the Flag");
        const FlagDef& f = cur();
        c.textC(1, diffsOf(2)[diff], th.dim);
        c.textC(2, "ROUND " + to_string(round + 1) + " / " + to_string(rounds) + "      SCORE " + to_string(score) + "      STREAK " + to_string(streak), th.text);
        int fxp = 26, fyp = 10;
        int sh = shakeT > 0 ? (int)(std::sin(shakeT * 70) * 2) : 0;
        c.panel(fxp - 3, 3, FWD + 6, 24, th.panel, shakeT > 0 ? Col(255, 100, 110) : th.a1, shakeT > 0 ? Col(255, 100, 110) : th.a3);
        // pixelation: blocks shrink as time passes (or all at once when the round is over)
        static const int blocks[8] = { 16, 12, 8, 6, 4, 3, 2, 1 };
        int idx = blockStart + (int)(clampf(t / sharpenTime, 0, 1) * (8 - blockStart));
        int blk = revealed ? 1 : blocks[min(7, idx)];
        for (int j = 0; j < FHT; j++) for (int i = 0; i < FWD; i++)
        {
            float u = ((i / blk) * blk + blk * 0.5f) / FWD, v = ((j / blk) * blk + blk * 0.5f) / FHT;
            c.setPx(fxp + sh + i, fyp + j, sampleFlag(f, min(0.999f, u), min(0.999f, v)));
        }
        for (int i = 0; i < FWD; i++) { c.blendPx(fxp + sh + i, fyp, Col(0, 0, 0), 0.18f); c.blendPx(fxp + sh + i, fyp + FHT - 1, Col(0, 0, 0), 0.25f); }
        // timer bar (hard mode)
        if (timeLimit > 0 && !revealed)
        {
            float left = clampf(1 - t / timeLimit, 0, 1);
            for (int i = 0; i < FWD; i++) c.put(fxp + i, 25, i < (int)(left * FWD) ? U'\u2501' : U' ', left < 0.3f ? Col(255, 90, 100) : th.a2);
            c.text(fxp + FWD - 6, 26, to_string((int)(timeLimit - t) + 1) + "s", left < 0.3f ? Col(255, 90, 100) : th.dim);
        }
        // guesses and hints left
        c.text(44, 27, "GUESSES", th.dim);
        for (int i = 0; i < maxG; i++) c.put(52 + i * 2, 27, U'\u2665', i < maxG - wrong ? Col(255, 90, 120) : th.panel2);
        c.text(52 + maxG * 2 + 3, 27, "HINTS LEFT " + to_string(hintsMax - hintsUsed), th.dim);
        for (int i = 0; i < hintsUsed; i++) c.textC(28 + i, "Hint " + to_string(i + 1) + ": " + hintText(i), Col(120, 200, 255));
        if (!msg.empty()) c.textC(31, msg, msgCol);
        if (!revealed)
        {
            drawField(c, 36, 32, 40, "Country: ", tf);
            hintRow(c, 35, { { "ENTER", "guess" }, { "TAB", "hint" }, { "ESC", "give up" } });
        }
        else c.textC(33, "ENTER / click  -  next flag", th.dim);
    }
};

// ===========================================================================
//  GAME 4 : GUESS THE NUMBER  (range bar + heat meter, 3 difficulties)
// ===========================================================================
class NumberScene : public Scene
{
    string name;
    int diff, maxN, hintsMax, attemptLimit, lives, livesStart;
    int target = 0, low = 1, high = 100, score = 0, attempts = 0, lastGuess = -1, hintsUsed = 0;
    TextField tf;
    string msg = "Make your first guess!";
    Col msgCol;
    float heat = 0, heatTarget = 0, t = 0, pauseT = 0;
    bool pausing = false, fail = false;
    void newTarget() { target = rnd(1, maxN); low = 1; high = maxN; attempts = 0; lastGuess = -1; heatTarget = 0; hintsUsed = 0; }
    void finish()
    {
        string n = name; int d = diff;
        goReplace(make_unique<ResultScene>(3, d, score, n, "GAME ENDED", score > 0, [n, d]() { return unique_ptr<Scene>(make_unique<NumberScene>(n, d)); }));
    }
    void hint()
    {
        if (hintsUsed >= hintsMax) { msg = "No hints left!"; msgCol = Col(255, 190, 90); sndBad(); return; }
        hintsUsed++;
        int w = max(2, maxN / 10);
        msg = "HINT: it is between " + to_string(max(1, target - w)) + " and " + to_string(min(maxN, target + w)); msgCol = Col(120, 200, 255); sndSelect();
    }
    void submit()
    {
        if (tf.s.empty()) return;
        int g = atoi(tf.s.c_str());
        tf.s = "";
        if (g == 0) { finish(); return; }
        if (g > maxN) { msg = "Pick a number from 1 to " + to_string(maxN) + "."; msgCol = Col(255, 120, 130); sndBad(); return; }
        lastGuess = g; attempts++;
        if (g == target)
        {
            score++; pausing = true; fail = false; pauseT = 0; msg = "CRACKED IT!"; msgCol = TH().a2; heatTarget = 1;
            sndWin(); fx.rainbowBurst(56, 26, 90, 55); fx.confetti(112, 60);
            return;
        }
        if (g < target) { low = max(low, g + 1); msg = to_string(g) + " is too LOW"; }
        else { high = min(high, g - 1); msg = to_string(g) + " is too HIGH"; }
        int d = std::abs(g - target);
        heatTarget = clampf(1.0f - d / (maxN * 0.5f), 0.04f, 0.98f);
        msgCol = Col(255, 160, 120);
        sndBad();
        if (attemptLimit > 0 && attempts >= attemptLimit)
        {
            lives--; pausing = true; fail = true; pauseT = 0; msg = "Out of attempts! It was " + to_string(target); msgCol = Col(255, 100, 120); sndLose();
        }
    }
public:
    NumberScene(const string& n, int d) : name(n), diff(d), msgCol(255, 255, 255)
    {
        static const int MX[3] = { 50, 100, 1000 }, HM[3] = { 3, 2, 1 }, AL[3] = { 0, 0, 12 };
        maxN = MX[d]; hintsMax = HM[d]; attemptLimit = AL[d]; lives = livesStart = (d == 2) ? 3 : 0;
        tf.maxLen = d == 2 ? 4 : (d == 1 ? 3 : 2); tf.digitsOnly = true;
        newTarget();
    }
    void update(float dt) override
    {
        t += dt;
        heat += (heatTarget - heat) * clampf(dt * 6, 0, 1);
        int k;
        if (pausing)
        {
            pauseT += dt;
            while (in.pop(k)) {}
            if (pauseT > 1.6f)
            {
                pausing = false;
                if (fail && lives <= 0) { finish(); return; }
                newTarget(); msg = "A brand new number is hiding..."; msgCol = TH().text;
            }
            return;
        }
        while (in.pop(k))
        {
            if (k == K_TAB) { hint(); continue; }
            int r = tf.feed(k);
            if (r == 1) submit();
            else if (r == 2) { finish(); return; }
        }
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        gameHeader(c, "Guess the Number");
        Col hc = mix(Col(70, 150, 255), Col(255, 80, 70), heat);
        c.panel(18, 3, 76, 30, th.panel, hc, mix(hc, th.a3, 0.5f));
        c.textC(4, diffsOf(3)[diff], th.dim);
        c.textC(5, "A secret number between 1 and " + to_string(maxN) + " is hiding...", th.dim);
        string st = "SCORE " + to_string(score) + "        ATTEMPTS " + to_string(attempts);
        if (attemptLimit > 0) st += " / " + to_string(attemptLimit);
        c.textC(7, st, th.text);
        if (livesStart > 0) for (int i = 0; i < livesStart; i++) c.put(54 + i * 2, 8, U'\u2665', i < lives ? Col(255, 90, 120) : th.panel2);
        string big = lastGuess < 0 ? "?" : to_string(lastGuess);
        Col bc = hc;
        bigText(c, (c.W - bigWidth(big, 3)) / 2, 10 * 2 + 2, big, 3, 3, [&](int px, int py, int) { return (pausing && !fail) ? rainbow(gTime * 200 + px * 6.0f) : mix(bc, Col(255, 255, 255), (float)((py % 6)) / 14.0f); });
        c.textC(19, (pausing && !fail) ? "FOUND IT" : (lastGuess < 0 ? "" : (heat > 0.9f ? "BURNING!" : heat > 0.72f ? "HOT" : heat > 0.5f ? "WARM" : "COLD")), hc);
        for (int i = 0; i < 50; i++)
        {
            float p = (float)i / 49;
            bool on = p <= heat + 0.001f;
            c.put(31 + i, 21, on ? U'\u2588' : U'\u2591', on ? mix(Col(70, 150, 255), Col(255, 80, 70), p) : th.panel2, th.panel);
        }
        c.text(26, 21, "cold", Col(110, 170, 255)); c.text(82, 21, "hot", Col(255, 110, 100));
        c.text(26, 24, "1", th.dim); c.textR(87, 24, to_string(maxN), th.dim);
        for (int i = 0; i < 60; i++)
        {
            int lo = (int)(i * (float)maxN / 60.0f) + 1, hi = (int)((i + 1) * (float)maxN / 60.0f);
            bool inR = hi >= low && lo <= high;
            c.put(26 + i, 25, inR ? U'\u2588' : U'\u2591', inR ? mix(th.a1, th.a3, (float)i / 60) : th.panel2, th.panel);
        }
        if (lastGuess > 0) c.put(26 + clampi((int)((lastGuess - 1) * 60.0f / maxN), 0, 59), 24, U'\u25BC', th.text);
        c.textC(26, "still possible: " + to_string(low) + " to " + to_string(high) + "        hints left: " + to_string(hintsMax - hintsUsed), th.dim);
        c.textC(28, msg, msgCol);
        drawField(c, 36, 29, 40, "Guess: ", tf);
        hintRow(c, 35, { { "0-9", "type" }, { "ENTER", "guess" }, { "TAB", "hint" }, { "0 / ESC", "end game" } });
    }
};

// ===========================================================================
//  GAME 5 : HANGMAN  (pixel gallows that swings, letter tiles, on-screen keys)
// ===========================================================================
static const char* HM_EASY[] = { "COMET", "ORBIT", "COSMOS", "GRAVITY", "CANYON", "DESERT", "OCEAN", "VALLEY", "EAGLE", "TACO", "BURGER", "WAFFLE", "DRAGON", "HYDRA", "PORTAL", "OXYGEN", "FOSSIL", "ELEMENT", "JUNGLE", "ICEBERG" };
static const char* HM_MED[] = { "ALGORITHM", "COMPILER", "DATABASE", "FIREWALL", "HARDWARE", "KEYBOARD", "NETWORK", "PROTOCOL", "SOFTWARE", "VARIABLE", "ASTEROID", "AVALANCHE", "GLACIER", "PENINSULA", "RAINFOREST", "VOLCANO", "WATERFALL", "BLIZZARD", "ALLIGATOR", "CHAMELEON" };
static const char* HM_HARD[] = { "ENCRYPTION", "BANDWIDTH", "PROCESSOR", "TERMINAL", "RECURSION", "BLACKHOLE", "LIGHTYEAR", "SATELLITE", "SUPERNOVA", "TELESCOPE", "UNIVERSE", "CROISSANT", "BARBECUE", "PINEAPPLE", "SPAGHETTI" };

class HangmanScene : public Scene
{
    string name, secret, shown, msg;
    int diff, wins = 0, fails = 0, hintsLeft = 2, state[26];
    vector<float> revealT;
    Col msgCol;
    bool over = false, won = false, typing = false;
    float t = 0, endT = 0, shakeT = 0;
    TextField tf;
    static const char* ROWS3(int r) { static const char* rows[3] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" }; return rows[r]; }

    void newWord()
    {
        if (diff == 0) secret = HM_EASY[rnd(0, 19)];
        else if (diff == 1) secret = HM_MED[rnd(0, 19)];
        else secret = HM_HARD[rnd(0, 14)];
        shown = string(secret.size(), '_');
        revealT.assign(secret.size(), -1.0f);
        fails = 0; hintsLeft = (diff == 0 ? 3 : (diff == 1 ? 2 : 1)); over = won = typing = false; endT = 0;
        for (int i = 0; i < 26; i++) state[i] = 0;
        msg = "The word has " + to_string(secret.size()) + " letters. Good luck!";
        msgCol = TH().text;
        tf.s = "";
    }
    void finish()
    {
        string n = name; int d = diff;
        goReplace(make_unique<ResultScene>(4, d, wins, n, "SESSION OVER", wins > 0, [n, d]() { return unique_ptr<Scene>(make_unique<HangmanScene>(n, d)); }));
    }
    void reveal(char ch)
    {
        for (size_t i = 0; i < secret.size(); i++)
            if (secret[i] == ch && shown[i] == '_') { shown[i] = ch; revealT[i] = t; }
    }
    void checkEnd()
    {
        if (shown == secret) { over = won = true; wins++; msg = "YOU WON!  The word was " + secret; msgCol = TH().a2; sndWin(); fx.confetti(112, 130); }
        else if (fails >= 6) { over = true; won = false; msg = "GAME OVER  -  the word was " + secret; msgCol = Col(255, 100, 120); sndLose(); }
    }
    void guessLetter(char ch)
    {
        ch = (char)toupper((unsigned char)ch);
        if (ch < 'A' || ch > 'Z') return;
        if (state[ch - 'A'] != 0) { msg = string("You already tried ") + ch; msgCol = Col(255, 190, 90); sndBad(); return; }
        if (secret.find(ch) != string::npos)
        {
            state[ch - 'A'] = 1; reveal(ch); msg = string("Nice! ") + ch + " is in the word."; msgCol = TH().a2; sndPop(3);
            fx.burst(70, 14, 14, TH().a2, 24, 0.5f, 20);
        }
        else { state[ch - 'A'] = 2; fails++; shakeT = 0.3f; msg = string("No ") + ch + " in there."; msgCol = Col(255, 110, 120); sndBad(); }
        checkEnd();
    }
    void useHint()
    {
        if (hintsLeft <= 0) { msg = "No hints left!"; msgCol = Col(255, 190, 90); sndBad(); return; }
        for (size_t i = 0; i < secret.size(); i++)
            if (shown[i] == '_')
            {
                char ch = secret[i]; state[ch - 'A'] = 1; reveal(ch); hintsLeft--;
                msg = string("HINT used - revealed ") + ch; msgCol = Col(120, 200, 255); sndSelect();
                checkEnd();
                return;
            }
    }

public:
    HangmanScene(const string& n, int d) : name(n), diff(d), msgCol(255, 255, 255) { tf.maxLen = 12; newWord(); }
    void update(float dt) override
    {
        t += dt;
        if (shakeT > 0) shakeT -= dt;
        if (over) endT += dt;
        int k;
        while (in.pop(k))
        {
            if (over) { if (k == K_ENTER || k == K_SPACE) newWord(); else if (k == K_ESC) { finish(); return; } continue; }
            if (typing)
            {
                int r = tf.feed(k);
                if (r == 2) { typing = false; tf.s = ""; }
                else if (r == 1)
                {
                    string w;
                    for (size_t i = 0; i < tf.s.size(); i++) w += (char)toupper((unsigned char)tf.s[i]);
                    typing = false; tf.s = "";
                    if (w == secret) { for (size_t i = 0; i < secret.size(); i++) { if (shown[i] == '_') revealT[i] = t; } shown = secret; checkEnd(); }
                    else if (!w.empty()) { fails++; shakeT = 0.3f; msg = "Wrong word! That costs a life."; msgCol = Col(255, 110, 120); sndBad(); checkEnd(); }
                }
                continue;
            }
            if (k == K_ESC) { finish(); return; }
            if (k == '?') useHint();
            else if (k == K_ENTER) { typing = true; tf.s = ""; }
            else if (k < 256 && isalpha(k)) guessLetter((char)k);
        }
        // on-screen keyboard (mouse)
        int len = (int)strlen("QWERTYUIOP");
        (void)len;
        for (int r = 0; r < 3; r++)
        {
            const char* row = ROWS3(r);
            int n = (int)strlen(row), x0 = 44 + (66 - 40) / 2 + r * 2;
            for (int i = 0; i < n; i++)
                if (!over && !typing && in.lclick && in.over(x0 + i * 4, 15 + r * 2, 3, 1)) guessLetter(row[i]);
        }
        if (over && in.lclick) newWord();
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        gameHeader(c, "Hangman");
        // ---- gallows ----
        c.panel(3, 3, 38, 30, th.panel, th.a1, th.a3);
        Col wood = th.light ? Col(150, 105, 70) : Col(214, 168, 110);
        c.linePx(9, 60, 36, 60, wood, 2); c.linePx(15, 60, 15, 14, wood, 2); c.linePx(15, 14, 33, 14, wood, 2); c.linePx(15, 23, 24, 14, wood, 1.5f);
        c.linePx(33, 14, 33, 22, th.dim, 1);
        Col fig = mix(Col(90, 225, 150), Col(255, 90, 100), fails / 6.0f);
        float ang = (over && !won) ? std::sin(gTime * 3.2f) * 0.22f * clampf(endT * 2, 0, 1) : 0;
        if (shakeT > 0) ang += std::sin(shakeT * 60) * 0.12f;
        float cs = std::cos(ang), sn = std::sin(ang);
        auto rot = [&](float x, float y) { float dx = x - 33, dy = y - 22; return std::make_pair(33 + dx * cs - dy * sn, 22 + dx * sn + dy * cs); };
        auto seg = [&](float x0, float y0, float x1, float y1) { auto a = rot(x0, y0), b = rot(x1, y1); c.linePx(a.first, a.second, b.first, b.second, fig, 1.6f); };
        if (fails >= 1) { auto h = rot(33, 28); c.discPx(h.first, h.second, 4.6f, fig); c.discPx(h.first, h.second, 3.2f, th.panel); }
        if (fails >= 2) seg(33, 33, 33, 45);
        if (fails >= 3) seg(33, 36, 26, 42);
        if (fails >= 4) seg(33, 36, 40, 42);
        if (fails >= 5) seg(33, 45, 27, 55);
        if (fails >= 6) seg(33, 45, 39, 55);
        if (over && !won && fails >= 1) { auto h = rot(33, 28); c.put((int)h.first - 1, (int)(h.second / 2), 'x', Col(255, 255, 255)); c.put((int)h.first + 1, (int)(h.second / 2), 'x', Col(255, 255, 255)); }
        // ---- word side ----
        c.panel(44, 3, 66, 30, th.panel, th.a1, th.a3);
        c.text(48, 4, "WORD  (" + string(diff == 0 ? "easy" : diff == 1 ? "medium" : "hard") + ")", th.dim);
        int n = (int)secret.size(), tx0 = 44 + (66 - n * 4 + 1) / 2;
        for (int i = 0; i < n; i++)
        {
            bool vis = shown[i] != '_';
            float since = vis && revealT[i] >= 0 ? t - revealT[i] : 9;
            int yo = since < 0.25f ? -(int)(std::sin(since / 0.25f * PI) * 2) : 0;
            Col bg = vis ? mix(th.a2, th.a1, (float)i / max(1, n - 1)) : th.panel2;
            if (over && !won && vis && state[shown[i] - 'A'] == 0) bg = Col(255, 120, 130);
            c.fillRect(tx0 + i * 4, 6 + yo, 3, 3, bg);
            if (vis) c.put(tx0 + i * 4 + 1, 7 + yo, (char32_t)shown[i], Col(30, 20, 60), bg);
        }
        // misses + hints
        c.text(48, 11, "MISSES", th.dim);
        for (int i = 0; i < 6; i++) c.put(55 + i * 2, 11, U'\u2716', i < fails ? Col(255, 100, 110) : th.panel2);
        c.text(72, 11, "HINTS LEFT " + to_string(hintsLeft) + "    wins " + to_string(wins), th.dim);
        // keyboard
        for (int r = 0; r < 3; r++)
        {
            const char* row = ROWS3(r);
            int cnt = (int)strlen(row), x0 = 44 + (66 - 40) / 2 + r * 2;
            for (int i = 0; i < cnt; i++)
            {
                int s = state[row[i] - 'A'];
                bool hov = in.over(x0 + i * 4, 15 + r * 2, 3, 1) && !over && !typing;
                Col bg = s == 0 ? (hov ? mix(th.panel2, th.a1, 0.5f) : th.panel2) : (s == 1 ? Col(90, 225, 145) : th.panel);
                Col fg = s == 0 ? th.text : (s == 1 ? Col(20, 40, 30) : Col(150, 70, 90));
                c.text(x0 + i * 4, 15 + r * 2, string(" ") + row[i] + " ", fg, bg);
            }
        }
        c.textC(22, msg, msgCol);
        if (typing)
        {
            drawField(c, 56, 24, 40, "Word: ", tf);
            c.textC(28, "ENTER to submit   ESC to cancel", th.dim);
        }
        if (over)
        {
            c.rainbowC(25, won ? "W E L L   D O N E !" : "B E T T E R   L U C K   N E X T   T I M E", gTime * 100);
            c.textC(28, "ENTER / click  next word        ESC  finish session", th.dim);
        }
        hintRow(c, 35, { { "A-Z", "guess" }, { "CLICK", "key" }, { "?", "hint" }, { "ENTER", "whole word" }, { "ESC", "finish" } });
    }
};

// ===========================================================================
//  GAME 6 : MINESWEEPER  (mouse or keyboard, chording, explosion chain)
// ===========================================================================
class MinesScene : public Scene
{
    enum Phase { PLAY, LOST, WON };
    string name;
    int level, size, mines, cw, chh, x0, y0;
    int mine[9][9], rev[9][9], flag[9][9];
    int safeLeft, flags = 0, moves = 0, curR = 0, curC = 0;
    bool first = true;
    Phase phase = PLAY;
    float t = 0, playT = 0, endT = 0, boomT = 0;
    int boomN = 0;
    string msg;
    vector<std::pair<int, int>> boomList;
    bool quit = false;

    bool inb(int r, int c) const { return r >= 0 && r < size && c >= 0 && c < size; }
    int around(int r, int c) const { int n = 0; for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (inb(r + i, c + j) && mine[r + i][c + j]) n++; return n; }
    int flagsAround(int r, int c) const { int n = 0; for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (inb(r + i, c + j) && flag[r + i][c + j]) n++; return n; }
    void placeMines(int sr, int sc)
    {
        int placed = 0;
        while (placed < mines)
        {
            int r = rnd(0, size - 1), c = rnd(0, size - 1);
            if (mine[r][c] || (std::abs(r - sr) <= 1 && std::abs(c - sc) <= 1)) continue;
            mine[r][c] = 1; placed++;
        }
    }
    // recursion: opening an empty cell opens all of its neighbours too
    void openCell(int r, int c)
    {
        if (!inb(r, c) || rev[r][c] || flag[r][c]) return;
        rev[r][c] = 1; safeLeft--;
        float px = (float)(x0 + c * cw + cw / 2), py = (float)((y0 + r * chh) * 2 + chh);
        fx.burst(px, py, 4, Col(255, 255, 255), 14, 0.3f, 10);
        if (around(r, c) == 0) for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) openCell(r + i, c + j);
    }
    void open(int r, int c)
    {
        if (phase != PLAY) return;
        if (flag[r][c]) { msg = "That cell is flagged - unflag it first."; return; }
        if (rev[r][c])
        {
            // chord: a satisfied number opens everything around it
            if (around(r, c) > 0 && flagsAround(r, c) == around(r, c))
                for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) if (inb(r + i, c + j) && !flag[r + i][c + j] && !rev[r + i][c + j]) hit(r + i, c + j);
            return;
        }
        hit(r, c);
    }
    void hit(int r, int c)
    {
        if (phase != PLAY || rev[r][c] || flag[r][c]) return;
        if (first) { placeMines(r, c); first = false; }
        moves++;
        if (mine[r][c]) { lose(r, c); return; }
        openCell(r, c);
        sndPop(min(8, moves / 2));
        if (safeLeft == 0) win();
    }
    void toggleFlag(int r, int c)
    {
        if (phase != PLAY || rev[r][c]) return;
        flag[r][c] = !flag[r][c];
        flags += flag[r][c] ? 1 : -1;
        sndTick();
    }
    void lose(int hr, int hc)
    {
        phase = LOST; endT = 0; boomT = 0; boomN = 0;
        boomList.clear();
        boomList.push_back(std::make_pair(hr, hc));
        for (int r = 0; r < size; r++) for (int c = 0; c < size; c++) if (mine[r][c] && !(r == hr && c == hc)) boomList.push_back(std::make_pair(r, c));
        msg = "BOOM!  You hit a mine.";
    }
    void win()
    {
        phase = WON; endT = 0;
        for (int r = 0; r < size; r++) for (int c = 0; c < size; c++) if (mine[r][c] && !flag[r][c]) { flag[r][c] = 1; flags++; }
        msg = "You cleared the field in " + to_string(moves) + " moves!";
        sndWin(); fx.confetti(112, 150);
    }
    void finish()
    {
        string n = name; int l = level;
        int sc = size * size - mines - safeLeft;
        string head = phase == WON ? "YOU WIN!" : (phase == LOST ? "BOOM!" : "RUN ENDED");
        goReplace(make_unique<ResultScene>(5, l, sc, n, head, phase == WON, [n, l]() { return unique_ptr<Scene>(make_unique<MinesScene>(n, l)); }));
    }
    bool cellAt(int mx, int my, int& r, int& c) const
    {
        if (mx < x0 || my < y0) return false;
        c = (mx - x0) / cw; r = (my - y0) / chh;
        return inb(r, c);
    }
    static Col numColor(int n)
    {
        static const Col cols[9] = { Col(0, 0, 0), Col(30, 100, 230), Col(0, 150, 60), Col(230, 50, 60), Col(120, 50, 200), Col(170, 30, 30), Col(0, 150, 150), Col(60, 60, 70), Col(110, 110, 120) };
        return cols[clampi(n, 0, 8)];
    }

public:
    MinesScene(const string& n, int lv) : name(n), level(lv)
    {
        size = lv == 0 ? 5 : (lv == 1 ? 7 : 9);
        mines = lv == 0 ? 4 : (lv == 1 ? 10 : 18);
        cw = lv == 0 ? 8 : (lv == 1 ? 7 : 6);
        chh = lv == 0 ? 4 : 3;
        x0 = 6 + (54 - size * cw) / 2; y0 = 4 + (27 - size * chh) / 2;
        for (int r = 0; r < 9; r++) for (int c = 0; c < 9; c++) mine[r][c] = rev[r][c] = flag[r][c] = 0;
        safeLeft = size * size - mines;
        msg = "Clear every safe cell without touching a mine!";
    }
    void update(float dt) override
    {
        t += dt;
        if (phase == PLAY && !first) playT += dt;
        if (phase != PLAY)
        {
            endT += dt;
            if (phase == LOST)
            {
                boomT += dt;
                while (boomT > 0.09f && boomN < (int)boomList.size())
                {
                    boomT -= 0.09f;
                    int r = boomList[boomN].first, c = boomList[boomN].second;
                    fx.burst((float)(x0 + c * cw + cw / 2), (float)((y0 + r * chh) * 2 + chh), 34, Col(255, rnd(90, 200), 60), 44, 0.8f, 60);
                    play({ { 140 + rnd(0, 80), 70 } });
                    boomN++;
                }
            }
        }
        int k;
        while (in.pop(k))
        {
            if (k == K_ESC) { quit = true; finish(); return; }
            if (phase != PLAY) { if (k == K_ENTER || k == K_SPACE) { finish(); return; } continue; }
            if (k == K_UP) curR = max(0, curR - 1);
            else if (k == K_DOWN) curR = min(size - 1, curR + 1);
            else if (k == K_LEFT) curC = max(0, curC - 1);
            else if (k == K_RIGHT) curC = min(size - 1, curC + 1);
            else if (k == K_SPACE || k == K_ENTER || k == 'o' || k == 'O') { msg = ""; open(curR, curC); }
            else if (k == 'f' || k == 'F') toggleFlag(curR, curC);
        }
        int r, c;
        if (cellAt(in.mx, in.my, r, c) && phase == PLAY)
        {
            curR = r; curC = c;
            if (in.lclick) { msg = ""; open(r, c); }
            if (in.rclick) toggleFlag(r, c);
        }
        if (phase != PLAY && (in.lclick) && endT > 0.8f) finish();
        if (phase == WON && endT > 2.6f) finish();
        if (phase == LOST && boomN >= (int)boomList.size() && endT > 2.2f + 0.09f * boomList.size()) finish();
    }
    void draw(Canvas& c) override
    {
        const Theme& th = TH();
        drawBackdrop(c, false);
        gameHeader(c, "Minesweeper");
        c.panel(x0 - 3, y0 - 1, size * cw + 6, size * chh + 2, th.panel, th.a1, th.a3);
        for (int r = 0; r < size; r++) for (int cc = 0; cc < size; cc++)
        {
            int cx = x0 + cc * cw, cy = y0 + r * chh;
            bool showMine = mine[r][cc] && ((phase == LOST && boomN > 0 && std::find(boomList.begin(), boomList.begin() + min((int)boomList.size(), boomN), std::make_pair(r, cc)) != boomList.begin() + min((int)boomList.size(), boomN)) || (phase == WON && false));
            bool opened = rev[r][cc] != 0;
            bool light = ((r + cc) % 2 == 0);
            Col base;
            if (opened) base = light ? Col(228, 232, 244) : Col(214, 219, 234);
            else base = light ? Col(122, 134, 184) : Col(106, 118, 168);
            if (showMine) base = Col(238, 76, 96);
            bool cur = (r == curR && cc == curC && phase == PLAY);
            if (cur) base = mix(base, Col(255, 226, 110), 0.75f);
            for (int j = 0; j < chh; j++) for (int i = 0; i < cw; i++)
            {
                Col col = base;
                if (!opened && !showMine)
                {
                    if (j == 0) col = mix(base, Col(255, 255, 255), 0.30f);
                    else if (j == chh - 1) col = shade(base, 0.72f);
                    if (i == cw - 1) col = shade(base, 0.78f);
                    if (i == 0 && j > 0) col = mix(base, Col(255, 255, 255), 0.12f);
                }
                c.put(cx + i, cy + j, U' ', Col(0, 0, 0), col);
            }
            int mx = cx + cw / 2, my = cy + chh / 2;
            if (showMine) c.put(mx, my, U'\u25CF', Col(40, 10, 30), base);
            else if (opened)
            {
                int nn = around(r, cc);
                if (nn > 0) c.put(mx, my, (char32_t)('0' + nn), numColor(nn), base);
            }
            else if (flag[r][cc]) c.put(mx, my, U'\u25B6', Col(235, 40, 70), base);
        }
        // side panel
        c.panel(70, 4, 38, 27, th.panel, th.a1, th.a3);
        c.text(75, 6, "MINES LEFT", th.dim);
        string ml = to_string(max(0, mines - flags));
        bigText(c, 75, 15, ml, 2, 2, [&](int px, int, int) { return mix(Col(255, 120, 130), th.a1, (float)(px % 20) / 20.0f); });
        c.text(75, 12, "", th.dim);
        c.text(75, 12 + 3, "", th.dim);
        c.text(75, 13 + 0, "", th.dim);
        c.text(75, 18, "TIME", th.dim);
        string ts = to_string((int)playT);
        bigText(c, 75, 39, ts, 2, 2, [&](int px, int, int) { return mix(th.a2, th.a3, (float)(px % 24) / 24.0f); });
        c.text(75, 25, "SAFE LEFT  " + to_string(safeLeft), th.text);
        c.text(75, 27, "MOVES      " + to_string(moves), th.text);
        c.text(75, 29, "BEST       " + to_string(bestOf(5, level)), th.dim);
        if (!msg.empty()) c.textC(33, msg, phase == LOST ? Col(255, 110, 120) : (phase == WON ? th.a2 : th.text));
        hintRow(c, 35, { { "ARROWS", "move" }, { "SPACE/L-CLICK", "open" }, { "F/R-CLICK", "flag" }, { "ESC", "finish" } });
    }
};

// ---------------------------------------------------------------------------
//  game launcher + main
// ---------------------------------------------------------------------------
void startGame(int idx, const string& name)
{
    if (idx == 0)
        goReplace(make_unique<ChoiceScene>("Breakout", "Choose a difficulty",
            vector<string>{ "Easy      5 lives, slower ball, wide paddle", "Normal    3 lives", "Hard      2 lives, fast ball, small paddle" },
            [name](int d) { goReplace(make_unique<BreakoutScene>(name, d)); }));
    else if (idx == 1)
        goReplace(make_unique<ChoiceScene>("Connect Four", "Choose who you play against",
            vector<string>{ "Two players", "Computer - Easy     (makes mistakes)", "Computer - Normal   (thinks 3 moves ahead)", "Computer - Hard     (thinks 6 moves ahead)" },
            [name](int o)
            {
                if (o == 0)
                {
                    gLastName = "";
                    goReplace(make_unique<NameEntryScene>("Player 2", [name](const string& n2) { gLastName = name; goReplace(make_unique<ConnectFourScene>(name, n2, 0)); }));
                }
                else goReplace(make_unique<ConnectFourScene>(name, "CPU", o));
            }));
    else if (idx == 2)
        goReplace(make_unique<ChoiceScene>("Guess the Flag", "Choose a difficulty",
            vector<string>{ "Easy      12 famous flags, 5 guesses, 3 hints", "Medium    all flags, 3 guesses, 2 hints", "Hard      10 rounds, 2 guesses, 1 hint, 25s timer" },
            [name](int d) { goReplace(make_unique<FlagScene>(name, d)); }));
    else if (idx == 3)
        goReplace(make_unique<ChoiceScene>("Guess the Number", "Choose a difficulty",
            vector<string>{ "Easy      1 to 50, 3 hints", "Medium    1 to 100, 2 hints", "Hard      1 to 1000, 12 tries per number, 3 lives" },
            [name](int d) { goReplace(make_unique<NumberScene>(name, d)); }));
    else if (idx == 4)
        goReplace(make_unique<ChoiceScene>("Hangman", "Choose a difficulty",
            vector<string>{ "Easy      short words, 3 hints", "Medium    tech and nature words, 2 hints", "Hard      long words, 1 hint" },
            [name](int d) { goReplace(make_unique<HangmanScene>(name, d)); }));
    else
        goReplace(make_unique<ChoiceScene>("Minesweeper", "Choose a level",
            vector<string>{ "Easy      5 x 5    4 mines", "Medium    7 x 7   10 mines", "Hard      9 x 9   18 mines" },
            [name](int l) { goReplace(make_unique<MinesScene>(name, l)); }));
}

#ifdef __EMSCRIPTEN__
// ---------------------------------------------------------------------------
//  web entry points (called from app.js) and the browser main loop
// ---------------------------------------------------------------------------
extern "C"
{
    EMSCRIPTEN_KEEPALIVE void web_key(int vk, int ch, int down) { WebEvent e = { 0, vk, ch, down }; gWebEvents.push_back(e); }
    EMSCRIPTEN_KEEPALIVE void web_mouse(int x, int y, int buttons) { WebEvent e = { 1, x, y, buttons }; gWebEvents.push_back(e); }
    EMSCRIPTEN_KEEPALIVE void web_blur() { WebEvent e = { 2, 0, 0, 0 }; gWebEvents.push_back(e); }
}

static App* gWebApp = nullptr;
static double gWebLast = 0;
static void webFrame()
{
    double now = emscripten_get_now();
    float dt = (float)((now - gWebLast) / 1000.0);
    gWebLast = now;
    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0) dt = 0;
    gTime += dt;
    App& app = *gWebApp;
    in.pump();
    app.syncSize();
    app.tick(dt);
    EM_ASM({ if (window.webPresent) window.webPresent(HEAPU32, $0 >> 2); }, (int)(intptr_t)app.cv.webBuf.data());
    if (!app.running)
    {
        app.shutdown();
        emscripten_cancel_main_loop();
        EM_ASM({ if (window.webQuit) window.webQuit(); });
    }
}

int main()
{
    static App app;
    gWebApp = &app;
    gApp = &app;
    app.init();
    // ?game=N in the page address starts that game directly (the menu stays behind it)
    int direct = EM_ASM_INT({ return (typeof window.arcadianGame === "number") ? window.arcadianGame : -1; });
    if (direct >= 0 && direct < NUM_GAMES)
    {
        app.stack.push_back(make_unique<MenuScene>());
        goPush(make_unique<NameEntryScene>(gameNames[direct], [direct](const string& n) { startGame(direct, n); }));
    }
    else app.stack.push_back(make_unique<IntroScene>());
    gWebLast = emscripten_get_now();
    emscripten_set_main_loop(webFrame, 0, 1);
    return 0;
}
#else
int main()
{
    App app;
    gApp = &app;
    SetConsoleCtrlHandler(onCtrl, TRUE);
    app.init();
    app.stack.push_back(make_unique<IntroScene>());
    app.run();
    app.shutdown();
    return 0;
}
#endif
