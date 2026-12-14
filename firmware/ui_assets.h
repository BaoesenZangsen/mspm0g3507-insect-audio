#ifndef UI_ASSETS_H
#define UI_ASSETS_H

#include <stdint.h>

#define UI_IMG_WIDTH  88U
#define UI_IMG_HEIGHT 64U
#define UI_IMG_COUNT  4U

typedef struct {
    const uint16_t *palette;
    const uint8_t *rle;
    uint16_t rleLen;
} UiImage;

typedef struct {
    uint16_t code;
    uint16_t rows[16];
} UiZhGlyph;

extern const UiImage g_uiImages[UI_IMG_COUNT];
const uint16_t *UiAssets_findZh(uint16_t unicode);

#endif
