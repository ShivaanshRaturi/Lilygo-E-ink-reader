/*
 * E-ink reader: manga reader
 * Board  : LILYGO T5 4.7 inch (ED047TC1, 960 x 540), ESP32-S3 or ESP32
 * Library: LilyGo-EPD47, ESP32 board package 2.0.x
 *
 * Books: .mgb files in the folder /manga on the microSD card.
 *        Make them on a PC with tools/manga_convert.py.
 *        Default layout: landscape, two manga pages side by side on each screen.
 *
 * Page modes:
 *   FAST : 1-bit dithered page, balanced drive (about 170 ms + SD read).
 *   GREY : 16-grey page, full clear first (about 2 s, the screen flashes).
 *   (GREY is the default. Change the mode in the menu or with "m".)
 *   AUTO : FAST page turn. If you stay on the page for AUTO_GREY_MS, the page
 *          changes to the 16-grey image.
 *
 * Buttons:
 *   S3 version (one button, BUTTON_1 = IO21):
 *     short push  = next page
 *     long push   (0.7 s) = previous page
 *     hold        (2.5 s) = menu
 *   ESP32 version: BUTTON_1 = next, BUTTON_2 = previous, BUTTON_3 = menu.
 *   Menu: short push = next line, long push = select.
 *
 * Touch (S3 board with the GT911 touch panel): the screen has 3 zones,
 * as you hold the reader for the current picture (landscape or portrait):
 *   left third = BACK (previous page), middle third = MENU, right third = NEXT.
 *   Menu line "Touch: NEXT page on the ... side" swaps NEXT and BACK.
 *   Menu line "Touch help" shows the zones. In the menu, tap a line to select it.
 * Portrait screens: hold the reader with the USB port at the bottom.
 *
 * Orientation: each screen can be landscape or portrait (the converter chooses
 * the one that shows the art bigger). Turn the reader when the picture turns.
 *
 * Serial commands (115200 baud, "Newline"):
 *   n / p      next / previous page
 *   g <num>    go to page <num> (1 = first page)
 *   m <v>      mode: 0 = FAST, 1 = GREY, 2 = AUTO
 *   f          full refresh of the current page
 *   l          list the books
 *   o <num>    open book <num> (from the list)
 *   a <v>      FAST mode: full refresh after each <v> page turns (0 = off)
 *   k <v>      black pulse (10..2000, unit 0.1 us)
 *   c <v>      1 = full clear on the first FAST turn after a grey page, 0 = no clear
 *   t <v>      AUTO: seconds on a page before the grey image (1..30)
 *   h          touch help screen
 *   ?          status
 */

#ifndef BOARD_HAS_PSRAM
#error "Enable PSRAM: Tools -> PSRAM -> OPI PSRAM (S3) or Enabled (ESP32)"
#endif

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <Preferences.h>
#include "epd_driver.h"
#include "firasans.h"
#include "utilities.h"
#include "ed047tc1.h"     // low-level row output for the balanced mode

// Touch screen (GT911) on the S3 board with touch. Needs the library "SensorLib"
// (Arduino IDE -> Library Manager), the same as the LilyGo touch example.
// Set USE_TOUCH to 0 if your board has no touch panel or SensorLib is not installed.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define USE_TOUCH 1
#else
#define USE_TOUCH 0
#endif
#if USE_TOUCH
#include <Wire.h>
#include <TouchDrvGT911.hpp>
static TouchDrvGT911 touch;
static bool touchOK = false;
#endif

// ---------- Settings ----------
static int blackPulse   = 400;    // 0.1 us units (40 us). Same as the text tests.
static int blackPasses  = 3;      // balanced passes
static int erasePasses  = 2;      // passes on changed pixels only
static int autoFull     = 10;     // FAST: full refresh after this many turns (images ghost more than text)
static uint32_t AUTO_GREY_MS = 3000; // AUTO: time on a page before the grey image comes
static int nextOnRight = 1;      // touch: 1 = NEXT zone at the right, 0 = at the left
static int clearAfterGrey = 1;    // 1 = full clear on the first FAST turn after a grey page (less ghosting)
static const uint32_t LONG_MS = 700;
static const uint32_t MENU_MS = 2500;
static const uint32_t SD_HZ   = 20000000;

