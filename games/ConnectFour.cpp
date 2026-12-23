// ============================================================================
//  ARCADIAN  -  Connect Four  (standalone)
//
//  One game from the Arcadian console arcade, as a single self-contained file.
//  24-bit color half-block graphics, keyboard + mouse, three difficulty levels,
//  records saved in %APPDATA%\Arcadian\highscores.txt
//  Plain C++14, Windows 10+ console. Needs a console window of at least 112x36.
//  Enhanced with AI assistance (Claude, by Anthropic).
// ============================================================================
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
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
    HANDLE out;

    Canvas(int w, int h) : W(w), H(h), cur(w * h), prev(w * h) { out = GetStdHandle(STD_OUTPUT_HANDLE); }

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

#define INTRO_SUB gameNames[GAME_ID]
static const int GAME_ID = 1;

// ---------------------------------------------------------------------------
//  input: keyboard events, real held-key state, and the mouse
// ---------------------------------------------------------------------------
static const int K_UP = 1000, K_DOWN = 1001, K_LEFT = 1002, K_RIGHT = 1003;
static const int K_ENTER = 13, K_ESC = 27, K_BACK = 8, K_TAB = 9, K_SPACE = 32;

struct Input
{
    HANDLE hin = NULL;
    DWORD oldMode = 0;
    std::deque<int> keys;
    bool held[256];
    int mx = -1, my = -1;              // mouse, in canvas cells
    bool lclick = false, rclick = false, lheld = false, rheld = false;
    int offX = 0, offY = 0;            // window offset of the canvas (set by App)

    Input() { for (int i = 0; i < 256; i++) held[i] = false; }
    void init()
    {
        hin = GetStdHandle(STD_INPUT_HANDLE);
        GetConsoleMode(hin, &oldMode);
        SetConsoleMode(hin, ENABLE_EXTENDED_FLAGS | ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT | ENABLE_PROCESSED_INPUT);
    }
    void restore() { if (hin) SetConsoleMode(hin, oldMode); }
    void pump()
    {
        lclick = rclick = false;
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
                    WORD vk = k.wVirtualKeyCode;
                    if (vk < 256) held[vk] = k.bKeyDown != 0;
                    if (!k.bKeyDown) continue;
                    if (vk == VK_UP) keys.push_back(K_UP);
                    else if (vk == VK_DOWN) keys.push_back(K_DOWN);
                    else if (vk == VK_LEFT) keys.push_back(K_LEFT);
                    else if (vk == VK_RIGHT) keys.push_back(K_RIGHT);
                    else
                    {
                        int ch = (int)k.uChar.UnicodeChar;
                        if (ch == K_ENTER || ch == K_ESC || ch == K_BACK || ch == K_TAB || ch >= 32) keys.push_back(ch);
                    }
                }
                else if (r[i].EventType == MOUSE_EVENT)
                {
                    const MOUSE_EVENT_RECORD& m = r[i].Event.MouseEvent;
                    mx = m.dwMousePosition.X - offX;
                    my = m.dwMousePosition.Y - offY;
                    bool l = (m.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) != 0;
                    bool rr = (m.dwButtonState & RIGHTMOST_BUTTON_PRESSED) != 0;
                    if (l && !lheld) lclick = true;
                    if (rr && !rheld) rclick = true;
                    lheld = l; rheld = rr;
                }
                else if (r[i].EventType == FOCUS_EVENT && !r[i].Event.FocusEvent.bSetFocus)
                {
                    for (int q = 0; q < 256; q++) held[q] = false;
                    lheld = rheld = false;
                }
            }
        }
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
void saveScores()
{
    string tmp = gSavePath + ".tmp";
    {
        std::ofstream f(tmp.c_str(), std::ios::trunc);
        for (size_t i = 0; i < gScores.size(); i++) f << gScores[i].key << ": " << gScores[i].best << " " << gScores[i].holder << "\n\n";
        f.flush();
        gSaveFailed = !f.good();
    }
    if (!gSaveFailed && !MoveFileExA(tmp.c_str(), gSavePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) gSaveFailed = true;
}
static void applyScore(const string& key, int best, const string& holder)
{
    int i = findScore(key);
    if (i >= 0 && best > gScores[i].best) { gScores[i].best = best; gScores[i].holder = holder; }
}
static void readScoreFile(const string& path)
{
    std::ifstream f(path.c_str());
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
void loadScores()
{
    gScores.clear();
    for (int g = 0; g < NUM_GAMES; g++)
        for (size_t d = 0; d < diffsOf(g).size(); d++) { ScoreEntry e = { scoreKey(g, (int)d), 0, "-" }; gScores.push_back(e); }
    gSavePath = scoreDir() + "\\highscores.txt";
    readScoreFile(gSavePath);
    readScoreFile("highscores.txt");                 // old files from the previous versions
    readScoreFile(exeDir() + "\\highscores.txt");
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
            auto el = std::chrono::duration<float>(std::chrono::steady_clock::now() - frameStart).count();
            int ms = (int)((1.0f / 60 - el) * 1000);
            Sleep(ms > 1 ? ms : 1);
        }
    }
};
App* gApp = nullptr;

