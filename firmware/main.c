#include "board.h"
#include "insect.h"
#include "media.h"
#include "view.h"

#include <stddef.h>
#include <string.h>

#define AUDIO_CHUNK  128U
#define UI_PERIOD_MS 100U

static UiState uiState = {
    .page = UI_PAGE_HOME,
    .homeCursor = 0U,
    .synthCursor = 0U,
    .activeInsect = 0U
};

static uint16_t captured[BOARD_FRAME_SAMPLES];
static uint16_t dacCapture[BOARD_FRAME_SAMPLES];
static unsigned dacCaptureCount;
static InsectFrame latest;

static void applyPageAudio(void)
{
    Board_flushAudio();
    dacCaptureCount = 0U;
    Insect_resetHistory();
    latest = (InsectFrame){0};
    if (uiState.page == UI_PAGE_INSECT_DETAIL || uiState.page == UI_PAGE_SELF_RECOG) {
        Insect_startVoice(uiState.activeInsect);
    }
}

static bool serviceKeys(void)
{
    BoardKey key = Board_takeKey();
    if (key == BOARD_KEY_NONE) {
        return false;
    }

    switch (uiState.page) {
        case UI_PAGE_HOME:
            if (key == BOARD_KEY_UP || key == BOARD_KEY_LEFT) {
                uiState.homeCursor = (uint8_t)((uiState.homeCursor + 2U) % 3U);
            } else if (key == BOARD_KEY_DOWN || key == BOARD_KEY_RIGHT) {
                uiState.homeCursor = (uint8_t)((uiState.homeCursor + 1U) % 3U);
            } else if (key == BOARD_KEY_OK || key == BOARD_KEY_OK_HOLD) {
                if (uiState.homeCursor == 0U) {
                    uiState.page = UI_PAGE_SYNTH_MENU;
                    uiState.synthCursor = 0U;
                } else if (uiState.homeCursor == 1U) {
                    uiState.page = UI_PAGE_MIC_RECOG;
                } else {
                    uiState.page = UI_PAGE_SELF_RECOG;
                    uiState.activeInsect = 0U;
                }
                applyPageAudio();
            }
            break;

        case UI_PAGE_SYNTH_MENU:
            if (key == BOARD_KEY_UP) {
                static const uint8_t upMap[5] = {4U, 4U, 0U, 1U, 2U};
                uiState.synthCursor = upMap[uiState.synthCursor];
            } else if (key == BOARD_KEY_DOWN) {
                static const uint8_t dnMap[5] = {2U, 3U, 4U, 4U, 0U};
                uiState.synthCursor = dnMap[uiState.synthCursor];
            } else if (key == BOARD_KEY_LEFT || key == BOARD_KEY_RIGHT) {
                if (uiState.synthCursor < 4U) {
                    uiState.synthCursor ^= 1U;
                }
            } else if (key == BOARD_KEY_OK) {
                if (uiState.synthCursor < 4U) {
                    uiState.activeInsect = uiState.synthCursor;
                    uiState.page = UI_PAGE_INSECT_DETAIL;
                } else {
                    uiState.page = UI_PAGE_HOME;
                }
                applyPageAudio();
            } else if (key == BOARD_KEY_OK_HOLD || key == BOARD_KEY_BACK) {
                uiState.page = UI_PAGE_HOME;
                applyPageAudio();
            }
            break;

        case UI_PAGE_INSECT_DETAIL:
            if (key == BOARD_KEY_UP || key == BOARD_KEY_LEFT) {
                uiState.activeInsect = (uint8_t)((uiState.activeInsect + 3U) % 4U);
                uiState.synthCursor = uiState.activeInsect;
                applyPageAudio();
            } else if (key == BOARD_KEY_DOWN || key == BOARD_KEY_RIGHT) {
                uiState.activeInsect = (uint8_t)((uiState.activeInsect + 1U) % 4U);
                uiState.synthCursor = uiState.activeInsect;
                applyPageAudio();
            } else if (key == BOARD_KEY_OK) {
                uiState.page = UI_PAGE_SYNTH_MENU;
                applyPageAudio();
            } else if (key == BOARD_KEY_OK_HOLD || key == BOARD_KEY_BACK) {
                uiState.page = UI_PAGE_HOME;
                applyPageAudio();
            }
            break;

        case UI_PAGE_MIC_RECOG:
            if (key == BOARD_KEY_LEFT || key == BOARD_KEY_RIGHT) {
                Insect_resetHistory();
                latest = (InsectFrame){0};
            } else if (key == BOARD_KEY_OK || key == BOARD_KEY_OK_HOLD || key == BOARD_KEY_BACK) {
                uiState.page = UI_PAGE_HOME;
                applyPageAudio();
            }
            break;

        case UI_PAGE_SELF_RECOG:
            if (key == BOARD_KEY_UP || key == BOARD_KEY_LEFT) {
                uiState.activeInsect = (uint8_t)((uiState.activeInsect + 4U) % 5U);
                applyPageAudio();
            } else if (key == BOARD_KEY_DOWN || key == BOARD_KEY_RIGHT) {
                uiState.activeInsect = (uint8_t)((uiState.activeInsect + 1U) % 5U);
                applyPageAudio();
            } else if (key == BOARD_KEY_OK || key == BOARD_KEY_OK_HOLD || key == BOARD_KEY_BACK) {
                uiState.page = UI_PAGE_HOME;
                applyPageAudio();
            }
            break;
    }
    return true;
}

