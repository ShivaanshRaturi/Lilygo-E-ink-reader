/*
 * E-ink reader: 1-bit (black and white) refresh test
 * Board  : LILYGO T5 4.7 inch (ED047TC1, 960 x 540), ESP32-S3 or ESP32
 * Library: LilyGo-EPD47, ESP32 board package 2.0.x
 *
 * Commands (Serial Monitor, 115200 baud, "Newline" line ending):
 *   s        Run the automatic test (tests 1, 2 and 3 below)
 *   1        Test 1: time against box height (full width)
 *   2        Test 2: pulse time and pass count sweep on a full text page
 *   3        Test 3: ghosting test (20 page turns in 1-bit mode)
 *   n        Next page with the current settings (BUTTON_1 does the same)
 *   f        Full 16-grey refresh of the current page (removes ghosting)
 *   p <v>    Set black pulse time (10..2000, unit 0.1 us)  example: p 400
 *   t <v>    Set white pulse time (5..100, unit 1 us)     example: t 50
 *   b <v>    Set black passes (1..8)                        example: b 3
 *   w <v>    Set white passes (0..8)                        example: w 3
 *   c <v>    Set clear mode: 0 = white pulses, 1 = 1-cycle clear, 2 = balanced (default)
 *   a <v>    Full refresh after each <v> page turns (0 = off)      example: a 15
 *   e <v>    Erase passes before the balanced passes (0..8)       example: e 2
 *   g        Full refresh with 16 grey levels (old method, darker text)
 *   ?        Show the current settings
 *
 * How a 1-bit page turn works:
 *   1. White step : push all pixels to white (white passes, or one clear cycle).
 *   2. Black step : drive the text pixels to black (black passes x pulse time).
 */

#ifndef BOARD_HAS_PSRAM
#error "Enable PSRAM: Tools -> PSRAM -> OPI PSRAM (S3) or Enabled (ESP32)"
#endif

#include <Arduino.h>
#include "epd_driver.h"
#include "firasans.h"
#include "utilities.h"
#include <vector>
#include "ed047tc1.h"     // low-level row output for the balanced mode

// 1 = correct the byte order bug of epd_draw_frame_1bit (garbled text). 0 = no correction.
#define FIX_1BIT_BYTE_ORDER 1

// ---------- Settings (change with serial commands) ----------
// NOTE: the units are different! The white pulse is in 1 us units, the black
// pulse is in 0.1 us units. Old default (black 50 = 5 us, white 50 us) gave
// a 10 times stronger white drive than black drive: the text was light.
static int blackPulse  = 400;  // 0.1 us units -> 400 = 40 us for each row
static int blackPasses = 3;
static int whitePasses = 2;
static int whiteTime   = 50;   // 1 us units, for epd_push_pixels
static int clearMode   = 2;    // 0 = white pulses, 1 = one clear cycle,
                               // 2 = balanced: each pass makes text black AND background white
static int autoFull    = 15;   // full refresh after this many page turns (0 = off)
static int erasePasses = 2;    // extra passes only on changed pixels (old text -> white, new text -> black)
static int turnsSinceFull = 0;

// ---------- Buffers ----------
static const size_t FB_SIZE   = EPD_WIDTH * EPD_HEIGHT / 2;   // 4 bit per pixel
static const size_t BITS_SIZE = EPD_WIDTH * EPD_HEIGHT / 8;   // 1 bit per pixel
static uint8_t *fb   = nullptr;
static uint8_t *bits = nullptr;   // natural bit order (used by the balanced mode)
static uint8_t *bitsSw = nullptr; // byte pairs swapped (used by epd_draw_frame_1bit)
static uint8_t *prevBits = nullptr; // page now on the display (natural order)
static uint16_t darkCode[256];    // 8 pixels -> 16 bits of 2-bit codes (01 = darken)
static int page = 0;

