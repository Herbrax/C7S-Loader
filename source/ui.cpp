#include <switch.h>

#include <algorithm>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "imgui.h"
#include "raster.h"

extern "C" {
#include "app.h"
#include "artemis.h"
#include "seedsow.h"
#include "carry.h"
#include "c7s.h"
#include "debuglog.h"
#include "httpd.h"
#include "ldn_route.h"
#include "library.h"
#include "remote_js.h"
#include "live.h"
#include "record.h"
#include "settings.h"
#include "temp_ftp.h"
#include "update.h"
#include "switch_init.h"
#include "usb_composite.h"
#include "usb_worker.h"

extern "C" const char *c7s_preview_text(void);
}

extern "C" {
extern const unsigned char font_regular_ttf[];
extern const unsigned long font_regular_ttf_size;
extern const unsigned char font_bold_ttf[];
extern const unsigned long font_bold_ttf_size;
extern const unsigned char font_mono_ttf[];
extern const unsigned long font_mono_ttf_size;
}

namespace platform {
ImFont *font_regular = nullptr;
ImFont *font_bold = nullptr;
ImFont *font_mono = nullptr;
bool g_windowed = false;
float g_density = 1.0f;
}  // namespace platform

namespace {

constexpr float W = 1920.0f;
constexpr float H = 1080.0f;
constexpr float MARGIN = 36.0f;
constexpr float GAP = 24.0f;
constexpr float TOP = 104.0f;
constexpr float BOTTOM = 92.0f;
constexpr float LIST_X = MARGIN;
constexpr float LIST_Y = TOP + 14.0f;
constexpr float LIST_W = 1120.0f;
constexpr float LIST_H = H - BOTTOM - LIST_Y - 14.0f;
constexpr float SIDE_X = LIST_X + LIST_W + GAP;
constexpr float SIDE_W = W - MARGIN - SIDE_X;
constexpr float SIDE_Y = LIST_Y;
constexpr float SIDE_H = LIST_H;
constexpr float ROW_H = 88.0f;
constexpr float ROW_GAP = 12.0f;
constexpr float ROW_TOP = 96.0f;

enum Action {
    ACT_NONE,
    ACT_UP,
    ACT_DOWN,
    ACT_LEFT,
    ACT_RIGHT,
    ACT_CROSS,
    ACT_CIRCLE,
    ACT_SQUARE,
    ACT_TRIANGLE,
    ACT_L1,
    ACT_L2,
    ACT_R1,
    ACT_OPTIONS,
    ACT_TOUCHPAD,
};

namespace draw {
const ImU32 BG = IM_COL32(11, 18, 32, 255);
const ImU32 PANEL = IM_COL32(18, 26, 43, 255);
const ImU32 PANEL2 = IM_COL32(25, 35, 58, 255);
const ImU32 LINE = IM_COL32(38, 50, 77, 255);
const ImU32 TEXT = IM_COL32(232, 237, 245, 255);
const ImU32 MUTED = IM_COL32(142, 154, 179, 255);
const ImU32 ACCENT = IM_COL32(47, 140, 255, 255);
const ImU32 ACCENT2 = IM_COL32(255, 196, 64, 255);
const ImU32 OK = IM_COL32(60, 207, 145, 255);
const ImU32 ERR = IM_COL32(255, 107, 107, 255);
const ImU32 SEL = IM_COL32(36, 70, 122, 255);
const ImU32 RED = IM_COL32(227, 38, 54, 255);
const ImU32 RED_HOT = IM_COL32(255, 64, 82, 255);
const ImU32 GOLD = IM_COL32(217, 182, 94, 255);
const ImU32 WHITE = IM_COL32(255, 255, 255, 255);

ImDrawList *dl() { return ImGui::GetBackgroundDrawList(); }

ImFont *pick(bool bold) { return bold ? platform::font_bold : platform::font_regular; }

ImVec2 text_size(float size, const char *t, bool bold = false) {
    return pick(bold)->CalcTextSizeA(size, FLT_MAX, 0, t);
}

void text(float x, float y, float size, ImU32 col, const char *t, bool bold = false) {
    dl()->AddText(pick(bold), size, ImVec2(x, y), col, t);
}

void text_clip(float x, float y, float size, ImU32 col, const char *t, float max_w,
               bool bold = false) {
    ImFont *f = pick(bold);
    if (f->CalcTextSizeA(size, FLT_MAX, 0, t).x <= max_w) {
        dl()->AddText(f, size, ImVec2(x, y), col, t);
        return;
    }
    float ell = f->CalcTextSizeA(size, FLT_MAX, 0, "...").x;
    const char *end = t + strlen(t);
    while (end > t && f->CalcTextSizeA(size, FLT_MAX, 0, t, end).x + ell > max_w) {
        end--;
        while (end > t && ((unsigned char)*end & 0xC0) == 0x80) end--;
    }
    dl()->AddText(f, size, ImVec2(x, y), col, t, end);
    float w = f->CalcTextSizeA(size, FLT_MAX, 0, t, end).x;
    dl()->AddText(f, size, ImVec2(x + w, y), col, "...");
}

void rect(float x, float y, float w, float h, ImU32 col, float rounding = 0) {
    dl()->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), col, rounding);
}

void frame(float x, float y, float w, float h, ImU32 col, float rounding = 0, float thick = 2) {
    dl()->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), col, rounding, ImDrawFlags_None, thick);
}

float button(float x, float y, float s, Action a) {
    ImDrawList *d = dl();
    const float r = s / 2;
    const ImVec2 c(x + r, y + r);
    const char *label = nullptr;
    switch (a) {
        case ACT_CROSS:
        case ACT_CIRCLE:
        case ACT_SQUARE:
        case ACT_TRIANGLE: {
            const char *letter = a == ACT_CROSS ? "A" : a == ACT_CIRCLE ? "B" : a == ACT_SQUARE ? "Y" : "X";
            ImU32 col = a == ACT_CROSS   ? IM_COL32(124, 168, 255, 255)
                        : a == ACT_CIRCLE ? IM_COL32(255, 107, 129, 255)
                        : a == ACT_SQUARE ? IM_COL32(241, 154, 222, 255)
                                          : IM_COL32(63, 224, 181, 255);
            d->AddCircleFilled(c, r, IM_COL32(32, 44, 70, 255), 32);
            d->AddCircle(c, r - 1.5f, col, 32, 2.0f);
            float fs = s * 0.58f;
            ImVec2 ts = text_size(fs, letter, true);
            d->AddText(platform::font_bold, fs, ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), col, letter);
            return s;
        }
        case ACT_OPTIONS:
        case ACT_TOUCHPAD: {
            const float bar = s * 0.17f, arm = s * 0.27f;
            const ImU32 face = IM_COL32(206, 216, 232, 255), ink = IM_COL32(16, 24, 40, 255);
            d->AddCircleFilled(c, r, face, 32);
            d->AddRectFilled(ImVec2(c.x - arm, c.y - bar / 2), ImVec2(c.x + arm, c.y + bar / 2), ink,
                             bar * 0.35f);
            if (a == ACT_OPTIONS) {
                d->AddRectFilled(ImVec2(c.x - bar / 2, c.y - arm), ImVec2(c.x + bar / 2, c.y + arm), ink,
                                 bar * 0.35f);
            }
            return s;
        }
        case ACT_L1: label = "L"; break;
        case ACT_L2: label = "ZL"; break;
        case ACT_R1: label = "R"; break;
        case ACT_UP:
        case ACT_DOWN:
        case ACT_LEFT:
        case ACT_RIGHT: {
            float t = s * 0.28f;
            ImU32 dim = IM_COL32(60, 74, 104, 255);
            d->AddRectFilled(ImVec2(c.x - t / 2, y + 2), ImVec2(c.x + t / 2, y + s - 2), dim, 3);
            d->AddRectFilled(ImVec2(x + 2, c.y - t / 2), ImVec2(x + s - 2, c.y + t / 2), dim, 3);
            ImU32 on = TEXT;
            if (a == ACT_UP || a == ACT_DOWN) {
                d->AddRectFilled(ImVec2(c.x - t / 2, y + 2), ImVec2(c.x + t / 2, y + s - 2), on, 3);
            } else {
                d->AddRectFilled(ImVec2(x + 2, c.y - t / 2), ImVec2(x + s - 2, c.y + t / 2), on, 3);
            }
            return s;
        }
        default: return 0;
    }
    float fs = s * 0.52f;
    ImVec2 ts = text_size(fs, label, true);
    float w = ts.x + s * 0.7f;
    if (w < s * 0.8f) w = s * 0.8f;
    d->AddRectFilled(ImVec2(x, y + s * 0.10f), ImVec2(x + w, y + s * 0.90f),
                     IM_COL32(206, 216, 232, 255), s * 0.32f);
    d->AddText(platform::font_bold, fs, ImVec2(x + (w - ts.x) / 2, y + (s - ts.y) / 2),
               IM_COL32(16, 24, 40, 255), label);
    return w;
}

float hint(float x, float y, Action a, const char *caption) {
    const float s = 44;
    float w = button(x, y, s, a);
    if (w <= 0) return 0;
    text(x + w + 12, y + (s - 30) / 2 - 1, 30, MUTED, caption);
    return w + 12 + text_size(30, caption).x + 34;
}


float wordmark(float x, float y, float size) {
    ImDrawList *d = dl();
    const char *a = "C7S";
    const char *b = "-Loader";
    float cx = x;
    for (const char *p = a; *p; p++) {
        char c[2] = {*p, 0};
        d->AddText(platform::font_mono, size, ImVec2(cx, y), IM_COL32(245, 243, 236, 255), c);
        cx += platform::font_mono->CalcTextSizeA(size, FLT_MAX, 0, c).x - 0.02f * size;
    }
    for (const char *p = b; *p; p++) {
        char c[2] = {*p, 0};
        d->AddText(platform::font_mono, size, ImVec2(cx, y), GOLD, c);
        cx += platform::font_mono->CalcTextSizeA(size, FLT_MAX, 0, c).x - 0.02f * size;
    }
    return cx - x;
}

void panel(float x, float y, float w, float h) {
    rect(x, y, w, h, PANEL, 16);
    frame(x, y, w, h, LINE, 16, 1.5f);
}

float pill(float x, float y, const char *label, ImU32 dot) {
    ImVec2 ts = text_size(22, label, true);
    const float w = ts.x + 50, h = 40;
    rect(x, y, w, h, PANEL2, 20);
    frame(x, y, w, h, LINE, 20, 1.0f);
    dl()->AddCircleFilled(ImVec2(x + 20, y + h / 2), 6, dot, 12);
    text(x + 34, y + (h - ts.y) / 2 - 1, 22, TEXT, label, true);
    return w;
}

void red_button(float x, float y, float w, float h, const char *label, bool focused) {
    ImDrawList *d = dl();
    if (focused) d->AddRectFilled(ImVec2(x - 6, y - 6), ImVec2(x + w + 6, y + h + 6),
                                  IM_COL32(255, 255, 255, 26), h * 0.18f);
    d->AddRectFilled(ImVec2(x, y + 6), ImVec2(x + w, y + h + 6), IM_COL32(0, 0, 0, 90), h * 0.16f);
    d->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), RED, h * 0.16f);
    if (focused) d->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(255, 255, 255, 210),
                            h * 0.16f, ImDrawFlags_None, 3.0f);
    ImVec2 ts = text_size(48, label, true);
    d->AddText(platform::font_bold, 48, ImVec2(x + (w - ts.x) / 2, y + (h - ts.y) / 2 - 2), WHITE,
               label);
}

void accent_button(float x, float y, float w, float h, const char *label, bool focused) {
    rect(x, y, w, h, focused ? ACCENT : PANEL2, 12);
    frame(x, y, w, h, focused ? WHITE : LINE, 12, focused ? 2.5f : 1.5f);
    ImVec2 ts = text_size(30, label, true);
    text(x + (w - ts.x) / 2, y + (h - ts.y) / 2, 30, focused ? WHITE : TEXT, label, true);
}

void file_icon(float x, float y, float s, ImU32 col) {
    ImDrawList *d = dl();
    float w = s * 0.72f;
    float fold = s * 0.24f;
    float x0 = x + (s - w) / 2;
    d->AddRectFilled(ImVec2(x0, y + s * 0.08f), ImVec2(x0 + w - fold, y + s * 0.92f), col, 2);
    d->AddRectFilled(ImVec2(x0, y + s * 0.08f + fold), ImVec2(x0 + w, y + s * 0.92f), col, 2);
    d->AddTriangleFilled(ImVec2(x0 + w - fold, y + s * 0.08f), ImVec2(x0 + w, y + s * 0.08f + fold),
                         ImVec2(x0 + w - fold, y + s * 0.08f + fold), IM_COL32(200, 210, 228, 255));
}

void spinner(float cx, float cy, float r, ImU32 col) {
    float t = (float)ImGui::GetTime() * 6.0f;
    ImDrawList *d = dl();
    d->PathClear();
    d->PathArcTo(ImVec2(cx, cy), r, t, t + 4.2f, 24);
    d->PathStroke(col, ImDrawFlags_None, 4.0f);
}
}  // namespace draw

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool hit(float tx, float ty) const { return w > 0 && h > 0 && tx >= x && tx <= x + w && ty >= y && ty <= y + h; }
};

struct Input {
    bool up = false, down = false, left = false, right = false;
    bool a = false, b = false, x = false, y = false, plus = false, minus = false;
    bool l = false, r = false, zl = false, zr = false;
    bool plus_held = false;
    bool minus_held = false;
    bool touch = false;
    bool touch_down = false, touch_up = false, touch_held = false;
    float tx = 0, ty = 0;
};

struct Hint {
    Action a;
    const char *text;
};

// ---- layout ----
constexpr float TABS_Y = 28.0f;
constexpr float CONTENT_Y = TOP + 24.0f;
constexpr float CONTENT_H = H - BOTTOM - CONTENT_Y - 24.0f;
constexpr float COL_GAP = 24.0f;
constexpr float SEND_LIST_W = 1120.0f;

enum Tab { TAB_SEND = 0, TAB_LIVE = 1, TAB_CONNECT = 2, TAB_LDN = 3, TAB_JS = 4, TAB_ARTEMIS = 5, TAB_SEEDSOW = 6, TAB_HOME = 7 };
static const int TAB_COUNT = 7;
enum Overlay { OV_NONE, OV_RUNNING, OV_RESULT };
enum LiveView { LV_KBD, LV_PAD };
enum Mode { MODE_TEXT, MODE_SCRIPT, MODE_CHAT, MODE_JS, MODE_SLE, MODE_ARTEMIS, MODE_UNKNOWN };

NWindow *g_win = nullptr;
Framebuffer g_fb;
bool g_fb_ready = false;
PadState g_pad;
bool g_touch_ready = false;
uint64_t g_last_frame = 0;
uint64_t g_prev_buttons = 0;
bool g_prev_touch = false;
uint64_t g_plus_start = 0;

Tab g_tab = TAB_HOME;
Overlay g_overlay = OV_NONE;
LiveView g_liveview = LV_KBD;

C7sEntry g_entries[64];
Mode g_modes[64];
int g_count = 0;
int g_cursor = 0;
int g_first = 0;
uint64_t g_last_refresh = 0;
bool g_quit = false;
char g_toast[192] = {0};
uint64_t g_toast_until = 0;

char g_preview[8][160];
int g_preview_count = 0;
char g_preview_name[160] = {0};

Rect g_tab_rects[8];

static int  g_home_sel = 0;
static unsigned g_pre_seen = 0;
static int  g_pre_modal = 0;      /* 1 LDN, 2 JS(net), 3 Seedsow(net) */
static bool g_usb_modal = false;
static Rect g_home_rects[7];
static Rect g_rail_rects[4];
static Rect g_modal_close;
static inline bool usb_link_ready(const UsbCompositeStatus *u) {
    return u && u->initialized && u->pad_ready && u->kbd_ready;
}
Rect g_ldn_scan_rect;
Rect g_ldn_send_rect;
Rect g_ldn_test_rect;
Rect g_ldn_js_rect;    // stage 3: jump to the JS Payload tab
Rect g_ldn_row_rects[24];
int g_ldn_row_ent[24];   // network row -> scan item index
int g_ldn_row_count = 0;
int g_ldn_selected = 0;
Rect g_ldn_pay_rects[64];
int g_ldn_pay_ent[64];   // payload row -> g_entries index
int g_ldn_pay_count = 0;
int g_ldn_pay_sel = 0;   // focused payload row (d-pad)
char g_ldn_pay_name[128] = {0};  // selected payload file name

// ---- LDN / JS redesign: focus + modal state ----
// Which column holds the d-pad focus: the file/lobby list, or the action
// buttons on the right. Left/Right toggles it; Up/Down moves within it.
enum ColFocus { COL_LIST = 0, COL_ACTIONS = 1 };
int g_ldn_focus = COL_LIST;
int g_ldn_act = 0;             // focused action-button index
int g_ldn_act_count = 0;
Rect g_ldn_act_rects[4];
enum LdnModal { LM_NONE = 0, LM_LEAVE = 1 };
int g_ldn_modal = LM_NONE;
int g_ldn_modal_sel = 0;       // 0 = Stay, 1 = Leave
int g_ldn_pending_tab = -1;    // tab to open after confirming leave (-1 = stay)
int g_ldn_err_sel = 0;         // join-failed overlay: 0 = Try again, 1 = Back
Rect g_ldn_err_rects[2];
Rect g_ldn_modal_rects[2];
uint64_t g_ldn_scan_at = 0;    // when the last scan completed (for "N s ago")

// ---- JS Payload tab ----
Rect g_js_scan_rect;
Rect g_js_reset_rect;
Rect g_js_send_rect;
Rect g_js_row_rects[64];
char g_js_names[64][128];
int g_js_count = 0;
int g_js_selected = 0;
static int g_js_finder_sel = 0;
static Rect g_js_finder_rects[16];
static Rect g_js_finder_scan;
static Rect g_js_finder_connect;
int g_js_first = 0;
int g_js_focus = COL_LIST;       // list vs the Send button
uint64_t g_js_refresh_at = 0;    // throttle directory listing

Rect g_web_rect;
Rect g_menu_item_rects[8];
int g_menu_item_count = 0;
int g_menu_sel = 0;
enum MenuPage { MENU_NONE, MENU_ROOT, MENU_SETTINGS, MENU_ABOUT };
MenuPage g_menu = MENU_NONE;
uint64_t g_minus_start = 0;
Rect g_row_rects[64];
Rect g_start_rect;
Rect g_refresh_rect;
Rect g_cancel_rect;
Rect g_back_rect;
Rect g_again_rect;
Rect g_port_rect;
Rect g_ktest_rect;
Rect g_kbdtab_rect;
Rect g_padtab_rect;

enum LiveKind { LK_KEY, LK_MOD, LK_PAD, LK_HAT, LK_SHORTCUT, LK_CARRY, LK_RELEASE, LK_RECORD };
struct LiveKey {
    Rect r;
    const char *label;
    LiveKind kind;
    uint8_t mod;
    uint8_t key;
    uint16_t bit;
    uint8_t hat;
};
LiveKey g_live_keys[128];
int g_live_key_count = 0;
int g_live_active = -1;
uint8_t g_live_mods = 0;
C7sPadReport g_live_pad;

uint64_t ticks_ms() { return armTicksToNs(armGetSystemTick()) / 1000000ull; }

void set_toast(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(g_toast, sizeof(g_toast), fmt, args);
    va_end(args);
    g_toast_until = ticks_ms() + 3500;
}

bool gfx_init() {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&g_pad);
    hidInitializeTouchScreen();
    g_touch_ready = true;

    g_win = nwindowGetDefault();
    if (!g_win) return false;
    if (R_FAILED(framebufferCreate(&g_fb, g_win, (u32)W, (u32)H, PIXEL_FORMAT_RGBA_8888, 2))) return false;
    if (R_FAILED(framebufferMakeLinear(&g_fb))) {
        framebufferClose(&g_fb);
        return false;
    }
    g_fb_ready = true;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = ImVec2(W, H);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.BackendRendererName = "c7s-raster";

    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = cfg.OversampleV = 2;
    platform::font_regular = io.Fonts->AddFontFromMemoryTTF((void *)font_regular_ttf, (int)font_regular_ttf_size, 40.0f, &cfg);
    platform::font_bold = io.Fonts->AddFontFromMemoryTTF((void *)font_bold_ttf, (int)font_bold_ttf_size, 52.0f, &cfg);
    platform::font_mono = io.Fonts->AddFontFromMemoryTTF((void *)font_mono_ttf, (int)font_mono_ttf_size, 52.0f, &cfg);
    g_last_frame = ticks_ms();
    return platform::font_regular && platform::font_bold && platform::font_mono;
}

void gfx_shutdown() {
    if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
    if (g_fb_ready) {
        framebufferClose(&g_fb);
        g_fb_ready = false;
    }
    g_win = nullptr;
}

void frame_begin() {
    ImGuiIO &io = ImGui::GetIO();
    uint64_t now = ticks_ms();
    io.DeltaTime = now > g_last_frame ? (float)(now - g_last_frame) / 1000.0f : 1.0f / 60.0f;
    g_last_frame = now;
    io.DisplaySize = ImVec2(W, H);
    ImGui::NewFrame();
}

void frame_end() {
    ImGui::Render();
    ImDrawData *data = ImGui::GetDrawData();
    raster::update_textures(data);
    u32 stride = 0;
    uint32_t *dst = (uint32_t *)framebufferBegin(&g_fb, &stride);
    if (!dst) return;
    raster::render(data, raster::Target{dst, (int)W, (int)H, (int)(stride / 4)}, IM_COL32(11, 18, 32, 255));
    framebufferEnd(&g_fb);
}

Input poll_input() {
    Input in;
    if (!appletMainLoop()) {
        g_quit = true;
        return in;
    }
    padUpdate(&g_pad);
    uint64_t cur = padGetButtons(&g_pad);
    uint64_t down = cur & ~g_prev_buttons;
    g_prev_buttons = cur;

    in.up = (down & HidNpadButton_AnyUp) != 0;
    in.down = (down & HidNpadButton_AnyDown) != 0;
    in.left = (down & HidNpadButton_AnyLeft) != 0;
    in.right = (down & HidNpadButton_AnyRight) != 0;
    in.a = (down & HidNpadButton_A) != 0;
    in.b = (down & HidNpadButton_B) != 0;
    in.x = (down & HidNpadButton_X) != 0;
    in.y = (down & HidNpadButton_Y) != 0;
    in.l = (down & HidNpadButton_L) != 0;
    in.r = (down & HidNpadButton_R) != 0;
    in.zl = (down & HidNpadButton_ZL) != 0;
    in.zr = (down & HidNpadButton_ZR) != 0;
    in.plus = (down & HidNpadButton_Plus) != 0;
    in.plus_held = (cur & HidNpadButton_Plus) != 0;
    in.minus = (down & HidNpadButton_Minus) != 0;
    in.minus_held = (cur & HidNpadButton_Minus) != 0;

    HidTouchScreenState ts{};
    bool has_touch = g_touch_ready && hidGetTouchScreenStates(&ts, 1) && ts.count > 0;
    if (has_touch) {
        in.touch = !g_prev_touch;
        in.touch_down = in.touch;
        in.touch_held = true;
        in.tx = (float)ts.touches[0].x * (W / 1280.0f);
        in.ty = (float)ts.touches[0].y * (H / 720.0f);
    } else {
        in.touch_up = g_prev_touch;
    }
    g_prev_touch = has_touch;
    carry_update_pad(&g_pad);
    return in;
}

