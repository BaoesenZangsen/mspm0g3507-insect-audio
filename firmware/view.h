#ifndef VIEW_H
#define VIEW_H

#include "insect.h"

#define USE_OLED 1 /* 128x64 SH1106 on the course expansion board */
#ifndef USE_LCD
#define USE_LCD  1 /* 320x240 ILI9341 on DY-IoT-LPB V1.0 */
#endif

typedef enum {
    UI_PAGE_HOME = 0,
    UI_PAGE_SYNTH_MENU,
    UI_PAGE_INSECT_DETAIL,
    UI_PAGE_MIC_RECOG,
    UI_PAGE_SELF_RECOG
} UiPage;

typedef struct {
    UiPage page;
    uint8_t homeCursor;     /* 0: speaker out, 1: mic recog, 2: self-recog */
    uint8_t synthCursor;    /* 0..3: insects, 4: back to home */
    uint8_t activeInsect;   /* 0..3 for detail, 0..4 (incl. MOS+CRI) for self-recog */
} UiState;

void View_init(void);
void View_setAudioPump(void (*pump)(void));
void View_queue(const UiState *state, const InsectFrame *frame);
void View_service(void);

#endif
