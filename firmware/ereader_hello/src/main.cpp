/*
 * E-ink reader: display bring-up test
 * Board : LILYGO T5 4.7 inch (ED047TC1, 960 x 540, 16 grey levels)
 * Works on: ESP32-S3 version (T5-ePaper-S3) and original ESP32 version (T5-ePaper)
 * Library: LilyGo-EPD47 (https://github.com/Xinyuan-LilyGO/LilyGo-EPD47)
 *
 * What it does:
 *   - Clears the screen.
 *   - Shows a title, a word-wrapped page of text and the battery voltage.
 *   - Push BUTTON_1 (IO21 on S3, IO34 on ESP32) to go to the next page.
 *   - Turns off the display power between refreshes (e-ink keeps the image).
 */

#ifndef BOARD_HAS_PSRAM
#error "Enable PSRAM: Arduino IDE -> Tools -> PSRAM -> OPI PSRAM (S3) or Enabled (ESP32)"
#endif

#include <Arduino.h>
#include "epd_driver.h"
#include "firasans.h"
#include "utilities.h"

// ---------- Page text (replace later with text from the SD card) ----------
static const char *PAGES[] = {
    "Light travels at about 299 792 km each second in a vacuum. "
    "When light goes into glass or water, it slows down and changes direction. "
    "We call this change of direction refraction. A prism uses refraction to "
    "split white light into a spectrum of colours.",

    "Every atom has a small, dense nucleus with protons and neutrons. "
    "Electrons move around the nucleus in energy levels. When an electron "
    "drops to a lower level, the atom gives off a photon. The energy of the "
    "photon sets the colour of the light.",

    "Plants use photosynthesis to make food. They take in carbon dioxide and "
    "water, and use the energy of sunlight to make glucose and oxygen. "
    "The green pigment chlorophyll absorbs red and blue light."
};
static const int PAGE_COUNT = sizeof(PAGES) / sizeof(PAGES[0]);

// ---------- Layout ----------
static const int32_t MARGIN_X = 40;
static const int32_t TOP_Y    = 70;     // baseline of the title
static const int32_t MAX_W    = EPD_WIDTH - 2 * MARGIN_X;

static uint8_t *framebuffer = nullptr;
static int currentPage = 0;

// Width in pixels of a string in the given font.
static int32_t textWidth(const GFXfont *font, const char *s)
{
    int32_t x = 0, y = 0, x1, y1, w, h;
    get_text_bounds(font, s, &x, &y, &x1, &y1, &w, &h, NULL);
    return w;
}

// Write text with word wrap. Returns the y position after the last line.
static int32_t writeWrapped(const GFXfont *font, const char *text,
                            int32_t x, int32_t y, int32_t maxW)
{
    String line;
    String word;
    const char *p = text;

    auto flushLine = [&]() {
        if (line.length() == 0) return;
        int32_t cx = x, cy = y;
        writeln(font, line.c_str(), &cx, &cy, framebuffer);
        y += font->advance_y;
        line = "";
    };

    while (true) {
        char c = *p;
        if (c == ' ' || c == '\n' || c == '\0') {
            if (word.length() > 0) {
                String test = line.length() ? line + " " + word : word;
                if (textWidth(font, test.c_str()) > maxW) {
                    flushLine();
                    line = word;
                } else {
                    line = test;
                }
                word = "";
            }
            if (c == '\n') flushLine();
            if (c == '\0') break;
        } else {
            word += c;
        }
        p++;
    }
    flushLine();
    return y;
}

static float readBatteryVolts()
{
    // The board has a 1:2 voltage divider on BATT_PIN.
    uint32_t mv = analogReadMilliVolts(BATT_PIN);
    return (mv * 2) / 1000.0f;
}

static void drawPage(int page)
{
    // White background (0xFF = two white pixels per byte, 4 bits per pixel).
    memset(framebuffer, 0xFF, EPD_WIDTH * EPD_HEIGHT / 2);

    // Title
    int32_t cx = MARGIN_X, cy = TOP_Y;
    writeln(&FiraSans, "Science Reader - display test", &cx, &cy, framebuffer);

    // Line under the title
    epd_draw_hline(MARGIN_X, TOP_Y + 20, MAX_W, 0x00, framebuffer);

    // Body text
    writeWrapped(&FiraSans, PAGES[page], MARGIN_X, TOP_Y + 80, MAX_W);

    // Footer: page number and battery
    epd_poweron();                       // the battery divider needs power on
    float vbat = readBatteryVolts();
    char footer[64];
    snprintf(footer, sizeof(footer), "Page %d / %d      Battery %.2f V",
             page + 1, PAGE_COUNT, vbat);
    epd_draw_hline(MARGIN_X, EPD_HEIGHT - 70, MAX_W, 0x00, framebuffer);
    cx = MARGIN_X;
    cy = EPD_HEIGHT - 25;
    writeln(&FiraSans, footer, &cx, &cy, framebuffer);

    // Full refresh: clear, then draw the framebuffer.
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), framebuffer);
    epd_poweroff();

    Serial.printf("Page %d shown, battery %.2f V\n", page + 1, vbat);
}

void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("E-ink display bring-up");

    framebuffer = (uint8_t *)ps_calloc(1, EPD_WIDTH * EPD_HEIGHT / 2);
    if (!framebuffer) {
        Serial.println("PSRAM allocation failed. Check the PSRAM setting.");
        while (true) delay(1000);
    }

    pinMode(BUTTON_1, INPUT);            // the board has an external pull-up
    epd_init();
    drawPage(currentPage);
}

void loop()
{
    static bool lastState = HIGH;
    bool state = digitalRead(BUTTON_1);
    if (lastState == HIGH && state == LOW) {      // button pushed
        currentPage = (currentPage + 1) % PAGE_COUNT;
        drawPage(currentPage);
    }
    lastState = state;
    delay(30);
}