// ---------- Text ----------
// Paragraphs of the test book. The program wraps them into lines and
// makes as many pages as necessary.
static const char *PARAS[] = {
    "Chapter 1. Light. Light travels at about 299 792 km each second in a vacuum. "
    "When light goes into glass or water, it slows down and changes direction. "
    "We call this change of direction refraction. The refractive index n of a "
    "material is the speed of light in a vacuum divided by the speed of light in "
    "the material. For water, n is about 1.33. For glass, n is about 1.5. "
    "A prism uses refraction to split white light into a spectrum of colours, "
    "because each colour has a slightly different refractive index.",

    "Chapter 2. Atoms. Every atom has a small, dense nucleus with protons and "
    "neutrons. Electrons move around the nucleus in energy levels. When an "
    "electron drops to a lower level, the atom gives off a photon. The energy "
    "of the photon is E = h f, where h is the Planck constant and f is the "
    "frequency. Each element gives off a different set of colours. We call this "
    "set the emission spectrum. Astronomers use spectra to find which elements "
    "are in distant stars.",

    "Chapter 3. Plants. Plants use photosynthesis to make food. They take in "
    "carbon dioxide and water, and use the energy of sunlight to make glucose "
    "and oxygen. The green pigment chlorophyll absorbs red and blue light and "
    "reflects green light. Photosynthesis occurs in the chloroplasts. The light "
    "reactions make ATP and NADPH. The Calvin cycle uses them to fix carbon "
    "dioxide into sugar."
};
static const int PARA_COUNT = sizeof(PARAS) / sizeof(PARAS[0]);

// ---------- Page layout ----------
static const int32_t MARGIN_X    = 40;
static const int32_t TEXT_TOP    = 60;                 // baseline of the first line
static const int32_t FOOTER_LINE = EPD_HEIGHT - 60;    // y of the footer rule
static const int32_t FOOTER_BASE = EPD_HEIGHT - 20;    // baseline of the footer text
static const int32_t FOOTER_GAP  = 12;                 // free space above the footer rule

static std::vector<String> lines;   // all wrapped lines ("" = paragraph gap)
static int linesPerPage = 1;
static int PAGE_COUNT = 1;

// ---------- Drawing helpers ----------
static int32_t textWidth(const char *s)
{
    int32_t x = 0, y = 0, x1, y1, w, h;
    get_text_bounds(&FiraSans, s, &x, &y, &x1, &y1, &w, &h, NULL);
    return w;
}

// Wrap one paragraph into lines of at most maxW pixels and add them to 'lines'.
static void wrapParagraph(const char *text, int32_t maxW)
{
    String line, word;
    const char *p = text;
    while (true) {
        char c = *p;
        if (c == ' ' || c == '\0') {
            if (word.length()) {
                String t = line.length() ? line + " " + word : word;
                if (textWidth(t.c_str()) > maxW) { lines.push_back(line); line = word; }
                else line = t;
                word = "";
            }
            if (c == '\0') break;
        } else {
            word += c;
        }
        p++;
    }
    if (line.length()) lines.push_back(line);
}

// Make all lines and calculate how many lines fit above the footer.
static void layoutBook()
{
    lines.clear();
    for (int i = 0; i < PARA_COUNT; i++) {
        wrapParagraph(PARAS[i], EPD_WIDTH - 2 * MARGIN_X);
        lines.push_back("");                       // gap after each paragraph
    }
    int32_t descent = abs(FiraSans.descender);
    int32_t lastBase = FOOTER_LINE - FOOTER_GAP - descent;   // lowest allowed baseline
    linesPerPage = (lastBase - TEXT_TOP) / FiraSans.advance_y + 1;
    PAGE_COUNT = (lines.size() + linesPerPage - 1) / linesPerPage;
    Serial.printf("Layout: %d lines, %d lines per page, %d pages\n",
                  (int)lines.size(), linesPerPage, PAGE_COUNT);
}

// Convert the 4-bit framebuffer to 1-bit. Bit = 1 means "make this pixel black".
static void fbToBits()
{
    memset(bits, 0, BITS_SIZE);
    for (int i = 0; i < EPD_WIDTH * EPD_HEIGHT; i++) {
        uint8_t b = fb[i / 2];
        uint8_t v = (i & 1) ? (b >> 4) : (b & 0x0F);
        if (v < 8) bits[i / 8] |= (1 << (i % 8));
    }
memcpy(bitsSw, bits, BITS_SIZE);
#if FIX_1BIT_BYTE_ORDER
    // The library 1-bit routine sends each pair of bytes in the wrong order
    // (8-pixel blocks swapped). Swap each byte pair to compensate.
    for (size_t i = 0; i < BITS_SIZE; i += 2) {
        uint8_t t = bitsSw[i];
        bitsSw[i] = bitsSw[i + 1];
        bitsSw[i + 1] = t;
    }
#endif
}

