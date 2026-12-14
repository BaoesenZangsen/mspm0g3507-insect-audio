#include "view.h"

#include "display.h"
#include "media.h"
#include "ui_assets.h"

#include <stdio.h>
#include <string.h>

/* Color palette (RGB565) */
#define COL_BG         0x0842U /* deep navy */
#define COL_HEADER     0x1107U /* dark slate blue */
#define COL_CARD       0x10A5U /* card background */
#define COL_CARD_SEL   0x120CU /* selected blue card */
#define COL_CARD_GRN   0x0A27U /* selected green card */
#define COL_CARD_AMB   0x2184U /* selected amber card */
#define COL_BORDER     0x39E9U /* subtle slate border */
#define COL_CYAN       0x3DFFU /* bright cyan accent */
#define COL_GREEN      0x3693U /* bright emerald */
#define COL_AMBER      0xFD60U /* warm gold/amber */
#define COL_ORANGE     0xFB40U /* high bar orange */
#define COL_RED        0xF9A6U /* peak bar red */
#define COL_TEXT       0xFFFFU /* white */
#define COL_MUTED      0xAD75U /* light slate gray */
#define COL_HINT_BG    0x0821U /* bottom hint bar */
#define COL_GRID       0x2968U /* spectrum grid */

/* 320x240 spectrum graph geometry */
#define GRAPH_X        16U
#define GRAPH_Y        204U
#define BAR_HEIGHT     74U
#define BAR_STRIDE     6U
#define BAR_WIDTH      4U
#define RECOG_HOLD_MS  2000U

typedef struct {
    const char *zhName;
    const char *enName;
    const char *orderLine;
    const char *freqLine;
    const char *shortFreq;
} InsectMeta;

static const InsectMeta g_meta[UI_IMG_COUNT] = {
    {"蚊子", "Mosquito", "双翅目 振翅发声", "375-680Hz 连续嗡鸣", "375-680Hz"},
    {"蟋蟀", "Cricket",  "直翅目 擦翅发声", "4.2-4.9kHz 脉冲鸣叫", "4.2-4.9kHz"},
    {"蝉",   "Cicada",   "半翅目 鼓膜共鸣", "5.0-8.0kHz 宽带蝉鸣", "5.0-8.0kHz"},
    {"螽斯", "Katydid",  "直翅目 高频擦翅", "8.4-9.3kHz 清脆脉冲", "8.4-9.3kHz"},
};

extern const uint8_t Front_8x6Tab[][6];

static uint8_t heights[SPECTRUM_BARS];
static uint8_t drawn[SPECTRUM_BARS];
static unsigned nextBar = SPECTRUM_BARS;
static unsigned oledPage = 8U;

static UiState renderedState;
static bool stateInitialized;
static uint8_t lastRecogLabels = UINT8_MAX;
static uint32_t lastInsectHitMs[UI_IMG_COUNT];
static uint16_t lastPeakHz = UINT16_MAX;
static uint16_t lastSpanHz = UINT16_MAX;
static uint16_t lastDcLevel = UINT16_MAX;
static uint16_t lastPtpLevel = UINT16_MAX;
static void (*audioPump)(void);

static void pumpAudio(void)
{
    if (audioPump != NULL) {
        audioPump();
    }
}

void View_setAudioPump(void (*pump)(void))
{
    audioPump = pump;
}

/* ---------- Low-level LCD drawing primitives ---------- */

static const uint8_t *asciiGlyph(unsigned char c)
{
    return Front_8x6Tab[c >= ' ' && c <= 'z' ? c - ' ' : 0U];
}

static void lcdDrawRectBorder(unsigned x, unsigned y, unsigned w, unsigned h,
    unsigned thickness, uint16_t color)
{
    Media_fill(x, y, w, thickness, color);
    Media_fill(x, y + h - thickness, w, thickness, color);
    Media_fill(x, y, thickness, h, color);
    Media_fill(x + w - thickness, y, thickness, h, color);
}

static void lcdDrawAscii8x16(unsigned x, unsigned y, unsigned char c,
    uint16_t fg, uint16_t bg)
{
    uint16_t tile[8U * 16U];
    const uint8_t *bits = asciiGlyph(c);
    for (unsigned row = 0U; row < 16U; ++row) {
        unsigned mask = 1U << (row >> 1U);
        tile[row * 8U] = bg;
        for (unsigned col = 0U; col < 6U; ++col) {
            tile[row * 8U + col + 1U] = (bits[col] & mask) != 0U ? fg : bg;
        }
        tile[row * 8U + 7U] = bg;
    }
    Media_pixels(x, y, 8U, 16U, tile);
}