// Primary mode shown as the list tag. A file can carry two types; for the
// single tag we surface Script > Civ7LDN > Text.
Mode mode_from_types(int types) {
    if (types & C7S_TYPE_ARTEMIS) return MODE_ARTEMIS;
    if (types & C7S_TYPE_SLE) return MODE_SLE;
    if (types & C7S_TYPE_JS) return MODE_JS;
    if (types & C7S_TYPE_SCRIPT) return MODE_SCRIPT;
    if (types & C7S_TYPE_CIV7LDN) return MODE_CHAT;
    if (types & C7S_TYPE_TEXT) return MODE_TEXT;
    return MODE_UNKNOWN;
}
Mode mode_of(const char *path, const C7sEntry &e) {
    (void)path;
    return mode_from_types(e.types);
}

void refresh_preview() {
    g_preview_count = 0;
    g_preview_name[0] = 0;
    if (g_count <= 0 || g_cursor < 0 || g_cursor >= g_count) return;
    const C7sEntry &e = g_entries[g_cursor];
    char path[512];
    if (snprintf(path, sizeof(path), "%s/%s", C7S_DIR, e.name) >= (int)sizeof(path)) return;
    snprintf(g_preview_name, sizeof(g_preview_name), "%s", e.name);
    C7sPayload p;
    if (!c7s_parse_file(path, &p)) return;
    int n = p.line_count < 8 ? p.line_count : 8;
    for (int i = 0; i < n; i++) {
        snprintf(g_preview[i], sizeof(g_preview[i]), "%s", p.lines[i] ? p.lines[i] : "");
        g_preview[i][sizeof(g_preview[i]) - 1] = 0;
    }
    g_preview_count = n;
    c7s_free(&p);
}

void refresh_entries(bool prefer_selected) {
    char keep[128] = {0};
    if (g_count > 0 && g_cursor >= 0 && g_cursor < g_count) snprintf(keep, sizeof(keep), "%s", g_entries[g_cursor].name);

    C7sEntry fresh[64];
    int n = c7s_list(fresh, 64);
    memcpy(g_entries, fresh, sizeof(C7sEntry) * (size_t)n);
    g_count = n;
    for (int i = 0; i < n; i++) {
        char path[512];
        if (snprintf(path, sizeof(path), "%s/%s", C7S_DIR, g_entries[i].name) < (int)sizeof(path)) g_modes[i] = mode_of(path, g_entries[i]);
        else g_modes[i] = MODE_UNKNOWN;
    }

    char wanted[128] = {0};
    if (prefer_selected) {
        char app_sel[128];
        app_get_selected(app_sel, sizeof(app_sel));
        if (app_sel[0]) snprintf(wanted, sizeof(wanted), "%s", app_sel);
        else if (keep[0]) snprintf(wanted, sizeof(wanted), "%s", keep);
    } else if (keep[0]) {
        snprintf(wanted, sizeof(wanted), "%s", keep);
    }

    if (g_count == 0) {
        g_cursor = 0;
        g_first = 0;
    } else {
        if (wanted[0]) {
            for (int i = 0; i < g_count; i++) {
                if (strcmp(g_entries[i].name, wanted) == 0) {
                    g_cursor = i;
                    break;
                }
            }
        }
        if (g_cursor >= g_count) g_cursor = g_count - 1;
        if (g_cursor < 0) g_cursor = 0;
    }
    g_last_refresh = ticks_ms();
    refresh_preview();
}

// ---------- shared widgets ----------
void mode_tag(float x, float y, Mode m) {
    const char *label = m == MODE_TEXT ? "TEXT" : m == MODE_SCRIPT ? "SCRIPT" : m == MODE_CHAT ? "CIV 7 CHAT" : m == MODE_JS ? "JS PAYLOAD" : m == MODE_SLE ? "SLE" : m == MODE_ARTEMIS ? "ARTEMIS" : "UNREADABLE";
    ImU32 fg = m == MODE_TEXT ? IM_COL32(143, 193, 255, 255)
               : m == MODE_SCRIPT ? IM_COL32(126, 230, 184, 255)
               : m == MODE_CHAT ? IM_COL32(236, 210, 145, 255)
               : m == MODE_JS ? IM_COL32(196, 166, 255, 255)
               : m == MODE_SLE ? IM_COL32(255, 198, 120, 255)
               : m == MODE_ARTEMIS ? IM_COL32(150, 220, 255, 255)
                                : IM_COL32(255, 176, 176, 255);
    ImU32 bg = m == MODE_TEXT ? IM_COL32(47, 140, 255, 40)
               : m == MODE_SCRIPT ? IM_COL32(60, 207, 145, 38)
               : m == MODE_CHAT ? IM_COL32(217, 182, 94, 40)
               : m == MODE_JS ? IM_COL32(140, 90, 255, 38)
               : m == MODE_SLE ? IM_COL32(255, 150, 50, 40)
               : m == MODE_ARTEMIS ? IM_COL32(60, 150, 220, 40)
                                : IM_COL32(255, 107, 107, 38);
    ImVec2 ts = draw::text_size(20, label, true);
    float w = ts.x + 24, h = 30;
    draw::rect(x, y, w, h, bg, 7);
    draw::text(x + 12, y + (h - ts.y) / 2, 20, fg, label, true);
}
float mode_tag_w(Mode m) {
    const char *label = m == MODE_TEXT ? "TEXT" : m == MODE_SCRIPT ? "SCRIPT" : m == MODE_CHAT ? "CIV 7 CHAT" : m == MODE_JS ? "JS PAYLOAD" : m == MODE_SLE ? "SLE" : m == MODE_ARTEMIS ? "ARTEMIS" : "UNREADABLE";
    return draw::text_size(20, label, true).x + 24;
}
ImU32 mode_icon_col(Mode m) {
    return m == MODE_TEXT ? IM_COL32(143, 193, 255, 255)
           : m == MODE_SCRIPT ? IM_COL32(126, 230, 184, 255)
           : m == MODE_CHAT ? IM_COL32(236, 210, 145, 255)
           : m == MODE_JS ? IM_COL32(196, 166, 255, 255)
           : m == MODE_SLE ? IM_COL32(255, 198, 120, 255)
           : m == MODE_ARTEMIS ? IM_COL32(150, 220, 255, 255)
                            : IM_COL32(255, 176, 176, 255);
}
// Draws every type tag a file carries (same labels as the web). Returns width.
float draw_type_tags(float x, float y, int types) {
    struct Def { int bit; const char *label; ImU32 fg; ImU32 bg; };
    static const Def defs[] = {
        {C7S_TYPE_TEXT, "Chat Payload", IM_COL32(143, 193, 255, 255), IM_COL32(47, 140, 255, 40)},
        {C7S_TYPE_CIV7LDN, "Civ 7 LDN", IM_COL32(236, 210, 145, 255), IM_COL32(217, 182, 94, 40)},
        {C7S_TYPE_SCRIPT, "Script", IM_COL32(126, 230, 184, 255), IM_COL32(60, 207, 145, 38)},
        {C7S_TYPE_JS, "JS Payload", IM_COL32(196, 166, 255, 255), IM_COL32(140, 90, 255, 38)},
        {C7S_TYPE_SLE, "SLE", IM_COL32(255, 198, 120, 255), IM_COL32(255, 150, 50, 40)},
        {C7S_TYPE_ARTEMIS, "Artemis Payload", IM_COL32(150, 220, 255, 255), IM_COL32(60, 150, 220, 40)},
    };
    float x0 = x;
    int drawn = 0;
    for (const Def &d : defs) {
        if (!(types & d.bit)) continue;
        ImVec2 ts = draw::text_size(20, d.label, true);
        float w = ts.x + 24, h = 30;
        draw::rect(x, y, w, h, d.bg, 7);
        draw::text(x + 12, y + (h - ts.y) / 2, 20, d.fg, d.label, true);
        x += w + 8;
        drawn++;
    }
    if (!drawn) {
        ImVec2 ts = draw::text_size(20, "UNREADABLE", true);
        float w = ts.x + 24;
        draw::rect(x, y, w, 30, IM_COL32(255, 107, 107, 38), 7);
        draw::text(x + 12, y + (30 - ts.y) / 2, 20, IM_COL32(255, 176, 176, 255), "UNREADABLE", true);
        x += w + 8;
    }
    return x - x0;
}
float type_tags_w(int types) {
    const char *labels[6] = {"Chat Payload", "Civ 7 LDN", "Script", "JS Payload", "SLE", "Artemis Payload"};
    int bits[6] = {C7S_TYPE_TEXT, C7S_TYPE_CIV7LDN, C7S_TYPE_SCRIPT, C7S_TYPE_JS, C7S_TYPE_SLE, C7S_TYPE_ARTEMIS};
    float w = 0;
    int n = 0;
    for (int i = 0; i < 6; i++)
        if (types & bits[i]) { w += draw::text_size(20, labels[i], true).x + 24 + 8; n++; }
    if (!n) w = draw::text_size(20, "UNREADABLE", true).x + 24 + 8;
    return w;
}

void toggle_switch(float x, float y, bool on) {
    float w = 64, h = 36;
    draw::rect(x, y, w, h, on ? draw::OK : draw::LINE, h / 2);
    float r = h / 2 - 5;
    float cx = on ? x + w - h / 2 : x + h / 2;
    draw::dl()->AddCircleFilled(ImVec2(cx, y + h / 2), r, draw::WHITE, 20);
}

void draw_top(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    draw::wordmark(MARGIN, 24, 48);

    // Right-hand status chip is contextual to the tab:
    //  USB Macros / Live -> USB link; Webapp / JS -> Wi-Fi; LDN -> LDN ready.
    bool wifi = s.ip[0] && strcmp(s.ip, "unknown") != 0 && strcmp(s.ip, "0.0.0.0") != 0;
    const char *chip_txt; ImU32 dot;
    if (g_tab == TAB_LDN) {
        chip_txt = wifi ? "LDN ready" : "LDN unavailable";
        dot = wifi ? draw::OK : draw::ERR;
    } else if (g_tab == TAB_CONNECT || g_tab == TAB_JS) {
        chip_txt = wifi ? "Wi-Fi connected" : "Wi-Fi off";
        dot = wifi ? draw::OK : draw::ERR;
    } else {
        bool usb_ok = u && u->initialized && u->pad_ready && u->kbd_ready;
        chip_txt = (!u || !u->initialized) ? "Plug in USB" : usb_ok ? "Switch 2 linked" : "USB waiting";
        dot = (!u || !u->initialized) ? draw::ERR : usb_ok ? draw::OK : draw::ACCENT2;
    }
    if (g_tab != TAB_HOME) {
        float cw = draw::text_size(22, chip_txt, true).x + 50;
        float cx = W - MARGIN - cw;
        draw::pill(cx, 34, chip_txt, dot);

        if (record_active()) {
            const char *rc = "REC";
            float rw = draw::text_size(22, rc, true).x + 50;
            draw::pill(cx - rw - 12, 34, rc, draw::RED_HOT);
        }
    }
}

void draw_bottom(const Hint *hints, int n) {
    draw::rect(0, H - BOTTOM, W, BOTTOM, draw::PANEL, 0);
    draw::rect(0, H - BOTTOM, W, 1.5f, draw::LINE, 0);
    float x = MARGIN;
    float y = H - BOTTOM + (BOTTOM - 44) / 2 - 2;
    Hint list[8];
    int m = 0;
    for (int i = 0; i < n && m < 7; i++) {
        if (hints[i].a == ACT_L1 || hints[i].a == ACT_R1 || hints[i].a == ACT_NONE) continue;
        if (!hints[i].text || !hints[i].text[0]) continue;
        list[m++] = hints[i];
    }
    bool allow_b = g_tab != TAB_HOME && g_pre_modal == 0 && !g_usb_modal && g_overlay == OV_NONE;
    if (g_tab == TAB_LDN && g_ldn_modal != LM_NONE) allow_b = false;
    if (allow_b && m < 8) list[m++] = Hint{ACT_CIRCLE, "Return to Menu"};
    for (int i = 0; i < m; i++) x += draw::hint(x, y, list[i].a, list[i].text);
    const char *exit_txt = "Hold + to exit";
    float ew = draw::text_size(30, exit_txt).x;
    draw::text(W - MARGIN - ew, H - BOTTOM + (BOTTOM - 30) / 2 - 1, 30, draw::MUTED, exit_txt);
}

void draw_toast() {
    if (!g_toast[0] || ticks_ms() >= g_toast_until) return;
    ImVec2 ts = draw::text_size(28, g_toast, true);
    float w = ts.x + 56, h = 64;
    float x = (W - w) / 2, y = TOP + 12;
    draw::rect(x, y, w, h, draw::PANEL2, 14);
    draw::frame(x, y, w, h, draw::ACCENT, 14, 2);
    draw::text(x + 28, y + (h - ts.y) / 2, 28, draw::TEXT, g_toast, true);
}

void format_size(long long n, char *buf, size_t len) {
    if (n < 1024) snprintf(buf, len, "%lld B", n);
    else if (n < 1024 * 1024) snprintf(buf, len, "%.1f KB", (double)n / 1024.0);
    else snprintf(buf, len, "%.1f MB", (double)n / (1024.0 * 1024.0));
}

bool has_net_ip(const C7sAppSnapshot &s) {
    return s.ip[0] && strcmp(s.ip, "unknown") != 0;
}

void web_url(const C7sAppSnapshot &s, char *buf, size_t len) {
    if (!has_net_ip(s)) {
        snprintf(buf, len, "Connect to a network to use Web Server");
        return;
    }
    snprintf(buf, len, "http://%s:%u", s.ip, (unsigned)s.port);
}

// ---------- SEND ----------
void draw_send(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    float lx = MARGIN, ly = CONTENT_Y, lw = SEND_LIST_W, lh = CONTENT_H;
    draw::panel(lx, ly, lw, lh);
    draw::text(lx + 28, ly + 22, 26, draw::MUTED, "SCRIPTS ON SD CARD", true);

    char cnt[32];
    snprintf(cnt, sizeof(cnt), "%d files", g_count);
    float cntw = draw::text_size(24, cnt).x;
    g_refresh_rect = {lx + lw - 170, ly + 18, 150, 44};
    draw::rect(g_refresh_rect.x, g_refresh_rect.y, g_refresh_rect.w, g_refresh_rect.h, draw::PANEL2, 10);
    draw::frame(g_refresh_rect.x, g_refresh_rect.y, g_refresh_rect.w, g_refresh_rect.h, draw::LINE, 10, 1.5f);
    ImVec2 rts = draw::text_size(24, "Refresh", true);
    draw::text(g_refresh_rect.x + (g_refresh_rect.w - rts.x) / 2, g_refresh_rect.y + (g_refresh_rect.h - rts.y) / 2, 24, draw::TEXT, "Refresh", true);
    draw::text(g_refresh_rect.x - 20 - cntw, ly + 24, 24, draw::MUTED, cnt);

    const float row_top = 86.0f, row_h = 104.0f, row_gap = 12.0f;
    int visible = (int)((lh - row_top - 16) / (row_h + row_gap));
    if (visible < 1) visible = 1;
    if (g_cursor < g_first) g_first = g_cursor;
    if (g_cursor >= g_first + visible) g_first = g_cursor - visible + 1;
    if (g_first < 0) g_first = 0;

    for (int i = 0; i < 64; i++) g_row_rects[i] = Rect{};

    if (g_count == 0) {
        const char *a = "No scripts yet";
        const char *b = "Drop a .C7S from the web app, or record one from Live input.";
        ImVec2 ta = draw::text_size(36, a, true);
        ImVec2 tb = draw::text_size(26, b);
        float cx = lx + lw / 2, cy = ly + lh / 2 - 40;
        draw::text(cx - ta.x / 2, cy, 36, draw::TEXT, a, true);
        draw::text(cx - tb.x / 2, cy + 52, 26, draw::MUTED, b);
    }

    for (int i = 0; i < visible; i++) {
        int idx = g_first + i;
        if (idx >= g_count) break;
        C7sEntry &e = g_entries[idx];
        Rect r{lx + 16, ly + row_top + i * (row_h + row_gap), lw - 32, row_h};
        g_row_rects[idx] = r;
        bool sel = idx == g_cursor;
        draw::rect(r.x, r.y, r.w, r.h, sel ? draw::SEL : draw::PANEL2, 14);
        draw::frame(r.x, r.y, r.w, r.h, sel ? draw::ACCENT : draw::LINE, 14, sel ? 2.5f : 1.2f);

        draw::file_icon(r.x + 20, r.y + 28, 48, mode_icon_col(g_modes[idx]));
        float tx = r.x + 84;
        float tagw = type_tags_w(e.types);
        char sz[32];
        format_size(e.size, sz, sizeof(sz));
        float szw = draw::text_size(22, sz).x;
        float right_pad = tagw + szw + 48;
        draw::text_clip(tx, r.y + 22, 32, draw::TEXT, e.name, r.w - 84 - right_pad, true);
        char meta[220];
        if (e.header) snprintf(meta, sizeof(meta), "%s - %d lines", e.title, e.lines);
        else snprintf(meta, sizeof(meta), "no header - %d lines", e.lines);
        draw::text_clip(tx, r.y + 60, 23, draw::MUTED, meta, r.w - 84 - right_pad);

        float tagx = r.x + r.w - 20 - szw - 16 - tagw;
        draw_type_tags(tagx, r.y + (r.h - 30) / 2, e.types);
        draw::text(r.x + r.w - 20 - szw, r.y + (r.h - 24) / 2, 22, draw::MUTED, sz);
    }

    if (g_first > 0) draw::text(lx + lw / 2 - 6, ly + row_top - 24, 22, draw::MUTED, "^");
    if (g_first + visible < g_count) draw::text(lx + lw / 2 - 6, ly + lh - 28, 22, draw::MUTED, "v");

    // detail panel
    float dx = lx + lw + COL_GAP, dy = CONTENT_Y, dw = W - MARGIN - dx, dh = CONTENT_H;
    draw::panel(dx, dy, dw, dh);
    draw::text(dx + 28, dy + 22, 26, draw::MUTED, "SELECTED", true);
    g_start_rect = Rect{};

    if (g_count == 0) {
        draw::text(dx + 28, dy + 70, 28, draw::MUTED, "Nothing to send yet.");
        char url[160];
        web_url(s, url, sizeof(url));
        draw::text(dx + 28, dy + 120, 26, draw::MUTED,
                   has_net_ip(s) ? "Open the web app:" : "");
        draw::text_clip(dx + 28, dy + 154, has_net_ip(s) ? 28 : 24,
                        has_net_ip(s) ? draw::ACCENT : draw::GOLD, url, dw - 56);
    } else {
        C7sEntry &e = g_entries[g_cursor];
        Mode m = mode_from_types(e.types);
        float x = dx + 28, y = dy + 62;
        draw_type_tags(x, y, e.types);
        y += 44;
        draw::text_clip(x, y, 38, draw::TEXT, e.name, dw - 56, true);
        y += 50;
        char sz[32];
        format_size(e.size, sz, sizeof(sz));
        char factline[256];
        if (e.header) snprintf(factline, sizeof(factline), "%d lines    %s    \"%s\"", e.lines, sz, e.title);
        else snprintf(factline, sizeof(factline), "%d lines    %s", e.lines, sz);
        draw::text_clip(x, y, 24, draw::MUTED, factline, dw - 56);
        y += 34;
        if (e.desc[0]) {
            char dline[300];
            snprintf(dline, sizeof(dline), "\"%s\"", e.desc);
            draw::text_clip(x, y, 22, draw::MUTED, dline, dw - 56);
            y += 28;
        }
        y += 6;

        // preview box
        float pbx = x, pby = y, pbw = dw - 56, pbh = 240;
        draw::rect(pbx, pby, pbw, pbh, IM_COL32(10, 16, 28, 255), 12);
        draw::frame(pbx, pby, pbw, pbh, draw::LINE, 12, 1.2f);
        float py = pby + 14;
        draw::dl()->PushClipRect(ImVec2(pbx + 2, pby + 2), ImVec2(pbx + pbw - 2, pby + pbh - 2), true);
        for (int i = 0; i < g_preview_count && py < pby + pbh - 24; i++) {
            char num[8];
            snprintf(num, sizeof(num), "%d", i + 1);
            draw::dl()->AddText(platform::font_mono, 22, ImVec2(pbx + 14, py), draw::MUTED, num);
            draw::dl()->AddText(platform::font_mono, 22, ImVec2(pbx + 54, py), IM_COL32(185, 197, 217, 255), g_preview[i]);
            py += 30;
        }
        draw::dl()->PopClipRect();
        y = pby + pbh + 22;

        const char *expl = m == MODE_TEXT ? "Types each line, then presses Enter."
                           : m == MODE_CHAT ? "Opens Civ 7 chat with the gamepad, types each line, and sends it."
                           : m == MODE_SCRIPT ? "Replays the recorded key and button timings."
                           : m == MODE_ARTEMIS ? "Push it from the Seedsow - Artemis Loader tab."
                           : m == MODE_SLE ? "Types each line into the Seedsow editor, then Plus, Plus, X."
                           : m == MODE_JS ? "Use the Civ 7 - Remote JS Loader tab to send this over Wi-Fi."
                                              : "This file could not be parsed.";
        draw::text_clip(x, y, 24, draw::MUTED, expl, dw - 56);

        float bw = dw - 56, bh = 112;
        float bx = dx + 28, by = dy + dh - 28 - bh;
        bool usb_ok = u && u->initialized && u->pad_ready && u->kbd_ready;
        bool js_payload = (e.types & C7S_TYPE_JS) != 0;
        bool artemis = (e.types & C7S_TYPE_ARTEMIS) != 0;
        bool remote = js_payload || artemis;
        bool can_usb = !remote && usb_ok;
        ImU32 bg = remote ? draw::PANEL2 : can_usb ? draw::ACCENT : IM_COL32(58, 44, 20, 255);
        ImU32 border = remote ? draw::LINE : can_usb ? draw::ACCENT : draw::GOLD;
        ImU32 fg = remote ? draw::TEXT : can_usb ? draw::WHITE : draw::GOLD;
        draw::rect(bx, by, bw, bh, bg, 18);
        draw::frame(bx, by, bw, bh, border, 18, (can_usb || remote) ? 2.0f : 1.5f);
        draw::button(bx + 28, by + (bh - 56) / 2, 56, ACT_CROSS);
        float tx = bx + 104;
        draw::text(tx, by + 22, 38, fg, remote ? (artemis ? "Open in Artemis Loader" : "Open in Remote JS Loader") : "Send to Switch 2 via USB", true);
        const char *sub;
        if (remote) sub = "Sent over Wi-Fi from its tool tab.";
        else if (!usb_ok) sub = "USB interface not ready. Connect the USB link to Switch 2.";
        else sub = "USB link ready. Press A or click to send.";
        draw::text_clip(tx, by + 70, 22, can_usb ? draw::MUTED : fg, sub, bw - 132);
        g_start_rect = {bx, by, bw, bh};
    }

    Hint hints[] = {{ACT_CROSS, "Send"}, {ACT_TRIANGLE, "Refresh"}, {ACT_L1, ""}, {ACT_R1, "Switch tab"}};
    draw_bottom(hints, 4);
}

