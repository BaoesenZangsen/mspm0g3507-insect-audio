#include "board.h"

#include <string.h>
#include <ti/driverlib/driverlib.h>
#include <ti/driverlib/m0p/dl_core.h>

#define SAMPLE_TIMER_COUNTS 833U
#define SAMPLE_EVENT        12U /* Single publisher, two subscribers */
#define ADC_DMA_CHANNEL     0U  /* Full-featured DMA channel */
#define DMA_HALF            DL_DMA_FULL_CH_INTERRUPT_EARLY_CHANNEL0
#define DMA_FULL            DL_DMA_INTERRUPT_CHANNEL0
#define K5                  DL_GPIO_PIN_18
#define BTN_S2              DL_GPIO_PIN_21
#define I2C_SDA             DL_GPIO_PIN_28
#define I2C_SCL             DL_GPIO_PIN_31
#define I2C_LINES           (I2C_SDA | I2C_SCL)
#define CODEC_ADDRESS       0x18U /* 7-bit I2C address */
#define AUDIO_RING_SIZE     1024U
#define DAC_FIFO_DEPTH      4U
#define DAC_IRQS (DL_DAC12_INTERRUPT_FIFO_TWO_QTRS_EMPTY | DL_DAC12_INTERRUPT_FIFO_UNDERRUN)

#define KEY_QUEUE_SIZE      8U
#define JOY_SWAP_XY         0   /* Set 1 if X and Y axes are swapped */
#define JOY_INVERT_X        0   /* Set 1 to flip Left <-> Right */
#define JOY_INVERT_Y        0   /* Set 1 to flip Up <-> Down */
#define JOY_TRIG_DELTA      750 /* Deflection from center to trigger step */
#define JOY_RELEASE_DELTA   320 /* Return near center to re-arm */

volatile BoardStats g_stats;
static uint16_t adcBuffer[2][BOARD_FRAME_SAMPLES];
static uint16_t audioRing[AUDIO_RING_SIZE];
static volatile uint32_t adcSequence;
static uint32_t consumed;
static volatile uint32_t audioRead;
static volatile uint32_t audioWrite;
static volatile uint32_t millis;
static volatile BoardKey keyQueue[KEY_QUEUE_SIZE];
static volatile uint8_t keyHead;
static volatile uint8_t keyTail;
static volatile bool joyEnabled;

typedef struct {
    uint32_t pressedAt;
    unsigned debounce;
    bool held;
    bool longSent;
} ButtonState;

static void pushKey(BoardKey key)
{
    uint8_t next = (uint8_t)((keyHead + 1U) & (KEY_QUEUE_SIZE - 1U));
    if (next != keyTail) {
        keyQueue[keyHead] = key;
        keyHead = next;
    }
}

static void pollDigitalButton(ButtonState *btn, bool level, BoardKey onShort, BoardKey onLong)
{
    if (level == btn->held) {
        btn->debounce = 0U;
    } else if (++btn->debounce == 20U) {
        btn->held = level;
        btn->debounce = 0U;
        if (btn->held) {
            btn->pressedAt = millis;
            btn->longSent = false;
        } else if (!btn->longSent && onShort != BOARD_KEY_NONE) {
            pushKey(onShort);
        }
    }
    if (btn->held && !btn->longSent && onLong != BOARD_KEY_NONE &&
        millis - btn->pressedAt >= 550U) {
        btn->longSent = true;
        pushKey(onLong);
    }
}

/* Purple expansion board joystick on ADC1: PA16 (ADC1.1 = JS-X), PA17 (ADC1.2 = JS-Y).
 * Polled every 10 ms without extra IRQ: start conversion on tick N, read MEM0/MEM1 on tick N+1.
 */