static void lcdDrawAscii6x8(unsigned x, unsigned y, const char *text,
    uint16_t fg, uint16_t bg)
{
    uint16_t tile[6U * 8U];
    while (*text != '\0' && x + 6U <= LCD_WIDTH) {
        const uint8_t *bits = asciiGlyph((unsigned char)*text++);
        for (unsigned row = 0U; row < 8U; ++row) {
            unsigned mask = 1U << row;
            for (unsigned col = 0U; col < 6U; ++col) {
                tile[row * 6U + col] = (bits[col] & mask) != 0U ? fg : bg;
            }
        }
        Media_pixels(x, y, 6U, 8U, tile);
        x += 6U;
    }
}

static void lcdDrawZh16x16(unsigned x, unsigned y, uint16_t unicode,
    uint16_t fg, uint16_t bg)
{
    const uint16_t *rows = UiAssets_findZh(unicode);
    uint16_t tile[16U * 16U];
    if (rows == NULL) {
        for (unsigned i = 0U; i < 256U; ++i) {
            tile[i] = bg;
        }
        Media_pixels(x, y, 16U, 16U, tile);
        return;
    }
    for (unsigned r = 0U; r < 16U; ++r) {
        uint16_t bits = rows[r];
        for (unsigned c = 0U; c < 16U; ++c) {
            tile[r * 16U + c] = (bits & (0x8000U >> c)) != 0U ? fg : bg;
        }
    }
    Media_pixels(x, y, 16U, 16U, tile);
}

static unsigned lcdDrawUtf8(unsigned x, unsigned y, unsigned maxW,
    const char *text, uint16_t fg, uint16_t bg)
{
    unsigned startX = x;
    unsigned limitX = startX + maxW;
    if (limitX > LCD_WIDTH) {
        limitX = LCD_WIDTH;
    }
    const uint8_t *p = (const uint8_t *)text;
    while (*p != 0U) {
        if (*p < 0x80U) {
            if (x + 8U > limitX) {
                break;
            }
            lcdDrawAscii8x16(x, y, *p++, fg, bg);
            x += 8U;
        } else if ((*p & 0xF0U) == 0xE0U && p[1] != 0U && p[2] != 0U) {
            uint16_t code = (uint16_t)(((uint16_t)(p[0] & 0x0FU) << 12U) |
                ((uint16_t)(p[1] & 0x3FU) << 6U) | (uint16_t)(p[2] & 0x3FU));
            p += 3;
            if (x + 16U > limitX) {
                break;
            }
            lcdDrawZh16x16(x, y, code, fg, bg);
            x += 16U;
        } else {
            ++p;
        }
    }
    if (x < limitX) {
        Media_fill(x, y, limitX - x, 16U, bg);
    }
    return x - startX;
}

static void lcdDrawInsectImage(unsigned x, unsigned y, unsigned index)
{
    if (index >= UI_IMG_COUNT) {
        return;
    }
    const UiImage *img = &g_uiImages[index];
    uint16_t rowBuf[UI_IMG_WIDTH];
    unsigned col = 0U;
    unsigned row = 0U;

    for (unsigned i = 0U; i < img->rleLen && row < UI_IMG_HEIGHT; ++i) {
        uint8_t b = img->rle[i];
        unsigned cnt = (unsigned)(b >> 4U) + 1U;
        uint16_t color = img->palette[b & 0x0FU];
        while (cnt-- > 0U && row < UI_IMG_HEIGHT) {
            rowBuf[col++] = color;
            if (col == UI_IMG_WIDTH) {
                Media_pixels(x, y + row, UI_IMG_WIDTH, 1U, rowBuf);
                col = 0U;
                ++row;
                if ((row & 7U) == 0U) {
                    pumpAudio();
                }
            }
        }
    }
}

static void lcdDrawInsectThumb44x32(unsigned x, unsigned y, unsigned index)
{
    if (index >= UI_IMG_COUNT) {
        return;
    }
    const UiImage *img = &g_uiImages[index];
    uint16_t rowBuf[UI_IMG_WIDTH / 2U];
    unsigned col = 0U;
    unsigned row = 0U;

    for (unsigned i = 0U; i < img->rleLen && row < UI_IMG_HEIGHT; ++i) {
        uint8_t b = img->rle[i];
        unsigned cnt = (unsigned)(b >> 4U) + 1U;
        uint16_t color = img->palette[b & 0x0FU];
        while (cnt-- > 0U && row < UI_IMG_HEIGHT) {
            if ((row & 1U) == 0U && (col & 1U) == 0U) {
                rowBuf[col >> 1U] = color;
            }
            if (++col == UI_IMG_WIDTH) {
                if ((row & 1U) == 0U) {
                    Media_pixels(x, y + (row >> 1U), UI_IMG_WIDTH / 2U, 1U, rowBuf);
                    if (((row >> 1U) & 7U) == 7U) {
                        pumpAudio();
                    }
                }
                col = 0U;
                ++row;
            }
        }
    }
}