enum Mode { MODE_FAST = 0, MODE_GREY = 1, MODE_AUTO = 2 };
static const char *MODE_NAME[] = { "FAST", "GREY", "AUTO" };
static int mode = MODE_GREY;      // best image quality (default)

// ---------- .mgb file (see tools/manga_convert.py) ----------
static const uint32_t HEADER_SIZE = 128;
static const size_t GREY_SIZE = EPD_WIDTH * EPD_HEIGHT / 2;  // 259 200
static const size_t BITS_SIZE = EPD_WIDTH * EPD_HEIGHT / 8;  //  64 800

struct BookInfo {
    String path;
    String title;
    uint16_t pages;
    uint32_t stride;
    uint32_t greySize;
    uint32_t bitsSize;
    uint8_t orientation;   // layout byte (4 = mixed, see the table)
    uint8_t flags;
    uint8_t rtl;           // 1 = right to left (manga)
    uint32_t tableOff;     // orientation table (one byte for each screen), 0 = none
};

static const int MAX_BOOKS = 40;
static BookInfo books[MAX_BOOKS];
static int bookCount = 0;
static int curBook = -1;
static int page = 0;
static File bookFile;
static uint8_t screenOrient(int p);

// ---------- Buffers (PSRAM) ----------
static uint8_t *fb       = nullptr;   // 4-bit grey image (also used to draw the menu)
static uint8_t *bits     = nullptr;   // 1-bit image of the current page
static uint8_t *prevBits = nullptr;   // 1-bit image now on the display
static uint8_t *nextBits = nullptr;   // prefetched 1-bit image
static int nextBitsPage  = -1;
static uint16_t darkCode[256];

static int turnsSinceFull = 0;
static bool greyShown = false;        // AUTO: the grey image of this page is on the display
static uint32_t pageShownAt = 0;
static Preferences prefs;
static SPIClass sdSPI(HSPI);

// ---------- Balanced 1-bit drive (from onebit_test) ----------
static void buildDarkCode()
{
    for (int v = 0; v < 256; v++) {
        uint16_t c = 0;
        for (int b = 0; b < 8; b++) if (v & (1 << b)) c |= (1 << (2 * b));
        darkCode[v] = c;
    }
}

// 2-bit codes: 01 = darken, 10 = lighten, 00 = no drive.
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
            out[2 * j]     = c & 0xFF;
            out[2 * j + 1] = c >> 8;
        }
        epd_output_row(time);
    }
    epd_output_row(time);
    epd_end_frame();
}

static void showFast(bool full)
{
    if (full) {
        epd_clear();
        memset(prevBits, 0, BITS_SIZE);
        for (int i = 0; i < blackPasses; i++) driveFrame(bits, prevBits, false, blackPulse);
        turnsSinceFull = 0;
    } else {
        for (int i = 0; i < erasePasses; i++) driveFrame(bits, prevBits, true, blackPulse);
        for (int i = 0; i < blackPasses; i++) driveFrame(bits, prevBits, false, blackPulse);
        turnsSinceFull++;
    }
    memcpy(prevBits, bits, BITS_SIZE);
}

static void showGrey()
{
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);
    memcpy(prevBits, bits, BITS_SIZE);   // nearest 1-bit picture of the screen
    turnsSinceFull = 0;
}

