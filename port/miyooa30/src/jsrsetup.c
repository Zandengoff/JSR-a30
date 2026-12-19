/* On-device first-run extraction menu for Jet Set Radio (A30).
 *
 * Everything is drawn from the user's own OBB at run time: the game's green
 * graffiti mural becomes the background and the original wordmark is cropped
 * from the upsell panel.  No game artwork is stored in this project.  The
 * layout follows the JGR Portable A30 setup: dark screen, game art, green
 * progress bar and a warning not to power off.
 */
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "jsr_logo.h"
#include "jsr_png.h"
#include "jsr_setup_platform.h"
#include "jsr_setup_ui.h"
#include "jsr_zip.h"

static JsrSetupUi ui;
static unsigned long long last_present;
static unsigned current_percent;
static char current_phase[96];
static int have_logo;

static uint32_t rgba(unsigned r, unsigned g, unsigned b, unsigned a) {
    return (r & 255u) | ((g & 255u) << 8) | ((b & 255u) << 16) | ((a & 255u) << 24);
}

static void text_shadow(int x, int y, int scale, const char *text) {
    jsr_ui_text(&ui, x + 2, y + 2, scale, rgba(0, 0, 0, 255), text);
}

static void label(int x, int y, int scale, uint32_t color, const char *text) {
    text_shadow(x, y, scale, text);
    jsr_ui_text(&ui, x, y, scale, color, text);
}

static void chrome(void) {
    jsr_ui_rect(&ui, 0, 0, JSR_UI_W, 4, rgba(0, 255, 51, 255));
    if (have_logo) {
        jsr_ui_rect(&ui, 6, 6, 160, 156, rgba(0, 0, 0, 150));
        jsr_ui_frame(&ui, 6, 6, 160, 156, 2, rgba(0, 255, 51, 170));
        jsr_ui_logo(&ui, 14, 10, 148);
    }
}

static void short_name(char *out, size_t size, const char *name) {
    size_t n = strlen(name);
    if (n < size) { memcpy(out, name, n + 1); return; }
    if (size < 5) { if (size) out[0] = 0; return; }
    memcpy(out, name, size - 4);
    memcpy(out + size - 4, "...", 4);
}

static void draw_progress(const char *file) {
    char line[96];
    int tx = have_logo ? 176 : 24;
    int bw = JSR_UI_W - tx - 16;

    jsr_ui_reset(&ui);
    chrome();

    label(tx, 18, 2, rgba(0, 255, 51, 255), "FIRST-RUN SETUP");
    label(tx, 46, 1, rgba(220, 236, 220, 255), "GAME DATA EXTRACTION");

    snprintf(line, sizeof line, "%u%%", current_percent);
    label(tx, 70, 4, rgba(0, 255, 51, 255), line);

    jsr_ui_progress(&ui, tx, 130, bw, 28, current_percent);

    label(tx, 172, 1, rgba(238, 246, 238, 255), current_phase);
    if (file && *file) {
        char name[64];
        short_name(name, sizeof name, file);
        label(tx, 198, 1, rgba(0, 255, 51, 255), name);
    }

    label(tx, 246, 1, rgba(255, 214, 64, 255),
          "THIS TAKES SEVERAL MINUTES");
    label(tx, 270, 1, rgba(255, 214, 64, 255),
          "DO NOT POWER OFF");
    label(tx, 294, 1, rgba(200, 216, 200, 255),
          "ABOUT 1.2 GB WILL BE WRITTEN TO THE SD CARD");

    label(16, JSR_UI_H - 26, 1, rgba(0, 255, 51, 255),
          "JET SET RADIO - A30 PORT");
    a30_ui_present(ui.pixels);
}

static void show_error(const char *title, const char *line1,
                       const char *line2) {
    jsr_ui_reset(&ui);
    chrome();
    int tx = have_logo ? 176 : 24;
    label(tx, 30, 2, rgba(255, 92, 92, 255), title);
    label(tx, 84, 1, rgba(238, 246, 238, 255), line1);
    if (line2)
        label(tx, 108, 1, rgba(238, 246, 238, 255), line2);
    a30_ui_present(ui.pixels);
    a30_ui_wait(8000);
}

static void progress_cb(unsigned long long done, unsigned long long total,
                        const char *name, void *user) {
    (void)user;
    unsigned pct = total ? (unsigned)(done * 100ull / total) : 0;
    if (pct > 100) pct = 100;
    current_percent = pct;
    if (current_phase[0] == 0 || strcmp(current_phase, "PREPARING") == 0)
        snprintf(current_phase, sizeof current_phase, "EXTRACTING GAME DATA");

    unsigned long long now = a30_ui_millis();
    if (now - last_present < 120 && pct != 100)
        return;
    last_present = now;
    draw_progress(name);
}

