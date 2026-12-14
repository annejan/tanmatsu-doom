// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Crispy Doom's i_video.c for the Tanmatsu, on tanmatsu-port-kit.
//
// The engine draws 8-bit pixels into I_VideoBuffer: 320x200, or 640x400 with
// crispy->hires, wider with widescreen (400x200 or 800x400 for the 800x480
// panel). I_FinishUpdate turns that into RGB565 through the palette, into one
// of three pictures, and offers it to tpk_display: the PPA scales it with
// 1.2:1 pixels and rotates it onto the panel on core 1. The newest picture
// wins; there is no wait for the panel.
//
// Command line: -hires or -lores, -wide or -nowide override the configuration
// file (Crispy's menu writes it). Defaults: i_main_tanmatsu.c.

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crispy.h"
#include "d_event.h"
#include "d_loop.h"
#include "deh_str.h"
#include "doomtype.h"
#include "driver/ppa.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i_input.h"
#include "i_joystick.h"
#include "i_system.h"
#include "i_timer.h"
#include "i_video.h"
#include "m_argv.h"
#include "m_config.h"
#include "m_misc.h"
#include "tables.h"
#include "tpk_display.h"
#include "v_diskicon.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"

void I_TanmatsuInitInput(void);  // i_input_tanmatsu.c
void I_TanmatsuPollInput(void);

static char const TAG[] = "crispy-video";

// The panel, landscape. Crispy's "match screen" widescreen uses it.
#define PANEL_W 800
#define PANEL_H 480

int SCREENWIDTH, SCREENHEIGHT, SCREENHEIGHT_4_3;
int NONWIDEWIDTH;
int WIDESCREENDELTA;

pixel_t* I_VideoBuffer   = NULL;
boolean  screensaver_mode = false;
boolean  screenvisible    = true;
char*    video_driver     = "";
char*    window_position  = "center";
int      usemouse         = 0;
int      png_screenshots  = 0;
int      usegamma         = 0;
unsigned int joywait      = 0;
fixed_t  fractionaltic;

int fullscreen              = true;
int aspect_ratio_correct    = true;
int integer_scaling         = false;
int smooth_pixel_scaling    = false;
int vga_porch_flash         = false;
int force_software_renderer = true;
int screen_width            = PANEL_W;
int screen_height           = PANEL_H;

static int video_display             = 0;
static int window_width              = PANEL_W;
static int window_height             = PANEL_H;
static int fullscreen_width          = 0;
static int fullscreen_height         = 0;
static int max_scaling_buffer_pixels = 16000000;
static int startup_delay             = 0;
static int grabmouse                 = 0;

static boolean  initialized;
static boolean  noblit;
static boolean  display_fps_dots;
static boolean  palette_to_set;
static byte     palette_rgb[256][3];

static uint16_t* pictures[3];

// The PPA path of I_FinishUpdate (below).
static DRAM_ATTR uint32_t    clut[256];
static ppa_client_handle_t   blend_client;
static int                   convert_mode;  // 0 by size, 1 CPU, 2 PPA
static unsigned  next_picture;

// Frame statistics, for the heartbeat in i_main_tanmatsu.c.
volatile uint32_t crispy_frames;
volatile int64_t  crispy_convert_us;

byte gamma2table[18][256];

static const float gammalevels[9] = {
    0.50f, 0.55f, 0.60f, 0.65f, 0.70f, 0.75f, 0.80f, 0.85f, 0.90f,
};

void I_SetGammaTable(void) {
    int i, j, k;
    for (i = 0; i < 9; ++i) {
        for (j = 0; j < 256; ++j) {
            gamma2table[i][j] = (byte)(pow(j / 255.0, 1.0 / gammalevels[i]) * 255.0 + 0.5);
        }
    }
    for (i = 9, k = 0; i < 18 && k < 5; i += 2, k++) {
        memcpy(gamma2table[i], gammatable[k], 256);
    }
    for (i = 10, k = 0; i < 18 && k < 4; i += 2, k++) {
        for (j = 0; j < 256; j++) {
            gamma2table[i][j] = (gammatable[k][j] + gammatable[k + 1][j]) / 2;
        }
    }
}

void I_SetPalette(byte* doompalette) {
    for (int i = 0; i < 256; ++i) {
        palette_rgb[i][0] = gamma2table[crispy->gamma][*doompalette++] & ~3;
        palette_rgb[i][1] = gamma2table[crispy->gamma][*doompalette++] & ~3;
        palette_rgb[i][2] = gamma2table[crispy->gamma][*doompalette++] & ~3;
    }
    palette_to_set = true;
}