// ---------- SD card and books ----------
static bool readHeader(File &f, BookInfo &b)
{
    uint8_t h[HEADER_SIZE];
    if (f.read(h, HEADER_SIZE) != (int)HEADER_SIZE) return false;
    if (memcmp(h, "MGB1", 4) != 0) return false;
    uint16_t w  = h[4] | (h[5] << 8);
    uint16_t ht = h[6] | (h[7] << 8);
    if (w != EPD_WIDTH || ht != EPD_HEIGHT) return false;
    b.pages       = h[8] | (h[9] << 8);
    b.orientation = h[10];
    memcpy(&b.stride,   h + 12, 4);
    memcpy(&b.greySize, h + 16, 4);
    memcpy(&b.bitsSize, h + 20, 4);
    if (b.greySize != GREY_SIZE || b.bitsSize != BITS_SIZE || b.pages == 0) return false;
    char t[65];
    memcpy(t, h + 32, 64);
    t[64] = 0;
    b.title = String(t);
    b.flags = h[11];
    b.rtl   = h[24];
    memcpy(&b.tableOff, h + 28, 4);
    if (!(b.flags & 0x04)) b.tableOff = 0;
    return true;
}

static void scanBooks()
{
    bookCount = 0;
    File dir = SD.open("/manga");
    if (!dir || !dir.isDirectory()) {
        Serial.println("No /manga folder on the SD card.");
        return;
    }
    File f = dir.openNextFile();
    while (f && bookCount < MAX_BOOKS) {
        String name = String(f.name());
        if (!f.isDirectory() && name.endsWith(".mgb") && !name.startsWith(".")) {
            BookInfo b;
            b.path = name.startsWith("/") ? name : "/manga/" + name;
            if (readHeader(f, b)) books[bookCount++] = b;
            else Serial.printf("Not a valid .mgb file: %s\n", name.c_str());
        }
        f.close();
        f = dir.openNextFile();
    }
    dir.close();
    // Sort by title.
    for (int i = 1; i < bookCount; i++)
        for (int j = i; j > 0 && books[j].title.compareTo(books[j - 1].title) < 0; j--) {
            BookInfo t = books[j]; books[j] = books[j - 1]; books[j - 1] = t;
        }
    Serial.printf("%d books found.\n", bookCount);
}

static bool readBlock(uint32_t pos, uint8_t *dst, size_t len)
{
    if (!bookFile.seek(pos)) return false;
    size_t done = 0;
    while (done < len) {
        int r = bookFile.read(dst + done, min((size_t)32768, len - done));
        if (r <= 0) return false;
        done += r;
    }
    return true;
}

static uint32_t pagePos(int p) { return HEADER_SIZE + (uint32_t)p * books[curBook].stride; }

static bool loadBits(int p, uint8_t *dst) { return readBlock(pagePos(p) + GREY_SIZE, dst, BITS_SIZE); }
static bool loadGrey(int p)               { return readBlock(pagePos(p), fb, GREY_SIZE); }

static String prefKey(const String &path)
{
    uint32_t h = 2166136261u;                    // FNV-1a hash of the file name
    for (size_t i = 0; i < path.length(); i++) { h ^= (uint8_t)path[i]; h *= 16777619u; }
    char k[12];
    snprintf(k, sizeof(k), "p%08lx", (unsigned long)h);
    return String(k);
}

static void savePosition()
{
    if (curBook < 0) return;
    prefs.putUShort(prefKey(books[curBook].path).c_str(), page);
    prefs.putString("book", books[curBook].path);
}

// ---------- Show a page ----------
static void showPage(bool forceFull)
{
    if (curBook < 0) return;
    uint32_t t0 = millis();
    bool ok;
    if (nextBitsPage == page) {
        uint8_t *t = bits; bits = nextBits; nextBits = t;
        ok = true;
    } else {
        ok = loadBits(page, bits);
    }
    nextBitsPage = -1;
    bool needGrey = (mode == MODE_GREY);
    if (needGrey) ok = ok && loadGrey(page);
    uint32_t t1 = millis();
    if (!ok) { Serial.println("SD read error."); return; }

    epd_poweron();
    if (needGrey) {
        showGrey();
    } else {
        bool full = forceFull || (autoFull > 0 && turnsSinceFull >= autoFull)
                    || (clearAfterGrey && greyShown);
        showFast(full);
    }
    epd_poweroff();
    uint32_t t2 = millis();

    greyShown = needGrey;
    pageShownAt = millis();
    Serial.printf("Page %d / %d  %s  mode %s  SD %lu ms  display %lu ms\n",
                  page + 1, books[curBook].pages, screenOrient(page) ? "portrait" : "landscape", MODE_NAME[mode],
                  (unsigned long)(t1 - t0), (unsigned long)(t2 - t1));
    savePosition();
}