static void pollJoystick(void)
{
    static uint8_t tickDiv;
    static bool convStarted;
    static uint8_t calCount;
    static uint32_t sumX;
    static uint32_t sumY;
    static int16_t centerX = 2048;
    static int16_t centerY = 2048;
    static bool calibrated;
    static bool armed = true;

    if (!joyEnabled) {
        return;
    }
    if (++tickDiv < 10U) {
        return;
    }
    tickDiv = 0U;

    if (convStarted) {
        uint16_t rawX = DL_ADC12_getMemResult(ADC1, DL_ADC12_MEM_IDX_0);
        uint16_t rawY = DL_ADC12_getMemResult(ADC1, DL_ADC12_MEM_IDX_1);
        g_stats.joyX = rawX;
        g_stats.joyY = rawY;

        if (!calibrated) {
            if (rawX >= 700U && rawX <= 3400U && rawY >= 700U && rawY <= 3400U) {
                sumX += rawX;
                sumY += rawY;
                if (++calCount >= 16U) {
                    centerX = (int16_t)(sumX / 16U);
                    centerY = (int16_t)(sumY / 16U);
                    calibrated = true;
                }
            } else {
                calCount = 0U;
                sumX = 0U;
                sumY = 0U;
            }
        } else {
            int dx = (int)rawX - (int)centerX;
            int dy = (int)rawY - (int)centerY;
#if JOY_SWAP_XY
            int tmp = dx;
            dx = dy;
            dy = tmp;
#endif
#if JOY_INVERT_X
            dx = -dx;
#endif
#if JOY_INVERT_Y
            dy = -dy;
#endif
            int ax = dx >= 0 ? dx : -dx;
            int ay = dy >= 0 ? dy : -dy;

            if (!armed) {
                if (ax < JOY_RELEASE_DELTA && ay < JOY_RELEASE_DELTA) {
                    armed = true;
                }
            } else if (ax > JOY_TRIG_DELTA || ay > JOY_TRIG_DELTA) {
                armed = false;
                if (ax >= ay) {
                    pushKey(dx > 0 ? BOARD_KEY_RIGHT : BOARD_KEY_LEFT);
                } else {
                    pushKey(dy > 0 ? BOARD_KEY_UP : BOARD_KEY_DOWN);
                }
            }
        }
    }

    DL_ADC12_enableConversions(ADC1);
    DL_ADC12_startConversion(ADC1);
    convStarted = true;
}

void SysTick_Handler(void)
{
    static ButtonState k5State;
    static ButtonState lpS2State;
    ++millis;

    pollDigitalButton(&k5State, DL_GPIO_readPins(GPIOA, K5) != 0U,
        BOARD_KEY_OK, BOARD_KEY_OK_HOLD);
    pollDigitalButton(&lpS2State, DL_GPIO_readPins(GPIOB, BTN_S2) == 0U,
        BOARD_KEY_BACK, BOARD_KEY_BACK);
    pollJoystick();
}

BoardKey Board_takeKey(void)
{
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    BoardKey key = BOARD_KEY_NONE;
    if (keyTail != keyHead) {
        key = keyQueue[keyTail];
        keyTail = (uint8_t)((keyTail + 1U) & (KEY_QUEUE_SIZE - 1U));
    }
    __set_PRIMASK(mask);
    return key;
}

uint32_t Board_millis(void) { return millis; }

/* SysTick also supplies sub-millisecond timestamps for the debugger. */
uint32_t Board_cycles(void)
{
    uint32_t ms;
    uint32_t sub;
    do {
        ms = millis;
        sub = SysTick->VAL;
    } while (ms != millis);
    return ms * (BOARD_CPU_HZ / 1000U) + SysTick->LOAD - sub;
}