// ---------- RUNNING / RESULT overlays ----------
void draw_running(const C7sAppSnapshot &s) {
    draw::dl()->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(4, 8, 16, 200));
    bool counting = s.total <= 0;
    const float cw = 1200, ch = 620;
    const float cx = (W - cw) / 2, cy = (H - ch) / 2;
    draw::panel(cx, cy, cw, ch);

    if (counting) {
        draw::text(cx + 48, cy + 44, 28, draw::MUTED, "STARTING", true);
        const char *big = "Switch to the Switch 2 now";
        ImVec2 bt = draw::text_size(52, big, true);
        draw::text(cx + (cw - bt.x) / 2, cy + 180, 52, draw::TEXT, big, true);
        const char *sub = "Open the chat or text field you want to type into.";
        ImVec2 st = draw::text_size(30, sub);
        draw::text(cx + (cw - st.x) / 2, cy + 256, 30, draw::MUTED, sub);
        char line[220];
        snprintf(line, sizeof(line), "Sending %s", s.selected[0] ? s.selected : "payload");
        ImVec2 lt = draw::text_size(28, line, true);
        draw::text(cx + (cw - lt.x) / 2, cy + 300, 28, draw::ACCENT, line, true);
        draw::spinner(cx + cw / 2, cy + 110, 26, draw::ACCENT);
    } else {
        draw::text(cx + 48, cy + 44, 28, draw::MUTED, "SENDING TO SWITCH 2", true);
        draw::text_clip(cx + 48, cy + 84, 44, draw::TEXT, s.selected[0] ? s.selected : "payload", cw - 96, true);
        float pct = s.total > 0 ? (float)s.step / (float)s.total : 0;
        if (pct > 1) pct = 1;
        char big[32];
        snprintf(big, sizeof(big), "%d%%", (int)(pct * 100));
        draw::text(cx + 48, cy + 200, 90, draw::TEXT, big, true);
        char stp[64];
        snprintf(stp, sizeof(stp), "step %d / %d", s.step, s.total);
        draw::text(cx + 260, cy + 244, 32, draw::MUTED, stp);
        float bx = cx + 48, by = cy + 330, bw = cw - 96, bh = 26;
        draw::rect(bx, by, bw, bh, draw::PANEL2, bh / 2);
        if (pct > 0) draw::rect(bx, by, bw * pct, bh, draw::ACCENT, bh / 2);

        const char *pv = c7s_preview_text();
        if (pv && pv[0]) {
            char pb[256];
            snprintf(pb, sizeof(pb), "%s", pv);
            size_t pl = strlen(pb);
            while (pl > 0 && pb[pl - 1] == '\n') pb[--pl] = '\0';
            char *l2 = pb, *l1 = NULL;
            char *nl = strrchr(pb, '\n');
            if (nl) {
                *nl = '\0';
                l2 = nl + 1;
                l1 = pb;
                char *nl2 = strrchr(pb, '\n');
                if (nl2) l1 = nl2 + 1;
            }
            if (l1 && l1[0]) draw::text_clip(cx + 48, cy + 368, 22, draw::MUTED, l1, cw - 96);
            if (l2 && l2[0]) draw::text_clip(cx + 48, cy + 394, 22, draw::TEXT, l2, cw - 96);
        }
        draw::text(cx + 48, cy + 436, 24, draw::MUTED, "Leave both consoles alone and keep the cable plugged in.");
    }

    float bw = 360, bh = 92;
    float bx = cx + (cw - bw) / 2, by = cy + ch - 48 - bh;
    draw::red_button(bx, by, bw, bh, "STOP", true);
    g_cancel_rect = {bx, by, bw, bh};

    Hint hints[] = {{ACT_CIRCLE, "Stop"}};
    draw_bottom(hints, 1);
}

void draw_result(const C7sAppSnapshot &s) {
    draw::dl()->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(4, 8, 16, 200));
    const float cw = 1000, ch = 540;
    const float cx = (W - cw) / 2, cy = (H - ch) / 2;
    draw::panel(cx, cy, cw, ch);

    float orbr = 72;
    float ocx = cx + cw / 2, ocy = cy + 150;
    draw::dl()->AddCircleFilled(ImVec2(ocx, ocy), orbr, s.ok ? IM_COL32(60, 207, 145, 40) : IM_COL32(255, 107, 107, 40), 32);
    const char *big = s.ok ? "Sent" : "Stopped";
    ImVec2 bt = draw::text_size(54, big, true);
    draw::text(cx + (cw - bt.x) / 2, cy + 250, 54, s.ok ? draw::OK : draw::ERR, big, true);
    ImVec2 mt = draw::text_size(28, s.message);
    draw::text_clip(cx + (cw - mt.x) / 2 < cx + 40 ? cx + 40 : cx + (cw - mt.x) / 2, cy + 322, 28, draw::MUTED, s.message, cw - 80);
    ImVec2 nt = draw::text_size(26, s.selected);
    draw::text_clip(cx + (cw - nt.x) / 2 < cx + 40 ? cx + 40 : cx + (cw - nt.x) / 2, cy + 360, 26, draw::MUTED, s.selected, cw - 80);

    float bw = 300, bh = 86, gap = 28;
    float totw = bw * 2 + gap;
    float bx = cx + (cw - totw) / 2, by = cy + ch - 48 - bh;
    draw::accent_button(bx, by, bw, bh, "Back", false);
    g_back_rect = {bx, by, bw, bh};
    draw::accent_button(bx + bw + gap, by, bw, bh, "Send again", true);
    g_again_rect = {bx + bw + gap, by, bw, bh};

    Hint hints[] = {{ACT_CIRCLE, "Back"}, {ACT_CROSS, "Send again"}};
    draw_bottom(hints, 2);
}

// Pop the Switch software keyboard for a line of text. Returns false if
// cancelled or empty. Blocks while the overlay is up (that's fine).
bool ask_text(const char *header, const char *guide, const char *initial,
              char *out, size_t outlen) {
    SwkbdConfig kbd;
    if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetType(&kbd, SwkbdType_Normal);
    if (header) swkbdConfigSetHeaderText(&kbd, header);
    if (guide) swkbdConfigSetGuideText(&kbd, guide);
    if (initial && initial[0]) swkbdConfigSetInitialText(&kbd, initial);
    swkbdConfigSetStringLenMax(&kbd, (u32)(outlen > 1 ? outlen - 1 : 1));
    swkbdConfigSetReturnButtonFlag(&kbd, 0);  // OK/Enter submits a single line
    out[0] = '\0';
    Result rc = swkbdShow(&kbd, out, outlen);
    swkbdClose(&kbd);
    padUpdate(&g_pad);
    g_prev_buttons = padGetButtons(&g_pad);
    return R_SUCCEEDED(rc) && out[0];
}

// ---------- CONNECT ----------
bool ask_port(unsigned short current, unsigned short *out) {
    SwkbdConfig kbd;
    if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetType(&kbd, SwkbdType_NumPad);
    swkbdConfigSetHeaderText(&kbd, "Web app port");
    swkbdConfigSetGuideText(&kbd, "1 to 65535");
    char initial[16];
    snprintf(initial, sizeof(initial), "%u", (unsigned)current);
    swkbdConfigSetInitialText(&kbd, initial);
    swkbdConfigSetStringLenMax(&kbd, 5);
    swkbdConfigSetInitialCursorPos(&kbd, 1);
    char buf[16] = {0};
    Result rc = swkbdShow(&kbd, buf, sizeof(buf));
    swkbdClose(&kbd);
    padUpdate(&g_pad);
    g_prev_buttons = padGetButtons(&g_pad);
    if (R_FAILED(rc)) return false;
    int p = atoi(buf);
    if (p < 1 || p > 65535) return false;
    *out = (unsigned short)p;
    return true;
}

void kv_row(float x, float y, float w, const char *k, const char *v, ImU32 vcol) {
    draw::text(x, y, 26, draw::MUTED, k);
    ImVec2 vt = draw::text_size(26, v, true);
    draw::text(x + w - vt.x, y, 26, vcol, v, true);
    draw::rect(x, y + 44, w, 1.2f, draw::LINE, 0);
}

void draw_connect(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    (void)u;
    float lw = W - 2 * MARGIN, lx = MARGIN, ly = CONTENT_Y, lh = CONTENT_H;
    draw::panel(lx, ly, lw, lh);
    draw::text(lx + 28, ly + 22, 26, draw::MUTED, "WEB APP", true);
    draw::text(lx + 28, ly + 74, 36, draw::TEXT, "Open on a phone or PC", true);
    char url[160];
    web_url(s, url, sizeof(url));
    bool net = has_net_ip(s);
    draw::text_clip(lx + 28, ly + 128, net ? 56 : 36,
                    net ? (httpd_running() ? draw::ACCENT : draw::ERR) : draw::GOLD,
                    net ? (httpd_running() ? url : "web server offline") : url, lw - 56);
    draw::text(lx + 28, ly + 200, 26, draw::MUTED, "The device must be on the same Wi-Fi as this Switch.");
    draw::text(lx + 28, ly + 240, 26, draw::MUTED, "Upload scripts, type from a real keyboard, record macros.");

    g_web_rect = {lx + 28, ly + lh - 110, 380, 72};
    draw::accent_button(g_web_rect.x, g_web_rect.y, g_web_rect.w, g_web_rect.h,
                        httpd_running() ? "Restart web server" : "Trigger web server", true);
    char pl[64];
    snprintf(pl, sizeof(pl), "Port %u (change in Menu > Settings)", (unsigned)s.port);
    draw::text(g_web_rect.x + g_web_rect.w + 24, g_web_rect.y + (72 - 28) / 2, 26, draw::MUTED, pl);

    Hint hints[] = {{ACT_TRIANGLE, "Web server"}, {ACT_L1, ""}, {ACT_R1, "Switch tab"}};
    draw_bottom(hints, 3);
}

// ---------- LIVE ----------
void live_neutral() {
    memset(&g_live_pad, 0, sizeof(g_live_pad));
    g_live_pad.hat = SWITCH_HAT_NOTHING;
    g_live_pad.lx = g_live_pad.ly = g_live_pad.rx = g_live_pad.ry = SWITCH_STICK_MID;
}

void live_add(float x, float y, float w, float h, const char *label, LiveKind kind, uint8_t mod = 0, uint8_t key = 0, uint16_t bit = 0, uint8_t hat = SWITCH_HAT_NOTHING) {
    if (g_live_key_count >= (int)(sizeof(g_live_keys) / sizeof(g_live_keys[0]))) return;
    g_live_keys[g_live_key_count++] = LiveKey{Rect{x, y, w, h}, label, kind, mod, key, bit, hat};
}

void leave_live() {
    if (carry_enabled()) carry_set_enabled(false);
    live_release_all();
    live_set_enabled(false);
    g_live_mods = 0;
    g_live_active = -1;
}

void enter_live() {
    live_set_enabled(true);
    live_release_all();
    g_live_mods = 0;
    g_live_active = -1;
    live_neutral();
    live_set_pad(&g_live_pad);
}

void live_key_release() {
    if (g_live_active < 0) return;
    const LiveKey &k = g_live_keys[g_live_active];
    if (k.kind == LK_KEY || k.kind == LK_SHORTCUT) {
        live_set_key(g_live_mods, 0);
    } else if (k.kind == LK_PAD) {
        g_live_pad.buttons &= (uint16_t)~k.bit;
        live_set_pad(&g_live_pad);
    } else if (k.kind == LK_HAT) {
        g_live_pad.hat = SWITCH_HAT_NOTHING;
        live_set_pad(&g_live_pad);
    }
    g_live_active = -1;
}

void live_key_press(int i) {
    const LiveKey &k = g_live_keys[i];
    switch (k.kind) {
        case LK_KEY:
            g_live_active = i;
            live_set_key(g_live_mods, k.key);
            break;
        case LK_MOD:
            g_live_mods ^= k.mod;
            live_set_key(g_live_mods, 0);
            break;
        case LK_PAD:
            g_live_active = i;
            g_live_pad.buttons |= k.bit;
            live_set_pad(&g_live_pad);
            break;
        case LK_HAT:
            g_live_active = i;
            g_live_pad.hat = k.hat;
            live_set_pad(&g_live_pad);
            break;
        case LK_SHORTCUT:
            g_live_active = i;
            live_set_key(k.mod, k.key);
            break;
        case LK_CARRY:
            carry_set_enabled(!carry_enabled());
            break;
        case LK_RELEASE:
            live_release_all();
            g_live_mods = 0;
            live_neutral();
            live_set_pad(&g_live_pad);
            g_live_active = -1;
            break;
        case LK_RECORD:
            set_toast(record_toggle() ? "Recording presses..." : "Recording saved");
            break;
    }
}

// Does the physical controller currently hold the button this on-screen key
// represents? Lets a real Joy-Con press light up the drawn gamepad.
bool phys_live_active(const LiveKey &k) {
    // Only reflect the physical controller when its input is actually being
    // passed through; otherwise the Joy-Con is driving this app's menus, not
    // the virtual pad, and lighting it up would be misleading. With
    // pass-through off, only touchscreen presses light the buttons.
    if (!carry_enabled()) return false;
    uint64_t h = padGetButtons(&g_pad);
    if (k.kind == LK_PAD) {
        switch (k.bit) {
            case SWITCH_BTN_A: return (h & HidNpadButton_A) != 0;
            case SWITCH_BTN_B: return (h & HidNpadButton_B) != 0;
            case SWITCH_BTN_X: return (h & HidNpadButton_X) != 0;
            case SWITCH_BTN_Y: return (h & HidNpadButton_Y) != 0;
            case SWITCH_BTN_L: return (h & HidNpadButton_L) != 0;
            case SWITCH_BTN_R: return (h & HidNpadButton_R) != 0;
            case SWITCH_BTN_ZL: return (h & HidNpadButton_ZL) != 0;
            case SWITCH_BTN_ZR: return (h & HidNpadButton_ZR) != 0;
            case SWITCH_BTN_MINUS: return (h & HidNpadButton_Minus) != 0;
            case SWITCH_BTN_PLUS: return (h & HidNpadButton_Plus) != 0;
            case SWITCH_BTN_L3: return (h & HidNpadButton_StickL) != 0;
            case SWITCH_BTN_R3: return (h & HidNpadButton_StickR) != 0;
            default: return false;
        }
    }
    if (k.kind == LK_HAT) {
        switch (k.hat) {
            case SWITCH_HAT_UP: return (h & HidNpadButton_Up) != 0;
            case SWITCH_HAT_DOWN: return (h & HidNpadButton_Down) != 0;
            case SWITCH_HAT_LEFT: return (h & HidNpadButton_Left) != 0;
            case SWITCH_HAT_RIGHT: return (h & HidNpadButton_Right) != 0;
            default: return false;
        }
    }
    return false;
}

void draw_live_key(const LiveKey &k, int i) {
    bool active = (i == g_live_active) || (k.kind == LK_MOD && (g_live_mods & k.mod) != 0) || phys_live_active(k);
    bool round = (k.kind == LK_PAD && (k.bit == SWITCH_BTN_A || k.bit == SWITCH_BTN_B || k.bit == SWITCH_BTN_X || k.bit == SWITCH_BTN_Y));
    float rounding = round ? k.r.h / 2 : 12;
    draw::rect(k.r.x, k.r.y, k.r.w, k.r.h, active ? draw::ACCENT : draw::PANEL2, rounding);
    draw::frame(k.r.x, k.r.y, k.r.w, k.r.h, active ? draw::WHITE : draw::LINE, rounding, active ? 2.0f : 1.2f);
    float fs = strlen(k.label) > 6 ? 22.0f : 30.0f;
    ImVec2 ts = draw::text_size(fs, k.label, true);
    if (ts.x > k.r.w - 10) {
        draw::text_clip(k.r.x + 6, k.r.y + (k.r.h - ts.y) / 2, fs, active ? draw::WHITE : draw::TEXT, k.label, k.r.w - 10, true);
    } else {
        draw::text(k.r.x + (k.r.w - ts.x) / 2, k.r.y + (k.r.h - ts.y) / 2, fs, active ? draw::WHITE : draw::TEXT, k.label, true);
    }
}

void draw_live(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    (void)u;
    g_live_key_count = 0;
    float px = MARGIN, py = CONTENT_Y, pw = W - 2 * MARGIN;
    float live_bottom = H - 24.0f;
    float ty = py, segh = 72;

    draw::text(px, ty + (segh - 32) / 2, 32, draw::TEXT, "Keyboard + Gamepad", true);

    // right-aligned controls
    float rel_w = 190, rec_w = 210, carry_w = 420;
    float cx = px + pw - rel_w;
    live_add(cx, ty, rel_w, segh, "Release all", LK_RELEASE);
    cx -= rec_w + 14;
    live_add(cx, ty, rec_w, segh, record_active() ? "Stop recording" : "Record", LK_RECORD);
    cx -= carry_w + 14;
    live_add(cx, ty, carry_w, segh, "", LK_CARRY);

    float body_y = ty + segh + 20;
    if (carry_enabled()) {
        float bh = 60;
        draw::rect(px, body_y, pw, bh, IM_COL32(217, 182, 94, 32), 12);
        draw::frame(px, body_y, pw, bh, IM_COL32(217, 182, 94, 140), 12, 1.5f);
        draw::text(px + 20, body_y + (bh - 27) / 2, 27, draw::GOLD,
                   "Joy-Con pass-through is on - use the touchscreen to control this app.", true);
        body_y += bh + 16;
    }

    float body_h = live_bottom - body_y;
    float gap = 16;
    float game_h = body_h * 0.38f;
    if (game_h < 240) game_h = 240;
    float kbd_h = body_h - game_h - gap;

    // ---------- gamepad (top) ----------
    draw::panel(px, body_y, pw, game_h);
    draw::text(px + 18, body_y + 10, 22, draw::MUTED, "GAMEPAD", true);

    float sh_y = body_y + 34, sh_w = 132, sh_h = 52, sh_g = 14;
    const char *shl[] = {"L", "ZL", "R", "ZR"};
    uint16_t shb[] = {SWITCH_BTN_L, SWITCH_BTN_ZL, SWITCH_BTN_R, SWITCH_BTN_ZR};
    float sh_total = 4 * sh_w + 3 * sh_g;
    float sh_x = px + pw / 2 - sh_total / 2;
    for (int i = 0; i < 4; i++) live_add(sh_x + i * (sh_w + sh_g), sh_y, sh_w, sh_h, shl[i], LK_PAD, 0, 0, shb[i]);

    float mid_y = body_y + game_h * 0.52f;
    float dcx = px + 180, db = 60;
    live_add(dcx - db / 2, mid_y - db - 4, db, db, "Up", LK_HAT, 0, 0, 0, SWITCH_HAT_UP);
    live_add(dcx - db - 4 - db / 2, mid_y, db, db, "Lt", LK_HAT, 0, 0, 0, SWITCH_HAT_LEFT);
    live_add(dcx + 4 + db / 2, mid_y, db, db, "Rt", LK_HAT, 0, 0, 0, SWITCH_HAT_RIGHT);
    live_add(dcx - db / 2, mid_y + db + 4, db, db, "Dn", LK_HAT, 0, 0, 0, SWITCH_HAT_DOWN);

    float fcx = px + pw - 180, fb = 72;
    live_add(fcx - fb / 2, mid_y - fb - 4, fb, fb, "X", LK_PAD, 0, 0, SWITCH_BTN_X);
    live_add(fcx - fb - 4 - fb / 2, mid_y, fb, fb, "Y", LK_PAD, 0, 0, SWITCH_BTN_Y);
    live_add(fcx + 4 + fb / 2, mid_y, fb, fb, "A", LK_PAD, 0, 0, SWITCH_BTN_A);
    live_add(fcx - fb / 2, mid_y + fb + 4, fb, fb, "B", LK_PAD, 0, 0, SWITCH_BTN_B);

    float sy_y = body_y + game_h - 62, sy_w = 132, sy_h = 48, sy_g = 14;
    const char *syl[] = {"-", "+", "L3", "R3"};
    uint16_t syb[] = {SWITCH_BTN_MINUS, SWITCH_BTN_PLUS, SWITCH_BTN_L3, SWITCH_BTN_R3};
    float sy_total = 4 * sy_w + 3 * sy_g;
    float sy_x = px + pw / 2 - sy_total / 2;
    for (int i = 0; i < 4; i++) live_add(sy_x + i * (sy_w + sy_g), sy_y, sy_w, sy_h, syl[i], LK_PAD, 0, 0, syb[i]);

    // ---------- keyboard (below) ----------
    float ky0 = body_y + game_h + gap;
    draw::panel(px, ky0, pw, kbd_h);
    draw::text(px + 18, ky0 + 10, 22, draw::MUTED, "KEYBOARD", true);

    float kx = px + 20, ky = ky0 + 40;
    float kw = (pw - 40 - 13 * 10) / 14.0f;
    float kg = 8;
    float kh = (kbd_h - 56 - 4 * kg) / 5.0f;
    if (kh < 44) kh = 44;

    static const char *r1l[] = {"`", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "Back"};
    static const uint8_t r1k[] = {53, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 45, 46, 42};
    static const char *r2l[] = {"Tab", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "[", "]", "\\"};
    static const uint8_t r2k[] = {43, 20, 26, 8, 21, 23, 28, 24, 12, 18, 19, 47, 48, 49};
    static const char *r3l[] = {"Esc", "a", "s", "d", "f", "g", "h", "j", "k", "l", ";", "'", "Enter", ""};
    static const uint8_t r3k[] = {41, 4, 22, 7, 9, 10, 11, 13, 14, 15, 51, 52, 40, 0};
    static const char *r4l[] = {"z", "x", "c", "v", "b", "n", "m", ",", ".", "/", "Up", "Left", "Down", "Right"};
    static const uint8_t r4k[] = {29, 27, 6, 25, 5, 17, 16, 54, 55, 56, 82, 80, 81, 79};

    auto row = [&](const char *labels[], const uint8_t keys[], int n, float y) {
        for (int i = 0; i < n; i++) {
            if (!labels[i][0]) continue;
            live_add(kx + i * (kw + kg), y, kw, kh, labels[i], LK_KEY, 0, keys[i]);
        }
    };
    row(r1l, r1k, 14, ky);
    row(r2l, r2k, 14, ky + (kh + kg));
    row(r3l, r3k, 13, ky + 2 * (kh + kg));
    row(r4l, r4k, 14, ky + 3 * (kh + kg));

    float y5 = ky + 4 * (kh + kg);
    live_add(kx, y5, kw * 2 + kg, kh, "Ctrl", LK_MOD, 1);
    live_add(kx + 2 * (kw + kg), y5, kw * 2 + kg, kh, "Alt", LK_MOD, 4);
    live_add(kx + 4 * (kw + kg), y5, kw * 2 + kg, kh, "Shift", LK_MOD, 2);
    live_add(kx + 6 * (kw + kg), y5, kw * 4 + 3 * kg, kh, "Space", LK_KEY, 0, 44);
    live_add(kx + 10 * (kw + kg), y5, kw * 2 + kg, kh, "Alt+Enter", LK_SHORTCUT, 4, 40);
    live_add(kx + 12 * (kw + kg), y5, kw * 2 + kg, kh, "Alt+Esc", LK_SHORTCUT, 4, 41);

    for (int i = 0; i < g_live_key_count; i++) draw_live_key(g_live_keys[i], i);
    for (int i = 0; i < g_live_key_count; i++) {
        const LiveKey &k = g_live_keys[i];
        if ((k.kind == LK_CARRY && carry_enabled()) || (k.kind == LK_RECORD && record_active())) {
            draw::frame(k.r.x, k.r.y, k.r.w, k.r.h,
                        k.kind == LK_RECORD ? draw::RED_HOT : draw::ACCENT, 16, 2.5f);
        }
        if (k.kind == LK_CARRY) {
            toggle_switch(k.r.x + 16, k.r.y + (k.r.h - 36) / 2, carry_enabled());
            ImVec2 lt = draw::text_size(27, "Pass through Joy-Con", true);
            draw::text(k.r.x + 92, k.r.y + (k.r.h - lt.y) / 2, 27, draw::TEXT, "Pass through Joy-Con", true);
        }
    }
}