/* ---------- Static page layouts (320x240) ---------- */

static void drawBottomHint(const char *hint)
{
    Media_fill(0U, 222U, LCD_WIDTH, 18U, COL_HINT_BG);
    Media_fill(0U, 221U, LCD_WIDTH, 1U, COL_BORDER);
    lcdDrawUtf8(8U, 223U, 304U, hint, COL_MUTED, COL_HINT_BG);
}

static void drawHomeCard(unsigned idx, bool selected)
{
    unsigned y = 38U + idx * 60U;
    uint16_t accent = (idx == 0U) ? COL_CYAN : ((idx == 1U) ? COL_GREEN : COL_AMBER);
    uint16_t selFill = (idx == 0U) ? COL_CARD_SEL : ((idx == 1U) ? COL_CARD_GRN : COL_CARD_AMB);
    uint16_t fill = selected ? selFill : COL_CARD;
    uint16_t border = selected ? accent : COL_BORDER;

    Media_fill(18U, y, 284U, 54U, fill);
    lcdDrawRectBorder(18U, y, 284U, 54U, selected ? 2U : 1U, border);
    Media_fill(18U, y, 6U, 54U, selected ? accent : COL_BORDER);

    if (idx == 0U) {
        lcdDrawUtf8(34U, y + 7U,  256U, "1. 音响输出", selected ? accent : COL_TEXT, fill);
        lcdDrawUtf8(34U, y + 30U, 256U, "选择虫类 发声与信息图鉴", COL_MUTED, fill);
    } else if (idx == 1U) {
        lcdDrawUtf8(34U, y + 7U,  256U, "2. 麦克风识别", selected ? accent : COL_TEXT, fill);
        lcdDrawUtf8(34U, y + 30U, 256U, "实时频谱分析 虫鸣自动识别", COL_MUTED, fill);
    } else {
        lcdDrawUtf8(34U, y + 7U,  256U, "3. 输出自识别", selected ? accent : COL_TEXT, fill);
        lcdDrawUtf8(34U, y + 30U, 256U, "音箱播放 同步麦克风识别", COL_MUTED, fill);
    }
}

static bool isGraphPage(UiPage page)
{
    return page == UI_PAGE_INSECT_DETAIL ||
        page == UI_PAGE_MIC_RECOG ||
        page == UI_PAGE_SELF_RECOG;
}

static void drawHomePage(uint8_t cursor)
{
    nextBar = SPECTRUM_BARS;
    memset(drawn, 0, sizeof(drawn));
    Media_fill(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COL_BG);
    Media_fill(0U, 0U, LCD_WIDTH, 30U, COL_HEADER);
    Media_fill(0U, 30U, LCD_WIDTH, 2U, COL_CYAN);
    lcdDrawUtf8(72U, 7U, 184U, "昆虫鸣声合成与识别系统", COL_TEXT, COL_HEADER);

    drawHomeCard(0U, cursor == 0U);
    drawHomeCard(1U, cursor == 1U);
    drawHomeCard(2U, cursor == 2U);
    drawBottomHint("摇杆:上下选择     S5:确认");
}

static void drawSynthMenuItem(unsigned idx, bool selected)
{
    if (idx < UI_IMG_COUNT) {
        unsigned col = idx & 1U;
        unsigned row = idx >> 1U;
        unsigned x = 12U + col * 154U;
        unsigned y = 40U + row * 74U;
        uint16_t fill = selected ? COL_CARD_SEL : COL_CARD;
        uint16_t border = selected ? COL_CYAN : COL_BORDER;

        Media_fill(x, y, 142U, 66U, fill);
        lcdDrawRectBorder(x, y, 142U, 66U, selected ? 2U : 1U, border);

        char title[24];
        (void)snprintf(title, sizeof(title), "%u. %s", idx + 1U, g_meta[idx].zhName);
        lcdDrawUtf8(x + 10U, y + 8U, 124U, title, selected ? COL_AMBER : COL_TEXT, fill);
        lcdDrawUtf8(x + 10U, y + 28U, 124U, g_meta[idx].enName, selected ? COL_CYAN : COL_MUTED, fill);
        lcdDrawAscii6x8(x + 10U, y + 50U, g_meta[idx].shortFreq, COL_MUTED, fill);
    } else {
        uint16_t fill = selected ? COL_CARD_GRN : COL_CARD;
        uint16_t border = selected ? COL_GREEN : COL_BORDER;
        Media_fill(12U, 190U, 296U, 24U, fill);
        lcdDrawRectBorder(12U, 190U, 296U, 24U, selected ? 2U : 1U, border);
        lcdDrawUtf8(104U, 194U, 112U, "< 返回主界面", selected ? COL_GREEN : COL_TEXT, fill);
    }
}