// AUTO mode: change the page to grey after a pause.
static void upgradeToGrey()
{
    if (!loadGrey(page)) return;
    epd_poweron();
    showGrey();
    epd_poweroff();
    greyShown = true;
    Serial.printf("Page %d changed to 16 grey.\n", page + 1);
}

// Read the next page while the user reads (FAST and AUTO modes).
static void prefetch()
{
    if (curBook < 0 || mode == MODE_GREY) return;
    int n = page + 1;
    if (n >= books[curBook].pages || nextBitsPage == n) return;
    if (loadBits(n, nextBits)) nextBitsPage = n;
}

// Orientation of each screen: 0 = landscape, 1 = portrait (clockwise), 2 = portrait (counter-clockwise).
static uint8_t *orientTab = nullptr;

static uint8_t screenOrient(int p)
{
    if (curBook < 0) return 0;
    if (orientTab) return orientTab[p];
    uint8_t o = books[curBook].orientation;
    return (o == 1 || o == 2) ? o : 0;
}

static void loadOrientTable(int i)
{
    if (orientTab) { free(orientTab); orientTab = nullptr; }
    if (!books[i].tableOff) return;
    orientTab = (uint8_t *)ps_malloc(books[i].pages);
    if (!orientTab) return;
    if (!bookFile.seek(books[i].tableOff) ||
        bookFile.read(orientTab, books[i].pages) != books[i].pages) {
        free(orientTab); orientTab = nullptr;
        Serial.println("Cannot read the orientation table.");
    }
}

static void openBook(int i, int startPage)
{
    if (i < 0 || i >= bookCount) return;
    if (bookFile) bookFile.close();
    bookFile = SD.open(books[i].path.c_str(), FILE_READ);
    if (!bookFile) { Serial.println("Cannot open the book."); return; }
    curBook = i;
    loadOrientTable(i);
    if (startPage < 0) startPage = prefs.getUShort(prefKey(books[i].path).c_str(), 0);
    page = constrain(startPage, 0, books[i].pages - 1);
    nextBitsPage = -1;
    Serial.printf("Open \"%s\": %d pages, start at page %d\n",
                  books[i].title.c_str(), books[i].pages, page + 1);
    showPage(true);
}

static void goPage(int p)
{
    if (curBook < 0) return;
    p = constrain(p, 0, books[curBook].pages - 1);
    if (p == page) return;
    page = p;
    showPage(false);
}

// ---------- Menu ----------
static void drawText(const char *s, int32_t x, int32_t y)
{
    int32_t cx = x, cy = y;
    writeln(&FiraSans, s, &cx, &cy, fb);
}

static int32_t textW(const char *t)
{
    int32_t x = 0, y = 0, x1, y1, w, h;
    get_text_bounds(&FiraSans, t, &x, &y, &x1, &y1, &w, &h, NULL);
    return w;
}

// Draw text with word wrap inside maxW pixels. Returns the baseline of the next line.
static int32_t drawWrapped(const char *t, int32_t x, int32_t y, int32_t maxW)
{
    String line, word;
    for (const char *p = t; ; p++) {
        if (*p == ' ' || *p == '\0') {
            if (word.length()) {
                String test = line.length() ? line + " " + word : word;
                if (line.length() && textW(test.c_str()) > maxW) {
                    drawText(line.c_str(), x, y);
                    y += FiraSans.advance_y;
                    line = word;
                } else {
                    line = test;
                }
                word = "";
            }
            if (*p == '\0') break;
        } else {
            word += *p;
        }
    }
    if (line.length()) { drawText(line.c_str(), x, y); y += FiraSans.advance_y; }
    return y;
}