static void renderPage(int n, const char *label)
{
    memset(fb, 0xFF, FB_SIZE);
    n %= PAGE_COUNT;

    // Body text: only the lines of this page, so nothing goes into the footer.
    int first = n * linesPerPage;
    int last  = min((int)lines.size(), first + linesPerPage);
    // Do not start a page with an empty paragraph gap.
    while (first < last && lines[first].length() == 0) first++;
    int32_t y = TEXT_TOP;
    for (int i = first; i < last; i++) {
        if (lines[i].length()) {
            int32_t cx = MARGIN_X, cy = y;
            writeln(&FiraSans, lines[i].c_str(), &cx, &cy, fb);
        }
        y += FiraSans.advance_y;
    }

    // Footer: rule, page number at left, test label at right.
    epd_draw_hline(MARGIN_X, FOOTER_LINE, EPD_WIDTH - 2 * MARGIN_X, 0x00, fb);
    char num[24];
    snprintf(num, sizeof(num), "%d / %d", n + 1, PAGE_COUNT);
    int32_t cx = MARGIN_X, cy = FOOTER_BASE;
    writeln(&FiraSans, num, &cx, &cy, fb);
    cx = EPD_WIDTH - MARGIN_X - textWidth(label);
    cy = FOOTER_BASE;
    writeln(&FiraSans, label, &cx, &cy, fb);
    fbToBits();
}

// ---------- Refresh functions ----------
static void buildDarkCode()
{
    for (int v = 0; v < 256; v++) {
        uint16_t c = 0;
        for (int b = 0; b < 8; b++) if (v & (1 << b)) c |= (1 << (2 * b));
        darkCode[v] = c;
    }
}

// One full-screen frame with 2-bit codes: 01 = darken, 10 = lighten, 00 = no drive.
//   diffOnly = false (balanced): text -> darken, all other pixels -> lighten.
//   diffOnly = true  (erase)   : only changed pixels get a drive:
//                                old text that is now white -> lighten,
//                                new text that was white    -> darken.
static void IRAM_ATTR driveFrame(const uint8_t *now, const uint8_t *prev,
                                 bool diffOnly, uint32_t time)
{
    epd_start_frame();
    for (int row = 0; row < EPD_HEIGHT; row++) {
        uint8_t *out = epd_get_current_buffer();
        const uint8_t *n = now  + row * (EPD_WIDTH / 8);
        const uint8_t *o = prev + row * (EPD_WIDTH / 8);
        for (int j = 0; j < EPD_WIDTH / 8; j++) {
            uint8_t dk, lt;
            if (diffOnly) {
                dk = n[j] & (uint8_t)~o[j];
                lt = o[j] & (uint8_t)~n[j];
            } else {
                dk = n[j];
                lt = (uint8_t)~n[j];
            }
            uint16_t c = darkCode[dk] | (uint16_t)(darkCode[lt] << 1);
            out[2 * j]     = c & 0xFF;     // pixels 8j .. 8j+3
            out[2 * j + 1] = c >> 8;       // pixels 8j+4 .. 8j+7
        }
        epd_output_row(time);
    }
    epd_output_row(time);                  // latch the last row
    epd_end_frame();
}

// Erase passes (changed pixels only), then balanced passes (all pixels).
static void balancedPage()
{
    for (int i = 0; i < erasePasses; i++) driveFrame(bits, prevBits, true, blackPulse);
    for (int i = 0; i < blackPasses; i++) driveFrame(bits, prevBits, false, blackPulse);
    memcpy(prevBits, bits, BITS_SIZE);
}