static char *find_asset(const char *ext) {
    static char path[1024];
    DIR *d = opendir(".");
    if (!d) return NULL;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n > strlen(ext) &&
            !strcasecmp(e->d_name + n - strlen(ext), ext)) {
            snprintf(path, sizeof path, "%s", e->d_name);
            closedir(d);
            return path;
        }
    }
    closedir(d);
    return NULL;
}

/* Scale the 16:9 mural to cover the 640x480 surface, cropping the sides. */
static void compose_background(const uint8_t *src, unsigned w, unsigned h) {
    int sw, sh, ox, oy;
    if ((uint64_t)w * JSR_UI_H > (uint64_t)h * JSR_UI_W) {
        sh = JSR_UI_H;
        sw = (int)((uint64_t)w * JSR_UI_H / h);
        ox = (sw - JSR_UI_W) / 2;
        oy = 0;
    } else {
        sw = JSR_UI_W;
        sh = (int)((uint64_t)h * JSR_UI_W / w);
        ox = 0;
        oy = (sh - JSR_UI_H) / 2;
    }
    if (sw < 1) sw = 1;
    if (sh < 1) sh = 1;
    for (int y = 0; y < JSR_UI_H; y++) {
        int sy = (y + oy) * (int)h / sh;
        if (sy < 0) sy = 0;
        if (sy >= (int)h) sy = (int)h - 1;
        for (int x = 0; x < JSR_UI_W; x++) {
            int sx = (x + ox) * (int)w / sw;
            if (sx < 0) sx = 0;
            if (sx >= (int)w) sx = (int)w - 1;
            const uint8_t *p = src + ((size_t)sy * w + (size_t)sx) * 4;
            ui.background[y * JSR_UI_W + x] =
                rgba(p[0], p[1], p[2], 255);
        }
    }

    /* Dark wash with a green-lit top, like the reference setup screen. */
    for (int y = 0; y < JSR_UI_H; y++) {
        unsigned shade = 96;
        if (y < 110) shade += (unsigned)((110 - y) * 60 / 110);
        if (y > 340) shade += (unsigned)((y - 340) * 70 / 140);
        if (shade > 190) shade = 190;
        for (int x = 0; x < JSR_UI_W; x++) {
            uint32_t *dst = &ui.background[y * JSR_UI_W + x];
            unsigned r = *dst & 255u, g = (*dst >> 8) & 255u,
                     b = (*dst >> 16) & 255u;
            r = r * (255u - shade) / 255u;
            g = g * (255u - shade) / 255u;
            b = b * (255u - shade) / 255u;
            *dst = rgba(r, g, b, 255);
        }
    }
}

static void fallback_background(void) {
    for (int y = 0; y < JSR_UI_H; y++) {
        for (int x = 0; x < JSR_UI_W; x++) {
            unsigned g = 10u + (unsigned)y * 16u / JSR_UI_H;
            ui.background[y * JSR_UI_W + x] = rgba(4, g, 7, 255);
        }
    }
}

static int load_background(const char *obb) {
    fallback_background();
    if (!obb) return -1;

    size_t n = 0;
    uint8_t *png = jsr_zip_read(obb, "CUSTOM/BACKGROUND1.PNG", &n);
    if (!png) png = jsr_zip_read(obb, "CUSTOM/BACKGROUND1.png", &n);
    unsigned w = 0, h = 0;
    uint8_t *pixels = png ? jsr_png_decode(png, n, &w, &h) : NULL;
    free(png);
    if (!pixels) return -1;
    compose_background(pixels, w, h);
    free(pixels);
    return 0;
}

static int load_logo(const char *obb) {
    if (!obb) return -1;
    size_t n = 0;
    uint8_t *png = jsr_zip_read(obb, "CUSTOM/upsell.png", &n);
    unsigned w = 0, h = 0;
    uint8_t *pixels = png ? jsr_png_decode(png, n, &w, &h) : NULL;
    free(png);
    if (!pixels) return -1;
    unsigned cw = 0, ch = 0;
    uint8_t *logo = jsr_logo_crop_upsell(pixels, w, h, &cw, &ch);
    free(pixels);
    if (!logo) return -1;
    ui.logo = calloc((size_t)cw * ch, 4);
    if (!ui.logo) {
        free(logo);
        return -1;
    }
    ui.logo_w = (int)cw;
    ui.logo_h = (int)ch;
    for (size_t i = 0; i < (size_t)cw * ch; i++) {
        const uint8_t *p = logo + i * 4;
        ui.logo[i] = rgba(p[0], p[1], p[2], p[3]);
    }
    free(logo);
    have_logo = 1;
    return 0;
}