static void drawSynthMenuPage(uint8_t cursor)
{
    nextBar = SPECTRUM_BARS;
    memset(drawn, 0, sizeof(drawn));
    Media_fill(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COL_BG);
    Media_fill(0U, 0U, LCD_WIDTH, 30U, COL_HEADER);
    Media_fill(0U, 30U, LCD_WIDTH, 2U, COL_CYAN);
    lcdDrawUtf8(12U, 7U, 296U, "音响输出 - 选择虫类", COL_TEXT, COL_HEADER);

    for (unsigned i = 0U; i < 5U; ++i) {
        drawSynthMenuItem(i, cursor == i);
    }
    drawBottomHint("摇杆:上下左右     S5:确认");
}

static void drawSpectrumFrame(const char *label, const char *rightTag)
{
    Media_fill(0U, 108U, LCD_WIDTH, 113U, COL_BG);
    Media_fill(8U, 108U, 304U, 1U, COL_BORDER);
    lcdDrawUtf8(12U, 111U, 120U, label, COL_CYAN, COL_BG);
    lcdDrawUtf8(180U, 111U, 132U, rightTag, COL_MUTED, COL_BG);

    /* Subtle horizontal guide lines */
    Media_fill(GRAPH_X, GRAPH_Y - 50U, BAR_STRIDE * SPECTRUM_BARS, 1U, COL_GRID);
    Media_fill(GRAPH_X, GRAPH_Y - 25U, BAR_STRIDE * SPECTRUM_BARS, 1U, COL_GRID);
    Media_fill(GRAPH_X, GRAPH_Y, BAR_STRIDE * SPECTRUM_BARS, 1U, COL_MUTED);

    /* Frequency axis labels */
    lcdDrawAscii6x8(16U,  209U, "0k",  COL_MUTED, COL_BG);
    lcdDrawAscii6x8(84U,  209U, "3k",  COL_MUTED, COL_BG);
    lcdDrawAscii6x8(154U, 209U, "6k",  COL_MUTED, COL_BG);
    lcdDrawAscii6x8(224U, 209U, "9k",  COL_MUTED, COL_BG);
    lcdDrawAscii6x8(284U, 209U, "12k", COL_MUTED, COL_BG);

    memset(drawn, 0, sizeof(drawn));
    memset(heights, 0, sizeof(heights));
    nextBar = SPECTRUM_BARS;
}

static void drawInsectDetailPage(uint8_t insectIdx)
{
    if (insectIdx >= UI_IMG_COUNT) {
        insectIdx = 0U;
    }
    const InsectMeta *m = &g_meta[insectIdx];

    Media_fill(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COL_BG);
    Media_fill(0U, 0U, LCD_WIDTH, 26U, COL_HEADER);
    Media_fill(0U, 26U, LCD_WIDTH, 2U, COL_CYAN);

    char hdr[32];
    (void)snprintf(hdr, sizeof(hdr), "音响输出 [%u/4]", (unsigned)(insectIdx + 1U));
    lcdDrawUtf8(8U, 5U, 152U, hdr, COL_TEXT, COL_HEADER);

    /* Upper info card */
    Media_fill(6U, 31U, 308U, 74U, COL_CARD);
    lcdDrawRectBorder(6U, 31U, 308U, 74U, 1U, COL_BORDER);

    /* Left 88x64 clean insect photo */
    lcdDrawRectBorder(10U, 35U, UI_IMG_WIDTH + 2U, UI_IMG_HEIGHT + 2U, 1U, COL_CYAN);
    lcdDrawInsectImage(11U, 36U, insectIdx);

    /* Right Chinese + English name & brief info */
    char nameLine[40];
    (void)snprintf(nameLine, sizeof(nameLine), "%s %s", m->zhName, m->enName);
    lcdDrawUtf8(108U, 37U, 200U, nameLine, COL_AMBER, COL_CARD);
    lcdDrawUtf8(108U, 59U, 200U, m->orderLine, COL_TEXT, COL_CARD);
    lcdDrawUtf8(108U, 81U, 200U, m->freqLine, COL_CYAN, COL_CARD);

    drawSpectrumFrame("输出频谱", "带宽 ----Hz");
    drawBottomHint("摇杆:切换虫类     S5:返回");

    lastPeakHz = UINT16_MAX;
    lastSpanHz = UINT16_MAX;
}