// 1-bit update of an area. The area must be full width (x = 0, width = 960).
static float onebitUpdate(Rect_t area)
{
    uint8_t *src = bitsSw + area.y * (EPD_WIDTH / 8);
    uint32_t t0 = micros();
    if (clearMode == 2 && area.height == EPD_HEIGHT) {   // balanced mode: full screen only
        balancedPage();
        return (micros() - t0) / 1000.0f;
    }
    if (clearMode == 1) {
        epd_clear_area_cycles(area, 1, whiteTime);
    } else {
        for (int i = 0; i < whitePasses; i++) epd_push_pixels(area, whiteTime, 1);
    }
    for (int i = 0; i < blackPasses; i++) {
        epd_draw_frame_1bit(area, src, BLACK_ON_WHITE, blackPulse);
    }
    if (area.height == EPD_HEIGHT) memcpy(prevBits, bits, BITS_SIZE);
    return (micros() - t0) / 1000.0f;
}

static float fullRefresh();

static float onebitPage()
{
    float ms = onebitUpdate(epd_full_screen());
    turnsSinceFull++;
    if (autoFull > 0 && turnsSinceFull >= autoFull) {
        float f = fullRefresh();
        Serial.printf("Auto full refresh after %d turns: %.1f ms\n", autoFull, f);
    }
    return ms;
}

// Full refresh: clear all the screen, then draw the page with the SAME
// 1-bit balanced drive as a page turn. So all pages have the same darkness.
static float fullRefresh()
{
    uint32_t t0 = micros();
    epd_clear();
    memset(prevBits, 0, BITS_SIZE);        // the screen is white now
    if (clearMode == 2) {
        for (int i = 0; i < blackPasses; i++) driveFrame(bits, prevBits, false, blackPulse);
        memcpy(prevBits, bits, BITS_SIZE);
    } else {
        epd_draw_grayscale_image(epd_full_screen(), fb);
    }
    turnsSinceFull = 0;
    return (micros() - t0) / 1000.0f;
}

// Old full refresh with 16 grey levels (darker, slower).
static float greyRefresh()
{
    uint32_t t0 = micros();
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);
    memcpy(prevBits, bits, BITS_SIZE);
    turnsSinceFull = 0;
    return (micros() - t0) / 1000.0f;
}

static void printSettings()
{
    Serial.printf("Settings: black pulse=%d (%.1f us)  black passes=%d  white passes=%d  white time=%d us  clear mode=%d\n",
                  blackPulse, blackPulse / 10.0f, blackPasses, whitePasses, whiteTime, clearMode);
    Serial.printf("Drive per page: black %d us, white %d us for each row\n",
                  blackPulse * blackPasses / 10,
                  clearMode == 2 ? blackPulse * blackPasses / 10 : whiteTime * (clearMode ? 4 : whitePasses));
    Serial.printf("Auto full refresh after %d page turns (0 = off), erase passes %d\n", autoFull, erasePasses);
}

// ---------- Test 1: time against height ----------
static void test1()
{
    Serial.println("\n--- Test 1: 1-bit time against box height (full width) ---");
    printSettings();
    renderPage(page, "Test 1: height");
    fullRefresh();
    const int heights[] = { 60, 135, 270, 405, 540 };
    Serial.println("height px   time ms");
    for (int h : heights) {
        Rect_t a = { 0, 0, EPD_WIDTH, h };
        float ms = onebitUpdate(a);
        Serial.printf("%6d     %7.1f\n", h, ms);
    }
}

// ---------- Test 2: pulse and pass sweep ----------
static void test2()
{
    Serial.println("\n--- Test 2: pulse time and black passes (full page) ---");
    Serial.println("Look at the text darkness on each page. Each page stays for 4 s.");
    const int pulses[] = { 100, 200, 400, 800 };
    const int passes[] = { 1, 2, 3, 4 };
    int savePulse = blackPulse, savePasses = blackPasses;

    Serial.println("pulse  passes  time ms");
    for (int p : pulses) {
        for (int n : passes) {
            blackPulse = p;
            blackPasses = n;
            char label[48];
            snprintf(label, sizeof(label), "pulse %d  passes %d", p, n);
            renderPage(page, label);
            float ms = onebitPage();
            Serial.printf("%5d  %6d  %7.1f\n", p, n, ms);
            delay(4000);
        }
    }
    blackPulse = savePulse;
    blackPasses = savePasses;
    Serial.println("Write down the lowest setting with dark, clean text.");
}

