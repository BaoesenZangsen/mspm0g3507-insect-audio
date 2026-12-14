#include "media.h"

#include <stddef.h>
#include <string.h>
#include <ti/driverlib/driverlib.h>
#include <ti/driverlib/m0p/dl_core.h>

#define FLASH_CS DL_GPIO_PIN_6
#define FONT_CS  DL_GPIO_PIN_0  /* DY-IoT-LPB onboard GB2312 font chip CS, kept HIGH */
#define LCD_CS   DL_GPIO_PIN_17
#define LCD_DC   DL_GPIO_PIN_15
#define LCD_RST  DL_GPIO_PIN_16
#define FLASH_BYTES (16UL * 1024UL * 1024UL)
#define HEADER_BYTES 256U
#define ASSET_ENTRIES 8U
#define ENTRY_BYTES 16U
#define PCM_SLICE_MAX 128U
#define LCD_MADCTL 0x28U /* MV | BGR, 320x240 landscape on DY-IoT-LPB ILI9341 */

typedef struct {
    uint8_t id;
    MediaAsset data;
} AssetEntry;

static AssetEntry directory[ASSET_ENTRIES];
static unsigned entryCount;
static bool hasFlash;

static void pinOutput(uint32_t pincm, uint32_t pin)
{
    DL_GPIO_initDigitalOutput(pincm);
    DL_GPIO_setPins(GPIOB, pin);
    DL_GPIO_enableOutput(GPIOB, pin);
}

static void spiInit(bool enableLcd)
{
    DL_SPI_reset(SPI1);
    DL_SPI_enablePower(SPI1);
    delay_cycles(16U);
    pinOutput(IOMUX_PINCM23, FLASH_CS);
    pinOutput(IOMUX_PINCM12, FONT_CS);
    if (enableLcd) {
        pinOutput(IOMUX_PINCM43, LCD_CS);
        pinOutput(IOMUX_PINCM32, LCD_DC);
        pinOutput(IOMUX_PINCM33, LCD_RST);
    }
    DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM26, IOMUX_PINCM26_PF_SPI1_SCLK);
    DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM25, IOMUX_PINCM25_PF_SPI1_PICO);
    DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM24, IOMUX_PINCM24_PF_SPI1_POCI,
        DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP,
        DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);

    const DL_SPI_ClockConfig clock = {DL_SPI_CLOCK_BUSCLK, DL_SPI_CLOCK_DIVIDE_RATIO_1};
    const DL_SPI_Config config = {
        .mode = DL_SPI_MODE_CONTROLLER,
        .frameFormat = DL_SPI_FRAME_FORMAT_MOTO3_POL0_PHA0,
        .parity = DL_SPI_PARITY_NONE,
        .dataSize = DL_SPI_DATA_SIZE_8,
        .bitOrder = DL_SPI_BIT_ORDER_MSB_FIRST,
        .chipSelectPin = DL_SPI_CHIP_SELECT_0
    };
    DL_SPI_setClockConfig(SPI1, &clock);
    DL_SPI_init(SPI1, &config);
    DL_SPI_setBitRateSerialClockDivider(SPI1, 1U); /* BUSCLK / 4 */
    DL_SPI_enable(SPI1);
}

static uint8_t exchange(uint8_t value)
{
    DL_SPI_transmitData8(SPI1, value);
    while (DL_SPI_isRXFIFOEmpty(SPI1)) {
    }
    return DL_SPI_receiveData8(SPI1);
}

static void drainRx(void)
{
    while (!DL_SPI_isRXFIFOEmpty(SPI1)) {
        (void)DL_SPI_receiveData8(SPI1);
    }
}

static void send(uint8_t value)
{
    while (DL_SPI_isTXFIFOFull(SPI1)) {
        drainRx();
    }
    DL_SPI_transmitData8(SPI1, value);
}

static void finish(void)
{
    while (DL_SPI_isBusy(SPI1)) {
        drainRx();
    }
    drainRx();
    DL_SPI_clearInterruptStatus(SPI1, DL_SPI_INTERRUPT_RX_OVERFLOW);
}

static void flashRead(uint32_t address, uint8_t *dst, unsigned count)
{
    DL_GPIO_clearPins(GPIOB, FLASH_CS);
    (void)exchange(0x03U);
    (void)exchange((uint8_t)(address >> 16U));
    (void)exchange((uint8_t)(address >> 8U));
    (void)exchange((uint8_t)address);
    for (unsigned i = 0; i < count; ++i) {
        dst[i] = exchange(0xFFU);
    }
    finish();
    DL_GPIO_setPins(GPIOB, FLASH_CS);
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8U) |
        ((uint32_t)p[2] << 16U) | ((uint32_t)p[3] << 24U);
}