static bool name_is_c7s(const char *name) {
    size_t n = strlen(name);
    if (n < 4) return false;
    const char *e = name + n - 4;
    return e[0] == '.' && (e[1] | 32) == 'c' && (e[2] | 32) == '7' && (e[3] | 32) == 's';
}

// ============================================================================
//  LDN + JS tabs (redesign)
//  A four-step wizard (Find lobby -> Join -> Inject loader -> Done) with
//  USB-Macros-style payload rows, roomy lobby cards, and a single always-
//  visible focus ring so the whole thing is usable with the d-pad alone.
//  Everything drawn here maps to real ldn_route_* / remote_js_* state.
// ============================================================================

void ldn_select_payload(int ent_idx);  // fwd
void ldn_prompt_test_chat();            // fwd

namespace ldnui {
const ImU32 SEL2 = IM_COL32(22, 41, 74, 255);   // "selected but not focused" fill
const ImU32 FOCUS_GLOW = IM_COL32(255, 255, 255, 30);

// A list row with the focus/selected/normal treatment shared by every list.
void row_frame(const Rect &r, bool focus, bool sel) {
    if (focus) draw::dl()->AddRectFilled(ImVec2(r.x - 6, r.y - 6), ImVec2(r.x + r.w + 6, r.y + r.h + 6),
                                         FOCUS_GLOW, 18);
    ImU32 bg = focus ? draw::SEL : sel ? SEL2 : draw::PANEL2;
    ImU32 br = focus ? draw::WHITE : sel ? draw::ACCENT : draw::LINE;
    draw::rect(r.x, r.y, r.w, r.h, bg, 14);
    draw::frame(r.x, r.y, r.w, r.h, br, 14, focus ? 3.0f : sel ? 2.0f : 1.2f);
}

// A roomy file row (icon + name + meta + type tags + size), like USB Macros.
void file_row(const Rect &r, const C7sEntry &e, bool focus, bool sel) {
    row_frame(r, focus, sel);
    draw::file_icon(r.x + 20, r.y + (r.h - 48) / 2, 48, mode_icon_col(mode_from_types(e.types)));
    float tx = r.x + 84;
    float tagw = type_tags_w(e.types);
    char sz[32];
    format_size(e.size, sz, sizeof(sz));
    float szw = draw::text_size(22, sz).x;
    float right_pad = tagw + szw + 48;
    draw::text_clip(tx, r.y + 22, 32, draw::TEXT, e.name, r.w - 84 - right_pad, true);
    char meta[220];
    if (e.header) snprintf(meta, sizeof(meta), "%s - %d lines", e.title, e.lines);
    else snprintf(meta, sizeof(meta), "no header - %d lines", e.lines);
    draw::text_clip(tx, r.y + 60, 23, draw::MUTED, meta, r.w - 84 - right_pad);
    float tagx = r.x + r.w - 20 - szw - 16 - tagw;
    draw_type_tags(tagx, r.y + (r.h - 30) / 2, e.types);
    draw::text(r.x + r.w - 20 - szw, r.y + (r.h - 24) / 2, 22, draw::MUTED, sz);
}

// Signal-strength bars (0..4).
void bars(float x, float cy, int level, ImU32 col) {
    int lv = level < 0 ? 0 : level > 4 ? 4 : level;
    const float bw = 8, gap = 5;
    for (int i = 0; i < 4; i++) {
        float bh = 10.0f + i * 6.0f;
        draw::rect(x + i * (bw + gap), cy - bh, bw, bh, (i < lv) ? col : draw::LINE, 2);
    }
}

// Player-count pips.
void pips(float x, float y, int n, int max) {
    if (max < 1) max = 1;
    if (max > 8) max = 8;
    float r = 9, g = 7;
    for (int i = 0; i < max; i++) {
        float cx = x + r + i * (2 * r + g), cy = y + r;
        if (i < n) draw::dl()->AddCircleFilled(ImVec2(cx, cy), r, draw::OK, 16);
        else draw::dl()->AddCircle(ImVec2(cx, cy), r, draw::MUTED, 16, 2.0f);
    }
}

// A lobby card. `letter` is A, B, C... from the row index.
void lobby_row(const Rect &r, const LdnLobbyInfo *li, char letter, bool focus, bool sel) {
    bool full = !li->joinable;
    row_frame(r, focus, sel);
    // avatar
    float av = 64, ax = r.x + 20, ay = r.y + (r.h - av) / 2;
    draw::rect(ax, ay, av, av, IM_COL32(217, 182, 94, 36), 14);
    draw::frame(ax, ay, av, av, IM_COL32(217, 182, 94, 110), 14, 1.5f);
    char ls[2] = {letter, 0};
    ImVec2 lt = draw::text_size(30, ls, true);
    draw::dl()->AddText(platform::font_mono, 30, ImVec2(ax + (av - lt.x) / 2, ay + (av - lt.y) / 2), draw::GOLD, ls);
    // title + ssid
    float tx = ax + av + 18;
    ImU32 tc = full ? draw::MUTED : draw::TEXT;
    char title[64];
    snprintf(title, sizeof(title), "Civ 7 lobby - channel %d", (int)li->channel);
    draw::text_clip(tx, r.y + 24, 30, tc, title, 360, true);
    draw::dl()->AddText(platform::font_mono, 20, ImVec2(tx, r.y + 60), draw::MUTED,
                        li->ssid[0] ? li->ssid : "(hidden network)");
    // players
    float colx = r.x + r.w - 150 - 130 - 250;
    pips(colx, r.y + 24, li->node_count, li->node_count_max);
    char pc[24];
    snprintf(pc, sizeof(pc), "%d/%d players", (int)li->node_count, (int)li->node_count_max);
    draw::text(colx, r.y + 58, 20, draw::MUTED, pc);
    // signal
    float sigx = r.x + r.w - 150 - 130;
    bars(sigx, r.y + 44, li->link_level, full ? draw::MUTED : draw::TEXT);
    draw::text(sigx, r.y + 58, 20, draw::MUTED, "signal");
    // badge
    const char *bt = full ? "Full" : "Joinable";
    ImU32 bfg = full ? IM_COL32(255, 176, 176, 255) : IM_COL32(126, 230, 184, 255);
    ImU32 bbg = full ? IM_COL32(255, 107, 107, 36) : IM_COL32(60, 207, 145, 36);
    ImVec2 bts = draw::text_size(20, bt, true);
    float bw = bts.x + 24, bx = r.x + r.w - 20 - bw;
    draw::rect(bx, r.y + (r.h - 30) / 2, bw, 30, bbg, 8);
    draw::text(bx + 12, r.y + (r.h - bts.y) / 2, 20, bfg, bt, true);
}

// The four-step wizard header. Returns its bottom Y.
float stepper(float x, float y, float w, int cur, const char *sub2, const char *sub3) {
    static const char *labels[4] = {"Find lobby", "Join", "Inject loader", "Done"};
    const char *subs[4] = {nullptr, sub2, sub3, nullptr};
    float gap = 10, aw = (w - 3 * gap) / 4, h = 60;
    for (int i = 0; i < 4; i++) {
        int n = i + 1;
        bool cur_s = n == cur, done = n < cur;
        float bx = x + i * (aw + gap);
        ImU32 fr = cur_s ? draw::ACCENT : done ? draw::OK : draw::LINE;
        ImU32 bg = cur_s ? SEL2 : draw::PANEL;
        draw::rect(bx, y, aw, h, bg, 14);
        draw::frame(bx, y, aw, h, fr, 14, cur_s ? 2.0f : 1.3f);
        // number / check badge
        float bd = 36, bdx = bx + 22, bdy = y + (h - bd) / 2;
        if (done) {
            draw::dl()->AddCircleFilled(ImVec2(bdx + bd / 2, bdy + bd / 2), bd / 2, draw::OK, 20);
            ImVec2 ck = draw::text_size(22, "\xE2\x9C\x93", true);
            draw::text(bdx + (bd - ck.x) / 2, bdy + (bd - ck.y) / 2, 22, draw::BG, "\xE2\x9C\x93", true);
        } else {
            ImU32 c = cur_s ? draw::ACCENT : draw::MUTED;
            if (cur_s) draw::dl()->AddCircleFilled(ImVec2(bdx + bd / 2, bdy + bd / 2), bd / 2, draw::ACCENT, 20);
            else draw::dl()->AddCircle(ImVec2(bdx + bd / 2, bdy + bd / 2), bd / 2, c, 20, 2.0f);
            char ns[2] = {(char)('0' + n), 0};
            ImVec2 nt = draw::text_size(20, ns, true);
            draw::text(bdx + (bd - nt.x) / 2, bdy + (bd - nt.y) / 2, 20, cur_s ? draw::WHITE : c, ns, true);
        }
        ImU32 tc = cur_s ? draw::TEXT : done ? draw::OK : draw::MUTED;
        draw::text(bdx + bd + 14, y + (h - 26) / 2, 26, tc, labels[i], true);
        if (subs[i] && subs[i][0]) {
            ImVec2 st = draw::text_size(20, subs[i]);
            draw::text(bx + aw - 18 - st.x, y + (h - st.y) / 2, 20, draw::MUTED, subs[i]);
        }
    }
    return y + h;
}

// A stacked action button. Returns its rect for hit-testing.
Rect action(float x, float y, float w, float h, Action glyph, const char *title,
            const char *sub, bool primary, bool focus, bool danger, bool disabled) {
    ImU32 bg = primary ? (disabled ? draw::PANEL2 : draw::ACCENT) : draw::PANEL2;
    ImU32 br = focus ? draw::WHITE : primary && !disabled ? draw::ACCENT : draw::LINE;
    if (focus) draw::dl()->AddRectFilled(ImVec2(x - 6, y - 6), ImVec2(x + w + 6, y + h + 6), FOCUS_GLOW, 18);
    draw::rect(x, y, w, h, bg, 16);
    draw::frame(x, y, w, h, br, 16, focus ? 3.0f : 1.6f);
    draw::button(x + 26, y + (h - (sub ? 56 : 48)) / 2, sub ? 56 : 48, glyph);
    float tx = x + 26 + (sub ? 56 : 48) + 22;
    ImU32 fg = disabled ? draw::MUTED : primary ? draw::WHITE : danger ? IM_COL32(255, 154, 154, 255) : draw::TEXT;
    draw::text(tx, y + (sub ? 22 : (h - 32) / 2), sub ? 34 : 32, fg, title, true);
    if (sub) {
        ImU32 sc = primary ? IM_COL32(255, 255, 255, 210) : draw::MUTED;
        draw::text_clip(tx, y + 68, 21, sc, sub, w - (tx - x) - 24);
    }
    return {x, y, w, h};
}

// Dim scrim behind a modal/overlay card.
void scrim(float a = 200) {
    draw::dl()->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(4, 8, 16, (int)a));
}

// A checklist row used in the joining overlay. state: 0 todo, 1 now, 2 done.
void check(float x, float y, float w, int state, const char *label, const char *right) {
    float c = 44, cy = y + (48 - c) / 2;
    if (state == 2) {
        draw::dl()->AddCircleFilled(ImVec2(x + c / 2, cy + c / 2), c / 2, draw::OK, 20);
        ImVec2 ck = draw::text_size(24, "\xE2\x9C\x93", true);
        draw::text(x + (c - ck.x) / 2, cy + (c - ck.y) / 2, 24, draw::BG, "\xE2\x9C\x93", true);
    } else if (state == 1) {
        draw::dl()->AddCircle(ImVec2(x + c / 2, cy + c / 2), c / 2, draw::ACCENT, 20, 3.0f);
        draw::spinner(x + c / 2, cy + c / 2, c / 2 - 3, draw::ACCENT);
    } else {
        draw::dl()->AddCircle(ImVec2(x + c / 2, cy + c / 2), c / 2, draw::MUTED, 20, 2.5f);
    }
    ImU32 tc = state == 0 ? draw::MUTED : draw::TEXT;
    draw::text(x + c + 20, y + (48 - 32) / 2, 32, tc, label, false);
    if (right && right[0]) {
        ImVec2 rt = draw::text_size(24, right);
        draw::text(x + w - rt.x, y + (48 - rt.y) / 2, 24, draw::MUTED, right);
    }
}
}  // namespace ldnui

// ----- payload list helpers (Civ7LDN files from the SD card) -----
void ldn_rebuild_payloads() {
    g_ldn_pay_count = 0;
    for (int i = 0; i < g_count && g_ldn_pay_count < 64; i++) {
        if (!(g_entries[i].types & C7S_TYPE_CIV7LDN)) continue;
        g_ldn_pay_ent[g_ldn_pay_count++] = i;
    }
    if (g_ldn_pay_sel >= g_ldn_pay_count) g_ldn_pay_sel = g_ldn_pay_count > 0 ? g_ldn_pay_count - 1 : 0;
    if (g_ldn_pay_sel < 0) g_ldn_pay_sel = 0;
    // Keep the route's selected payload in sync with the focused row, defaulting
    // to the RemoteJSLoader when nothing is chosen yet.
    if (g_ldn_pay_count > 0) {
        if (!g_ldn_pay_name[0]) {
            int pick = 0;
            for (int i = 0; i < g_ldn_pay_count; i++)
                if (strstr(g_entries[g_ldn_pay_ent[i]].name, "RemoteJSLoader")) { pick = i; break; }
            g_ldn_pay_sel = pick;
            ldn_select_payload(g_ldn_pay_ent[pick]);
        }
    }
}