// ---------- Test 3: ghosting ----------
static void test3()
{
    Serial.println("\n--- Test 3: ghosting (20 page turns in 1-bit mode) ---");
    printSettings();
    renderPage(page, "Test 3 start");
    fullRefresh();
    float sum = 0;
    for (int i = 1; i <= 20; i++) {
        page = (page + 1) % PAGE_COUNT;
        char label[32];
        snprintf(label, sizeof(label), "Test 3 turn %d / 20", i);
        renderPage(page, label);
        float ms = onebitPage();
        sum += ms;
        Serial.printf("turn %2d: %.1f ms\n", i, ms);
        delay(500);
    }
    Serial.printf("Average 1-bit page turn: %.1f ms\n", sum / 20);
    Serial.println("Look at the display now for grey ghost text. Next: full refresh in 10 s.");
    delay(10000);
    float f = fullRefresh();
    Serial.printf("Full refresh: %.1f ms. Compare the page with the view before.\n", f);
}

// ---------- Serial commands ----------
static void handleCommand(String cmd)
{
    cmd.trim();
    if (!cmd.length()) return;
    char c = cmd.charAt(0);
    int v = cmd.length() > 1 ? cmd.substring(1).toInt() : -1;

    epd_poweron();
    switch (c) {
    case 's': test1(); test2(); test3(); break;
    case '1': test1(); break;
    case '2': test2(); break;
    case '3': test3(); break;
    case 'n': {
        page = (page + 1) % PAGE_COUNT;
        renderPage(page, "1-bit");
        float ms = onebitPage();
        Serial.printf("1-bit page turn: %.1f ms\n", ms);
        break;
    }
    case 'f': {
        renderPage(page, "full refresh");
        Serial.printf("Full refresh: %.1f ms\n", fullRefresh());
        break;
    }
    case 'p': if (v >= 10 && v <= 2000) blackPulse = v; printSettings(); break;
    case 't': if (v >= 5 && v <= 100)  whiteTime = v;   printSettings(); break;
    case 'b': if (v >= 1 && v <= 8)    blackPasses = v; printSettings(); break;
    case 'w': if (v >= 0 && v <= 8)    whitePasses = v; printSettings(); break;
    case 'c': if (v >= 0 && v <= 2)    clearMode = v;   printSettings(); break;
    case 'a': if (v >= 0 && v <= 100)  autoFull = v;    printSettings(); break;
    case 'e': if (v >= 0 && v <= 8)    erasePasses = v; printSettings(); break;
    case 'g': renderPage(page, "grey refresh"); Serial.printf("Grey refresh: %.1f ms\n", greyRefresh()); break;
    case '?': printSettings(); break;
    default:  Serial.println("Unknown command. Use s, 1, 2, 3, n, f, g, p, t, b, w, c, a, e or ?"); break;
    }
    epd_poweroff();
}

void setup()
{
    Serial.begin(115200);
    delay(1000);
    fb   = (uint8_t *)ps_calloc(1, FB_SIZE);
    bits = (uint8_t *)ps_calloc(1, BITS_SIZE);
    bitsSw = (uint8_t *)ps_calloc(1, BITS_SIZE);
    prevBits = (uint8_t *)ps_calloc(1, BITS_SIZE);
    if (!fb || !bits || !bitsSw || !prevBits) {
        Serial.println("PSRAM allocation failed. Check the PSRAM setting.");
        while (true) delay(1000);
    }
    pinMode(BUTTON_1, INPUT);
    buildDarkCode();
    layoutBook();
    epd_init();

    epd_poweron();
    renderPage(page, "Start - type s in the Serial Monitor");
    fullRefresh();
    epd_poweroff();

    Serial.println("\n1-bit display test ready.");
    Serial.println("Type s for the automatic test, or ? for the settings.");
    printSettings();
}

void loop()
{
    if (Serial.available()) handleCommand(Serial.readStringUntil('\n'));

    static bool last = HIGH;
    bool now = digitalRead(BUTTON_1);
    if (last == HIGH && now == LOW) handleCommand("n");
    last = now;
    delay(20);
}