static bool validRange(uint32_t start, uint32_t bytes)
{
    return start >= HEADER_BYTES && start < FLASH_BYTES && bytes <= FLASH_BYTES - start;
}

static void readDirectory(void)
{
    DL_GPIO_clearPins(GPIOB, FLASH_CS);
    (void)exchange(0x9FU);
    uint8_t manufacturer = exchange(0xFFU);
    (void)exchange(0xFFU);
    uint8_t capacity = exchange(0xFFU);
    finish();
    DL_GPIO_setPins(GPIOB, FLASH_CS);
    hasFlash = manufacturer == 0xEFU && capacity == 0x18U;
    if (!hasFlash) {
        return;
    }

    uint8_t header[HEADER_BYTES];
    flashRead(0U, header, sizeof(header));
    if (memcmp(header, "INS1", 4U) != 0 || header[4] == 0U ||
        header[4] > ASSET_ENTRIES || header[5] != 1U) {
        return;
    }
    for (unsigned i = 0; i < header[4]; ++i) {
        const uint8_t *p = &header[8U + i * ENTRY_BYTES];
        uint32_t pcmAddr = le32(p + 4);
        uint32_t pcmSamples = le32(p + 8);
        uint32_t imageAddr = le32(p + 12);
        if (p[0] == 0U || Media_find(p[0]) != NULL) {
            continue;
        }
        MediaAsset asset = {0U, 0U, 0U};
        if (pcmSamples != 0U && pcmSamples <= FLASH_BYTES / 2U &&
            validRange(pcmAddr, 2U * pcmSamples)) {
            asset.pcmAddr = pcmAddr;
            asset.pcmSamples = pcmSamples;
        }
        if (validRange(imageAddr, 2U * ASSET_WIDTH * ASSET_HEIGHT)) {
            asset.imageAddr = imageAddr;
        }
        if (asset.pcmSamples != 0U || asset.imageAddr != 0U) {
            directory[entryCount++] = (AssetEntry){p[0], asset};
        }
    }
}

static void lcdCommand(uint8_t command, const uint8_t *params, unsigned count)
{
    DL_GPIO_clearPins(GPIOB, LCD_CS | LCD_DC);
    send(command);
    finish();
    DL_GPIO_setPins(GPIOB, LCD_DC);
    for (unsigned i = 0; i < count; ++i) {
        send(params[i]);
    }
    finish();
    DL_GPIO_setPins(GPIOB, LCD_CS);
}

static void lcdDelay(unsigned duration)
{
    uint32_t start = Board_millis();
    while (Board_millis() - start < duration) {
        __WFI();
    }
}

void Media_init(bool enableLcd)
{
    spiInit(enableLcd);
    readDirectory();
    if (!enableLcd) {
        return;
    }
    DL_GPIO_setPins(GPIOB, LCD_RST);
    lcdDelay(10U);
    DL_GPIO_clearPins(GPIOB, LCD_RST);
    lcdDelay(25U);
    DL_GPIO_setPins(GPIOB, LCD_RST);
    lcdDelay(120U);
    lcdCommand(0x01U, NULL, 0U);
    lcdDelay(120U);

    /* Verified ILI9341 init sequence for DY-IoT-LPB V1.0 (320x240) */
    static const uint8_t dCB[] = {0x39U, 0x2CU, 0x00U, 0x34U, 0x02U};
    static const uint8_t dCF[] = {0x00U, 0xC1U, 0x30U};
    static const uint8_t dE8[] = {0x85U, 0x00U, 0x78U};
    static const uint8_t dEA[] = {0x00U, 0x00U};
    static const uint8_t dED[] = {0x64U, 0x03U, 0x12U, 0x81U};
    static const uint8_t dF7[] = {0x20U};
    static const uint8_t dC0[] = {0x23U};
    static const uint8_t dC1[] = {0x10U};
    static const uint8_t dC5[] = {0x3EU, 0x28U};
    static const uint8_t dC7[] = {0x86U};
    static const uint8_t d36[] = {LCD_MADCTL};
    static const uint8_t d3A[] = {0x55U};
    static const uint8_t dB1[] = {0x00U, 0x18U};
    static const uint8_t dB6[] = {0x08U, 0x82U, 0x27U};
    static const uint8_t dF2[] = {0x00U};
    static const uint8_t d26[] = {0x01U};
    static const uint8_t dE0[] = {
        0x0FU, 0x31U, 0x2BU, 0x0CU, 0x0EU, 0x08U, 0x4EU, 0xF1U,
        0x37U, 0x07U, 0x10U, 0x03U, 0x0EU, 0x09U, 0x00U
    };
    static const uint8_t dE1[] = {
        0x00U, 0x0EU, 0x14U, 0x03U, 0x11U, 0x07U, 0x31U, 0xC1U,
        0x48U, 0x08U, 0x0FU, 0x0CU, 0x31U, 0x36U, 0x0FU
    };

    lcdCommand(0xCBU, dCB, sizeof(dCB));
    lcdCommand(0xCFU, dCF, sizeof(dCF));
    lcdCommand(0xE8U, dE8, sizeof(dE8));
    lcdCommand(0xEAU, dEA, sizeof(dEA));
    lcdCommand(0xEDU, dED, sizeof(dED));
    lcdCommand(0xF7U, dF7, sizeof(dF7));
    lcdCommand(0xC0U, dC0, sizeof(dC0));
    lcdCommand(0xC1U, dC1, sizeof(dC1));
    lcdCommand(0xC5U, dC5, sizeof(dC5));
    lcdCommand(0xC7U, dC7, sizeof(dC7));
    lcdCommand(0x36U, d36, sizeof(d36));
    lcdCommand(0x3AU, d3A, sizeof(d3A));
    lcdCommand(0xB1U, dB1, sizeof(dB1));
    lcdCommand(0xB6U, dB6, sizeof(dB6));
    lcdCommand(0xF2U, dF2, sizeof(dF2));
    lcdCommand(0x26U, d26, sizeof(d26));
    lcdCommand(0xE0U, dE0, sizeof(dE0));
    lcdCommand(0xE1U, dE1, sizeof(dE1));
    lcdCommand(0x11U, NULL, 0U);
    lcdDelay(120U);
    lcdCommand(0x29U, NULL, 0U);
}