static int write_blob(const char *path, const uint8_t *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(data, 1, n, f) == n;
    if (fclose(f)) ok = 0;
    return ok ? 0 : -1;
}

static int install_library(const char *apk) {
    if (!apk) return -1;
    static const char *names[] = {
        "lib/armeabi-v7a/libjetsetradio.so",
        "lib/armeabi-v7a/libjetsetradio-nn.so"
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        size_t n = 0;
        uint8_t *lib = jsr_zip_read(apk, names[i], &n);
        if (!lib) continue;
        int rc = write_blob("libjetsetradio.so", lib, n);
        free(lib);
        if (rc == 0) return 0;
    }
    return -1;
}

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int dir_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int main(void) {
    const char *dest = getenv("JSR_SETUP_DEST");
    if (!dest || !*dest) dest = "data/files";
    int dry = getenv("JSR_SETUP_DRYRUN") != NULL;
    int limit = 0;
    const char *lim = getenv("JSR_SETUP_LIMIT");
    if (lim && *lim) limit = atoi(lim);

    if (jsr_ui_init(&ui) != 0) return 1;
    if (a30_ui_open() != 0) return 1;

    const char *obb = getenv("JSR_SETUP_OBB");
    const char *apk = getenv("JSR_SETUP_APK");
    if (!obb || !*obb) obb = find_asset(".obb");
    if (!apk || !*apk) apk = find_asset(".apk");

    load_background(obb);
    load_logo(obb);

    if (dry) {
        current_percent = 47;
        snprintf(current_phase, sizeof current_phase, "EXTRACTING GAME DATA");
        draw_progress("DATA/JETRADIO/STAGE1TXP_ALL.AFS");
        a30_ui_wait(3000);
        jsr_ui_free(&ui);
        a30_ui_close();
        return 0;
    }

    if (!obb) {
        show_error("GAME OBB NOT FOUND",
                   "PLACE THE OBB NEXT TO THE LAUNCHER",
                   "MAIN.7.COM.SEGA.JETSETRADIO.OBB");
        jsr_ui_free(&ui);
        a30_ui_close();
        return 1;
    }
    if (!apk) {
        show_error("GAME APK NOT FOUND",
                   "PLACE THE APK NEXT TO THE LAUNCHER",
                   "JET SET RADIO 1.07 - ARMEABI-V7A");
        jsr_ui_free(&ui);
        a30_ui_close();
        return 1;
    }

    current_percent = 0;
    snprintf(current_phase, sizeof current_phase, "PREPARING");
    draw_progress("");

    mkdir("data", 0777);
    mkdir(dest, 0777);

    int rc = jsr_zip_extract(obb, dest, progress_cb, NULL, limit);
    fprintf(stderr, "[setup] OBB extraction rc=%d\n", rc);

    char check[1024];
    snprintf(check, sizeof check, "%s/DATA/PVR/FAT.DAT", dest);
    if (rc == 0 && limit == 0 && !file_exists(check)) {
        snprintf(current_phase, sizeof current_phase, "OBB CONTENT IS INCOMPLETE");
        rc = -1;
    }
    snprintf(check, sizeof check, "%s/CUSTOM", dest);
    if (rc == 0 && limit == 0 && !dir_exists(check)) {
        snprintf(current_phase, sizeof current_phase, "OBB CONTENT IS INCOMPLETE");
        rc = -1;
    }
    if (rc == 0) {
        current_percent = 100;
        snprintf(current_phase, sizeof current_phase, "INSTALLING GAME LIBRARY");
        last_present = 0;
        draw_progress("");
        if (install_library(apk) != 0) {
            snprintf(current_phase, sizeof current_phase,
                     "APK DOES NOT CONTAIN THE GAME LIBRARY");
            rc = -1;
        }
    }

    current_percent = rc == 0 ? 100 : current_percent;
    snprintf(current_phase, sizeof current_phase,
             rc == 0 ? "EXTRACTION COMPLETE" : "EXTRACTION FAILED");
    last_present = 0;
    draw_progress("");

    if (rc == 0) {
        a30_ui_wait(1800);
    } else {
        show_error("EXTRACTION FAILED",
                   "CHECK FREE SPACE AND THE APK/OBB VERSION",
                   "SEE /TMP/JSR.LOG");
        a30_ui_wait(2000);
    }

    jsr_ui_free(&ui);
    a30_ui_close();
    return rc == 0 ? 0 : 1;
}
