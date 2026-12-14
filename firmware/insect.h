#ifndef INSECT_H
#define INSECT_H

#include "board.h"

#define INSECT_LIMIT   8U
#define SPECTRUM_BARS  48U
#define SPECTRUM_TOP_HZ 12000U

typedef enum { DDS, BAND_NOISE } WaveKind;

typedef struct {
    WaveKind kind;
    uint16_t carrierHz;
    uint16_t deviationHz;
    uint16_t amplitude;
    uint16_t periodMs;
    uint16_t onMs;
} VoiceConfig;

typedef struct {
    uint16_t lowHz;
    uint16_t highHz;
    uint16_t referenceLowHz;
    uint16_t referenceHighHz;
    uint16_t envelopeHz;
    uint16_t envelopeWidthHz;
    uint16_t minPeak;
    uint8_t minBandPercent;
    uint8_t minShapePercent;
    bool wideband;
    uint8_t minDutyPercent;
    uint8_t maxDutyPercent;
    uint8_t minPeriodTicks;
    uint8_t maxPeriodTicks;
    uint8_t bandWeight;
    uint8_t shapeWeight;
    uint8_t rhythmWeight;
    uint8_t passScore;
} RuleConfig;

typedef struct {
    uint8_t id; /* Stable W25Q128 asset key */
    const char *name;
    const char *shortName;
    VoiceConfig voice;
    RuleConfig rule;
} InsectProfile;

typedef struct {
    uint16_t peakHz;
    uint16_t peak;
    uint8_t bandPercent;
    uint8_t shapePercent;
    uint8_t dutyPercent;
    uint8_t periodTicks;
    uint8_t score;
} InsectFeatures;

typedef struct {
    uint16_t bars[SPECTRUM_BARS];
    uint16_t peakHz;
    uint16_t peak;
    uint16_t spanHz;
    uint16_t dcLevel;
    uint16_t ptpLevel;
    uint8_t labels;
    InsectFeatures feature[INSECT_LIMIT];
} InsectFrame;

extern const InsectProfile g_profiles[];
extern const unsigned g_profileCount;

void Insect_init(void);
void Insect_resetHistory(void);
void Insect_analyze(const uint16_t *samples, InsectFrame *frame);
void Insect_startVoice(unsigned preset);
uint16_t Insect_nextSample(void);
unsigned Insect_presetCount(void);
const char *Insect_presetName(unsigned preset);

#endif