// ============================ LDN TAB =======================================
void draw_ldn(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    draw_top(s, u);
    using namespace ldnui;

    bool scanning = ldn_route_scanning();
    // Remember when the last scan finished, for the "N s ago" label.
    static bool was_scanning = false;
    if (was_scanning && !scanning) g_ldn_scan_at = ticks_ms();
    was_scanning = scanning;

    bool connected = ldn_route_connected();
    bool joined = ldn_route_joined();
    bool injecting = ldn_route_injecting();
    bool loader_sent = ldn_route_loader_sent();
    bool join_failed = ldn_route_join_failed();
    int ncount = ldn_route_scan_count();

    int step = 1;
    if (loader_sent) step = 4; else if (joined) step = 3; else if (connected) step = 2;

    char sub2[32] = {0}, sub3[32] = {0};
    if (scanning) {}
    if (connected && !joined) snprintf(sub2, sizeof(sub2), "attempt %d/3", ldn_route_join_attempt());
    if (injecting) snprintf(sub3, sizeof(sub3), "%d / %d", ldn_route_chat_sent(), ldn_route_chat_total());
    else if (joined && loader_sent) snprintf(sub3, sizeof(sub3), "sent");

    float sx = MARGIN, sy = CONTENT_Y, sw = W - 2 * MARGIN;
    float sbot = stepper(sx, sy, sw, step, sub2, sub3);
    float py0 = sbot + 18;
    float ph = H - BOTTOM - py0 - 16;
    float lw = 1120, lx = MARGIN, rx = MARGIN + lw + COL_GAP, rw = W - MARGIN - rx;

    // reset hit rects for this frame
    g_ldn_row_count = 0;
    g_ldn_act_count = 0;
    for (int i = 0; i < 24; i++) g_ldn_row_rects[i] = Rect{};
    for (int i = 0; i < 64; i++) g_ldn_pay_rects[i] = Rect{};
    for (int i = 0; i < 4; i++) g_ldn_act_rects[i] = Rect{};
    g_ldn_scan_rect = g_ldn_send_rect = g_ldn_test_rect = g_ldn_js_rect = Rect{};

    // ---------------- SCANNING ----------------
    if (scanning) {
        draw::panel(lx, py0, lw, ph);
        draw::text(lx + 28, py0 + 22, 22, draw::MUTED, "CIV 7 LOBBIES NEARBY", true);
        draw::spinner(lx + lw - 40, py0 + 36, 13, draw::ACCENT);
        // skeleton rows
        for (int i = 0; i < 3; i++) {
            float ry = py0 + 70 + i * 116;
            draw::rect(lx + 16, ry, lw - 32, 104, draw::PANEL2, 14);
            draw::rect(lx + 36, ry + 28, 64, 64, draw::LINE, 12);
            draw::rect(lx + 120, ry + 30, 360 - i * 40, 26, draw::LINE, 6);
            draw::rect(lx + 120, ry + 66, 520 - i * 60, 18, draw::LINE, 6);
        }
        ImVec2 lt = draw::text_size(27, "Listening on all local wireless channels...");
        draw::text(lx + (lw - lt.x) / 2, py0 + ph - 70, 27, draw::MUTED, "Listening on all local wireless channels...");

        draw::panel(rx, py0, rw, ph);
        draw::text(rx + 28, py0 + 22, 22, draw::MUTED, "SCANNING", true);
        draw::spinner(rx + 60, py0 + 120, 34, draw::ACCENT);
        draw::text(rx + 120, py0 + 96, 34, draw::TEXT, "Looking for lobbies", true);
        draw::text(rx + 120, py0 + 140, 24, draw::MUTED, "The screen stays responsive while it works");
        g_ldn_scan_rect = {rx + 28, py0 + ph - 84, rw - 56, 56};
        draw::red_button(g_ldn_scan_rect.x, g_ldn_scan_rect.y, g_ldn_scan_rect.w, g_ldn_scan_rect.h, "Cancel scan", true);

        Hint hints[] = {{ACT_CIRCLE, "Cancel"}};
        draw_bottom(hints, 1);
        return;
    }

    // ---------------- STAGE 3/4: payload list (joined) ----------------
    if (joined) {
        ldn_rebuild_payloads();
        draw::panel(lx, py0, lw, ph);
        draw::text(lx + 28, py0 + 22, 22, draw::MUTED, "LOADER PAYLOADS ON SD CARD", true);
        char cnt[24];
        snprintf(cnt, sizeof(cnt), "%d file%s", g_ldn_pay_count, g_ldn_pay_count == 1 ? "" : "s");
        float cw = draw::text_size(24, cnt).x;
        draw::text(lx + lw - 28 - cw, py0 + 22, 24, draw::MUTED, cnt);

        const float rtop = 82, rh = 104, rg = 12;
        for (int i = 0; i < g_ldn_pay_count; i++) {
            float ry = py0 + rtop + i * (rh + rg);
            if (ry + rh > py0 + ph - 12) break;
            Rect r{lx + 16, ry, lw - 32, rh};
            g_ldn_pay_rects[i] = r;
            bool focus = (g_ldn_focus == COL_LIST) && i == g_ldn_pay_sel && !loader_sent && !injecting;
            bool sel = i == g_ldn_pay_sel;
            file_row(r, g_entries[g_ldn_pay_ent[i]], focus, sel);
        }
        if (g_ldn_pay_count == 0) {
            const char *a = "No Civ 7 LDN payloads yet";
            const char *b = "Upload a Civ7LDN .C7S from the web app, then come back.";
            ImVec2 ta = draw::text_size(34, a, true), tb = draw::text_size(26, b);
            draw::text(lx + (lw - ta.x) / 2, py0 + ph / 2 - 40, 34, draw::TEXT, a, true);
            draw::text(lx + (lw - tb.x) / 2, py0 + ph / 2 + 10, 26, draw::MUTED, b);
        }

        // ---- right: detail + actions, or DONE ----
        draw::panel(rx, py0, rw, ph);
        if (loader_sent) {
            draw::text(rx + 28, py0 + 22, 22, draw::MUTED, "DONE", true);
            float oy = py0 + 70;
            draw::dl()->AddCircleFilled(ImVec2(rx + 28 + 42, oy + 42), 42, IM_COL32(60, 207, 145, 40), 24);
            ImVec2 ck = draw::text_size(44, "\xE2\x9C\x93", true);
            draw::text(rx + 28 + 42 - ck.x / 2, oy + 42 - ck.y / 2, 44, draw::OK, "\xE2\x9C\x93", true);
            draw::text(rx + 28 + 100, oy + 8, 36, draw::OK, "Loader injected", true);
            char l1[64];
            snprintf(l1, sizeof(l1), "%d of %d lines sent", ldn_route_chat_sent(), ldn_route_chat_total());
            draw::text(rx + 28 + 100, oy + 54, 24, draw::MUTED, l1);
            const char *b1 = "The Switch 2 now runs the RemoteJS loader on port 9026.";
            const char *b2 = "Send save files and other scripts from the JS tab over Wi-Fi.";
            draw::text(rx + 28, oy + 120, 24, draw::MUTED, b1);
            draw::text(rx + 28, oy + 154, 24, draw::MUTED, b2);

            float aw = rw - 56, ax = rx + 28, bh = 104, g = 14;
            float aby = py0 + ph - 28 - bh - g - 84;
            g_ldn_act_count = 3;
            g_ldn_act_rects[0] = action(ax, aby, aw, bh, ACT_CROSS, "Continue to JS tab",
                                        "Leaves the lobby and turns Wi-Fi back on", true,
                                        g_ldn_act == 0, false, false);
            float hw = (aw - g) / 2;
            g_ldn_act_rects[1] = action(ax, aby + bh + g, hw, 84, ACT_TRIANGLE, "Inject again",
                                        nullptr, false, g_ldn_act == 1, false, false);
            g_ldn_act_rects[2] = action(ax + hw + g, aby + bh + g, hw, 84, ACT_CIRCLE, "Leave lobby",
                                        nullptr, false, g_ldn_act == 2, true, false);
            Hint hints[] = {{ACT_CROSS, "Continue to JS"}, {ACT_TRIANGLE, "Inject again"}, {ACT_CIRCLE, "Leave lobby"}};
            draw_bottom(hints, 3);
        } else {
            draw::text(rx + 28, py0 + 22, 22, draw::MUTED, "SELECTED", true);
            if (g_ldn_pay_count > 0) {
                const C7sEntry &e = g_entries[g_ldn_pay_ent[g_ldn_pay_sel]];
                float x = rx + 28, y = py0 + 60;
                draw_type_tags(x, y, e.types);
                y += 44;
                draw::text_clip(x, y, 34, draw::TEXT, e.name, rw - 56, true);
                y += 46;
                char sz[32];
                format_size(e.size, sz, sizeof(sz));
                char facts[256];
                if (e.header) snprintf(facts, sizeof(facts), "%d chat lines - %s - \"%s\"", e.lines, sz, e.title);
                else snprintf(facts, sizeof(facts), "%d chat lines - %s", e.lines, sz);
                draw::text_clip(x, y, 24, draw::MUTED, facts, rw - 56);
                y += 36;
                draw::text_clip(x, y, 23, draw::MUTED, "Sends every line into the Civ 7 lobby chat.", rw - 56);
            }
            float aw = rw - 56, ax = rx + 28, bh = 112, g = 14;
            float aby = py0 + ph - 28 - bh - g - 84;
            bool can = g_ldn_pay_count > 0;
            g_ldn_act_count = 3;
            g_ldn_act_rects[0] = action(ax, aby, aw, bh, ACT_CROSS, "Inject into chat",
                                        can ? "Sends every line into the Civ 7 lobby chat"
                                            : "Pick a Civ 7 LDN payload first",
                                        true, g_ldn_focus == COL_ACTIONS && g_ldn_act == 0, false, !can);
            float hw = (aw - g) / 2;
            g_ldn_act_rects[1] = action(ax, aby + bh + g, hw, 84, ACT_TRIANGLE, "Test message",
                                        nullptr, false, g_ldn_focus == COL_ACTIONS && g_ldn_act == 1, false, false);
            g_ldn_act_rects[2] = action(ax + hw + g, aby + bh + g, hw, 84, ACT_CIRCLE, "Leave lobby",
                                        nullptr, false, g_ldn_focus == COL_ACTIONS && g_ldn_act == 2, true, false);
            g_ldn_send_rect = g_ldn_act_rects[0];
            g_ldn_test_rect = g_ldn_act_rects[1];
            Hint hints[] = {{ACT_UP, "Move"}, {ACT_CROSS, "Inject"}, {ACT_TRIANGLE, "Test message"}, {ACT_CIRCLE, "Leave lobby"}};
            draw_bottom(hints, 4);
        }

        // ---- INJECTING overlay ----
        if (injecting) {
            scrim(150);
            float cw = 1200, ch = 420, cx = (W - cw) / 2, cy = (H - ch) / 2;
            draw::panel(cx, cy, cw, ch);
            draw::text(cx + 48, cy + 40, 22, draw::MUTED, "INJECTING INTO THE LOBBY CHAT", true);
            draw::text_clip(cx + 48, cy + 76, 40, draw::TEXT, g_ldn_pay_name[0] ? g_ldn_pay_name : "payload", cw - 96, true);
            int sent = ldn_route_chat_sent(), total = ldn_route_chat_total();
            float pct = total > 0 ? (float)sent / (float)total : 0;
            if (pct > 1) pct = 1;
            char big[16];
            snprintf(big, sizeof(big), "%d%%", (int)(pct * 100));
            draw::text(cx + 48, cy + 150, 80, draw::TEXT, big, true);
            char line[48];
            snprintf(line, sizeof(line), "line %d of %d", sent, total);
            draw::text(cx + 230, cy + 188, 30, draw::MUTED, line);
            float bx = cx + 48, by = cy + 250, bw = cw - 96, bh = 24;
            draw::rect(bx, by, bw, bh, draw::PANEL2, bh / 2);
            if (pct > 0) draw::rect(bx, by, bw * pct, bh, draw::ACCENT, bh / 2);
            draw::text(cx + 48, cy + 300, 24, draw::MUTED, "Keep the Switch 2 in the lobby until this finishes.");
            float sbw = 300, sbh = 80;
            g_ldn_scan_rect = {cx + (cw - sbw) / 2, cy + ch - 40 - sbh, sbw, sbh};
            draw::red_button(g_ldn_scan_rect.x, g_ldn_scan_rect.y, sbw, sbh, "Stop", true);
            Hint hints[] = {{ACT_CIRCLE, "Stop"}};
            draw_bottom(hints, 1);
        }
        return;
    }

    // ---------------- STAGE 1: find / pick a lobby ----------------
    draw::panel(lx, py0, lw, ph);
    draw::text(lx + 28, py0 + 22, 22, draw::MUTED, "CIV 7 LOBBIES NEARBY", true);

    if (ncount > 0) {
        char hdr[48];
        uint64_t ago = g_ldn_scan_at ? (ticks_ms() - g_ldn_scan_at) / 1000 : 0;
        snprintf(hdr, sizeof(hdr), "%d found - %llus ago", ncount, (unsigned long long)ago);
        float hw = draw::text_size(24, hdr).x;
        g_ldn_test_rect = {lx + lw - 28 - 130, py0 + 18, 130, 44};  // reuse as rescan btn
        draw::rect(g_ldn_test_rect.x, g_ldn_test_rect.y, 130, 44, draw::PANEL2, 10);
        draw::frame(g_ldn_test_rect.x, g_ldn_test_rect.y, 130, 44, draw::LINE, 10, 1.4f);
        draw::button(g_ldn_test_rect.x + 10, py0 + 18 + 4, 36, ACT_SQUARE);
        draw::text(g_ldn_test_rect.x + 54, py0 + 18 + 10, 22, draw::TEXT, "Rescan", true);
        draw::text(g_ldn_test_rect.x - 20 - hw, py0 + 24, 24, draw::MUTED, hdr);

        const float rtop = 82, rh = 104, rg = 12;
        int shown = 0;
        if (g_ldn_selected >= ncount) g_ldn_selected = ncount - 1;
        if (g_ldn_selected < 0) g_ldn_selected = 0;
        for (int i = 0; i < ncount && shown < 24; i++) {
            const LdnLobbyInfo *li = ldn_route_scan_item(i);
            if (!li) break;
            float ry = py0 + rtop + shown * (rh + rg);
            if (ry + rh > py0 + ph - 60) break;
            Rect r{lx + 16, ry, lw - 32, rh};
            g_ldn_row_rects[shown] = r;
            g_ldn_row_ent[shown] = i;
            bool focus = (g_ldn_focus == COL_LIST) && i == g_ldn_selected;
            lobby_row(r, li, (char)('A' + i), focus, i == g_ldn_selected);
            shown++;
        }
        g_ldn_row_count = shown;
        draw::text(lx + 28, py0 + ph - 40, 23, draw::MUTED,
                   "Full lobbies can't be joined. Press A on a lobby to join it.");
    } else {
        // empty / first-run how-to
        float x = lx + 40, y = py0 + 50;
        draw::text(x, y, 44, draw::TEXT, "Find a Civ 7 lobby", true);
        draw::text(x, y + 56, 27, draw::MUTED, "Host a local wireless game on the Switch 2, then scan from here.");
        const char *steps[3][2] = {
            {"1  Start Civilization VII on the Switch 2", "Keep both consoles within a few metres"},
            {"2  Multiplayer > Local wireless > Host game", "Leave the lobby open and waiting for players"},
            {"3  Press A to scan", "Wi-Fi turns off while this tab is open, and comes back when you leave"},
        };
        for (int i = 0; i < 3; i++) {
            float ry = y + 130 + i * 92;
            draw::text(x, ry, 30, draw::TEXT, steps[i][0], true);
            draw::text(x + 40, ry + 40, 23, draw::MUTED, steps[i][1]);
        }
    }

    // right: lobby detail (or "Next" when empty)
    draw::panel(rx, py0, rw, ph);
    if (ncount > 0 && g_ldn_row_count > 0) {
        const LdnLobbyInfo *li = ldn_route_scan_item(g_ldn_selected);
        char cap[32];
        snprintf(cap, sizeof(cap), "LOBBY %c", (char)('A' + g_ldn_selected));
        draw::text(rx + 28, py0 + 22, 22, draw::MUTED, cap, true);
        float x = rx + 28, y = py0 + 64, kw = rw - 56;
        bool full = li && !li->joinable;
        draw::text(x, y, 36, full ? draw::MUTED : draw::TEXT, "Civ 7 lobby", true);
        draw::text(x, y + 44, 24, draw::MUTED, full ? (li->problem[0] ? li->problem : "Can't join") : "Ready to join");
        y += 96;
        char v[32];
        snprintf(v, sizeof(v), "%d of %d", li ? (int)li->node_count : 0, li ? (int)li->node_count_max : 0);
        kv_row(x, y, kw, "Players", v, draw::TEXT); y += 56;
        snprintf(v, sizeof(v), "%d", li ? (int)li->channel : 0);
        kv_row(x, y, kw, "Channel", v, draw::TEXT); y += 56;
        snprintf(v, sizeof(v), "v%d", li ? (int)li->version : 0);
        kv_row(x, y, kw, "Game version", v, draw::TEXT); y += 56;
        kv_row(x, y, kw, "Joinable", full ? "No" : "Yes", full ? draw::ERR : draw::OK); y += 56;

        char jl[48];
        snprintf(jl, sizeof(jl), "Join lobby %c", (char)('A' + g_ldn_selected));
        g_ldn_send_rect = action(x, py0 + ph - 28 - 112, kw, 112, ACT_CROSS, jl,
                                 full ? "This lobby is full" : "Joins as a player - nothing is sent yet",
                                 true, g_ldn_focus == COL_ACTIONS, false, full);
        g_ldn_act_count = 1;
        Hint hints[] = {{ACT_UP, "Choose lobby"}, {ACT_CROSS, "Join"}, {ACT_SQUARE, "Rescan"}, {ACT_R1, "Switch tab"}};
        draw_bottom(hints, 4);
    } else {
        draw::text(rx + 28, py0 + 22, 22, draw::MUTED, "NEXT", true);
        draw::text(rx + 28, py0 + 70, 26, draw::MUTED, "Scanning takes about 2 seconds.");
        draw::text(rx + 28, py0 + 106, 26, draw::MUTED, "Lobbies show player count and signal");
        draw::text(rx + 28, py0 + 142, 26, draw::MUTED, "so you can pick the right one.");
        g_ldn_scan_rect = action(rx + 28, py0 + ph - 28 - 112, rw - 56, 112, ACT_CROSS,
                                 "Scan for lobbies", "Local wireless (LDN)", true, true, false, false);
        Hint hints[] = {{ACT_CROSS, "Scan"}, {ACT_L1, ""}, {ACT_R1, "Switch tab"}};
        draw_bottom(hints, 3);
    }

    // ---------------- JOINING overlay ----------------
    if (connected && !joined) {
        scrim();
        float cw = 1000, ch = 560, cx = (W - cw) / 2, cy = (H - ch) / 2;
        draw::panel(cx, cy, cw, ch);
        char cap[32];
        snprintf(cap, sizeof(cap), "JOINING LOBBY %c", (char)('A' + g_ldn_selected));
        draw::text(cx + 48, cy + 40, 22, draw::ERR, cap, true);
        draw::text(cx + 48, cy + 72, 44, draw::TEXT, "Connecting to the host", true);
        draw::text(cx + 48, cy + 128, 25, draw::MUTED, "Keep the Switch 2 on the lobby screen.");
        int attempt = ldn_route_join_attempt();
        char at[24];
        snprintf(at, sizeof(at), "attempt %d of 3", attempt < 1 ? 1 : attempt);
        float cly = cy + 190;
        check(cx + 48, cly, cw - 96, 2, "Connect to local wireless", nullptr);
        check(cx + 48, cly + 64, cw - 96, 1, "Say hello to the host", at);
        check(cx + 48, cly + 128, cw - 96, 0, "Register as a player", nullptr);
        float sbw = 340, sbh = 80;
        g_ldn_scan_rect = {cx + (cw - sbw) / 2, cy + ch - 40 - sbh, sbw, sbh};
        draw::red_button(g_ldn_scan_rect.x, g_ldn_scan_rect.y, sbw, sbh, "Cancel", true);
        Hint hints[] = {{ACT_CIRCLE, "Cancel"}};
        draw_bottom(hints, 1);
    }

    // ---------------- JOIN-FAILED overlay ----------------
    if (join_failed) {
        scrim();
        float cw = 1000, ch = 640, cx = (W - cw) / 2, cy = (H - ch) / 2;
        draw::panel(cx, cy, cw, ch);
        draw::frame(cx, cy, cw, ch, IM_COL32(255, 107, 107, 130), 16, 1.5f);
        draw::text(cx + 48, cy + 40, 22, draw::ERR, "COULD NOT JOIN THE LOBBY", true);
        draw::text(cx + 48, cy + 74, 44, draw::TEXT,
                   ldn_route_join_error()[0] ? ldn_route_join_error() : "The host didn't answer", true);
        draw::text(cx + 48, cy + 132, 25, draw::MUTED, "No reply after 3 attempts.");
        draw::text(cx + 48, cy + 190, 22, draw::MUTED, "USUALLY THIS MEANS", true);
        const char *why[3] = {
            "- The lobby was closed or the game already started",
            "- The Switch 2 is too far away",
            "- The game version does not match (needs hold-R launch over Civ 7)",
        };
        for (int i = 0; i < 3; i++) draw::text(cx + 48, cy + 230 + i * 40, 25, draw::TEXT, why[i]);
        float bw = (cw - 96 - 18) / 2, bh = 86, by = cy + ch - 44 - bh;
        g_ldn_err_rects[0] = action(cx + 48, by, bw, bh, ACT_CROSS, "Try again", nullptr, true, g_ldn_err_sel == 0, false, false);
        g_ldn_err_rects[1] = action(cx + 48 + bw + 18, by, bw, bh, ACT_CIRCLE, "Back to lobbies", nullptr, false, g_ldn_err_sel == 1, false, false);
        Hint hints[] = {{ACT_CROSS, "Try again"}, {ACT_CIRCLE, "Back to lobbies"}};
        draw_bottom(hints, 2);
    }

    // ---------------- LEAVE confirm modal ----------------
    if (g_ldn_modal == LM_LEAVE) {
        scrim();
        float cw = 800, ch = 420, cx = (W - cw) / 2, cy = (H - ch) / 2;
        draw::panel(cx, cy, cw, ch);
        draw::text(cx + 48, cy + 48, 44, draw::TEXT, "Leave this lobby?", true);
        draw::text(cx + 48, cy + 120, 26, draw::MUTED, "You'll need to scan and join again to inject.");
        draw::text(cx + 48, cy + 156, 26, draw::MUTED, "Wi-Fi turns back on.");
        float bw = (cw - 96 - 18) / 2, bh = 86, by = cy + ch - 44 - bh;
        g_ldn_modal_rects[0] = action(cx + 48, by, bw, bh, ACT_CIRCLE, "Stay", nullptr, false, g_ldn_modal_sel == 0, false, false);
        g_ldn_modal_rects[1] = action(cx + 48 + bw + 18, by, bw, bh, ACT_CROSS, "Leave", nullptr, true, g_ldn_modal_sel == 1, true, false);
        Hint hints[] = {{ACT_CIRCLE, "Stay"}, {ACT_CROSS, "Leave"}};
        draw_bottom(hints, 2);
    }
}

void ldn_select_payload(int ent_idx) {
    if (ent_idx < 0 || ent_idx >= g_count) return;
    snprintf(g_ldn_pay_name, sizeof(g_ldn_pay_name), "%s", g_entries[ent_idx].name);
    ldn_route_set_payload(g_ldn_pay_name);
}
void ldn_prompt_test_chat() {
    char text[480] = {0};
    if (ask_text("Civ 7 chat", "Type a line, then OK to send", "", text, sizeof(text)))
        ldn_route_send_chat(text);
}

// ============================ JS TAB ========================================
void js_refresh_list() {
    g_js_count = remote_js_list(g_js_names, 64);
    if (g_js_selected >= g_js_count) g_js_selected = g_js_count > 0 ? g_js_count - 1 : 0;
    if (g_js_selected < 0) g_js_selected = 0;
}

void js_send_selected() {
    if (g_js_count <= 0 || remote_js_busy()) return;
    if (!remote_js_have_loader()) { remote_js_scan(); return; }
    const char *name = g_js_names[g_js_selected];
    if (remote_js_is_persist(name)) {
        static uint64_t armed_at = 0;
        uint64_t now = ticks_ms();
        if (armed_at == 0 || now - armed_at > 6000) {
            armed_at = now;
            set_toast("Press Send again to WRITE the Civ 7 save");
            return;
        }
        armed_at = 0;
    }
    remote_js_send(name);
}

// A plain .js row (combined .C7S files already show in the SD list too).
static void js_row(const Rect &r, const char *name, bool focus, bool sel) {
    ldnui::row_frame(r, focus, sel);
    bool persist = remote_js_is_persist(name);
    bool chain = remote_js_is_chain(name);
    draw::file_icon(r.x + 20, r.y + (r.h - 48) / 2, 48,
                    persist ? IM_COL32(255, 150, 140, 255)
                    : chain ? IM_COL32(255, 198, 120, 255)
                            : IM_COL32(196, 166, 255, 255));
    bool combined = name_is_c7s(name);
    draw::text_clip(r.x + 84, r.y + 22, 32, draw::TEXT, name, r.w - 84 - 200, true);
    draw::text_clip(r.x + 84, r.y + 60, 23, draw::MUTED,
                    persist ? "Writes Civ 7 save (one-time)"
                          : chain ? "CivSwitchFS + kaiHEN chain"
                                  : combined ? "JS Payload + save template" : "plain .js file",
                    r.w - 84 - 200);
    const char *tag = persist ? "PERSIST" : chain ? "FS/kaiHEN" : "JS Payload";
    ImU32 tfg = persist ? IM_COL32(255, 150, 140, 255)
               : chain ? IM_COL32(255, 198, 120, 255) : IM_COL32(196, 166, 255, 255);
    ImU32 tbg = persist ? IM_COL32(255, 107, 107, 38)
               : chain ? IM_COL32(255, 150, 50, 38) : IM_COL32(140, 90, 255, 38);
    ImVec2 ts = draw::text_size(20, tag, true);
    float tw = ts.x + 24, tx = r.x + r.w - 20 - tw;
    draw::rect(tx, r.y + (r.h - 30) / 2, tw, 30, tbg, 7);
    draw::text(tx + 12, r.y + (r.h - ts.y) / 2, 20, tfg, tag, true);
}


void draw_js_finder(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    draw_top(s, u);
    float x = MARGIN, w = W - 2 * MARGIN, y = CONTENT_Y;
    draw::panel(x, y, w, H - BOTTOM - y - 16);
    draw::text(x + 28, y + 20, 34, draw::TEXT, "Find a RemoteJS Loader", true);
    draw::text_clip(x + 28, y + 66, 22, draw::MUTED,
        "Scan your Wi-Fi for a Switch 2 running the Civ 7 RemoteJSLoader, then connect.", w - 56);
    bool busy = remote_js_busy();
    int n = remote_js_loader_count();
    if (busy) {
        draw::spinner(x + 64, y + 156, 28, draw::ACCENT);
        draw::text(x + 118, y + 138, 30, draw::TEXT, "Scanning Wi-Fi...", true);
        draw::text_clip(x + 118, y + 178, 22, draw::MUTED, remote_js_status(), w - 170);
    } else if (n == 0) {
        draw::text(x + 28, y + 140, 30, draw::MUTED, "No loader found.", true);
        draw::text(x + 28, y + 184, 24, draw::MUTED, "Press Y (or Scan) to scan your Wi-Fi.", true);
    } else {
        if (g_js_finder_sel >= n) g_js_finder_sel = n - 1;
        if (g_js_finder_sel < 0) g_js_finder_sel = 0;
        float ry = y + 120, rh = 82, rg = 12;
        for (int i = 0; i < n && i < 16; i++) {
            Rect r{x + 28, ry, w - 56, rh};
            g_js_finder_rects[i] = r;
            bool on = (g_js_finder_sel == i);
            draw::rect(r.x, r.y, r.w, r.h, on ? IM_COL32(33, 45, 72, 255) : draw::PANEL2, 14);
            draw::frame(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::LINE, 14, on ? 2.2f : 1.2f);
            draw::text(r.x + 24, r.y + (r.h - 30) / 2, 30, on ? draw::WHITE : draw::TEXT, remote_js_loader_at(i), true);
            draw::text(r.x + r.w - 24 - 70, r.y + (r.h - 24) / 2, 22, draw::ACCENT, "A: use");
            ry += rh + rg;
        }
    }
    float by = H - BOTTOM - 24 - 70;
    g_js_finder_scan = {x + 28, by, 260, 70};
    draw::rect(by ? g_js_finder_scan.x : 0, by, 260, 70, draw::PANEL2, 14);
    draw::frame(g_js_finder_scan.x, by, 260, 70, draw::LINE, 14, 1.2f);
    draw::text(g_js_finder_scan.x + 24, by + 22, 26, draw::TEXT, "Scan (Y)", true);
    g_js_finder_connect = {x + 308, by, 320, 70};
    bool can = !busy && n > 0;
    draw::rect(g_js_finder_connect.x, by, 320, 70, can ? draw::ACCENT : draw::PANEL2, 14);
    draw::frame(g_js_finder_connect.x, by, 320, 70, can ? draw::ACCENT : draw::LINE, 14, 1.2f);
    draw::text(g_js_finder_connect.x + 24, by + 22, 26, can ? draw::WHITE : draw::MUTED, "Connect (A)", true);
    Hint hints[] = {{ACT_SQUARE, "Scan"}, {ACT_CROSS, "Connect"}, {ACT_L1, ""}, {ACT_R1, "Menu"}};
    draw_bottom(hints, 4);
}

