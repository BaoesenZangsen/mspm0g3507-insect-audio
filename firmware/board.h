#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>

#define BOARD_CPU_HZ        40000000U
#define BOARD_SAMPLE_HZ     24010U /* 20 MHz / 833, rounded */
#define BOARD_FRAME_SAMPLES 1024U
#define BOARD_DAC_MID       2048U
#ifndef BOARD_USE_DY_CODEC
#define BOARD_USE_DY_CODEC  1
#endif

typedef enum {
    BOARD_CODEC_DISABLED = 0,
    BOARD_CODEC_NO_ACK,
    BOARD_CODEC_CONFIG_ERROR,
    BOARD_CODEC_BYPASS_SET
} BoardCodecStatus;

typedef enum {
    BOARD_KEY_NONE = 0,
    BOARD_KEY_UP,      /* Joystick UP    (ADC1 PA17) */
    BOARD_KEY_DOWN,    /* Joystick DOWN  (ADC1 PA17) */
    BOARD_KEY_LEFT,    /* Joystick LEFT  (ADC1 PA16) */
    BOARD_KEY_RIGHT,   /* Joystick RIGHT (ADC1 PA16) */
    BOARD_KEY_OK,      /* Expansion S5 / Joystick click (PA18 short) */
    BOARD_KEY_OK_HOLD, /* Expansion S5 / Joystick click (PA18 hold) */
    BOARD_KEY_BACK     /* LaunchPad onboard S2 (PB21) backup */
} BoardKey;

typedef struct {
    uint32_t adcFrames;
    uint32_t adcDropped;
    uint32_t dacStarved;
    uint32_t dacFifoUnderruns;
    uint32_t analysisMaxUs;
    uint32_t displayFrames;
    BoardCodecStatus codecStatus;
    uint8_t codecFailedRegister;
    uint16_t joyX;
    uint16_t joyY;
    uint16_t adcDc;
    uint16_t adcPtp;
} BoardStats;

extern volatile BoardStats g_stats;

void Board_init(void);
void Board_start(void);
void Board_initCodec(void);
bool Board_i2cWrite(uint8_t address, uint8_t prefix, const uint8_t *data, unsigned count);
uint32_t Board_millis(void);
uint32_t Board_cycles(void);
bool Board_takeFrame(uint16_t samples[BOARD_FRAME_SAMPLES], bool *gap);
unsigned Board_audioSpace(void);
void Board_writeAudio(const uint16_t *samples, unsigned count);
void Board_flushAudio(void);
BoardKey Board_takeKey(void);

#endif