static void drawMicRecogResultCard(uint8_t labels, bool isSelfRecog)
{
    pumpAudio();
    Media_fill(6U, 31U, 308U, 74U, COL_CARD);
    pumpAudio();
    if (labels == 0U) {
        lcdDrawRectBorder(6U, 31U, 308U, 74U, 1U, COL_BORDER);
        lcdDrawUtf8(16U, 38U, 288U, "当前状态: 未识别", COL_MUTED, COL_CARD);
        pumpAudio();
        lcdDrawUtf8(16U, 60U, 288U,
            isSelfRecog ? "正在监听音箱声音..." : "正在监听环境声音...", COL_TEXT, COL_CARD);
        pumpAudio();
        lcdDrawUtf8(16U, 82U, 288U, "主峰 ----Hz 带宽 ----Hz", COL_AMBER, COL_CARD);
        pumpAudio();
        return;
    }

    lcdDrawRectBorder(6U, 31U, 308U, 74U, 2U, COL_GREEN);

    unsigned found[UI_IMG_COUNT];
    unsigned count = 0U;
    for (unsigned i = 0U; i < UI_IMG_COUNT && i < g_profileCount; ++i) {
        if ((labels & (1U << i)) != 0U) {
            found[count++] = i;
        }
    }
    if (count == 0U) {
        return;
    }

    if (count == 1U) {
        unsigned primary = found[0];
        const InsectMeta *m = &g_meta[primary];
        lcdDrawRectBorder(10U, 35U, UI_IMG_WIDTH + 2U, UI_IMG_HEIGHT + 2U, 1U, COL_GREEN);
        lcdDrawInsectImage(11U, 36U, primary);
        pumpAudio();

        char nameLine[44];
        (void)snprintf(nameLine, sizeof(nameLine), "识别:%s %s", m->zhName, m->enName);
        lcdDrawUtf8(108U, 37U, 200U, nameLine, COL_GREEN, COL_CARD);
        pumpAudio();
        lcdDrawUtf8(108U, 59U, 200U, m->orderLine, COL_TEXT, COL_CARD);
        pumpAudio();
        lcdDrawUtf8(108U, 81U, 200U, m->freqLine, COL_AMBER, COL_CARD);
        pumpAudio();
    } else if (count == 2U) {
        /* Side-by-side dual-insect card: both thumbnails, CN/EN names, orders, freqs */
        Media_fill(160U, 34U, 1U, 68U, COL_BORDER);
        for (unsigned slot = 0U; slot < 2U; ++slot) {
            unsigned sx = (slot == 0U) ? 11U : 164U;
            const InsectMeta *m = &g_meta[found[slot]];
            lcdDrawRectBorder(sx, 35U, UI_IMG_WIDTH / 2U + 2U, UI_IMG_HEIGHT / 2U + 2U, 1U, COL_GREEN);
            lcdDrawInsectThumb44x32(sx + 1U, 36U, found[slot]);
            pumpAudio();

            char title[24];
            (void)snprintf(title, sizeof(title), "%u.%s", slot + 1U, m->zhName);
            lcdDrawUtf8(sx + 49U, 36U, 96U, title, COL_GREEN, COL_CARD);
            pumpAudio();
            lcdDrawAscii6x8(sx + 49U, 56U, m->enName, COL_TEXT, COL_CARD);
            lcdDrawUtf8(sx, 72U, 144U, m->orderLine, COL_TEXT, COL_CARD);
            pumpAudio();
            lcdDrawAscii6x8(sx, 91U, m->shortFreq, COL_AMBER, COL_CARD);
        }
        pumpAudio();
    } else {
        char zhLine[48] = "同鸣:";
        char enLine[48] = "";
        char frLine[48] = "";
        for (unsigned k = 0U; k < count; ++k) {
            const InsectMeta *m = &g_meta[found[k]];
            size_t len = strlen(zhLine);
            (void)snprintf(zhLine + len, sizeof(zhLine) - len, " %s", m->zhName);
            len = strlen(enLine);
            (void)snprintf(enLine + len, sizeof(enLine) - len, "%s%s", k == 0U ? "" : " ", m->enName);
            len = strlen(frLine);
            (void)snprintf(frLine + len, sizeof(frLine) - len, "%s%s", k == 0U ? "" : "/", m->shortFreq);
        }
        lcdDrawUtf8(14U, 37U, 292U, zhLine, COL_GREEN, COL_CARD);
        pumpAudio();
        lcdDrawUtf8(14U, 59U, 292U, enLine, COL_TEXT, COL_CARD);
        pumpAudio();
        lcdDrawAscii6x8(14U, 84U, frLine, COL_AMBER, COL_CARD);
        pumpAudio();
    }
}

