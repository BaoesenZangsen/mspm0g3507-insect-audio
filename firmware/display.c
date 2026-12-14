#include "display.h"

#include "board.h"
#include <string.h>

#define WIDTH 128U
#define PAGES 8U
#define SH1106_ADDRESS 0x3CU
#define SH1106_COLUMN_OFFSET 2U

static uint8_t frame[PAGES][WIDTH];
static uint8_t sent[PAGES][WIDTH];
static uint8_t syncedPages;
static bool initialized;

extern const uint8_t Front_8x6Tab[][6];

static bool transfer(uint8_t control, const uint8_t *data, unsigned count)
{
    return Board_i2cWrite(SH1106_ADDRESS, control, data, count);
}

static bool initOLED(void)
{
    /* Use the same display settings as the course OLED13_25b driver. */
    static const uint8_t commands[] = {
        0xAE, 0x02, 0x10, 0x40, 0x81, 0xCF, 0xA1, 0xC8,
        0xA8, 0x3F, 0xD3, 0x00, 0xD5, 0x80, 0xD9, 0xF1,
        0xDA, 0x12, 0xDB, 0x40, 0x20, 0x02, 0x8D, 0x14,
        0xA4, 0xA6, 0xAF
    };

    return transfer(0x00U, commands, sizeof(commands));
}

void Display_clear(void)
{
    memset(frame, 0, sizeof(frame));
}

static const uint8_t *textGlyph(unsigned char character)
{
    unsigned glyph = (character >= ' ' && character <= 'z') ? (unsigned)(character - ' ') : 0U;
    return Front_8x6Tab[glyph];
}

void Display_text(unsigned column, unsigned page, const char *text)
{
    for (; *text != '\0' && column + 6U <= WIDTH; column += 6U, ++text) {
        memcpy(&frame[page][column], textGlyph((unsigned char)*text), 6U);
    }
}

void Display_rect(unsigned x, unsigned y, unsigned width, unsigned height, bool on)
{
    for (unsigned row = y; row < y + height; ++row) {
        uint8_t mask = 1U << (row % 8U);
        for (unsigned col = x; col < x + width; ++col) {
            uint8_t *pixel = &frame[row / 8U][col];
            if (on) {
                *pixel |= mask;
            } else {
                *pixel &= (uint8_t)~mask;
            }
        }
    }
}

void Display_presentPage(unsigned page)
{
    if (!initialized) {
        initialized = initOLED();
        if (!initialized) {
            return;
        }
    }

    unsigned first = 0;
    unsigned end = WIDTH;
    if ((syncedPages & (1U << page)) != 0U) {
        while (first < end && frame[page][first] == sent[page][first]) {
            ++first;
        }
        while (end > first && frame[page][end - 1U] == sent[page][end - 1U]) {
            --end;
        }
    }
    if (first == end) {
        return;
    }

    unsigned column = first + SH1106_COLUMN_OFFSET;
    uint8_t commands[] = {0xB0U | page, 0x10U | (column >> 4U), column & 0x0FU};
    if (transfer(0x00U, commands, sizeof(commands)) &&
        transfer(0x40U, &frame[page][first], end - first)) {
        memcpy(&sent[page][first], &frame[page][first], end - first);
        syncedPages |= 1U << page;
    } else {
        /* The display may have accepted only part of this page. */
        syncedPages &= (uint8_t)~(1U << page);
    }
}
