/*
 * E-ink reader: refresh time test
 * Board  : LILYGO T5 4.7 inch (ED047TC1, 960 x 540), ESP32-S3 or ESP32
 * Library: LilyGo-EPD47, ESP32 board package 2.0.x
 *
 * This program measures how fast the display can change.
 * It tests 5 refresh modes. Each mode runs some times and the program
 * calculates the average time and the updates per second.
 *
 *   A  Full refresh      : clear full screen (4 cycles) + 16-grey draw
 *   B  Partial, normal   : clear one box (4 cycles) + 16-grey draw
 *   C  Partial, quick    : clear one box (1 cycle)  + 16-grey draw
 *   D  Partial, no clear : 16-grey draw only (ghosting increases)
 *   E  Partial, 1-bit    : quick white pulse + black-only draw (fastest)
 *
 * The results show on the Serial Monitor (115200 baud) and on the display.
 * Push BUTTON_1 to do the test again.
 */

#ifndef BOARD_HAS_PSRAM
#error "Enable PSRAM: Tools -> PSRAM -> OPI PSRAM (S3) or Enabled (ESP32)"
#endif

#include <Arduino.h>
#include "epd_driver.h"
#include "firasans.h"
#include "utilities.h"

// ---------- Test settings (you can change these) ----------
static const int FULL_RUNS    = 3;    // number of full refreshes
static const int PARTIAL_RUNS = 20;   // number of updates for each partial mode
static const int ONEBIT_PULSE = 50;   // drive time for each 1-bit pass (driver units)
static const int ONEBIT_PASSES = 3;   // passes for 1-bit black and white

// Test box (x and width must be a multiple of 8 for the 1-bit mode)
static const Rect_t BOX = { 40, 40, 320, 80 };   // x, y, width, height

// ---------- Buffers ----------
static uint8_t *fb      = nullptr;  // full 4-bit framebuffer (960 x 540 / 2)
static uint8_t *box4    = nullptr;  // 4-bit buffer for the box
static uint8_t *box1    = nullptr;  // 1-bit buffer for the box

struct Result {
    const char *name;
    float avgMs;
    float minMs;
    float maxMs;
};
static Result results[5];

// ---------- Helpers ----------
static void fbWhite(uint8_t *buf, size_t len) { memset(buf, 0xFF, len); }

// Draw text "label n" into the box area of fb, then copy to box4 and box1.
static void renderBox(const char *label, int n)
{
    // Make the box area white in the full framebuffer.
    for (int r = 0; r < BOX.height; r++) {
        memset(fb + (BOX.y + r) * (EPD_WIDTH / 2) + BOX.x / 2, 0xFF, BOX.width / 2);
    }
    char txt[32];
    snprintf(txt, sizeof(txt), "%s %d", label, n);
    int32_t cx = BOX.x + 10;
    int32_t cy = BOX.y + 55;
    writeln(&FiraSans, txt, &cx, &cy, fb);

    // Copy the box to the 4-bit box buffer.
    for (int r = 0; r < BOX.height; r++) {
        memcpy(box4 + r * (BOX.width / 2),
               fb + (BOX.y + r) * (EPD_WIDTH / 2) + BOX.x / 2,
               BOX.width / 2);
    }

    // Make the 1-bit buffer: bit = 1 means "make this pixel black".
    memset(box1, 0, BOX.width / 8 * BOX.height);
    for (int r = 0; r < BOX.height; r++) {
        for (int c = 0; c < BOX.width; c++) {
            uint8_t b = box4[r * (BOX.width / 2) + c / 2];
            uint8_t v = (c & 1) ? (b >> 4) : (b & 0x0F);
            if (v < 8) {
                box1[r * (BOX.width / 8) + c / 8] |= (1 << (c % 8));
            }
        }
    }
}

static void addSample(float ms, float &sum, float &mn, float &mx)
{
    sum += ms;
    if (ms < mn) mn = ms;
    if (ms > mx) mx = ms;
}

// ---------- Tests ----------
static void testFull(Result &res)
{
    float sum = 0, mn = 1e9, mx = 0;
    for (int i = 0; i < FULL_RUNS; i++) {
        fbWhite(fb, EPD_WIDTH * EPD_HEIGHT / 2);
        char txt[40];
        snprintf(txt, sizeof(txt), "Full refresh %d / %d", i + 1, FULL_RUNS);
        int32_t cx = 300, cy = 290;
        writeln(&FiraSans, txt, &cx, &cy, fb);

        uint32_t t0 = micros();
        epd_clear();
        epd_draw_grayscale_image(epd_full_screen(), fb);
        float ms = (micros() - t0) / 1000.0f;
        addSample(ms, sum, mn, mx);
        Serial.printf("  A run %d: %.1f ms\n", i + 1, ms);
    }
    res = { "A Full refresh", sum / FULL_RUNS, mn, mx };
}

