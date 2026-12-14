#ifndef MEDIA_H
#define MEDIA_H

#include "board.h"

#define LCD_WIDTH   320U
#define LCD_HEIGHT  240U
#define ASSET_WIDTH 88U
#define ASSET_HEIGHT 64U

typedef struct {
    uint32_t pcmAddr;
    uint32_t pcmSamples;
    uint32_t imageAddr;
} MediaAsset;

void Media_init(bool enableLcd);
bool Media_flashPresent(void);
const MediaAsset *Media_find(uint8_t id);
unsigned Media_pcmDac(const MediaAsset *asset, uint32_t offset, uint16_t *dst,
    unsigned count);
void Media_imageRow(const MediaAsset *asset, unsigned row, uint16_t *dst);
void Media_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color);
void Media_pixels(unsigned x, unsigned y, unsigned w, unsigned h, const uint16_t *pixels);

#endif