void goPush(unique_ptr<Scene> s) { gApp->pend = App::PUSH; gApp->pendScene = std::move(s); }
void goPop() { gApp->pend = App::POP; }
void goReplace(unique_ptr<Scene> s) { gApp->pend = App::REPLACE; gApp->pendScene = std::move(s); }
void goHome() { gApp->pend = App::HOME; }

static BOOL WINAPI onCtrl(DWORD)
{
    DWORD n;
    const wchar_t* s = L"\x1b[0m\x1b[?25h\x1b[?1049l";
    WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)wcslen(s), &n, NULL);
    return FALSE;
}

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

class SoloMenuScene : public Scene
{
    int sel = 0;
    float selY = 0;
    void activate(int i);
public:
    void update(float dt) override
    {
        selY += (sel - selY) * clampf(dt * 14, 0, 1);
        int k;
        while (in.pop(k))
        {
            if (k == K_UP) { sel = (sel + 2) % 3; sndTick(); }
            else if (k == K_DOWN) { sel = (sel + 1) % 3; sndTick(); }
            else if (k == K_ENTER || k == K_SPACE) { activate(sel); return; }
            else if (k == 'p' || k == 'P' || k == '1') { sel = 0; activate(0); return; }
            else if (k == 'l' || k == 'L' || k == '2') { sel = 1; activate(1); return; }
            else if (k == 't' || k == 'T') { gTheme = (gTheme + 1) % 3; gApp->needClear = true; sndSelect(); }
            else if (k == 'm' || k == 'M') { gMute = !gMute; }
            else if (k == K_ESC || k == 'q' || k == 'Q' || k == '3') { activate(2); return; }
        }
        for (int i = 0; i < 3; i++)
            if (in.over(30, 17 + i * 3, 52, 3))
            {
                if (sel != i) { sel = i; sndTick(); }
                if (in.lclick) { activate(i); return; }
            }
    }
    void draw(Canvas& c) override
    {
        const Theme& t = TH();
        drawBackdrop(c, true);
        string nm;
        for (size_t i = 0; i < gameNames[GAME_ID].size(); i++) nm += (char)toupper((unsigned char)gameNames[GAME_ID][i]);
        int off = (int)(std::sin(gTime * 2.6f) * 1.6f);
        bigRainbowC(c, 4 + off, nm, 1, 2, gTime * 90);
        c.rainbowC(1, "A R C A D I A N", gTime * 90);
        c.textC(11, gameTags[GAME_ID], t.dim);
        int bd = 0, bv = bestAny(GAME_ID, bd);
        if (bv > 0) c.textC(13, "BEST  " + to_string(bv) + "   " + holderOf(GAME_ID, bd) + " (" + diffsOf(GAME_ID)[bd] + ")", t.a1);
        else c.textC(13, "no record yet - set the first one", t.dim);
        c.panel(28, 15, 56, 13, t.panel, t.a1, t.a3);
        int hy = 17 + (int)(selY * 3 + 0.5f);
        for (int x = 30; x < 82; x++)
        {
            Col col = mix(t.a1, t.a3, (float)(x - 30) / 52.0f);
            col = mix(t.panel, col, 0.38f + 0.12f * std::sin(gTime * 4 + x * 0.1f));
            c.fillRect(x, hy, 1, 2, col);
        }
        const char* labels[3] = { "Play", "Hall of Fame", "Quit" };
        const char* keys[3] = { "P", "L", "Q" };
        for (int i = 0; i < 3; i++)
        {
            int y = 17 + i * 3;
            bool on = (i == sel);
            Col txt = on ? (t.light ? Col(40, 20, 80) : Col(255, 255, 255)) : t.text;
            c.text(32, y, string(" ") + keys[i] + " ", on ? t.panel : t.text, on ? t.a1 : t.panel2);
            c.text(38, y, labels[i], txt);
        }
        hintRow(c, 33, { { "UP/DOWN", "move" }, { "ENTER", "select" }, { "T", string("theme: ") + t.name }, { "M", gMute ? "unmute" : "mute" }, { "ESC", "quit" } });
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
        for (int g = GAME_ID; g <= GAME_ID; g++)
        {
            float p = easeOutCubic(clampf(t / 0.5f, 0, 1));
            int y = 14, x = 9 - (int)((1 - p) * 60);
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
    if (t > 3.0f || skip) goReplace(make_unique<SoloMenuScene>());
}


void SoloMenuScene::activate(int i)
{
    sndSelect();
    if (i == 0) goPush(make_unique<NameEntryScene>(gameNames[GAME_ID], [](const string& n) { startGame(GAME_ID, n); }));
    else if (i == 1) goPush(make_unique<LeaderboardScene>());
    else goPop();
}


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

// ---------------------------------------------------------------------------
//  launcher + main
// ---------------------------------------------------------------------------
void startGame(int, const string& name)
{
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
}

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