static void drawMicRecogPage(void)
{
    Media_fill(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COL_BG);
    Media_fill(0U, 0U, LCD_WIDTH, 26U, COL_HEADER);
    Media_fill(0U, 26U, LCD_WIDTH, 2U, COL_GREEN);

    lcdDrawUtf8(8U, 5U, 128U, "麦克风识别", COL_GREEN, COL_HEADER);
    const char *codecTag = (g_stats.codecStatus == BOARD_CODEC_BYPASS_SET)
        ? "音频板就绪" : "直接采样";
    lcdDrawUtf8(216U, 5U, 96U, codecTag, COL_MUTED, COL_HEADER);

    drawMicRecogResultCard(0U, false);
    drawSpectrumFrame("实时频谱", "主峰 ----Hz");
    drawBottomHint("摇杆左右:重测     S5:返回");

    lastRecogLabels = 0U;
    memset(lastInsectHitMs, 0, sizeof(lastInsectHitMs));
    lastPeakHz = UINT16_MAX;
    lastSpanHz = UINT16_MAX;
}

static void drawSelfRecogPage(uint8_t presetIdx)
{
    static const char *const playNames[5] = {"蚊子", "蟋蟀", "蝉", "螽斯", "蚊+蟀"};
    if (presetIdx >= 5U) {
        presetIdx = 0U;
    }

    Media_fill(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COL_BG);
    Media_fill(0U, 0U, LCD_WIDTH, 26U, COL_HEADER);
    Media_fill(0U, 26U, LCD_WIDTH, 2U, COL_AMBER);

    char hdr[36];
    (void)snprintf(hdr, sizeof(hdr), "播:%s[%u/5]", playNames[presetIdx], (unsigned)(presetIdx + 1U));
    lcdDrawUtf8(8U, 5U, 196U, hdr, COL_AMBER, COL_HEADER);
    const char *codecTag = (g_stats.codecStatus == BOARD_CODEC_BYPASS_SET)
        ? "音频板就绪" : "直接采样";
    lcdDrawUtf8(216U, 5U, 96U, codecTag, COL_MUTED, COL_HEADER);

    drawMicRecogResultCard(0U, true);
    drawSpectrumFrame("自识别频谱", "主峰 ----Hz");
    drawBottomHint("摇杆:切发声虫类   S5:返回");

    lastRecogLabels = 0U;
    memset(lastInsectHitMs, 0, sizeof(lastInsectHitMs));
    lastPeakHz = UINT16_MAX;
    lastSpanHz = UINT16_MAX;
}

/* ---------- Public API & OLED sync ---------- */

void View_init(void)
{
    if (USE_LCD) {
        Media_fill(0U, 0U, LCD_WIDTH, LCD_HEIGHT, COL_BG);
    }
    if (USE_OLED) {
        Display_clear();
        Display_text(0U, 0U, "Insect Audio");
        Display_text(0U, 2U, "ILI9341 320x240");
        for (unsigned page = 0U; page < 8U; ++page) {
            Display_presentPage(page);
        }
    }
    stateInitialized = false;
}

static unsigned barHeight(unsigned value, unsigned max, unsigned height)
{
    return (value * height + max / 2U) / max;
}

static uint16_t barColor(unsigned height)
{
    if (height >= (BAR_HEIGHT * 3U) / 4U) {
        return COL_RED;
    }
    if (height >= BAR_HEIGHT / 2U) {
        return COL_AMBER;
    }
    return COL_CYAN;
}