// mode: 0 = normal clear, 1 = quick clear, 2 = no clear, 3 = 1-bit
static void testPartial(int mode, const char *name, const char *label, Result &res)
{
    // Start from a clean box.
    epd_clear_area(BOX);
    float sum = 0, mn = 1e9, mx = 0;

    for (int i = 0; i < PARTIAL_RUNS; i++) {
        renderBox(label, i);              // not counted in the time

        uint32_t t0 = micros();
        switch (mode) {
        case 0:
            epd_clear_area(BOX);          // 4 cycles
            epd_draw_grayscale_image(BOX, box4);
            break;
        case 1:
            epd_clear_area_cycles(BOX, 1, 50);
            epd_draw_grayscale_image(BOX, box4);
            break;
        case 2:
            epd_draw_grayscale_image(BOX, box4);
            break;
        case 3:
            for (int p = 0; p < ONEBIT_PASSES; p++) epd_push_pixels(BOX, 50, 1);   // to white
            for (int p = 0; p < ONEBIT_PASSES; p++) epd_draw_frame_1bit(BOX, box1, BLACK_ON_WHITE, ONEBIT_PULSE);
            break;
        }
        float ms = (micros() - t0) / 1000.0f;
        addSample(ms, sum, mn, mx);
    }
    res = { name, sum / PARTIAL_RUNS, mn, mx };
    Serial.printf("  %s: avg %.1f ms\n", name, res.avgMs);
}

static void showResults(float powerOnMs)
{
    Serial.println();
    Serial.println("Mode                      avg ms   min ms   max ms   updates/s");
    for (int i = 0; i < 5; i++) {
        Serial.printf("%-24s %7.1f  %7.1f  %7.1f   %6.2f\n",
                      results[i].name, results[i].avgMs, results[i].minMs,
                      results[i].maxMs, 1000.0f / results[i].avgMs);
    }
    Serial.printf("Display power on time: %.1f ms\n", powerOnMs);
    Serial.printf("Box size for partial tests: %d x %d px\n", BOX.width, BOX.height);

    // Results page on the display
    fbWhite(fb, EPD_WIDTH * EPD_HEIGHT / 2);
    int32_t cx = 40, cy = 60;
    writeln(&FiraSans, "Refresh time test results", &cx, &cy, fb);
    epd_draw_hline(40, 80, EPD_WIDTH - 80, 0x00, fb);

    int32_t y = 140;
    for (int i = 0; i < 5; i++) {
        char line[80];
        snprintf(line, sizeof(line), "%s:  %.0f ms  (%.1f per s)",
                 results[i].name, results[i].avgMs, 1000.0f / results[i].avgMs);
        cx = 40; cy = y;
        writeln(&FiraSans, line, &cx, &cy, fb);
        y += 60;
    }
    char note[80];
    snprintf(note, sizeof(note), "Box %d x %d px. Push BUTTON_1 to test again.",
             BOX.width, BOX.height);
    cx = 40; cy = EPD_HEIGHT - 30;
    writeln(&FiraSans, note, &cx, &cy, fb);

    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);
}

static void runAllTests()
{
    Serial.println("\n=== Refresh time test ===");

    uint32_t t0 = micros();
    epd_poweron();
    float powerOnMs = (micros() - t0) / 1000.0f;

    Serial.println("A: full refresh");
    testFull(results[0]);

    // Clean screen with a label for the partial tests
    fbWhite(fb, EPD_WIDTH * EPD_HEIGHT / 2);
    int32_t cx = 40, cy = 200;
    writeln(&FiraSans, "Partial refresh tests: look at the box at the top left.", &cx, &cy, fb);
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);

    Serial.println("Partial tests");
    testPartial(0, "B Partial normal", "Normal", results[1]);
    testPartial(1, "C Partial quick", "Quick", results[2]);
    testPartial(2, "D Partial no clear", "NoClear", results[3]);
    testPartial(3, "E Partial 1-bit", "OneBit", results[4]);

    showResults(powerOnMs);
    epd_poweroff();
    Serial.println("=== Done. Push BUTTON_1 to test again. ===");
}

void setup()
{
    Serial.begin(115200);
    delay(1000);

    fb   = (uint8_t *)ps_calloc(1, EPD_WIDTH * EPD_HEIGHT / 2);
    box4 = (uint8_t *)ps_calloc(1, BOX.width / 2 * BOX.height);
    box1 = (uint8_t *)ps_calloc(1, BOX.width / 8 * BOX.height);
    if (!fb || !box4 || !box1) {
        Serial.println("PSRAM allocation failed. Check the PSRAM setting.");
        while (true) delay(1000);
    }

    pinMode(BUTTON_1, INPUT);
    epd_init();
    runAllTests();
}

void loop()
{
    static bool last = HIGH;
    bool now = digitalRead(BUTTON_1);
    if (last == HIGH && now == LOW) runAllTests();
    last = now;
    delay(30);
}