static void drawMessage(const char *l1, const char *l2)
{
    memset(fb, 0xFF, GREY_SIZE);
    int32_t y = drawWrapped(l1, 40, 120, EPD_WIDTH - 80);
    if (l2) drawWrapped(l2, 40, y + 30, EPD_WIDTH - 80);
    epd_poweron();
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);
    epd_poweroff();
    memset(prevBits, 0, BITS_SIZE);
    greyShown = true;
}

// Menu lines: 0 = mode, 1 = touch side, 2 = touch help, 3.. = books, last = back.
static const int MENU_FIXED = 3;
static int menuLines() { return bookCount + MENU_FIXED + 1; }

static void menuText(int i, char *s, size_t n)
{
    if (i == 0) snprintf(s, n, "Mode: %s", MODE_NAME[mode]);
    else if (i == 1) snprintf(s, n, "Touch: NEXT page on the %s side", nextOnRight ? "RIGHT" : "LEFT");
    else if (i == 2) snprintf(s, n, "Touch help");
    else if (i == menuLines() - 1) snprintf(s, n, "Back to the page");
    else {
        const BookInfo &b = books[i - MENU_FIXED];
        snprintf(s, n, "%s  (%d screens)", b.title.c_str(), b.pages);
    }
}

static void drawMenu(int sel, int first, int rows)
{
    memset(fb, 0xFF, GREY_SIZE);
    drawText("Manga reader", 40, 60);
    epd_draw_hline(40, 80, EPD_WIDTH - 80, 0x00, fb);
    int lines = menuLines();
    for (int r = 0; r < rows && first + r < lines; r++) {
        int i = first + r;
        char s[96];
        menuText(i, s, sizeof(s));
        while (strlen(s) > 4 && textW(s) > EPD_WIDTH - 120) {   // too long: cut and add "..."
            size_t n = strlen(s);
            s[n - 4] = '.'; s[n - 3] = '.'; s[n - 2] = '.'; s[n - 1] = 0;
        }
        int32_t y = 130 + r * 50;
        if (i == sel) drawText(">", 40, y);
        drawText(s, 80, y);
    }
    drawText("Tap a line to select it.", 40, EPD_HEIGHT - 20);
    epd_poweron();
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);
    epd_poweroff();
    memset(prevBits, 0, BITS_SIZE);
}

// Help screen with the three touch zones. Tap or push the button to close it.
static void drawCentered(const char *t, int32_t cx, int32_t y)
{
    drawText(t, cx - textW(t) / 2, y);
}

static bool readTouch(int16_t &x, int16_t &y);
static int readButton1();

static void showTouchHelp()
{
    memset(fb, 0xFF, GREY_SIZE);
    const int w3 = EPD_WIDTH / 3;
    const char *lbl[3];
    lbl[0] = nextOnRight ? "BACK" : "NEXT";
    lbl[1] = "MENU";
    lbl[2] = nextOnRight ? "NEXT" : "BACK";
    for (int k = 0; k < 3; k++) {
        epd_draw_rect(k * w3 + 6, 6, w3 - 12, EPD_HEIGHT - 150, 0x00, fb);
        drawCentered(lbl[k], k * w3 + w3 / 2, 200);
    }
    drawCentered(nextOnRight ? "previous page" : "next page", w3 / 2, 260);
    drawCentered(nextOnRight ? "next page" : "previous page", 2 * w3 + w3 / 2, 260);
    drawCentered("book list, mode", w3 + w3 / 2, 260);
    drawText("Portrait pictures: USB port at the bottom.", 30, EPD_HEIGHT - 95);
    drawText("Zones: left, middle, right, as you look.", 30, EPD_HEIGHT - 55);
    drawText("Tap anywhere to close this help.", 30, EPD_HEIGHT - 15);
    epd_poweron();
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), fb);
    epd_poweroff();
    memset(prevBits, 0, BITS_SIZE);
    prefs.putUChar("help", 1);
    delay(500);
    int16_t tx, ty;
    while (true) {
        if (readTouch(tx, ty) || readButton1() != 0 || Serial.available()) break;
        delay(10);
    }
}