static void queueOled(const UiState *state, const InsectFrame *frame, unsigned max)
{
    char line[22];
    Display_clear();
    if (state->page == UI_PAGE_HOME) {
        Display_text(0U, 0U, "Mode Select");
        Display_text(0U, 2U, state->homeCursor == 0U ? "> 1. Speaker Out" : "  1. Speaker Out");
        Display_text(0U, 3U, state->homeCursor == 1U ? "> 2. Mic Recog" : "  2. Mic Recog");
        Display_text(0U, 4U, state->homeCursor == 2U ? "> 3. Self Recog" : "  3. Self Recog");
        Display_text(0U, 7U, "Joy:Move    S5:OK");
    } else if (state->page == UI_PAGE_SYNTH_MENU) {
        Display_text(0U, 0U, "Select Insect");
        for (unsigned i = 0U; i < UI_IMG_COUNT; ++i) {
            (void)snprintf(line, sizeof(line), "%c %u.%s",
                state->synthCursor == i ? '>' : ' ', i + 1U, g_meta[i].enName);
            Display_text(0U, i + 2U, line);
        }
        Display_text(0U, 6U, state->synthCursor == 4U ? "> Back Home" : "  Back Home");
    } else {
        if (state->page == UI_PAGE_INSECT_DETAIL) {
            (void)snprintf(line, sizeof(line), "OUT %s", g_meta[state->activeInsect].enName);
        } else if (state->page == UI_PAGE_SELF_RECOG) {
            (void)snprintf(line, sizeof(line), "LOOP %s", Insect_presetName(state->activeInsect));
        } else {
            (void)snprintf(line, sizeof(line), "MIC %s",
                g_stats.codecStatus == BOARD_CODEC_BYPASS_SET ? "DY-OK" : "ADC");
        }
        Display_text(0U, 0U, line);

        if (frame->peakHz != 0U) {
            (void)snprintf(line, sizeof(line), "PK %4u BW %4uHz", frame->peakHz, frame->spanHz);
        } else {
            (void)snprintf(line, sizeof(line), "PK ---- BW ----");
        }
        Display_text(0U, 1U, line);
        for (unsigned bar = 0U; bar < SPECTRUM_BARS; ++bar) {
            unsigned h = barHeight(frame->bars[bar], max, 27U);
            Display_rect(bar * 128U / SPECTRUM_BARS, 44U - h, 2U, h, true);
        }
        Display_rect(0U, 44U, 128U, 1U, true);
        Display_text(0U, 6U, "0k    4k     8k   12k");
        if (state->page == UI_PAGE_INSECT_DETAIL) {
            Display_text(0U, 7U, g_meta[state->activeInsect].shortFreq);
        } else {
            line[0] = '\0';
            for (unsigned i = 0U; i < g_profileCount; ++i) {
                if ((frame->labels & (1U << i)) != 0U) {
                    size_t off = strlen(line);
                    (void)snprintf(line + off, sizeof(line) - off, "%s%s",
                        off == 0U ? "" : " ", g_profiles[i].shortName);
                }
            }
            Display_text(0U, 7U, line[0] != '\0' ? line : "Unrecognized");
        }
    }
    oledPage = 0U;
}