int I_GetPaletteIndex(int r, int g, int b) {
    int best = 0, best_diff = INT_MAX;
    for (int i = 0; i < 256; ++i) {
        const int dr   = r - palette_rgb[i][0];
        const int dg   = g - palette_rgb[i][1];
        const int db   = b - palette_rgb[i][2];
        const int diff = dr * dr + dg * dg + db * db;
        if (diff < best_diff) {
            best      = i;
            best_diff = diff;
        }
        if (diff == 0) {
            break;
        }
    }
    return best;
}

void I_GetScreenDimensions(void) {
    int w = 16, h = 10;
    int ah;

    SCREENWIDTH  = ORIGWIDTH << crispy->hires;
    SCREENHEIGHT = ORIGHEIGHT << crispy->hires;
    NONWIDEWIDTH = SCREENWIDTH;

    ah = (aspect_ratio_correct == 1) ? (6 * SCREENHEIGHT / 5) : SCREENHEIGHT;

    if (PANEL_W * ah >= PANEL_H * SCREENWIDTH) {
        w = PANEL_W;
        h = PANEL_H;
    }

    if (crispy->widescreen && aspect_ratio_correct == 1) {
        switch (crispy->widescreen) {
            case RATIO_16_10: w = 16; h = 10; break;
            case RATIO_16_9: w = 16; h = 9; break;
            case RATIO_21_9: w = 21; h = 9; break;
            default: break;
        }
        SCREENWIDTH = w * ah / h;
        SCREENWIDTH = (SCREENWIDTH + (crispy->hires ? 0 : 3)) & (int)~3;
        SCREENWIDTH = MIN(SCREENWIDTH, MAXWIDTH);
    }

    WIDESCREENDELTA = ((SCREENWIDTH - NONWIDEWIDTH) >> crispy->hires) / 2;
    SCREENHEIGHT_4_3 = (aspect_ratio_correct == 1) ? 6 * SCREENHEIGHT / 5 : SCREENHEIGHT;
}

static void set_picture_size(void) {
    tpk_display_present_wait_ms(500);
    tpk_display_set_pixel_aspect(aspect_ratio_correct == 1 ? 1.2f : 1.0f);
    tpk_display_set_picture_size(SCREENWIDTH, SCREENHEIGHT);
    ESP_LOGI(TAG, "Screen %dx%d (hires %d, widescreen %d)", SCREENWIDTH, SCREENHEIGHT, crispy->hires,
             crispy->widescreen);
}