static void initI2c(void)
{
    /* Open drain: the output latches stay low, DOE selects pull-low/release. */
    DL_GPIO_disableOutput(GPIOA, I2C_LINES);
    DL_GPIO_clearPins(GPIOA, I2C_LINES);
    DL_GPIO_initDigitalInputFeatures(IOMUX_PINCM3, DL_GPIO_INVERSION_DISABLE,
        DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    DL_GPIO_initDigitalInputFeatures(IOMUX_PINCM6, DL_GPIO_INVERSION_DISABLE,
        DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
}

static void i2cDelay(void)
{
    delay_cycles(BOARD_CPU_HZ / 500000U);
}

static bool i2cStart(void)
{
    DL_GPIO_disableOutput(GPIOA, I2C_SDA);
    i2cDelay();
    DL_GPIO_disableOutput(GPIOA, I2C_SCL);
    i2cDelay();
    if (DL_GPIO_readPins(GPIOA, I2C_LINES) != I2C_LINES) {
        return false;
    }
    DL_GPIO_enableOutput(GPIOA, I2C_SDA);
    i2cDelay();
    DL_GPIO_enableOutput(GPIOA, I2C_SCL);
    return true;
}

static void i2cStop(void)
{
    DL_GPIO_enableOutput(GPIOA, I2C_SCL);
    DL_GPIO_enableOutput(GPIOA, I2C_SDA);
    i2cDelay();
    DL_GPIO_disableOutput(GPIOA, I2C_SCL);
    i2cDelay();
    DL_GPIO_disableOutput(GPIOA, I2C_SDA);
    i2cDelay();
}

static bool i2cWriteByte(uint8_t data)
{
    for (uint8_t mask = 0x80U; mask != 0U; mask >>= 1U) {
        if ((data & mask) != 0U) {
            DL_GPIO_disableOutput(GPIOA, I2C_SDA);
        } else {
            DL_GPIO_enableOutput(GPIOA, I2C_SDA);
        }
        i2cDelay();
        DL_GPIO_disableOutput(GPIOA, I2C_SCL);
        i2cDelay();
        DL_GPIO_enableOutput(GPIOA, I2C_SCL);
    }
    DL_GPIO_disableOutput(GPIOA, I2C_SDA);
    i2cDelay();
    DL_GPIO_disableOutput(GPIOA, I2C_SCL);
    i2cDelay();
    bool ack = DL_GPIO_readPins(GPIOA, I2C_SDA) == 0U;
    DL_GPIO_enableOutput(GPIOA, I2C_SCL);
    return ack;
}

bool Board_i2cWrite(uint8_t address, uint8_t prefix, const uint8_t *data, unsigned count)
{
    if (!i2cStart()) {
        return false;
    }
    bool ok = i2cWriteByte(address << 1U) && i2cWriteByte(prefix);
    for (unsigned i = 0U; ok && i < count; ++i) {
        ok = i2cWriteByte(data[i]);
    }
    i2cStop();
    return ok;
}

static bool codecRead(uint8_t reg, uint8_t *value)
{
    if (!i2cStart()) {
        return false;
    }
    bool ok = i2cWriteByte(CODEC_ADDRESS << 1U) && i2cWriteByte(reg) &&
        i2cStart() && i2cWriteByte((CODEC_ADDRESS << 1U) | 1U);
    if (ok) {
        uint8_t data = 0U;
        DL_GPIO_disableOutput(GPIOA, I2C_SDA);
        for (unsigned i = 0U; i < 8U; ++i) {
            i2cDelay();
            DL_GPIO_disableOutput(GPIOA, I2C_SCL);
            i2cDelay();
            data = (uint8_t)((data << 1U) | (DL_GPIO_readPins(GPIOA, I2C_SDA) != 0U));
            DL_GPIO_enableOutput(GPIOA, I2C_SCL);
        }
        /* Leave SDA released for the controller's NACK after the last byte. */
        i2cDelay();
        DL_GPIO_disableOutput(GPIOA, I2C_SCL);
        i2cDelay();
        DL_GPIO_enableOutput(GPIOA, I2C_SCL);
        *value = data;
    }
    i2cStop();
    return ok;
}

static void codecDelay(unsigned ms)
{
    uint32_t start = Board_millis();
    while (Board_millis() - start < ms) {
        __WFI();
    }
}

void Board_initCodec(void)
{
    if (!BOARD_USE_DY_CODEC) {
        return;
    }
    g_stats.codecFailedRegister = 0U;
    codecDelay(50U); /* The module's hardware RESET pin has an RC delay. */
    uint8_t page = 0U;
    if (!Board_i2cWrite(CODEC_ADDRESS, 0U, &page, 1U)) {
        g_stats.codecStatus = BOARD_CODEC_NO_ACK;
        return;
    }

    g_stats.codecStatus = BOARD_CODEC_CONFIG_ERROR;
    uint8_t reset = 1U;
    g_stats.codecFailedRegister = 1U;
    if (!Board_i2cWrite(CODEC_ADDRESS, 1U, &reset, 1U)) {
        return;
    }
    codecDelay(5U);

    /* SLAA408A p.127-143: DY-IOT-Stereo has LDO_SEL=VDD and no external AVDD,
     * so P1_R2 D0 MUST be 1 to power up the internal AVDD LDO (1.72 V).
     * Signal path: MIC -> IN3L -> Left PGA (+36 dB) -> MAL -> HPL (+8 dB).
     */
    static const uint8_t powerUp[][2] = {
        {0U, 1U},      /* select analog register page 1 */
        {1U, 0x08U},   /* disable crude AVDD before enabling internal AVDD LDO */
        {2U, 0x01U},   /* D3=0 enable analog blocks, D0=1 power UP AVDD LDO (1.72 V) */
    };
    for (unsigned i = 0U; i < sizeof(powerUp) / sizeof(powerUp[0]); ++i) {
        g_stats.codecFailedRegister = powerUp[i][0];
        if (!Board_i2cWrite(CODEC_ADDRESS, powerUp[i][0], &powerUp[i][1], 1U)) {
            return;
        }
    }
    codecDelay(20U); /* allow external 10 uF C7 on AVDD to charge */

    static const uint8_t setup[][2] = {
        {10U, 0x73U},  /* 0.75 V chip CM; HPL powered by LDOIN (3.3 V) at 1.5 V CM */
        {123U, 0x05U}, /* force reference on, 40 ms fast charge */
        {20U, 0x25U},  /* headphone soft-start for 47 uF coupling */
        {51U, 0x68U},  /* MICBIAS 2.075 V sourced from LDOIN (3.3 V) */
        {52U, 0x04U},  /* IN3L to left PGA positive, 10 kohms */
        {54U, 0x40U},  /* internal common mode to left PGA negative, 10 kohms */
        {59U, 0x42U},  /* left microphone PGA gain +33 dB (unmuted) */
        {12U, 0x02U},  /* route left mixer amplifier (MAL) to HPL */
        {9U, 0x22U},   /* power up HPL and MAL */
    };
    for (unsigned i = 0U; i < sizeof(setup) / sizeof(setup[0]); ++i) {
        g_stats.codecFailedRegister = setup[i][0];
        if (!Board_i2cWrite(CODEC_ADDRESS, setup[i][0], &setup[i][1], 1U)) {
            return;
        }
    }
    codecDelay(120U);
    g_stats.codecFailedRegister = 16U;
    uint8_t hplGain = 0x0BU; /* HPL unmuted, +11 dB (total +44 dB mic bypass) */
    if (!Board_i2cWrite(CODEC_ADDRESS, 16U, &hplGain, 1U)) {
        return;
    }
    uint8_t power;
    g_stats.codecFailedRegister = 9U;
    if (codecRead(9U, &power) && power == 0x22U) {
        g_stats.codecFailedRegister = UINT8_MAX;
        g_stats.codecStatus = BOARD_CODEC_BYPASS_SET;
    }
}

static void initTimer(void)
{
    const DL_TimerG_ClockConfig clock = {
        .clockSel = DL_TIMER_CLOCK_BUSCLK,
        .divideRatio = DL_TIMER_CLOCK_DIVIDE_1,
        .prescale = 0U
    };
    const DL_TimerG_TimerConfig timer = {
        .period = SAMPLE_TIMER_COUNTS - 1U,
        .timerMode = DL_TIMER_TIMER_MODE_PERIODIC,
        .startTimer = DL_TIMER_STOP
    };
    DL_TimerG_setClockConfig(TIMG0, &clock);
    DL_TimerG_initTimerMode(TIMG0, &timer);
    DL_TimerG_enableClock(TIMG0);
    DL_TimerG_setPublisherChanID(TIMG0, DL_TIMERG_PUBLISHER_INDEX_0, SAMPLE_EVENT);
    DL_TimerG_enableEvent(TIMG0, DL_TIMERG_EVENT_ROUTE_1, DL_TIMERG_EVENT_ZERO_EVENT);
}

static void initAdc(void)
{
    DL_GPIO_initPeripheralAnalogFunction(IOMUX_PINCM54); /* PA24 / ADC0.3 audio */
    const DL_ADC12_ClockConfig clock = {
        .clockSel = DL_ADC12_CLOCK_SYSOSC,
        .divideRatio = DL_ADC12_CLOCK_DIVIDE_1,
        .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32
    };
    DL_ADC12_setClockConfig(ADC0, &clock);
    DL_ADC12_initSingleSample(ADC0, DL_ADC12_REPEAT_MODE_ENABLED,
        DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_EVENT,
        DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
    DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0,
        DL_ADC12_INPUT_CHAN_3, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
        DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED,
        DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_TRIGGER_NEXT,
        DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    DL_ADC12_setSampleTime0(ADC0, 32U);
    DL_ADC12_setPowerDownMode(ADC0, DL_ADC12_POWER_DOWN_MODE_MANUAL);
    DL_ADC12_setSubscriberChanID(ADC0, SAMPLE_EVENT);
    DL_ADC12_enableDMATrigger(ADC0, DL_ADC12_DMA_MEM0_RESULT_LOADED);
    DL_ADC12_setDMASamplesCnt(ADC0, 1U);
    DL_ADC12_enableDMA(ADC0);

    const DL_DMA_Config dma = {
        .transferMode = DL_DMA_FULL_CH_REPEAT_SINGLE_TRANSFER_MODE,
        .extendedMode = DL_DMA_NORMAL_MODE,
        .srcIncrement = DL_DMA_ADDR_UNCHANGED,
        .destIncrement = DL_DMA_ADDR_INCREMENT,
        .srcWidth = DL_DMA_WIDTH_HALF_WORD,
        .destWidth = DL_DMA_WIDTH_HALF_WORD,
        .trigger = DMA_ADC0_EVT_GEN_BD_TRIG,
        .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL
    };
    DL_DMA_initChannel(DMA, ADC_DMA_CHANNEL, &dma);
    DL_DMA_setSrcAddr(DMA, ADC_DMA_CHANNEL,
        DL_ADC12_getMemResultAddress(ADC0, DL_ADC12_MEM_IDX_0));
    DL_DMA_setDestAddr(DMA, ADC_DMA_CHANNEL, (uintptr_t)adcBuffer);
    DL_DMA_setTransferSize(DMA, ADC_DMA_CHANNEL, 2U * BOARD_FRAME_SAMPLES);
    DL_DMA_Full_Ch_setEarlyInterruptThreshold(DMA, ADC_DMA_CHANNEL,
        DL_DMA_EARLY_INTERRUPT_THRESHOLD_HALF);
    DL_DMA_clearInterruptStatus(DMA, DMA_HALF | DMA_FULL);
    DL_DMA_enableInterrupt(DMA, DMA_HALF | DMA_FULL);
}

static void initJoystickAdc(void)
{
    /* PA16 = ADC1.1 (JS-X), PA17 = ADC1.2 (JS-Y) via purple board JP4 13-14 & 15-16 */
    DL_GPIO_initPeripheralAnalogFunction(IOMUX_PINCM38);
    DL_GPIO_initPeripheralAnalogFunction(IOMUX_PINCM39);
    const DL_ADC12_ClockConfig clock = {
        .clockSel = DL_ADC12_CLOCK_ULPCLK,
        .divideRatio = DL_ADC12_CLOCK_DIVIDE_8,
        .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_16_TO_20
    };
    DL_ADC12_setClockConfig(ADC1, &clock);
    DL_ADC12_initSeqSample(ADC1, DL_ADC12_REPEAT_MODE_DISABLED,
        DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_SOFTWARE,
        DL_ADC12_SEQ_START_ADDR_00, DL_ADC12_SEQ_END_ADDR_01,
        DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
    DL_ADC12_configConversionMem(ADC1, DL_ADC12_MEM_IDX_0,
        DL_ADC12_INPUT_CHAN_1, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
        DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED,
        DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT,
        DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    DL_ADC12_configConversionMem(ADC1, DL_ADC12_MEM_IDX_1,
        DL_ADC12_INPUT_CHAN_2, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
        DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED,
        DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT,
        DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    DL_ADC12_setSampleTime0(ADC1, 160U);
    DL_ADC12_setPowerDownMode(ADC1, DL_ADC12_POWER_DOWN_MODE_MANUAL);
    joyEnabled = true;
}

static void initDac(void)
{
    DL_GPIO_initPeripheralAnalogFunction(IOMUX_PINCM37); /* PA15 / DAC0 */
    const DL_DAC12_Config config = {
        .outputEnable = DL_DAC12_OUTPUT_ENABLED,
        .resolution = DL_DAC12_RESOLUTION_12BIT,
        .representation = DL_DAC12_REPRESENTATION_BINARY,
        .voltageReferenceSource = DL_DAC12_VREF_SOURCE_VDDA_VSSA,
        .amplifierSetting = DL_DAC12_AMP_ON,
        .fifoEnable = DL_DAC12_FIFO_ENABLED,
        .fifoTriggerSource = DL_DAC12_FIFO_TRIGGER_HWTRIG0,
        .dmaTriggerEnable = DL_DAC12_DMA_TRIGGER_DISABLED,
        .dmaTriggerThreshold = DL_DAC12_FIFO_THRESHOLD_TWO_QTRS_EMPTY,
        .sampleTimeGeneratorEnable = DL_DAC12_SAMPLETIMER_DISABLE,
        .sampleRate = DL_DAC12_SAMPLES_PER_SECOND_500
    };
    DL_DAC12_init(DAC0, &config);
    DL_DAC12_setSubscriberChanID(DAC0, DL_DAC12_SUBSCRIBER_INDEX_0, SAMPLE_EVENT);
    DL_DAC12_enable(DAC0);
}

void Board_init(void)
{
    DL_SYSCTL_setMCLKDivider(DL_SYSCTL_MCLK_DIVIDER_DISABLE);
    DL_SYSCTL_setSYSOSCFreq(DL_SYSCTL_SYSOSC_FREQ_BASE);
    IOMUX->SECCFG.PINCM[IOMUX_PINCM10] = 0U; /* PA5 / HFXIN */
    IOMUX->SECCFG.PINCM[IOMUX_PINCM11] = 0U; /* PA6 / HFXOUT */
    DL_SYSCTL_setFlashWaitState(DL_SYSCTL_FLASH_WAIT_STATE_2);
    DL_SYSCTL_setHFCLKSourceHFXTParams(DL_SYSCTL_HFXT_RANGE_32_48_MHZ, 10U, true);
    DL_SYSCTL_setULPCLKDivider(DL_SYSCTL_ULPCLK_DIV_2);
    DL_SYSCTL_setMCLKSource(SYSOSC, HSCLK, DL_SYSCTL_HSCLK_SOURCE_HFCLK);

    DL_GPIO_reset(GPIOA);
    DL_GPIO_reset(GPIOB);
    DL_TimerG_reset(TIMG0);
    DL_ADC12_reset(ADC0);
    DL_ADC12_reset(ADC1);
    DL_DAC12_reset(DAC0);
    DL_GPIO_enablePower(GPIOA);
    DL_GPIO_enablePower(GPIOB);
    DL_TimerG_enablePower(TIMG0);
    DL_ADC12_enablePower(ADC0);
    DL_ADC12_enablePower(ADC1);
    DL_DAC12_enablePower(DAC0);
    delay_cycles(16U);

    DL_GPIO_initDigitalInputFeatures(IOMUX_PINCM40, DL_GPIO_INVERSION_DISABLE,
        DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_ENABLE, DL_GPIO_WAKEUP_DISABLE);
    DL_GPIO_initDigitalInputFeatures(IOMUX_PINCM49, DL_GPIO_INVERSION_DISABLE,
        DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_ENABLE, DL_GPIO_WAKEUP_DISABLE);
    initI2c();
    initTimer();
    initAdc();
    initJoystickAdc();
    initDac();
    (void)SysTick_Config(BOARD_CPU_HZ / 1000U);
}

void Board_start(void)
{
    DL_DMA_enableChannel(DMA, ADC_DMA_CHANNEL);
    DL_ADC12_enableConversions(ADC0);
    for (unsigned i = 0U; i < DAC_FIFO_DEPTH; ++i) {
        DL_DAC12_output12(DAC0, BOARD_DAC_MID);
    }
    DL_DAC12_clearInterruptStatus(DAC0, DAC_IRQS);
    DL_DAC12_enableInterrupt(DAC0, DAC_IRQS);

    NVIC_SetPriority(DAC0_INT_IRQn, 0U);
    NVIC_SetPriority(DMA_INT_IRQn, 1U);
    NVIC_EnableIRQ(DAC0_INT_IRQn);
    NVIC_EnableIRQ(DMA_INT_IRQn);
    DL_TimerG_startCounter(TIMG0);
}

void DMA_IRQHandler(void)
{
    uint32_t flags = DL_DMA_getRawInterruptStatus(DMA, DMA_HALF | DMA_FULL);
    DL_DMA_clearInterruptStatus(DMA, flags);
    /* Counter parity names the most recently completed half. */
    uint32_t expected = (adcSequence & 1U) != 0U ? DMA_FULL : DMA_HALF;
    if (flags != 0U) {
        adcSequence += flags == expected ? 1U : 2U;
    }
    g_stats.adcFrames = adcSequence;
}

bool Board_takeFrame(uint16_t samples[BOARD_FRAME_SAMPLES], bool *gap)
{
    uint32_t sequence = adcSequence;
    if (sequence == consumed) {
        return false;
    }

    __DMB();
    memcpy(samples, adcBuffer[(sequence - 1U) & 1U], sizeof(adcBuffer[0]));
    __DMB();
    if (adcSequence != sequence ||
        DL_DMA_getRawInterruptStatus(DMA, DMA_HALF | DMA_FULL) != 0U) {
        return false;
    }
    uint32_t dropped = sequence - consumed - 1U;
    g_stats.adcDropped += dropped;
    *gap = dropped != 0U;
    consumed = sequence;
    return true;
}

void DAC0_IRQHandler(void)
{
    uint32_t flags = DL_DAC12_getInterruptStatus(DAC0, DAC_IRQS);
    DL_DAC12_clearInterruptStatus(DAC0, flags | DL_DAC12_INTERRUPT_FIFO_FULL);
    if ((flags & DL_DAC12_INTERRUPT_FIFO_UNDERRUN) != 0U) {
        ++g_stats.dacFifoUnderruns;
    }
    if (flags != 0U) {
        uint32_t read = audioRead;
        uint32_t write = audioWrite;
        for (unsigned i = 0U; i < DAC_FIFO_DEPTH && !DL_DAC12_isFIFOFull(DAC0); ++i) {
            uint16_t sample = BOARD_DAC_MID;
            if (read != write) {
                sample = audioRing[read & (AUDIO_RING_SIZE - 1U)];
                ++read;
            } else {
                ++g_stats.dacStarved;
            }
            DL_DAC12_output12(DAC0, sample);
        }
        audioRead = read;
    }
}

unsigned Board_audioSpace(void)
{
    return AUDIO_RING_SIZE - (audioWrite - audioRead);
}

void Board_writeAudio(const uint16_t *samples, unsigned count)
{
    uint32_t write = audioWrite;
    for (unsigned i = 0U; i < count; ++i) {
        audioRing[(write + i) & (AUDIO_RING_SIZE - 1U)] = samples[i];
    }
    __DMB();
    audioWrite = write + count;
}

void Board_flushAudio(void)
{
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    audioWrite = audioRead;
    __set_PRIMASK(mask);
}