void draw_js(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    if (!remote_js_have_loader()) { draw_js_finder(s, u); return; }
    draw_top(s, u);
    using namespace ldnui;
    float x = MARGIN, w = W - 2 * MARGIN;

    uint64_t now = ticks_ms();
    if (now - g_js_refresh_at > 1000) { g_js_refresh_at = now; js_refresh_list(); }

    RjsPhase ph = remote_js_phase();
    bool busy = remote_js_busy();
    bool have = remote_js_have_loader();
    bool sending = busy && ph == RJS_SENDING;

    // ---- loader status strip ----
    float stripY = CONTENT_Y, stripH = 96;
    draw::panel(x, stripY, w, stripH);
    float ix = x + 28, iy = stripY + (stripH - 64) / 2;
    ImU32 dotc = ph == RJS_ERROR ? draw::ERR : have ? draw::OK : busy ? draw::ACCENT2 : draw::MUTED;
    draw::dl()->AddCircleFilled(ImVec2(ix + 32, iy + 32), 32, IM_COL32(255, 255, 255, 14), 24);
    if (busy) draw::spinner(ix + 32, iy + 32, 22, draw::ACCENT);
    else draw::dl()->AddCircleFilled(ImVec2(ix + 32, iy + 32), 11, dotc, 20);
    const char *big;
    char bigbuf[96];
    if (ph == RJS_ERROR) { snprintf(bigbuf, sizeof(bigbuf), "Lost the loader"); big = bigbuf; }
    else if (have) { snprintf(bigbuf, sizeof(bigbuf), "Loader running at %s", remote_js_loader_ip_str()); big = bigbuf; }
    else if (busy) big = "Searching your Wi-Fi for the Switch 2...";
    else big = "No loader found yet";
    draw::text(ix + 88, stripY + 24, 30, draw::TEXT, big, true);
    draw::text_clip(ix + 88, stripY + 60, 23, draw::MUTED, remote_js_status(), w - 400);
    // strip buttons (search / LDN)
    g_js_scan_rect = {x + w - 28 - 220, stripY + (stripH - 60) / 2, 220, 60};
    draw::rect(g_js_scan_rect.x, g_js_scan_rect.y, 220, 60, draw::PANEL2, 12);
    draw::frame(g_js_scan_rect.x, g_js_scan_rect.y, 220, 60, draw::LINE, 12, 1.4f);
    draw::button(g_js_scan_rect.x + 14, g_js_scan_rect.y + 8, 44, ACT_SQUARE);
    draw::text(g_js_scan_rect.x + 70, g_js_scan_rect.y + 16, 26, draw::TEXT, have ? "Search again" : "Search Wi-Fi", true);

    float py0 = stripY + stripH + 16;
    float ph_h = H - BOTTOM - py0 - 16;
    float lw = 1120, lx = MARGIN, rx = MARGIN + lw + COL_GAP, rw = W - MARGIN - rx;

    for (int i = 0; i < 64; i++) g_js_row_rects[i] = Rect{};

    // ---- payload list ----
    draw::panel(lx, py0, lw, ph_h);
    draw::text(lx + 28, py0 + 22, 22, draw::MUTED, "JS PAYLOADS ON SD CARD", true);
    char cnt[24];
    snprintf(cnt, sizeof(cnt), "%d file%s", g_js_count, g_js_count == 1 ? "" : "s");
    float cw2 = draw::text_size(24, cnt).x;
    draw::text(lx + lw - 28 - cw2, py0 + 22, 24, draw::MUTED, cnt);

    const float rtop = 82, rh = 104, rg = 12;
    int vis = (int)((ph_h - rtop - 16) / (rh + rg));
    if (vis < 1) vis = 1;
    if (g_js_selected < g_js_first) g_js_first = g_js_selected;
    if (g_js_selected >= g_js_first + vis) g_js_first = g_js_selected - vis + 1;
    if (g_js_first < 0) g_js_first = 0;
    for (int i = 0; i < vis; i++) {
        int idx = g_js_first + i;
        if (idx >= g_js_count) break;
        Rect r{lx + 16, py0 + rtop + i * (rh + rg), lw - 32, rh};
        g_js_row_rects[idx] = r;
        bool focus = (g_js_focus == COL_LIST) && idx == g_js_selected && !sending;
        js_row(r, g_js_names[idx], focus, idx == g_js_selected);
    }
    if (g_js_first > 0) draw::text(lx + lw / 2 - 6, py0 + rtop - 24, 22, draw::MUTED, "^");
    if (g_js_first + vis < g_js_count) draw::text(lx + lw / 2 - 6, py0 + ph_h - 28, 22, draw::MUTED, "v");

    if (g_js_count == 0) {
        const char *a = "No JS payloads yet";
        ImVec2 ta = draw::text_size(38, a, true);
        draw::text(lx + (lw - ta.x) / 2, py0 + ph_h / 2 - 50, 38, draw::TEXT, a, true);
        const char *b = "Add a .js file or a JS Payload .C7S to the SD card.";
        ImVec2 tb = draw::text_size(26, b);
        draw::text(lx + (lw - tb.x) / 2, py0 + ph_h / 2 + 4, 26, draw::MUTED, b);
    }

    // ---- right: detail + send, or add-from-web when empty ----
    draw::panel(rx, py0, rw, ph_h);
    if (g_js_count > 0) {
        draw::text(rx + 28, py0 + 22, 22, draw::MUTED, "SELECTED", true);
        const char *name = g_js_names[g_js_selected];
        bool combined = name_is_c7s(name);
        bool chain = remote_js_is_chain(name);
        bool persist = remote_js_is_persist(name);
        float dx = rx + 28, dy = py0 + 64;
        const char *tag = persist ? "PERSIST · Civ 7 save"
                          : chain ? "FS/kaiHEN · CivSwitchFS"
                          : combined ? "JS Payload + save template" : "JS Payload";
        ImVec2 tts = draw::text_size(20, tag, true);
        draw::rect(dx, dy, tts.x + 24, 30,
                   persist ? IM_COL32(255, 107, 107, 38)
                   : chain ? IM_COL32(255, 150, 50, 38) : IM_COL32(140, 90, 255, 38), 7);
        draw::text(dx + 12, dy + (30 - tts.y) / 2, 20,
                   persist ? IM_COL32(255, 150, 140, 255)
                   : chain ? IM_COL32(255, 198, 120, 255) : IM_COL32(196, 166, 255, 255), tag, true);
        dy += 44;
        draw::text_clip(dx, dy, 34, draw::TEXT, name, rw - 56, true);
        dy += 48;
        draw::text_clip(dx, dy, 24, draw::MUTED,
                        persist ? "Installs the save-resident chain once; afterwards Civ 7 runs kaiHEN on every launch."
                          : chain ? "Promotion + kaiHEN in one eval. Needs kaiHEN files on the Switch 2 SD; takes minutes."
                          : combined ? "Uploads a save template, then runs the installer."
                                     : "Evaluated by the loader on the Switch 2.", rw - 56);

        bool persist_sel = remote_js_is_persist(name);
        bool can = !busy;
        char sl[160];
        if (!have) snprintf(sl, sizeof(sl), "Search for the loader");
        else if (persist_sel) snprintf(sl, sizeof(sl), "Write persistence to save");
        else snprintf(sl, sizeof(sl), "Send to Switch 2");
        const char *sub = busy ? "Working..."
                        : !have ? "Find the Switch 2 loader first"
                        : persist_sel ? "Writes the Civ 7 save - asks twice"
                                      : "Sends over Wi-Fi to the loader";
        g_js_send_rect = action(dx, py0 + ph_h - 28 - 120, rw - 56, 120, ACT_CROSS, sl, sub,
                                true, g_js_focus == COL_ACTIONS, false, !can);

        // DONE / ERROR banners above the button
        if (ph == RJS_DONE && !busy) {
            float by = py0 + ph_h - 28 - 120 - 16 - 92;
            draw::rect(dx, by, rw - 56, 92, IM_COL32(60, 207, 145, 26), 12);
            draw::frame(dx, by, rw - 56, 92, IM_COL32(60, 207, 145, 120), 12, 1.4f);
            draw::text(dx + 20, by + 16, 30, draw::OK, "Done", true);
            draw::text_clip(dx + 20, by + 54, 22, draw::MUTED, remote_js_status(), rw - 96);
        } else if (ph == RJS_ERROR && !busy) {
            float by = py0 + ph_h - 28 - 120 - 16 - 92;
            draw::rect(dx, by, rw - 56, 92, IM_COL32(255, 107, 107, 24), 12);
            draw::frame(dx, by, rw - 56, 92, IM_COL32(255, 107, 107, 120), 12, 1.4f);
            draw::text(dx + 20, by + 16, 30, draw::ERR, "Last send failed", true);
            draw::text_clip(dx + 20, by + 54, 22, draw::MUTED, remote_js_status(), rw - 96);
        }
        Hint hints[] = {{ACT_UP, "Choose payload"}, {ACT_CROSS, have ? "Send" : "Find & send"},
                        {ACT_SQUARE, "Search Wi-Fi"}, {ACT_OPTIONS, "Enter IP"}};
        draw_bottom(hints, 4);
    } else {
        draw::text(rx + 28, py0 + 22, 22, draw::MUTED, "ADD ONE FROM YOUR PHONE OR PC", true);
        char url[160];
        web_url(s, url, sizeof(url));
        draw::text(rx + 28, py0 + 70, 26, draw::MUTED, has_net_ip(s) ? "Open the web app and drop the file in:" : "Connect to a network to use the web app.");
        if (has_net_ip(s)) draw::text_clip(rx + 28, py0 + 110, 40, draw::ACCENT, url, rw - 56, true);
        draw::text(rx + 28, py0 + 180, 24, draw::MUTED, "Or copy it to");
        draw::dl()->AddText(platform::font_mono, 24, ImVec2(rx + 28, py0 + 214), draw::TEXT, "sdmc:/switch/C7S-Loader/");
        Hint hints[] = {{ACT_SQUARE, "Search Wi-Fi"}, {ACT_L1, ""}, {ACT_R1, "Switch tab"}};
        draw_bottom(hints, 3);
    }

    // ---- SENDING overlay ----
    if (sending) {
        scrim(150);
        float cw = 1100, ch = 420, cx = (W - cw) / 2, cy = (H - ch) / 2;
        draw::panel(cx, cy, cw, ch);
        char cap[96];
        snprintf(cap, sizeof(cap), "SENDING TO %s", remote_js_loader_ip_str());
        draw::text(cx + 48, cy + 44, 22, draw::ACCENT2, cap, true);
        draw::text_clip(cx + 48, cy + 80, 42, draw::TEXT, g_js_names[g_js_selected], cw - 96, true);
        draw::spinner(cx + 72, cy + 210, 34, draw::ACCENT);
        draw::text_clip(cx + 130, cy + 186, 30, draw::TEXT, remote_js_status(), cw - 200, true);
        draw::text(cx + 130, cy + 228, 24, draw::MUTED, "Keep Civ 7 open on the Switch 2.");
        const char *lg = remote_js_log();
        if (lg && lg[0]) {
            size_t L = strlen(lg);
            const char *tail = L > 1600 ? lg + L - 1600 : lg;
            char copy[1664];
            snprintf(copy, sizeof(copy), "%s", tail);
            const char *ring[5];
            int ri = 0, rc = 0;
            char *p = copy;
            while (*p) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = '\0';
                if (*p) {
                    ring[ri] = p;
                    ri = (ri + 1) % 5;
                    if (rc < 5) rc++;
                }
                if (!nl) break;
                p = nl + 1;
            }
            float ly = cy + 266;
            int first = (ri - rc + 5) % 5;
            for (int i = 0; i < rc; i++) {
                const char *ln = ring[(first + i) % 5];
                draw::text_clip(cx + 48, ly, 20, draw::MUTED, ln, cw - 96);
                ly += 24;
            }
        }
        Hint hints[] = {{ACT_NONE, ""}};
        draw_bottom(hints, 0);
    }
}


// ============================ ARTEMIS TAB =================================
static int g_art_sel = 0;
static bool g_art_confirm = false;
static int g_art_confirm_sel = 0;
static bool g_art_same_lan = false;
static bool g_art_90dns = false;
static Rect g_art_cb_rects[2];
static Rect g_art_btn_rect;
static int g_art_uploader = 8;
static int g_art_launcher = 9;
static unsigned short g_art_port = 39393;
static Rect g_art_rects[8];

static bool artemis_slots_ok(void) {
    return g_art_uploader >= 4 && g_art_uploader <= 120 &&
           g_art_launcher >= 4 && g_art_launcher <= 120 &&
           g_art_uploader != g_art_launcher;
}

static bool artemis_confirm_ready(const C7sAppSnapshot &s) {
    const UsbCompositeStatus *u = usb_composite_status();
    bool usb = u && u->pad_ready && u->kbd_ready;
    bool wifi = s.ip[0] && strcmp(s.ip, "unknown") && strcmp(s.ip, "0.0.0.0");
    return g_art_same_lan && g_art_90dns && wifi && usb && artemis_slots_ok();
}

static void artemis_send_usb(const C7sAppSnapshot &s) {
    if (!usb_link_ready(usb_composite_status())) { g_usb_modal = true; return; }
    if (!artemis_confirm_ready(s)) { set_toast("Conditions not met"); return; }
    if (!artemis_write_sle("artemis-uploader.sle", s.ip, (int)g_art_port,
                           g_art_launcher, g_art_uploader)) {
        set_toast("Cannot write artemis-uploader.sle"); return;
    }
    app_request_start("artemis-uploader.sle");
    set_toast("Typing in 5s - open slot %d and press X", g_art_uploader);
}

static void artemis_activate(const C7sAppSnapshot &s) {
    char b[16], o[16];
    if (g_art_sel == 0) {
        snprintf(b, sizeof(b), "%d", g_art_uploader);
        if (ask_text("Uploader slot", "4-120 (keep 1-3 free)", b, o, sizeof(o))) {
            int v = atoi(o); if (v >= 4 && v <= 120) g_art_uploader = v; else set_toast("Slot must be 4-120");
        }
    } else if (g_art_sel == 1) {
        snprintf(b, sizeof(b), "%d", g_art_launcher);
        if (ask_text("Launcher slot", "4-120, different from uploader", b, o, sizeof(o))) {
            int v = atoi(o); if (v >= 4 && v <= 120) g_art_launcher = v; else set_toast("Slot must be 4-120");
        }
    } else if (g_art_sel == 2) {
        snprintf(b, sizeof(b), "%u", (unsigned)g_art_port);
        if (ask_text("Server port", "1-65535", b, o, sizeof(o))) {
            int v = atoi(o); if (v >= 1 && v <= 65535) g_art_port = (unsigned short)v; else set_toast("Bad port");
        }
    } else if (g_art_sel == 3) {
        if (!artemis_serve_busy()) { artemis_serve_start(g_art_port); set_toast("Listening on :%u", (unsigned)g_art_port); }
    } else if (g_art_sel == 4) {
        g_art_confirm = true;
        g_art_confirm_sel = 0;
    }
}

void draw_artemis(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    draw_top(s, u);
    float x = MARGIN, w = W - 2 * MARGIN, y = CONTENT_Y;
    draw::panel(x, y, w, H - BOTTOM - y - 16);
    draw::text(x + 28, y + 20, 34, draw::TEXT, "Seedsow - Save Updater", true);
    draw::text_clip(x + 28, y + 62, 22, draw::MUTED,
        "Add Alula's Artemis Launcher to an existing Seedsow Lua Editor save. Requires both consoles on the same Wi-Fi.", w - 56);
    bool usb = u && u->pad_ready && u->kbd_ready;
    char usbline[96];
    snprintf(usbline, sizeof(usbline), "USB to Switch 2: %s", usb ? "ready" : "not connected");
    draw::text(x + 28, y + 124, 22, usb ? draw::OK : draw::MUTED, usbline, true);
    char ipn[96];
    snprintf(ipn, sizeof(ipn), "Server: %s:%u   run %s",
             (s.ip[0] && strcmp(s.ip, "unknown")) ? s.ip : "(connect Wi-Fi)", (unsigned)g_art_port, artemis_run_id());
    draw::text_clip(x + 360, y + 124, 22, draw::MUTED, ipn, w - 400);
    if (s.running) {
        char pr[96]; snprintf(pr, sizeof(pr), "Typing: %d/%d", s.step, s.total);
        draw::text(x + 28, y + 152, 22, draw::ACCENT2, pr, true);
    }

    const char *labels[5] = {"Uploader slot", "Launcher slot", "Server port", "Launch Server Only", "INSTALL (review + send)"};
    char vals[5][32];
    snprintf(vals[0], 32, "%d", g_art_uploader);
    snprintf(vals[1], 32, "%d", g_art_launcher);
    snprintf(vals[2], 32, "%u", (unsigned)g_art_port);
    snprintf(vals[3], 32, "%s", artemis_serve_busy() ? "running" : "stopped");
    snprintf(vals[4], 32, "%s", "");
    float ry = y + 182, rh = 70, rg = 10;
    for (int i = 0; i < 5; i++) {
        Rect r{x + 28, ry, w - 56, rh};
        g_art_rects[i] = r;
        bool on = (g_art_sel == i);
        draw::rect(r.x, r.y, r.w, r.h, on ? IM_COL32(33, 45, 72, 255) : draw::PANEL2, 12);
        draw::frame(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::LINE, 12, on ? 2.0f : 1.2f);
        draw::text(r.x + 24, r.y + (r.h - 30) / 2, 28, on ? draw::WHITE : draw::TEXT, labels[i], true);
        if (i < 4) {
            ImVec2 ts = draw::text_size(26, vals[i]);
            draw::text(r.x + r.w - 24 - ts.x, r.y + (r.h - ts.y) / 2, 26, draw::MUTED, vals[i]);
        } else {
            draw::text(r.x + r.w - 24 - 70, r.y + (r.h - 24) / 2, 22, draw::ACCENT, "A: go");
        }
        ry += rh + rg;
    }
    {
        float sy = ry + 6;
        float sh = (H - BOTTOM - 16) - sy - 8;
        if (sh < 120) sh = 120;
        Rect box{x + 28, sy, w - 56, sh};
        draw::rect(box.x, box.y, box.w, box.h, draw::PANEL2, 14);
        draw::frame(box.x, box.y, box.w, box.h, draw::LINE, 14, 1.2f);
        ArtPhase ph = artemis_phase();
        const char *pl = ph == ART_LISTENING ? "LISTENING" : ph == ART_SENDING ? "UPLOADING"
                       : ph == ART_DONE ? "DONE" : ph == ART_ERROR ? "ERROR" : "IDLE";
        ImU32 pc = ph == ART_LISTENING ? draw::ACCENT : ph == ART_SENDING ? draw::ACCENT2
                 : ph == ART_DONE ? draw::OK : ph == ART_ERROR ? draw::ERR : draw::MUTED;
        draw::text(box.x + 24, box.y + 16, 32, pc, pl, true);
        char l[220];
        snprintf(l, sizeof(l), "port :%u   peer: %s",
                 (unsigned)artemis_port(), artemis_peer()[0] ? artemis_peer() : "(no client yet)");
        draw::text_clip(box.x + 24, box.y + 62, 24, draw::MUTED, l, box.w - 48);
        snprintf(l, sizeof(l), "sending: %s    run %s",
                 artemis_current()[0] ? artemis_current() : "-", artemis_run_id());
        draw::text_clip(box.x + 24, box.y + 94, 24, draw::MUTED, l, box.w - 48);
        unsigned long long sent = artemis_sent(), total = artemis_total();
        char bs[64];
        snprintf(bs, sizeof(bs), "%llu / %llu bytes", sent, total);
        float barx = box.x + 24, bary = box.y + 132, barh = 22;
        float barw = box.w - 48 - 250;
        if (barw < 100) barw = box.w - 48;
        draw::rect(barx, bary, barw, barh, draw::PANEL, barh / 2);
        float frac = total ? (float)((double)sent / (double)total) : 0.0f;
        if (frac > 1) frac = 1;
        if (frac > 0) draw::rect(barx, bary, barw * frac, barh,
                                 ph == ART_DONE ? draw::OK : draw::ACCENT, barh / 2);
        draw::text(barx + barw + 16, bary - 2, 24, draw::MUTED, bs);
        draw::text_clip(box.x + 24, box.y + 170, 22, draw::MUTED, artemis_status(), box.w - 48);
    }

    if (g_art_confirm) {
        ldnui::scrim(180);
        float cw = 1080, ch = 470, cx = (W - cw) / 2, cy = (H - ch) / 2;
        draw::panel(cx, cy, cw, ch);
        draw::text(cx + 40, cy + 24, 32, draw::TEXT, "Before installing", true);

        const char *cbtext[2] = {
            "Both consoles on the same Wi-Fi",
            "90DNS enabled on Switch 2 (blocks Nintendo)"
        };
        bool cbval[2] = { g_art_same_lan, g_art_90dns };
        for (int i = 0; i < 2; i++) {
            Rect r{cx + 32, cy + 80 + i * 64, cw - 64, 54};
            g_art_cb_rects[i] = r;
            bool foc = (g_art_confirm_sel == i);
            draw::rect(r.x, r.y, r.w, r.h, foc ? IM_COL32(33,45,72,255) : draw::PANEL2, 10);
            draw::frame(r.x, r.y, r.w, r.h, foc ? draw::ACCENT : draw::LINE, 10, foc ? 2.0f : 1.2f);
            float bx = r.x + 20, by = r.y + 13;
            draw::rect(bx, by, 28, 28, cbval[i] ? draw::OK : draw::PANEL, 6);
            draw::frame(bx, by, 28, 28, cbval[i] ? draw::OK : draw::LINE, 6, 1.5f);
            if (cbval[i]) draw::text(bx + 8, by + 2, 20, draw::BG, "x", true);
            draw::text(r.x + 66, r.y + (r.h - 26) / 2, 25, draw::TEXT, cbtext[i], true);
        }
        char l[200];
        snprintf(l, sizeof(l), "Switch 1 Wi-Fi: %s   USB: %s",
                 (s.ip[0] && strcmp(s.ip, "unknown") && strcmp(s.ip, "0.0.0.0")) ? s.ip : "NONE",
                 (usb_composite_status() && usb_composite_status()->pad_ready && usb_composite_status()->kbd_ready) ? "ready" : "not connected");
        draw::text_clip(cx + 40, cy + 214, 22, draw::MUTED, l, cw - 80);

        bool ready = artemis_confirm_ready(s);
        Rect b{cx + 32, cy + 258, cw - 64, 96};
        g_art_btn_rect = b;
        bool bfoc = (g_art_confirm_sel == 2);
        draw::rect(b.x, b.y, b.w, b.h, ready ? (bfoc ? draw::ACCENT : IM_COL32(60,120,90,255)) : draw::PANEL2, 16);
        draw::frame(b.x, b.y, b.w, b.h, ready ? draw::ACCENT : draw::LINE, 16, bfoc ? 2.4f : 1.2f);
        draw::text(b.x + 28, b.y + (b.h - 34) / 2, 34, ready ? draw::WHITE : draw::MUTED,
                   "Send USB Payload NOW", true);
        draw::text_clip(cx + 40, cy + 372, 22, draw::MUTED,
                        ready ? "Writes a fresh artemis-uploader.sle and types it over USB."
                              : "Check both boxes; need Wi-Fi and USB ready.",
                        cw - 80);
        Hint ch2[] = {{ACT_UP, "Select"}, {ACT_CROSS, "Toggle / Send"}, {ACT_CIRCLE, "Cancel"}};
        draw_bottom(ch2, 3);
    } else {
        Hint hints[] = {{ACT_UP, "Select"}, {ACT_CROSS, "Change / Go"}, {ACT_L1, ""}, {ACT_R1, "Switch tab"}};
        draw_bottom(hints, 4);
    }
}


// ========================== SEEDSOW KAIHEN TAB ============================
static int g_seed_sel = 0;
static char g_seed_ip[64] = "";
static Rect g_seed_rects[16];
static int g_seed_payload_sel = -1;
static bool g_seed_connected = false;
static int g_seed_list_sel = 0;
static char g_seed_payloads[32][128];
static int g_seed_payload_count = 0;
static uint64_t g_seed_payload_at = 0;