static void feedDac(void)
{
    uint16_t chunk[AUDIO_CHUNK];
    bool synthActive = (uiState.page == UI_PAGE_INSECT_DETAIL || uiState.page == UI_PAGE_SELF_RECOG);
    bool tapDac = (uiState.page == UI_PAGE_INSECT_DETAIL);
    while (Board_audioSpace() >= AUDIO_CHUNK) {
        for (unsigned i = 0U; i < AUDIO_CHUNK; ++i) {
            chunk[i] = synthActive ? Insect_nextSample() : BOARD_DAC_MID;
        }
        Board_writeAudio(chunk, AUDIO_CHUNK);
        if (tapDac) {
            unsigned space = BOARD_FRAME_SAMPLES - dacCaptureCount;
            unsigned copyCount = AUDIO_CHUNK < space ? AUDIO_CHUNK : space;
            memcpy(&dacCapture[dacCaptureCount], chunk, copyCount * sizeof(uint16_t));
            dacCaptureCount += copyCount;
        }
    }
}

int main(void)
{
    Board_init();
    Board_initCodec();
    Insect_init();
    Media_init(USE_LCD != 0);
    View_init();
    View_setAudioPump(feedDac);
    applyPageAudio();
    feedDac();
    Board_start();
    View_queue(&uiState, &latest);
    uint32_t lastDisplay = Board_millis();

    for (;;) {
        bool changed = serviceKeys();
        feedDac();

        bool gap = false;
        bool hasAdc = Board_takeFrame(captured, &gap);

        if ((uiState.page == UI_PAGE_MIC_RECOG || uiState.page == UI_PAGE_SELF_RECOG) && hasAdc) {
            if (gap) {
                Insect_resetHistory();
            }
            uint32_t start = Board_cycles();
            Insect_analyze(captured, &latest);
            uint32_t elapsed = (Board_cycles() - start) / (BOARD_CPU_HZ / 1000000U);
            if (elapsed > g_stats.analysisMaxUs) {
                g_stats.analysisMaxUs = elapsed;
            }
            feedDac();
        } else if (uiState.page == UI_PAGE_INSECT_DETAIL && dacCaptureCount >= BOARD_FRAME_SAMPLES) {
            uint32_t start = Board_cycles();
            Insect_analyze(dacCapture, &latest);
            uint32_t elapsed = (Board_cycles() - start) / (BOARD_CPU_HZ / 1000000U);
            if (elapsed > g_stats.analysisMaxUs) {
                g_stats.analysisMaxUs = elapsed;
            }
            dacCaptureCount = 0U;
            feedDac();
        }

        uint32_t now = Board_millis();
        bool livePage = (uiState.page == UI_PAGE_INSECT_DETAIL ||
            uiState.page == UI_PAGE_MIC_RECOG || uiState.page == UI_PAGE_SELF_RECOG);
        if (changed || (livePage && now - lastDisplay >= UI_PERIOD_MS)) {
            lastDisplay = now;
            View_queue(&uiState, &latest);
        }
        View_service();
    }
}