// Do the action of a menu line. Returns true when the menu must close.
static bool menuSelect(int sel, int first, int rows)
{
    int lines = menuLines();
    if (sel == 0) {
        mode = (mode + 1) % 3;
        prefs.putUChar("mode", mode);
    } else if (sel == 1) {
        nextOnRight = !nextOnRight;
        prefs.putUChar("nextR", nextOnRight);
    } else if (sel == 2) {
        showTouchHelp();
    } else if (sel == lines - 1) {
        if (curBook >= 0) showPage(true);
        return true;
    } else {
        openBook(sel - MENU_FIXED, -1);
        return true;
    }
    drawMenu(sel, first, rows);
    return false;
}

// Button state: returns 0 = none, 1 = short, 2 = long, 3 = hold (menu).
static int readButton1()
{
    static bool down = false;
    static uint32_t t0 = 0;
    static bool holdSent = false;
    bool pressed = digitalRead(BUTTON_1) == LOW;
    if (pressed && !down) { down = true; t0 = millis(); holdSent = false; return 0; }
    if (pressed && down) {
        if (!holdSent && millis() - t0 >= MENU_MS) { holdSent = true; return 3; }
        return 0;
    }
    if (!pressed && down) {
        down = false;
        if (holdSent) return 0;
        uint32_t d = millis() - t0;
        if (d < 30) return 0;                    // bounce
        return d >= LONG_MS ? 2 : 1;
    }
    return 0;
}

static bool buttonPushed(int pin)
{
#if defined(CONFIG_IDF_TARGET_ESP32)
    static bool last[40];
    static bool init = false;
    if (!init) { for (int i = 0; i < 40; i++) last[i] = true; init = true; }
    bool now = digitalRead(pin);
    bool hit = last[pin] && !now;
    last[pin] = now;
    return hit;
#else
    (void)pin;
    return false;
#endif
}

// ---------- Touch ----------
// Returns true once for each new touch, with the point in display pixels (960 x 540).
static bool readTouch(int16_t &x, int16_t &y)
{
#if USE_TOUCH
    static uint32_t lastPoll = 0;
    static bool wasDown = false;
    if (!touchOK || millis() - lastPoll < 50) return false;
    lastPoll = millis();
    int16_t tx, ty;
    bool down = touch.getPoint(&tx, &ty, 1) > 0;
    bool fresh = down && !wasDown;
    wasDown = down;
    if (fresh) { x = tx; y = ty; Serial.printf("Touch x=%d y=%d\n", x, y); }
    return fresh;
#else
    (void)x; (void)y;
    return false;
#endif
}

// Touch zones, as you hold the reader for the current screen (landscape or portrait):
//   +-----------+-----------+-----------+
//   |   BACK    |   MENU    |   NEXT    |     (nextOnRight = 1, default)
//   +-----------+-----------+-----------+
// The full height of the screen is used. Change the NEXT side in the menu.
// Returns 1 = next, -1 = previous, 3 = menu, 0 = nothing.
static int touchAction(int16_t x, int16_t y)
{
    int u, v, w, h;
    switch (screenOrient(page)) {
    case 1:  u = y;                  v = EPD_WIDTH - 1 - x;  w = EPD_HEIGHT; h = EPD_WIDTH; break;  // clockwise
    case 2:  u = EPD_HEIGHT - 1 - y; v = x;                  w = EPD_HEIGHT; h = EPD_WIDTH; break;  // counter-clockwise
    default: u = x;                  v = y;                  w = EPD_WIDTH;  h = EPD_HEIGHT; break;
    }
    (void)v; (void)h;
    if (u >= w / 3 && u < 2 * w / 3) return 3;      // middle third: menu
    bool right = u >= 2 * w / 3;
    return (right == (bool)nextOnRight) ? 1 : -1;
}