// Before the zone takes its 16 MiB: the 8-bit screen and three pictures at
// the largest size (1280x400), about 3.5 MB of PSRAM. The screen is aligned
// to the 128-byte cache line: the PPA reads it.
void I_TanmatsuAllocScreens(void) {
    I_VideoBuffer = heap_caps_aligned_alloc(128, MAXWIDTH * MAXHEIGHT, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
    for (int i = 0; i < 3; i++) {
        pictures[i] = tpk_display_alloc_buffer(MAXWIDTH, MAXHEIGHT);
    }
}

void I_InitGraphics(void) {
    if (M_ParmExists("-hires")) {
        crispy->hires = 1;
    } else if (M_ParmExists("-lores")) {
        crispy->hires = 0;
    }
    if (M_ParmExists("-wide")) {
        crispy->widescreen = RATIO_MATCH_SCREEN;
    } else if (M_ParmExists("-nowide")) {
        crispy->widescreen = RATIO_ORIG;
    }
    crispy->hires = crispy->hires ? 1 : 0;  // no 1280-wide quad resolution here

    I_GetScreenDimensions();
    V_Init();

    static boolean display_started;
    if (!display_started) {
        display_started = true;
        if (I_VideoBuffer == NULL || pictures[0] == NULL || pictures[1] == NULL || pictures[2] == NULL) {
            I_Error("No memory for the screen and the pictures");
        }
        tpk_display_set_pixel_aspect(aspect_ratio_correct == 1 ? 1.2f : 1.0f);
        if (tpk_display_init(SCREENWIDTH, SCREENHEIGHT) != ESP_OK) {
            I_Error("The display did not start");
        }
        I_TanmatsuInitInput();
        convert_mode = M_ParmExists("-cpuconvert") ? 1 : M_ParmExists("-ppaconvert") ? 2 : 0;
        const ppa_client_config_t config = {
            .oper_type             = PPA_OPERATION_BLEND,
            .max_pending_trans_num = 1,
        };
        if (ppa_register_client(&config, &blend_client) != ESP_OK) {
            ESP_LOGW(TAG, "No PPA blend client: the CPU converts");
            blend_client = NULL;
        }
    }
    set_picture_size();

    byte* doompal = W_CacheLumpName(DEH_String("PLAYPAL"), PU_CACHE);
    I_SetPalette(doompal);

    V_RestoreBuffer();
    memset(I_VideoBuffer, 0, SCREENWIDTH * SCREENHEIGHT * sizeof(*I_VideoBuffer));

    initialized = true;
    I_AtExit(I_ShutdownGraphics, true);
}

void I_ReInitGraphics(int reinit) {
    if (reinit & REINIT_FRAMEBUFFERS) {
        I_GetScreenDimensions();
        V_Init();
        V_RestoreBuffer();
        memset(I_VideoBuffer, 0, SCREENWIDTH * SCREENHEIGHT * sizeof(*I_VideoBuffer));
    }
    set_picture_size();
    palette_to_set = true;
}

void I_ToggleVsync(void) {}

void I_ShutdownGraphics(void) {
    initialized = false;
}

void I_GraphicsCheckCommandLine(void) {
    noblit = M_CheckParm("-noblit");
}

void I_CheckIsScreensaver(void) {}
void I_SetGrabMouseCallback(grabmouse_callback_t func) {}

void I_DisplayFPSDots(boolean dots_on) {
    display_fps_dots = dots_on;
}

void I_StartFrame(void) {}

void I_StartTic(void) {
    if (!initialized) {
        return;
    }
    I_TanmatsuPollInput();
}

void I_UpdateFracTic(void) {
    fractionaltic = I_GetFracRealTime();
}

void I_StartDisplay(void) {}
void I_UpdateNoBlit(void) {}

// 8-bit to RGB565 through the table: four pixels per 32-bit load, the table in
// internal RAM, the loop in IRAM (display.md, "8-bit games: convert through a
// table"). n is a multiple of 4 (every screen width is).
static DRAM_ATTR uint16_t lut_i[256];
static void IRAM_ATTR __attribute__((noinline)) convert(uint16_t* restrict dst, const uint8_t* restrict src, int n) {
    const uint32_t* s4 = (const uint32_t*)src;
    uint32_t*       d2 = (uint32_t*)dst;
    for (int i = 0; i < n / 4; i++) {
        const uint32_t p = s4[i];
        d2[2 * i]        = lut_i[p & 0xff] | ((uint32_t)lut_i[(p >> 8) & 0xff] << 16);
        d2[2 * i + 1]    = lut_i[(p >> 16) & 0xff] | ((uint32_t)lut_i[p >> 24] << 16);
    }
}

// Larger screens (hires): the PPA's blend engine reads the 8-bit screen as L8
// through a 256-entry table (components/esp_driver_ppa, from
// tanmatsu-descent). Below PPA_MIN_PIXELS the CPU loop is as quick.
// -cpuconvert and -ppaconvert force one way, for measuring.
#define PPA_MIN_PIXELS 100000

static boolean ppa_convert(uint16_t* dst, const uint8_t* src, int w, int h) {
    if (blend_client == NULL) {
        return false;
    }
    const ppa_in_pic_blk_config_t in = {
        .buffer   = (void*)src,
        .pic_w    = (uint32_t)w,
        .pic_h    = (uint32_t)h,
        .block_w  = (uint32_t)w,
        .block_h  = (uint32_t)h,
        .blend_cm = PPA_BLEND_COLOR_MODE_A8,  // read as L8 through clut
    };
    const ppa_blend_oper_config_t op = {
        .in_bg = in,
        .in_fg = in,
        .out =
            {
                .buffer      = dst,
                .buffer_size = ((size_t)w * h * 2 + 127) & ~(size_t)127,  // tpk_display_alloc_buffer()
                .pic_w       = (uint32_t)w,
                .pic_h       = (uint32_t)h,
                .blend_cm    = PPA_BLEND_COLOR_MODE_RGB565,
            },
        .bg_alpha_update_mode = PPA_ALPHA_FIX_VALUE,
        .bg_alpha_fix_val     = 255,
        .fg_alpha_update_mode = PPA_ALPHA_FIX_VALUE,
        .fg_alpha_fix_val     = 255,
        .mode                 = PPA_TRANS_MODE_BLOCKING,
    };
    ppa_blend_set_l8_clut(clut);
    const esp_err_t res = ppa_do_blend(blend_client, &op);
    ppa_blend_set_l8_clut(NULL);
    if (res != ESP_OK) {
        ESP_LOGW(TAG, "PPA blend failed (%s): the CPU converts from now on", esp_err_to_name(res));
        ppa_unregister_client(blend_client);
        blend_client = NULL;
        return false;
    }
    return true;
}

static uint16_t* free_picture(void) {
    for (;;) {
        for (int i = 0; i < 3; i++) {
            uint16_t* c = pictures[(next_picture + i) % 3];
            if (!tpk_display_picture_busy(c)) {
                next_picture++;
                return c;
            }
        }
        vTaskDelay(1);
    }
}

void I_FinishUpdate(void) {
    static int lasttic;
    if (!initialized || noblit) {
        return;
    }

    if (display_fps_dots) {
        int i    = I_GetTime();
        int tics = i - lasttic;
        lasttic  = i;
        if (tics > 20) {
            tics = 20;
        }
        for (i = 0; i < tics * 4; i += 4) {
            I_VideoBuffer[(SCREENHEIGHT - 1) * SCREENWIDTH + i] = 0xff;
        }
        for (; i < 20 * 4; i += 4) {
            I_VideoBuffer[(SCREENHEIGHT - 1) * SCREENWIDTH + i] = 0x0;
        }
    }

    {
        static int lastmili;
        static int fpscount;
        fpscount++;
        const int now  = I_GetTimeMS();
        const int mili = now - lastmili;
        if (mili >= 1000) {
            crispy->fps = (fpscount * 1000) / mili;
            fpscount    = 0;
            lastmili    = now;
        }
    }

    V_DrawDiskIcon();

    const int64_t t0 = esp_timer_get_time();
    if (palette_to_set) {
        for (int i = 0; i < 256; i++) {
            lut_i[i] = (uint16_t)(((palette_rgb[i][0] >> 3) << 11) | ((palette_rgb[i][1] >> 2) << 5) |
                                  (palette_rgb[i][2] >> 3));
            clut[i]  = 0xFF000000u | ((uint32_t)palette_rgb[i][0] << 16) | ((uint32_t)palette_rgb[i][1] << 8) |
                      palette_rgb[i][2];
        }
        palette_to_set = false;
    }
    uint16_t*      pic = free_picture();
    const int n       = SCREENWIDTH * SCREENHEIGHT;
    const boolean ppa = convert_mode == 2 || (convert_mode == 0 && n >= PPA_MIN_PIXELS);
    if (!ppa || !ppa_convert(pic, I_VideoBuffer, SCREENWIDTH, SCREENHEIGHT)) {
        convert(pic, I_VideoBuffer, n);
    }
    tpk_display_present_async(pic);
    crispy_convert_us += esp_timer_get_time() - t0;
    crispy_frames++;

    if (crispy->uncapped && !singletics && crispy->fpslimit >= TICRATE) {
        const uint64_t  target_time = 1000000ull / crispy->fpslimit;
        static uint64_t start_time;
        for (;;) {
            const uint64_t current_time = I_GetTimeUS();
            const uint64_t elapsed_time = current_time - start_time;
            if (elapsed_time >= target_time) {
                start_time = current_time;
                break;
            }
            const uint64_t remaining_time = target_time - elapsed_time;
            if (remaining_time > 1000) {
                I_Sleep((remaining_time - 1000) / 1000);
            }
        }
    }

    V_RestoreDiskBackground();
}

void I_ReadScreen(pixel_t* scr) {
    memcpy(scr, I_VideoBuffer, SCREENWIDTH * SCREENHEIGHT * sizeof(*scr));
}

void I_BeginRead(void) {}

void I_SetWindowTitle(const char* title) {
    ESP_LOGI(TAG, "%s", title);
}

void I_InitWindowTitle(void) {}
void I_RegisterWindowIcon(const unsigned int* icon, int width, int height) {}
void I_InitWindowIcon(void) {}

void I_GetWindowPosition(int* x, int* y, int w, int h) {
    *x = 0;
    *y = 0;
}

// Screenshots as PNG: no libpng here.
void I_RenderReadPixels(byte** data, int* w, int* h, int* p) {
    *data = NULL;
    *w    = 0;
    *h    = 0;
    *p    = 0;
}

void I_BindVideoVariables(void) {
    M_BindIntVariable("use_mouse", &usemouse);
    M_BindIntVariable("fullscreen", &fullscreen);
    M_BindIntVariable("video_display", &video_display);
    M_BindIntVariable("aspect_ratio_correct", &aspect_ratio_correct);
    M_BindIntVariable("integer_scaling", &integer_scaling);
    M_BindIntVariable("smooth_pixel_scaling", &smooth_pixel_scaling);
    M_BindIntVariable("vga_porch_flash", &vga_porch_flash);
    M_BindIntVariable("startup_delay", &startup_delay);
    M_BindIntVariable("fullscreen_width", &fullscreen_width);
    M_BindIntVariable("fullscreen_height", &fullscreen_height);
    M_BindIntVariable("force_software_renderer", &force_software_renderer);
    M_BindIntVariable("max_scaling_buffer_pixels", &max_scaling_buffer_pixels);
    M_BindIntVariable("window_width", &window_width);
    M_BindIntVariable("window_height", &window_height);
    M_BindIntVariable("grabmouse", &grabmouse);
    M_BindStringVariable("video_driver", &video_driver);
    M_BindStringVariable("window_position", &window_position);
    M_BindIntVariable("usegamma", &usegamma);
    M_BindIntVariable("png_screenshots", &png_screenshots);
}