bool Media_flashPresent(void) { return hasFlash; }

const MediaAsset *Media_find(uint8_t id)
{
    for (unsigned i = 0; i < entryCount; ++i) {
        if (directory[i].id == id) {
            return &directory[i].data;
        }
    }
    return NULL;
}

unsigned Media_pcmDac(const MediaAsset *asset, uint32_t offset, uint16_t *dst,
    unsigned count)
{
    if (asset == NULL || offset >= asset->pcmSamples) {
        return 0U;
    }
    uint8_t bytes[2U * PCM_SLICE_MAX];
    unsigned n = asset->pcmSamples - offset;
    if (n > count) {
        n = count;
    }
    if (n > PCM_SLICE_MAX) {
        n = PCM_SLICE_MAX;
    }
    flashRead(asset->pcmAddr + 2U * offset, bytes, 2U * n);
    for (unsigned i = 0; i < n; ++i) {
        uint16_t value = (uint16_t)bytes[2U * i] | ((uint16_t)bytes[2U * i + 1U] << 8U);
        dst[i] = (uint16_t)(BOARD_DAC_MID + ((int16_t)value >> 5U));
    }
    return n;
}

void Media_imageRow(const MediaAsset *asset, unsigned row, uint16_t *dst)
{
    uint8_t bytes[2U * ASSET_WIDTH];
    flashRead(asset->imageAddr + row * sizeof(bytes), bytes, sizeof(bytes));
    for (unsigned i = 0; i < ASSET_WIDTH; ++i) {
        dst[i] = ((uint16_t)bytes[2U * i] << 8U) | bytes[2U * i + 1U];
    }
}

static void lcdAddress(uint8_t command, unsigned start, unsigned end)
{
    const uint8_t args[] = {start >> 8U, start & 0xFFU, end >> 8U, end & 0xFFU};
    lcdCommand(command, args, sizeof(args));
}

static void lcdBeginPixels(unsigned x, unsigned y, unsigned w, unsigned h)
{
    lcdAddress(0x2AU, x, x + w - 1U);
    lcdAddress(0x2BU, y, y + h - 1U);
    DL_GPIO_clearPins(GPIOB, LCD_CS | LCD_DC);
    send(0x2CU);
    finish();
    DL_GPIO_setPins(GPIOB, LCD_DC);
}

static void lcdEndPixels(void)
{
    finish();
    DL_GPIO_setPins(GPIOB, LCD_CS);
}

void Media_pixels(unsigned x, unsigned y, unsigned w, unsigned h, const uint16_t *pixels)
{
    lcdBeginPixels(x, y, w, h);
    for (unsigned i = 0; i < w * h; ++i) {
        send((uint8_t)(pixels[i] >> 8U));
        send((uint8_t)pixels[i]);
    }
    lcdEndPixels();
}

void Media_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    lcdBeginPixels(x, y, w, h);
    for (unsigned i = 0; i < w * h; ++i) {
        send((uint8_t)(color >> 8U));
        send((uint8_t)color);
    }
    lcdEndPixels();
}