void draw_seedsow(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    draw_top(s, u);
    float x = MARGIN, w = W - 2 * MARGIN, y = CONTENT_Y;
    draw::panel(x, y, w, H - BOTTOM - y - 16);
    draw::text(x + 28, y + 20, 34, draw::TEXT, "Seedsow - Artemis Loader", true);
    draw::text_clip(x + 28, y + 62, 22, draw::MUTED,
        "Requires: same network as Switch 1, and the Artemis launcher running in HTTP mode (Y on :8080).", w - 56);

    if (ticks_ms() - g_seed_payload_at > 1000) {
        C7sEntry list[64];
        int n = c7s_list(list, 64);
        int k = 0;
        for (int i = 0; i < n && k < 8; i++)
            if (list[i].types & C7S_TYPE_ARTEMIS) snprintf(g_seed_payloads[k++], 128, "%s", list[i].name);
        g_seed_payload_count = k;
        if (g_seed_payload_sel >= k) g_seed_payload_sel = k - 1;
        g_seed_payload_at = ticks_ms();
    }

    if (!g_seed_connected) {
        if (seedsow_scan_busy()) {
            draw::spinner(x + 64, y + 170, 28, draw::ACCENT);
            draw::text(x + 118, y + 150, 30, draw::TEXT, "Scanning Wi-Fi...", true);
            draw::text_clip(x + 118, y + 192, 22, draw::MUTED, "Looking for Seedsow's Artemis server on :8080", w - 170);
        } else if (seedsow_scan_count() > 0) {
            int n = seedsow_scan_count();
            draw::text_clip(x + 28, y + 100, 22, draw::MUTED, "Pick a Seedsow console, then Connect (A).", w - 56);
            if (g_seed_sel >= n) g_seed_sel = n - 1;
            if (g_seed_sel < 0) g_seed_sel = 0;
            float ry = y + 138, rh = 72, rg = 10;
            for (int i = 0; i < n && i < 8; i++) {
                Rect r{x + 28, ry, w - 56, rh}; g_seed_rects[i] = r;
                bool on = (g_seed_sel == i);
                draw::rect(r.x, r.y, r.w, r.h, on ? IM_COL32(33,45,72,255) : draw::PANEL2, 14);
                draw::frame(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::LINE, 14, on ? 2.2f : 1.2f);
                draw::text(r.x + 24, r.y + (r.h - 28) / 2, 28, on ? draw::WHITE : draw::TEXT, seedsow_scan_at(i), true);
                draw::text(r.x + r.w - 24 - 70, r.y + (r.h - 24) / 2, 22, draw::ACCENT, "A: use");
                ry += rh + rg;
            }
            draw::text(x + 28, ry + 8, 22, draw::MUTED, "Y: rescan        +: type IP", true);
        } else {
            draw::text(x + 28, y + 140, 30, draw::MUTED, "No Artemis loader found.", true);
            draw::text(x + 28, y + 184, 24, draw::MUTED, "Press Y to scan, or A to type the IP.", true);
            Rect r0{x + 28, y + 240, w - 56, 76}; g_seed_rects[0] = r0;
            bool on = (g_seed_sel == 0);
            draw::rect(r0.x, r0.y, r0.w, r0.h, on ? IM_COL32(33,45,72,255) : draw::PANEL2, 14);
            draw::frame(r0.x, r0.y, r0.w, r0.h, on ? draw::ACCENT : draw::LINE, 14, on ? 2.0f : 1.2f);
            draw::text(r0.x + 24, r0.y + (r0.h - 28) / 2, 26, draw::TEXT, "Enter IP manually", true);
            draw::text(r0.x + r0.w - 24 - 70, r0.y + (r0.h - 24) / 2, 22, draw::ACCENT, "A: type");
        }
    } else {
        char l[160];
        snprintf(l, sizeof(l), "Connected to %s", g_seed_ip);
        draw::text(x + 28, y + 100, 26, draw::OK, l, true);
        draw::text_clip(x + 28, y + 138, 22, draw::MUTED, "Pick an Artemis Payload (.C7S) to push.", w - 56);
        int n = g_seed_payload_count;
        float ry = y + 178, rh = 72, rg = 10;
        if (n == 0) {
            draw::text(x + 28, ry + 10, 26, draw::MUTED, "No Artemis Payload .C7S found in C7S-Loader/.", true);
        }
        for (int i = 0; i < n && i < 8; i++) {
            Rect r{x + 28, ry, w - 56, rh};
            g_seed_rects[i] = r;
            bool on = (g_seed_list_sel == i);
            draw::rect(r.x, r.y, r.w, r.h, on ? IM_COL32(33,45,72,255) : draw::PANEL2, 14);
            draw::frame(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::LINE, 14, on ? 2.2f : 1.2f);
            draw::text(r.x + 24, r.y + (r.h - 28) / 2, 28, on ? draw::WHITE : draw::TEXT, g_seed_payloads[i], true);
            draw::text(r.x + r.w - 24 - 70, r.y + (r.h - 24) / 2, 22, draw::ACCENT, "A: push");
            ry += rh + rg;
        }
        Rect cl{x + 28, ry + 8, w - 56, 64};
        g_seed_rects[8] = cl;
        bool onc = (g_seed_list_sel == (n < 8 ? n : 8));
        draw::rect(cl.x, cl.y, cl.w, cl.h, onc ? IM_COL32(33,45,72,255) : draw::PANEL2, 12);
        draw::frame(cl.x, cl.y, cl.w, cl.h, onc ? draw::ACCENT : draw::LINE, 12, onc ? 2.0f : 1.2f);
        draw::text(cl.x + 24, cl.y + (cl.h - 26) / 2, 24, draw::MUTED, "Change loader", true);
    }

    char st[240];
    snprintf(st, sizeof(st), "%s   (%d/%d)", seedsow_status(), seedsow_index(), seedsow_op_count());
    draw::text_clip(x + 28, H - BOTTOM - 40, 22, draw::MUTED, st, w - 56);
    Hint hints[] = {{ACT_UP, "Select"}, {ACT_CROSS, g_seed_connected ? "Push / Change" : "Edit / Connect"}, {ACT_L1, ""}, {ACT_R1, "Menu"}};
    draw_bottom(hints, 4);
}


// ============================ HOME + RAIL + PREFLIGHT =====================
static Tab home_target(int i) {
    static const Tab t[7] = {TAB_LDN, TAB_JS, TAB_ARTEMIS, TAB_SEEDSOW, TAB_SEND, TAB_LIVE, TAB_CONNECT};
    return t[i < 0 || i > 6 ? 0 : i];
}
void draw_home(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    (void)u;
    float x = MARGIN, w = W - 2 * MARGIN, y = CONTENT_Y;
    draw::text(x, y, 44, draw::TEXT, "Choose a tool", true);
    draw::text(x, y + 54, 24, draw::MUTED, "Toolbox for Seedsow Lullaby and Civilization 7 Exploits", true);
    struct HCard { const char *title; const char *sub; };
    static const HCard cards[4] = {
        {"Civ 7 - LDN Chat Injection", "Send a payload over LDN to Civ 7"},
        {"Civ 7 - Remote JS Loader", "Code injection via Civ 7's RemoteJSLoader"},
        {"Seedsow - Save Updater", "Add Alula's Artemis Launcher to a Seedsow Lua Editor save"},
        {"Seedsow - Artemis Loader", "Push scripts to the Artemis Loader"},
    };
    float gy = y + 112, gap = 24, cw = (w - gap) / 2, ch = 206;
    for (int i = 0; i < 4; i++) {
        Rect r{x + (i % 2) * (cw + gap), gy + (i / 2) * (ch + gap), cw, ch};
        g_home_rects[i] = r;
        bool on = (g_home_sel == i);
        draw::rect(r.x, r.y, r.w, r.h, on ? IM_COL32(33, 45, 72, 255) : draw::PANEL2, 18);
        draw::frame(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::LINE, 18, on ? 2.4f : 1.2f);
        draw::text_clip(r.x + 28, r.y + 26, 32, draw::TEXT, cards[i].title, r.w - 56, true);
        draw::text_clip(r.x + 28, r.y + 82, 24, draw::MUTED, cards[i].sub, r.w - 56);
    }
    float ty = gy + 2 * (ch + gap) + 6;
    draw::text(x, ty, 22, draw::MUTED, "TOOLS", true);
    static const char *tl[3] = {"Scripts", "Live input", "Webapp"};
    float tw = (w - 2 * gap) / 3, th = 96;
    for (int i = 0; i < 3; i++) {
        Rect r{x + i * (tw + gap), ty + 36, tw, th};
        g_home_rects[4 + i] = r;
        bool on = (g_home_sel == 4 + i);
        draw::rect(r.x, r.y, r.w, r.h, on ? IM_COL32(33, 45, 72, 255) : draw::PANEL2, 16);
        draw::frame(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::LINE, 16, on ? 2.2f : 1.2f);
        ImVec2 ts = draw::text_size(28, tl[i], true);
        draw::text(r.x + (r.w - ts.x) / 2, r.y + (r.h - ts.y) / 2, 28, on ? draw::TEXT : draw::MUTED, tl[i], true);
    }
    Hint hints[] = {{ACT_UP, "Move"}, {ACT_CROSS, "Open"}, {ACT_L1, ""}, {ACT_R1, ""}};
    draw_bottom(hints, 4);
}
void draw_rail(const C7sAppSnapshot &s, const UsbCompositeStatus *u) {
    (void)s; (void)u;
    static const char *labels[4] = {"HOME", "SCRIPTS", "LIVE", "WEB"};
    static const Tab tabs[4] = {TAB_HOME, TAB_SEND, TAB_LIVE, TAB_CONNECT};
    float bw = 84, bh = 68, gap = 12;
    float x = W - MARGIN - bw;
    float total = 4 * bh + 3 * gap;
    float y = (H - total) / 2;
    draw::text(x + 6, y - 38, 20, draw::MUTED, "TOOLBOX", true);
    for (int i = 0; i < 4; i++) {
        Rect r{x, y + i * (bh + gap), bw, bh};
        g_rail_rects[i] = r;
        bool on = g_tab == tabs[i];
        draw::rect(r.x, r.y, r.w, r.h, on ? draw::ACCENT : draw::PANEL2, 14);
        ImVec2 ts = draw::text_size(20, labels[i], true);
        draw::text(r.x + (r.w - ts.x) / 2, r.y + (r.h - ts.y) / 2, 20, on ? draw::WHITE : draw::MUTED, labels[i], true);
    }
}
static void modal_close_button(float cx, float cy) {
    g_modal_close = {cx - 22, cy - 22, 44, 44};
    draw::dl()->AddCircleFilled(ImVec2(cx, cy), 22, IM_COL32(40, 52, 74, 255), 24);
    draw::dl()->AddCircle(ImVec2(cx, cy), 22, draw::LINE, 24, 1.5f);
    ImVec2 xs = draw::text_size(26, "x", true);
    draw::text(cx - xs.x / 2, cy - xs.y / 2, 26, draw::TEXT, "x", true);
}

static void draw_wrapped(float x, float y, float size, ImU32 col, const char *text, float maxw, float lh, int max_lines) {
    const char *p = text;
    float cy = y;
    int lines = 0;
    while (*p && lines < max_lines) {
        while (*p == ' ') p++;
        if (!*p) break;
        char line[256]; line[0] = 0;
        const char *next = p;
        while (*next) {
            const char *ws = next;
            while (*next && *next != ' ') next++;
            size_t wl = (size_t)(next - ws);
            char cand[256];
            if (line[0]) snprintf(cand, sizeof(cand), "%s %.*s", line, (int)wl, ws);
            else snprintf(cand, sizeof(cand), "%.*s", (int)wl, ws);
            if (line[0] && draw::text_size(size, cand).x > maxw) { next = ws; break; }
            snprintf(line, sizeof(line), "%s", cand);
            if (*next == ' ') next++;
        }
        if (!line[0]) break;
        draw::text(x, cy, size, col, line);
        cy += lh;
        lines++;
        p = next;
    }
}

void draw_pre_modal(const C7sAppSnapshot &s) {
    (void)s;
    ldnui::scrim(180);
    int kind = g_pre_modal;
    bool net = (kind == 2 || kind == 3);
    float cw = 1080, ch = kind == 1 ? 440 : kind == 4 ? 540 : 680;
    float cx = (W - cw) / 2, cy = (H - ch) / 2;
    draw::panel(cx, cy, cw, ch);
    const char *title = kind == 1 ? "LDN injection"
                      : kind == 2 ? "Civ 7 - Remote JS Loader"
                      : kind == 3 ? "Seedsow - Artemis Loader" : "Seedsow - Save Updater";
    draw::text(cx + 40, cy + 26, 32, draw::TEXT, title, true);
    if (kind == 1) {
        draw_wrapped(cx + 40, cy + 90, 26, draw::TEXT,
            "Important: To use this feature, make sure to run this app in Applet mode or over Civilization 7 on your Switch 1.", cw - 80, 34, 3);
        draw_wrapped(cx + 40, cy + 200, 24, draw::MUTED, "LDN is local wireless; no router or 90DNS needed.", cw - 80, 30, 2);
    } else if (kind == 4) {
        draw_wrapped(cx + 40, cy + 90, 24, draw::TEXT,
            "If Seedsow crashed after install, reopen your launcher slot on Seedsow and click on \"Launch Server Only\".", cw - 80, 30, 3);
        draw_wrapped(cx + 40, cy + 190, 24, draw::MUTED,
            "Note that Seedsow can hang for a minute or two. After a successful installation, close Seedsow and reopen it; you should find Artemis Updater on the slot you selected.", cw - 80, 30, 5);
        draw_wrapped(cx + 40, cy + 360, 24, draw::GOLD,
            "This feature is unstable and should only be used if you installed the Lua Editor but not Artemis Launcher.", cw - 80, 30, 3);
    } else {
        const char *l1 = kind == 2
            ? "To use this tool, make sure your Switch 2 is on the same network as your Switch 1, and that you opened Civilization 7 and started the RemoteJSLoader."
            : "To use this feature, make sure your Seedsow Lullaby savefile includes Artemis Loader, and that your Switch 2 is on the same network as your Switch 1.";
        draw_wrapped(cx + 40, cy + 84, 24, draw::TEXT, l1, cw - 80, 30, 5);
        draw_wrapped(cx + 40, cy + 240, 24, draw::GOLD,
            "Important: make sure your Switch 2 is on a network where 90DNS is configured, to avoid being 'nagged' by Nintendo's servers.", cw - 80, 30, 4);
        float qs = 190, qx = cx + 40, qy = cy + 400;
        draw::rect(qx, qy, qs, qs, draw::PANEL2, 12);
        draw::frame(qx, qy, qs, qs, draw::LINE, 12, 1.2f);
        ImVec2 qt = draw::text_size(26, "QR", true);
        draw::text(qx + (qs - qt.x) / 2, qy + (qs - qt.y) / 2, 26, draw::MUTED, "QR", true);
        draw::text_clip(qx + qs + 24, qy + 20, 22, draw::MUTED,
            "Scan to see how to configure your Switch 2's network (90DNS).", cw - 80 - qs - 24);
    }
    modal_close_button(cx + cw - 44, cy + 44);
    Hint hints[] = {{ACT_CROSS, "Close"}, {ACT_CIRCLE, "Close"}};
    draw_bottom(hints, 2);
}
void draw_usb_modal(const UsbCompositeStatus *u) {
    ldnui::scrim(200);
    float cw = 1120, ch = 640, cx = (W - cw) / 2, cy = (H - ch) / 2;
    draw::panel(cx, cy, cw, ch);
    draw::text(cx + 40, cy + 26, 32, draw::TEXT, "USB connection", true);
    draw_wrapped(cx + 40, cy + 90, 26, draw::TEXT, "Make sure the Switch 2 is connected to your Switch 1 properly.", cw - 80, 34, 2);
    draw_wrapped(cx + 40, cy + 160, 24, draw::MUTED,
        "Plug the cable into the bottom USB C port of your Switch 2, then plug it into your Switch 1 while both are powered on.", cw - 80, 30, 4);
    draw_wrapped(cx + 40, cy + 280, 24, draw::MUTED,
        "Make sure the cable is compatible; feel free to retry with different USB C 3.1 cables.", cw - 80, 30, 3);
    bool ready = usb_link_ready(u);
    char st[96];
    snprintf(st, sizeof(st), "Current status: %s", ready ? "Connected" : "Disconnected");
    draw::text(cx + 40, cy + 400, 28, ready ? draw::OK : draw::ERR, st, true);
    modal_close_button(cx + cw - 44, cy + 44);
    Hint hints[] = {{ACT_CROSS, "Close"}, {ACT_CIRCLE, "Close"}};
    draw_bottom(hints, 2);
}
void open_menu() {
    g_menu = MENU_ROOT;
    g_menu_sel = 0;
}

void draw_menu() {
    draw::rect(0, 0, W, H, IM_COL32(0, 0, 0, 180), 0);
    float mw = 820, mh = 620, mx = (W - mw) / 2, my = (H - mh) / 2;
    draw::panel(mx, my, mw, mh);
    g_menu_item_count = 0;

    if (g_menu == MENU_ROOT) {
        draw::text(mx + 40, my + 32, 42, draw::TEXT, "C7S-Loader", true);
        const char *items[] = {"Settings", "About C7S-Loader"};
        for (int i = 0; i < 2; i++) {
            float ry = my + 130 + i * 96;
            g_menu_item_rects[g_menu_item_count++] = {mx + 40, ry, mw - 80, 76};
            bool on = i == g_menu_sel;
            draw::rect(mx + 40, ry, mw - 80, 76, on ? IM_COL32(33, 45, 72, 255) : draw::PANEL2, 14);
            draw::frame(mx + 40, ry, mw - 80, 76, on ? draw::ACCENT : draw::LINE, 14, on ? 2.0f : 1.2f);
            draw::text(mx + 68, ry + (76 - 32) / 2, 32, on ? draw::WHITE : draw::TEXT, items[i], true);
        }
        draw::text(mx + 40, my + mh - 64, 22, draw::MUTED, "Up/Down select  A open  B close", true);
    } else if (g_menu == MENU_SETTINGS) {
        draw::text(mx + 40, my + 32, 40, draw::TEXT, "Settings", true);
        draw::text(mx + 40, my + 104, 24, draw::MUTED, "Web server port", true);
        char port[16];
        snprintf(port, sizeof(port), "%u", (unsigned)settings_load_port());
        draw::text(mx + 40, my + 146, 48, draw::TEXT, port, true);
        g_menu_item_rects[g_menu_item_count++] = {mx + 40, my + 230, 260, 68};
        draw::accent_button(mx + 40, my + 230, 260, 68, "Change port", true);
        draw::text(mx + 40, my + 330, 22, draw::MUTED, "Changing the port restarts the web server.", true);
        draw::text(mx + 40, my + mh - 64, 22, draw::MUTED, "A/click change  B back", true);
    } else if (g_menu == MENU_ABOUT) {
        draw::text(mx + 40, my + 32, 40, draw::TEXT, "About C7S-Loader", true);
        const char *lines[] = {
            "Lorem ipsum dolor sit amet, consectetur adipiscing elit.",
            "Sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.",
            "Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris.",
            "Duis aute irure dolor in reprehenderit in voluptate velit esse.",
            "Excepteur sint occaecat cupidatat non proident, sunt in culpa.",
            "Qui officia deserunt mollit anim id est laborum.",
        };
        for (int i = 0; i < 6; i++)
            draw::text(mx + 40, my + 120 + i * 42, 24, draw::MUTED, lines[i], true);
        draw::text(mx + 40, my + mh - 64, 22, draw::MUTED, "B back", true);
    }
}

void menu_input(Input &in) {
    if (g_menu == MENU_ROOT) {
        if (in.up) g_menu_sel = (g_menu_sel + 1) % 2;
        if (in.down) g_menu_sel = (g_menu_sel + 1) % 2;
        if (in.a) {
            g_menu = g_menu_sel == 0 ? MENU_SETTINGS : MENU_ABOUT;
            g_menu_sel = 0;
        }
        if (in.b) g_menu = MENU_NONE;
    } else if (g_menu == MENU_SETTINGS) {
        if (in.b) g_menu = MENU_ROOT;
        if (in.a) {
            unsigned short np;
            if (ask_port(settings_load_port(), &np)) {
                settings_save_port(np);
                app_request_restart(np);
                set_toast("Restarting web server on port %u...", (unsigned)np);
            }
        }
    } else if (g_menu == MENU_ABOUT) {
        if (in.b) g_menu = MENU_ROOT;
    }
    if (in.touch && g_menu_item_count > 0) {
        for (int i = 0; i < g_menu_item_count; i++) {
            if (g_menu_item_rects[i].hit(in.tx, in.ty)) {
                if (g_menu == MENU_ROOT) {
                    g_menu = i == 0 ? MENU_SETTINGS : MENU_ABOUT;
                    g_menu_sel = 0;
                } else if (g_menu == MENU_SETTINGS) {
                    unsigned short np;
                    if (ask_port(settings_load_port(), &np)) {
                        settings_save_port(np);
                        app_request_restart(np);
                        set_toast("Restarting web server on port %u...", (unsigned)np);
                    }
                }
                break;
            }
        }
    }
}

void set_tab(Tab t);

void start_selected() {
    if (g_count <= 0 || g_cursor < 0 || g_cursor >= g_count) return;
    if (g_entries[g_cursor].types & C7S_TYPE_JS) {
        set_tab(TAB_JS);
        return;
    }
    if (g_entries[g_cursor].types & C7S_TYPE_ARTEMIS) {
        set_tab(TAB_SEEDSOW);
        return;
    }
    if (!usb_link_ready(usb_composite_status())) { g_usb_modal = true; return; }
    app_request_start(g_entries[g_cursor].name);
    set_toast("Starting in 5s - focus the target text field");
    g_overlay = OV_RUNNING;
}

void set_tab(Tab t) {
    if (t == g_tab) return;
    if (g_tab == TAB_LIVE) leave_live();
    if (g_tab == TAB_LDN) ldn_route_stop();  // leaving LDN stops the service
    g_tab = t;
    g_ldn_focus = COL_LIST;
    g_ldn_act = 0;
    g_js_focus = COL_LIST;
    g_ldn_modal = LM_NONE;
    g_ldn_pending_tab = -1;
    if (g_tab == TAB_LIVE) enter_live();
    if (g_tab == TAB_LDN && !(g_pre_seen & 1u)) { g_pre_seen |= 1u; g_pre_modal = 1; }
    else if (g_tab == TAB_JS && !(g_pre_seen & 2u)) { g_pre_seen |= 2u; g_pre_modal = 2; }
    else if (g_tab == TAB_SEEDSOW && !(g_pre_seen & 4u)) { g_pre_seen |= 4u; g_pre_modal = 3; }
    else if (g_tab == TAB_ARTEMIS && !(g_pre_seen & 8u)) { g_pre_seen |= 8u; g_pre_modal = 4; }
    else if (g_tab == TAB_LIVE && !usb_link_ready(usb_composite_status())) g_usb_modal = true;
}

// Switch tabs, but if we're inside a live lobby, ask before leaving it.
static void request_tab(Tab target) {
    if (g_tab == TAB_LDN && ldn_route_connected() && !ldn_route_join_failed()) {
        g_ldn_modal = LM_LEAVE;
        g_ldn_modal_sel = 0;
        g_ldn_pending_tab = (int)target;
    } else {
        set_tab(target);
    }
}