static void runMenu()
{
    int lines = menuLines();
    const int rows = 7;
    int sel = (curBook >= 0) ? curBook + MENU_FIXED : (bookCount ? MENU_FIXED : 0);
    int first = 0;
    if (sel >= rows) first = sel - rows + 1;
    drawMenu(sel, first, rows);
    while (true) {
        int b = readButton1();
#if defined(CONFIG_IDF_TARGET_ESP32)
        if (buttonPushed(BUTTON_2)) b = 2;          // BUTTON_2 selects in the menu
#endif
        if (b == 1) {
            sel = (sel + 1) % lines;
            if (sel < first) first = sel;
            if (sel >= first + rows) first = sel - rows + 1;
            drawMenu(sel, first, rows);
        } else if (b == 2 || b == 3) {
            if (menuSelect(sel, first, rows)) return;
        }
        int16_t tx, ty;
        if (readTouch(tx, ty)) {                    // touch a line to select it (menu is landscape)
            int r = (ty - 90) / 50;
            if (ty >= 90 && r < rows && first + r < lines) {
                sel = first + r;
                if (menuSelect(sel, first, rows)) return;
            }
        }
        if (Serial.available()) return;
        delay(10);
    }
}

// ---------- Commands ----------
static void listBooks()
{
    for (int i = 0; i < bookCount; i++)
        Serial.printf("%2d  %-40s %4d pages  %s\n", i + 1, books[i].title.c_str(),
                      books[i].pages, books[i].path.c_str());
}

static void printStatus()
{
    Serial.printf("Mode %s, black pulse %d (%.1f us), passes %d, erase %d, auto full %d\n",
                  MODE_NAME[mode], blackPulse, blackPulse / 10.0f, blackPasses, erasePasses, autoFull);
    Serial.printf("Clear after grey %d, AUTO grey after %lu s\n", clearAfterGrey, (unsigned long)(AUTO_GREY_MS / 1000));
    if (curBook >= 0)
        Serial.printf("Book \"%s\", page %d / %d\n", books[curBook].title.c_str(), page + 1, books[curBook].pages);
    else
        Serial.println("No book open.");
    Serial.printf("Free PSRAM %u bytes\n", ESP.getFreePsram());
}

static void handleCommand(String cmd)
{
    cmd.trim();
    if (!cmd.length()) return;
    char c = cmd.charAt(0);
    int v = cmd.length() > 1 ? cmd.substring(1).toInt() : -1;
    switch (c) {
    case 'n': goPage(page + 1); break;
    case 'p': goPage(page - 1); break;
    case 'g': if (v > 0) goPage(v - 1); break;
    case 'm': if (v >= 0 && v <= 2) { mode = v; prefs.putUChar("mode", mode); showPage(true); } break;
    case 'f': showPage(true); break;
    case 'l': listBooks(); break;
    case 'o': if (v > 0) openBook(v - 1, -1); break;
    case 'a': if (v >= 0 && v <= 100) autoFull = v; printStatus(); break;
    case 'k': if (v >= 10 && v <= 2000) blackPulse = v; printStatus(); break;
    case 'c': if (v == 0 || v == 1) clearAfterGrey = v; printStatus(); break;
    case 't': if (v >= 1 && v <= 30) AUTO_GREY_MS = v * 1000; printStatus(); break;
    case 'h': showTouchHelp(); if (curBook >= 0) showPage(true); break;
    case '?': printStatus(); break;
    default:  Serial.println("Commands: n p g<num> m<0..2> f l o<num> a<v> k<v> c<v> t<v> ?"); break;
    }
}