void View_queue(const UiState *state, const InsectFrame *frame)
{
    unsigned max = (state->page == UI_PAGE_INSECT_DETAIL) ? 160U : 48U;
    for (unsigned i = 0U; i < SPECTRUM_BARS; ++i) {
        if (frame->bars[i] > max) {
            max = frame->bars[i];
        }
    }
    if (USE_OLED) {
        queueOled(state, frame, max);
    }
    if (!USE_LCD) {
        return;
    }

    bool fullRedraw = !stateInitialized || state->page != renderedState.page ||
        ((state->page == UI_PAGE_INSECT_DETAIL || state->page == UI_PAGE_SELF_RECOG) &&
         state->activeInsect != renderedState.activeInsect);

    if (fullRedraw) {
        switch (state->page) {
            case UI_PAGE_HOME:
                drawHomePage(state->homeCursor);
                break;
            case UI_PAGE_SYNTH_MENU:
                drawSynthMenuPage(state->synthCursor);
                break;
            case UI_PAGE_INSECT_DETAIL:
                drawInsectDetailPage(state->activeInsect);
                break;
            case UI_PAGE_MIC_RECOG:
                drawMicRecogPage();
                break;
            case UI_PAGE_SELF_RECOG:
                drawSelfRecogPage(state->activeInsect);
                break;
        }
        renderedState = *state;
        stateInitialized = true;
    } else if (state->page == UI_PAGE_HOME && state->homeCursor != renderedState.homeCursor) {
        drawHomeCard(renderedState.homeCursor, false);
        drawHomeCard(state->homeCursor, true);
        renderedState.homeCursor = state->homeCursor;
    } else if (state->page == UI_PAGE_SYNTH_MENU && state->synthCursor != renderedState.synthCursor) {
        drawSynthMenuItem(renderedState.synthCursor, false);
        drawSynthMenuItem(state->synthCursor, true);
        renderedState.synthCursor = state->synthCursor;
    }

    if (state->page == UI_PAGE_INSECT_DETAIL) {
        if (frame->peakHz != lastPeakHz) {
            char buf[24];
            if (frame->peakHz != 0U) {
                (void)snprintf(buf, sizeof(buf), "主峰 %4uHz", frame->peakHz);
            } else {
                (void)snprintf(buf, sizeof(buf), "主峰 ----Hz");
            }
            lcdDrawUtf8(184U, 5U, 128U, buf, COL_AMBER, COL_HEADER);
            lastPeakHz = frame->peakHz;
        }
        if (frame->spanHz != lastSpanHz) {
            char buf[24];
            if (frame->spanHz != 0U) {
                (void)snprintf(buf, sizeof(buf), "带宽 %4uHz", frame->spanHz);
            } else {
                (void)snprintf(buf, sizeof(buf), "带宽 ----Hz");
            }
            lcdDrawUtf8(180U, 111U, 132U, buf, COL_MUTED, COL_BG);
            lastSpanHz = frame->spanHz;
        }
        for (unsigned i = 0U; i < SPECTRUM_BARS; ++i) {
            heights[i] = (uint8_t)barHeight(frame->bars[i], max, BAR_HEIGHT);
        }
        nextBar = 0U;
    } else if (state->page == UI_PAGE_MIC_RECOG || state->page == UI_PAGE_SELF_RECOG) {
        bool isSelf = (state->page == UI_PAGE_SELF_RECOG);
        uint32_t now = Board_millis();
        uint8_t targetLabels = 0U;
        for (unsigned i = 0U; i < UI_IMG_COUNT && i < g_profileCount; ++i) {
            uint8_t bit = (uint8_t)(1U << i);
            if ((frame->labels & bit) != 0U) {
                lastInsectHitMs[i] = now;
                targetLabels |= bit;
            } else if ((lastRecogLabels & bit) != 0U &&
                       now - lastInsectHitMs[i] < RECOG_HOLD_MS) {
                targetLabels |= bit;
            }
        }
        if (targetLabels != lastRecogLabels) {
            drawMicRecogResultCard(targetLabels, isSelf);
            lastRecogLabels = targetLabels;
            lastPeakHz = UINT16_MAX;
            lastSpanHz = UINT16_MAX;
            lastDcLevel = UINT16_MAX;
            lastPtpLevel = UINT16_MAX;
        }
        if (frame->peakHz != lastPeakHz || frame->spanHz != lastSpanHz ||
            (lastRecogLabels == 0U && (frame->dcLevel != lastDcLevel || frame->ptpLevel != lastPtpLevel))) {
            char buf[36];
            if (frame->peakHz != 0U) {
                (void)snprintf(buf, sizeof(buf), "主峰 %4uHz", frame->peakHz);
            } else {
                (void)snprintf(buf, sizeof(buf), "主峰 ----Hz");
            }
            lcdDrawUtf8(180U, 111U, 132U, buf, COL_AMBER, COL_BG);
            pumpAudio();
            if (lastRecogLabels == 0U) {
                if (frame->peakHz != 0U) {
                    (void)snprintf(buf, sizeof(buf), "DC:%4u PP:%4u BW:%4u",
                        frame->dcLevel, frame->ptpLevel, frame->spanHz);
                } else {
                    (void)snprintf(buf, sizeof(buf), "DC:%4u PP:%4u (A0)",
                        frame->dcLevel, frame->ptpLevel);
                }
                lcdDrawUtf8(16U, 82U, 288U, buf, COL_AMBER, COL_CARD);
                pumpAudio();
            }
            lastPeakHz = frame->peakHz;
            lastSpanHz = frame->spanHz;
            lastDcLevel = frame->dcLevel;
            lastPtpLevel = frame->ptpLevel;
        }
        for (unsigned i = 0U; i < SPECTRUM_BARS; ++i) {
            heights[i] = (uint8_t)barHeight(frame->bars[i], max, BAR_HEIGHT);
        }
        nextBar = 0U;
    }
}

static void drawGraphSlice(void)
{
    unsigned end = nextBar + 4U;
    if (end > SPECTRUM_BARS) {
        end = SPECTRUM_BARS;
    }
    while (nextBar < end) {
        unsigned h = heights[nextBar];
        unsigned prev = drawn[nextBar];
        unsigned x = GRAPH_X + nextBar * BAR_STRIDE;
        if (h > prev) {
            Media_fill(x, GRAPH_Y - h, BAR_WIDTH, h - prev, barColor(h));
        } else if (prev > h) {
            Media_fill(x, GRAPH_Y - prev, BAR_WIDTH, prev - h, COL_BG);
            /* Restore faint guide lines if erased */
            if (prev >= 25U && h < 25U) {
                Media_fill(x, GRAPH_Y - 25U, BAR_WIDTH, 1U, COL_GRID);
            }
            if (prev >= 50U && h < 50U) {
                Media_fill(x, GRAPH_Y - 50U, BAR_WIDTH, 1U, COL_GRID);
            }
        }
        drawn[nextBar++] = (uint8_t)h;
    }
    if (nextBar == SPECTRUM_BARS) {
        ++g_stats.displayFrames;
    }
}

void View_service(void)
{
    if (USE_OLED && oledPage < 8U) {
        Display_presentPage(oledPage++);
        if (!USE_LCD && oledPage == 8U) {
            ++g_stats.displayFrames;
        }
    }
    if (USE_LCD && isGraphPage(renderedState.page) && nextBar < SPECTRUM_BARS) {
        drawGraphSlice();
    }
}