static void ldn_open_leave_confirm(int pending_tab) {
    g_ldn_modal = LM_LEAVE;
    g_ldn_modal_sel = 0;
    g_ldn_pending_tab = pending_tab;
}

// Returns true if the input was consumed by an LDN overlay/modal.
static bool ldn_capture_input(const Input &in) {
    if (g_tab != TAB_LDN) return false;

    // Leave-lobby confirmation. A (cross) = Leave, B (circle) = Stay, matching
    // the glyphs on the buttons; Left/Right just moves the cosmetic focus ring.
    if (g_ldn_modal == LM_LEAVE) {
        if (in.left || in.right) g_ldn_modal_sel ^= 1;
        bool leave = false, stay = false;
        if (in.a) leave = true;
        if (in.b) stay = true;
        if (in.touch) {
            if (g_ldn_modal_rects[0].hit(in.tx, in.ty)) stay = true;
            else if (g_ldn_modal_rects[1].hit(in.tx, in.ty)) leave = true;
        }
        if (leave) {
            int pend = g_ldn_pending_tab;
            g_ldn_modal = LM_NONE;
            g_ldn_pending_tab = -1;
            ldn_route_stop();
            if (pend >= 0 && pend != TAB_LDN) set_tab((Tab)pend);
        } else if (stay) {
            g_ldn_modal = LM_NONE;
            g_ldn_pending_tab = -1;
        }
        return true;
    }

    // Join-failed error card.
    if (ldn_route_join_failed()) {
        if (in.left || in.right) g_ldn_err_sel ^= 1;
        bool retry = false, back = false;
        if (in.a) retry = true;   // A = Try again
        if (in.b) back = true;    // B = Back to lobbies
        if (in.touch) {
            if (g_ldn_err_rects[0].hit(in.tx, in.ty)) retry = true;
            else if (g_ldn_err_rects[1].hit(in.tx, in.ty)) back = true;
        }
        if (retry) {
            int idx = g_ldn_selected;
            ldn_route_clear_join_error();
            ldn_route_join(idx);
            g_ldn_err_sel = 0;
        } else if (back) {
            ldn_route_clear_join_error();
            g_ldn_err_sel = 0;
        }
        return true;
    }

    // Busy states: scanning / joining / injecting -> only cancel (B) is live.
    if (ldn_route_scanning() || (ldn_route_connected() && !ldn_route_joined()) ||
        ldn_route_injecting()) {
        if (in.b || (in.touch && g_ldn_scan_rect.hit(in.tx, in.ty))) ldn_route_stop();
        return true;
    }
    return false;
}

void handle_input(const Input &in, const C7sAppSnapshot &s) {
    // USB-send overlays first.
    if (g_overlay == OV_RUNNING) {
        if (in.b) app_request_cancel();
        if (in.touch && g_cancel_rect.hit(in.tx, in.ty)) app_request_cancel();
        return;
    }
    if (g_overlay == OV_RESULT) {
        if (in.a || (in.touch && g_again_rect.hit(in.tx, in.ty))) {
            g_overlay = OV_NONE;
            refresh_entries(false);
            start_selected();
        } else if (in.b || (in.touch && g_back_rect.hit(in.tx, in.ty))) {
            g_overlay = OV_NONE;
            refresh_entries(false);
        }
        return;
    }

    // Modals swallow input first.
    if (g_usb_modal) {
        if (in.a || in.b || in.touch) g_usb_modal = false;
        return;
    }
    if (g_pre_modal) {
        if (in.a || in.b || in.touch) g_pre_modal = 0;
        return;
    }

    // LDN overlays/modals swallow everything else.
    if (ldn_capture_input(in)) return;

    // B always returns to the main menu (local sub-modals keep it first).
    if (in.b && g_tab != TAB_HOME && !g_art_confirm) { set_tab(TAB_HOME); return; }

    switch (g_tab) {
        case TAB_HOME: {
            if (in.up || in.left) g_home_sel = (g_home_sel + 6) % 7;
            if (in.down || in.right) g_home_sel = (g_home_sel + 1) % 7;
            if (in.a) set_tab(home_target(g_home_sel));
            if (in.touch) {
                for (int i = 0; i < 7; i++)
                    if (g_home_rects[i].hit(in.tx, in.ty)) { g_home_sel = i; set_tab(home_target(i)); break; }
            }
            break;
        }
        case TAB_SEND:
            if (g_count > 0) {
                if (in.up) g_cursor = (g_cursor + g_count - 1) % g_count, refresh_preview();
                if (in.down) g_cursor = (g_cursor + 1) % g_count, refresh_preview();
            }
            if (in.a && g_count > 0) start_selected();
            if (in.x) refresh_entries(false);
            if (in.touch) {
                for (int i = 0; i < g_count; i++)
                    if (g_row_rects[i].hit(in.tx, in.ty)) { g_cursor = i; refresh_preview(); }
                if (g_start_rect.hit(in.tx, in.ty) && g_count > 0) start_selected();
                if (g_refresh_rect.hit(in.tx, in.ty)) refresh_entries(false);
            }
            break;
        case TAB_LIVE:
            if (in.touch_down) {
                for (int i = 0; i < g_live_key_count; i++)
                    if (g_live_keys[i].r.hit(in.tx, in.ty)) { live_key_press(i); break; }
            }
            if (in.touch_up) live_key_release();
            break;
        case TAB_LDN: {
            bool joined = ldn_route_joined();
            bool loader_sent = ldn_route_loader_sent();

            if (!joined) {
                // ---- STAGE 1: find / pick a lobby ----
                int nc = ldn_route_scan_count();
                if (nc <= 0) {
                    if (in.a || in.x || in.y || (in.touch && g_ldn_scan_rect.hit(in.tx, in.ty))) {
                        ldn_route_scan_async();
                        g_ldn_selected = 0;
                    }
                    break;
                }
                if (g_ldn_selected >= nc) g_ldn_selected = nc - 1;
                if (g_ldn_selected < 0) g_ldn_selected = 0;
                if (g_ldn_focus == COL_LIST) {
                    if (in.up) g_ldn_selected = (g_ldn_selected + nc - 1) % nc;
                    if (in.down) g_ldn_selected = (g_ldn_selected + 1) % nc;
                    if (in.right) g_ldn_focus = COL_ACTIONS;
                } else {
                    if (in.left) g_ldn_focus = COL_LIST;
                }
                if (in.a) ldn_route_join(g_ldn_selected);
                if (in.x || in.y) { ldn_route_scan_async(); g_ldn_selected = 0; }
                if (in.touch) {
                    if (g_ldn_test_rect.hit(in.tx, in.ty)) {        // rescan chip
                        ldn_route_scan_async();
                        g_ldn_selected = 0;
                    } else if (g_ldn_send_rect.hit(in.tx, in.ty)) { // Join button
                        ldn_route_join(g_ldn_selected);
                    } else {
                        for (int i = 0; i < g_ldn_row_count; i++)
                            if (g_ldn_row_rects[i].hit(in.tx, in.ty)) {
                                g_ldn_selected = g_ldn_row_ent[i];
                                ldn_route_join(g_ldn_selected);
                                break;
                            }
                    }
                }
                break;
            }

            if (loader_sent) {
                // ---- STAGE 4: done ----  actions: Continue to JS / Inject again / Leave
                int na = 3;
                if (in.up) g_ldn_act = (g_ldn_act + na - 1) % na;
                if (in.down) g_ldn_act = (g_ldn_act + 1) % na;
                if (in.a) {
                    if (g_ldn_act == 0) { ldn_route_stop(); set_tab(TAB_JS); }
                    else if (g_ldn_act == 1) ldn_route_send_loader();
                    else ldn_open_leave_confirm(-1);
                }
                if (in.y) ldn_route_send_loader();
                if (in.b) ldn_open_leave_confirm(-1);
                if (in.touch) {
                    if (g_ldn_act_rects[0].hit(in.tx, in.ty)) { ldn_route_stop(); set_tab(TAB_JS); }
                    else if (g_ldn_act_rects[1].hit(in.tx, in.ty)) ldn_route_send_loader();
                    else if (g_ldn_act_rects[2].hit(in.tx, in.ty)) ldn_open_leave_confirm(-1);
                }
                break;
            }

            // ---- STAGE 3: pick payload + inject ----
            int pc = g_ldn_pay_count;
            if (g_ldn_focus == COL_LIST) {
                if (pc > 0 && in.up) { g_ldn_pay_sel = (g_ldn_pay_sel + pc - 1) % pc; ldn_select_payload(g_ldn_pay_ent[g_ldn_pay_sel]); }
                if (pc > 0 && in.down) { g_ldn_pay_sel = (g_ldn_pay_sel + 1) % pc; ldn_select_payload(g_ldn_pay_ent[g_ldn_pay_sel]); }
                if (in.right) { g_ldn_focus = COL_ACTIONS; g_ldn_act = 0; }
                if (in.a && pc > 0) ldn_route_send_loader();
            } else {
                int na = 3;
                if (in.up) g_ldn_act = (g_ldn_act + na - 1) % na;
                if (in.down) g_ldn_act = (g_ldn_act + 1) % na;
                if (in.left) g_ldn_focus = COL_LIST;
                if (in.a) {
                    if (g_ldn_act == 0) ldn_route_send_loader();
                    else if (g_ldn_act == 1) ldn_prompt_test_chat();
                    else ldn_open_leave_confirm(-1);
                }
            }
            if (in.y) ldn_prompt_test_chat();
            if (in.b) ldn_open_leave_confirm(-1);
            if (in.touch) {
                if (g_ldn_send_rect.hit(in.tx, in.ty)) ldn_route_send_loader();
                else if (g_ldn_test_rect.hit(in.tx, in.ty)) ldn_prompt_test_chat();
                else if (g_ldn_act_rects[2].hit(in.tx, in.ty)) ldn_open_leave_confirm(-1);
                else
                    for (int i = 0; i < g_ldn_pay_count; i++)
                        if (g_ldn_pay_rects[i].hit(in.tx, in.ty)) {
                            g_ldn_pay_sel = i;
                            ldn_select_payload(g_ldn_pay_ent[i]);
                            break;
                        }
            }
            break;
        }
        case TAB_CONNECT:
            if (in.y || (in.touch && g_web_rect.hit(in.tx, in.ty))) {
                if (httpd_running()) httpd_stop();
                if (httpd_start(settings_load_port()) == 0) set_toast("Web server running on port %u", (unsigned)settings_load_port());
                else set_toast("Web server failed to start");
            }
            break;
        case TAB_JS: {
            if (!remote_js_have_loader()) {
                int fcount = remote_js_loader_count();
                if (in.y || in.x) remote_js_scan();
                if (fcount > 0) {
                    if (in.up) g_js_finder_sel = (g_js_finder_sel + fcount - 1) % fcount;
                    if (in.down) g_js_finder_sel = (g_js_finder_sel + 1) % fcount;
                    if (in.a) { remote_js_select_loader(g_js_finder_sel); set_toast("Connected to %s", remote_js_loader_at(g_js_finder_sel)); }
                }
                if (in.touch) {
                    for (int i = 0; i < fcount && i < 16; i++)
                        if (g_js_finder_rects[i].hit(in.tx, in.ty)) { g_js_finder_sel = i; remote_js_select_loader(i); break; }
                    if (g_js_finder_scan.hit(in.tx, in.ty)) remote_js_scan();
                    if (g_js_finder_connect.hit(in.tx, in.ty) && fcount > 0) remote_js_select_loader(g_js_finder_sel);
                }
                break;
            }
            // The sending overlay is modal; the loader has no cancel path.
            if (remote_js_busy() && remote_js_phase() == RJS_SENDING) break;

            bool have = remote_js_have_loader();
            int n = g_js_count;
            if (g_js_focus == COL_LIST) {
                if (n > 0 && in.up) g_js_selected = (g_js_selected + n - 1) % n;
                if (n > 0 && in.down) g_js_selected = (g_js_selected + 1) % n;
                if (in.right && n > 0) g_js_focus = COL_ACTIONS;
                if (in.a && n > 0) js_send_selected();
            } else {
                if (in.left) g_js_focus = COL_LIST;
                if (in.a) js_send_selected();
            }
            if (in.x || in.y) { remote_js_reset(); remote_js_scan(); }
            if (in.plus) {
                char buf[64];
                if (ask_text("Loader IP", "Switch 2 address (port 9026), e.g. 192.168.1.50",
                             remote_js_loader_ip_str(), buf, sizeof(buf)))
                    remote_js_set_loader_ip(buf);
            }
            if (in.zl && !have) set_tab(TAB_LDN);
            if (in.touch) {
                if (g_js_scan_rect.hit(in.tx, in.ty)) {
                    remote_js_reset();
                    remote_js_scan();
                } else if (g_js_send_rect.hit(in.tx, in.ty)) {
                    js_send_selected();
                } else {
                    for (int i = 0; i < g_js_count; i++)
                        if (g_js_row_rects[i].hit(in.tx, in.ty)) { g_js_selected = i; break; }
                }
            }
            break;
        }
        case TAB_ARTEMIS: {
            if (g_art_confirm) {
                if (in.up) g_art_confirm_sel = (g_art_confirm_sel + 2) % 3;
                if (in.down) g_art_confirm_sel = (g_art_confirm_sel + 1) % 3;
                if (in.a) {
                    if (g_art_confirm_sel == 0) g_art_same_lan = !g_art_same_lan;
                    else if (g_art_confirm_sel == 1) g_art_90dns = !g_art_90dns;
                    else if (artemis_confirm_ready(s)) { g_art_confirm = false; artemis_send_usb(s); }
                    else set_toast("Conditions not met");
                }
                if (in.b) g_art_confirm = false;
                if (in.touch) {
                    for (int i = 0; i < 2; i++)
                        if (g_art_cb_rects[i].hit(in.tx, in.ty)) {
                            g_art_confirm_sel = i;
                            if (i == 0) g_art_same_lan = !g_art_same_lan; else g_art_90dns = !g_art_90dns;
                        }
                    if (g_art_btn_rect.hit(in.tx, in.ty)) {
                        g_art_confirm_sel = 2;
                        if (artemis_confirm_ready(s)) { g_art_confirm = false; artemis_send_usb(s); }
                        else set_toast("Conditions not met");
                    }
                }
                break;
            }
            if (s.running) break;
            if (in.up) g_art_sel = (g_art_sel + 4) % 5;
            if (in.down) g_art_sel = (g_art_sel + 1) % 5;
            if (in.a) artemis_activate(s);
            if (in.touch) {
                for (int i = 0; i < 5; i++)
                    if (g_art_rects[i].hit(in.tx, in.ty)) { g_art_sel = i; artemis_activate(s); break; }
            }
            break;
        }
        case TAB_SEEDSOW: {
            if (seedsow_busy()) break;
            if (!g_seed_connected) {
                if (in.y) seedsow_scan_start();
                if (in.plus) {
                    char o[64];
                    if (ask_text("Seedsow console IP", "Launcher shows HTTP server at <ip>:8080", g_seed_ip, o, sizeof(o)))
                        snprintf(g_seed_ip, sizeof(g_seed_ip), "%s", o);
                }
                int sn = seedsow_scan_count();
                if (sn > 0) {
                    if (in.up) g_seed_sel = (g_seed_sel + sn - 1) % sn;
                    if (in.down) g_seed_sel = (g_seed_sel + 1) % sn;
                    if (in.a) { snprintf(g_seed_ip, sizeof(g_seed_ip), "%s", seedsow_scan_at(g_seed_sel)); g_seed_connected = true; set_toast("Connected to %s", g_seed_ip); }
                    if (in.touch) {
                        for (int i = 0; i < sn && i < 8; i++)
                            if (g_seed_rects[i].hit(in.tx, in.ty)) { g_seed_sel = i; snprintf(g_seed_ip, sizeof(g_seed_ip), "%s", seedsow_scan_at(i)); g_seed_connected = true; break; }
                    }
                } else if (in.a) {
                    char o[64];
                    if (ask_text("Seedsow console IP", "Launcher shows HTTP server at <ip>:8080", g_seed_ip, o, sizeof(o))) {
                        snprintf(g_seed_ip, sizeof(g_seed_ip), "%s", o);
                        if (seedsow_probe(g_seed_ip)) { g_seed_connected = true; set_toast("Connected to %s", g_seed_ip); }
                        else set_toast("No Artemis server at %s:8080", g_seed_ip);
                    }
                }
                break;
            }
            int n = g_seed_payload_count;
            int total = (n < 8 ? n : 8) + 1;
            if (in.up) g_seed_list_sel = (g_seed_list_sel + total - 1) % total;
            if (in.down) g_seed_list_sel = (g_seed_list_sel + 1) % total;
            if (in.a) {
                if (g_seed_list_sel < n) {
                    seedsow_upload_file_start(g_seed_payloads[g_seed_list_sel], g_seed_ip);
                    set_toast("Pushing %s...", g_seed_payloads[g_seed_list_sel]);
                } else {
                    g_seed_connected = false;
                }
            }
            if (in.touch) {
                for (int i = 0; i < n && i < 8; i++)
                    if (g_seed_rects[i].hit(in.tx, in.ty)) { g_seed_list_sel = i; seedsow_upload_file_start(g_seed_payloads[i], g_seed_ip); break; }
                if (g_seed_rects[8].hit(in.tx, in.ty)) g_seed_connected = false;
            }
            break;
        }
    }
}

}  // namespace

extern "C" void chiral_imgui_check_failed(const char *expr, const char *file, int line) {
    fprintf(stderr, "ImGui check failed: %s (%s:%d)\n", expr, file, line);
}

extern "C" int c7s_ui_run(void) {
    if (!gfx_init()) {
        gfx_shutdown();
        return 1;
    }
    refresh_entries(true);

    while (!g_quit) {
        if (!appletMainLoop()) {
            g_quit = true;
            break;
        }
        unsigned short new_port;
        if (app_take_restart(&new_port)) {
            httpd_stop();
            httpd_start(new_port);
            set_toast("Web server on port %u", (unsigned)new_port);
        }

        if (app_take_update()) {
            frame_begin();
            draw::rect(0, 0, W, H, draw::BG, 0);
            ImVec2 ts = draw::text_size(42, "Applying update...", true);
            draw::text((W - ts.x) / 2, (H - ts.y) / 2, 42, draw::TEXT, "Applying update...", true);
            frame_end();
            for (int i = 0; i < 90; i++) svcSleepThread(10000000ull);
            httpd_stop();
            char err[192] = {0};
            if (update_apply(err, sizeof(err))) {
                g_quit = true;
                break;
            }
            set_toast("Update failed: %s", err);
            httpd_start(httpd_port());
        }

        static uint64_t last_ip_refresh = 0;
        if (httpd_running() && ticks_ms() - last_ip_refresh > 3000) {
            char ip[64];
            local_ip(ip, sizeof(ip));
            app_set_ip(ip);
            last_ip_refresh = ticks_ms();
        }

        C7sAppSnapshot s;
        app_snapshot(&s);
        const UsbCompositeStatus *u = usb_composite_status();

        if (s.running && g_overlay != OV_RUNNING) g_overlay = OV_RUNNING;
        if (g_overlay == OV_RUNNING && !s.running && s.finished) g_overlay = OV_RESULT;
        if (ticks_ms() - g_last_refresh > 2000 && g_overlay == OV_NONE) refresh_entries(false);

        Input in = poll_input();
        if (g_menu == MENU_NONE) {
            if (in.minus_held) {
                if (g_minus_start == 0) g_minus_start = ticks_ms();
                else if (ticks_ms() - g_minus_start > 650) {
                    g_minus_start = 0;
                    open_menu();
                }
            } else {
                g_minus_start = 0;
            }
        }
        if (carry_enabled()) {
            in.up = in.down = in.left = in.right = false;
            in.a = in.b = in.x = in.y = false;
            in.l = in.r = in.zl = in.zr = false;
            in.minus = false;
        }
        if (g_menu != MENU_NONE) {
            menu_input(in);
        } else {
            if (in.plus_held) {
                if (g_plus_start == 0) {
                    g_plus_start = ticks_ms();
                } else if (ticks_ms() - g_plus_start >= 2000) {
                    g_plus_start = 0;
                    if (s.running) app_request_cancel();
                    g_quit = true;
                }
            } else {
                g_plus_start = 0;
            }
            handle_input(in, s);
        }

        frame_begin();
        draw::rect(0, 0, W, H, draw::BG, 0);
        draw_top(s, u);
        switch (g_tab) {
            case TAB_HOME: draw_home(s, u); break;
            case TAB_SEND: draw_send(s, u); break;
            case TAB_LIVE: draw_live(s, u); break;
            case TAB_CONNECT: draw_connect(s, u); break;
            case TAB_LDN: draw_ldn(s, u); break;
            case TAB_JS: draw_js(s, u); break;
            case TAB_ARTEMIS: draw_artemis(s, u); break;
            case TAB_SEEDSOW: draw_seedsow(s, u); break;
        }
        if (g_overlay == OV_RUNNING) draw_running(s);
        else if (g_overlay == OV_RESULT) draw_result(s);
        if (g_menu != MENU_NONE) draw_menu();
        if (g_usb_modal) draw_usb_modal(u);
        if (g_pre_modal) draw_pre_modal(s);
        draw_toast();
        frame_end();
        svcSleepThread(16000000ull);
    }

    // Graceful shutdown (chiral-ftp style): returning from main hands control
    // to libnx, which runs userAppExit and tears down the socket driver. Any
    // thread still holding a socket or USB handle at that point makes the
    // process fall over on the way out instead of returning to hbmenu. So ask
    // the web server to stop, then keep the applet pumped and the frame
    // repainting while it actually comes down -- bounded, then exit anyway.
    app_exit_trace("ui: closing");
    // Ask every network thread to come down (all non-blocking: they set a
    // stop flag and shut down their sockets so a parked accept()/recv()
    // returns). ldn_route_shutdown() joins the LDN worker, which honours
    // its stop flag within ~100ms, so it is quick when idle.
    ldn_route_shutdown();
    httpd_request_stop();
    temp_ftp_stop();
    // Keep the applet pumped and the frame repainting while they actually
    // go down -- by the clock, bounded, then exit anyway. socketExit() in
    // userAppExit must not run while any of these still hold a socket.
    for (uint64_t until = ticks_ms() + 4000; ticks_ms() < until; ) {
        if (!httpd_running() && !temp_ftp_running()) break;
        if (!appletMainLoop()) break;
        frame_begin();
        draw::rect(0, 0, W, H, draw::BG, 0);
        ImVec2 cts = draw::text_size(42, "Closing...", true);
        draw::text((W - cts.x) / 2, (H - cts.y) / 2, 42, draw::TEXT, "Closing...", true);
        frame_end();
        svcSleepThread(40000000ull);
    }
    app_exit_trace("ui: after wait httpd=%d ftp=%d", httpd_running(), temp_ftp_running());
    httpd_stop();
    app_exit_trace("ui: httpd stopped");
    // Cancels any running payload (which now releases held keys), drains the
    // USB endpoints and exits the gadget, then joins the worker thread.
    usb_worker_stop();
    app_exit_trace("ui: worker stopped");
    gfx_shutdown();
    app_exit_trace("ui: gfx shutdown");
    return 0;
}