// ---------- Setup and loop ----------
void setup()
{
    Serial.begin(115200);
    delay(800);
    fb       = (uint8_t *)ps_calloc(1, GREY_SIZE);
    bits     = (uint8_t *)ps_calloc(1, BITS_SIZE);
    prevBits = (uint8_t *)ps_calloc(1, BITS_SIZE);
    nextBits = (uint8_t *)ps_calloc(1, BITS_SIZE);
    if (!fb || !bits || !prevBits || !nextBits) {
        Serial.println("PSRAM allocation failed. Check the PSRAM setting.");
        while (true) delay(1000);
    }
    pinMode(BUTTON_1, INPUT);
#if defined(CONFIG_IDF_TARGET_ESP32)
    pinMode(BUTTON_2, INPUT);
    pinMode(BUTTON_3, INPUT);
#endif
    buildDarkCode();
    epd_init();
#if USE_TOUCH
    // Same start-up as the LilyGo touch example.
    Wire.begin(BOARD_SDA, BOARD_SCL);
    pinMode(TOUCH_INT, OUTPUT);
    digitalWrite(TOUCH_INT, HIGH);
    uint8_t touchAddr = 0;
    Wire.beginTransmission(0x14);
    if (Wire.endTransmission() == 0) touchAddr = 0x14;
    Wire.beginTransmission(0x5D);
    if (Wire.endTransmission() == 0) touchAddr = 0x5D;
    if (touchAddr) {
        touch.setPins(-1, TOUCH_INT);
        touchOK = touch.begin(Wire, touchAddr, BOARD_SDA, BOARD_SCL);
        if (touchOK) {
            touch.setMaxCoordinates(EPD_WIDTH, EPD_HEIGHT);
            touch.setSwapXY(true);
            touch.setMirrorXY(false, true);
        }
    }
    Serial.println(touchOK ? "Touch panel found." : "No touch panel found. Use the button.");
#endif
    prefs.begin("manga", false);
    mode = prefs.getUChar("mode", MODE_GREY) % 3;
    nextOnRight = prefs.getUChar("nextR", 1) ? 1 : 0;
#if USE_TOUCH
    if (touchOK && !prefs.getUChar("help", 0)) showTouchHelp();   // first start: show the touch zones
#endif

    sdSPI.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);
    if (!SD.begin(SD_CS, sdSPI, SD_HZ)) {
        Serial.println("SD card not found.");
        drawMessage("No SD card found.", "Put a FAT32 card with a /manga folder in the board, then push RST.");
        return;
    }
    scanBooks();
    if (bookCount == 0) {
        drawMessage("No books in /manga.", "Make .mgb files with tools/manga_convert.py.");
        return;
    }

    // Open the last book, or the menu if there is no last book.
    String last = prefs.getString("book", "");
    int idx = -1;
    for (int i = 0; i < bookCount; i++) if (books[i].path == last) idx = i;
    if (idx >= 0) openBook(idx, -1);
    else if (bookCount == 1) openBook(0, 0);
    else runMenu();

    Serial.println("Manga reader ready. Type ? for the status.");
}

void loop()
{
    if (Serial.available()) handleCommand(Serial.readStringUntil('\n'));

    int b = readButton1();
    if (b == 1) goPage(page + 1);
    else if (b == 2) goPage(page - 1);
    else if (b == 3) runMenu();
#if defined(CONFIG_IDF_TARGET_ESP32)
    if (buttonPushed(BUTTON_2)) goPage(page - 1);
    if (buttonPushed(BUTTON_3)) runMenu();
#endif
    int16_t tx, ty;
    if (readTouch(tx, ty)) {
        int t = touchAction(tx, ty);
        if (t == 1) goPage(page + 1);
        else if (t == -1) goPage(page - 1);
        else if (t == 3) runMenu();
    }

    if (curBook >= 0) {
        prefetch();
        if (mode == MODE_AUTO && !greyShown && millis() - pageShownAt >= AUTO_GREY_MS)
            upgradeToGrey();
    }
    delay(10);
}
