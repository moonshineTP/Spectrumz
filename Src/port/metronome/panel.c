/**
 * @file panel.c
 * @brief Two RGB565 buffers in SDRAM and LTDC layer 0 (see panel.h).
 */
#include "panel.h"

#include "cmsis_os2.h"
#include "stm32f429i_discovery_lcd.h"

#include "show.h"

#define PIXELS (SHOW_W * SHOW_H)
#define FRAME_BYTES (PIXELS * 2u) /* one RGB565 frame: 153,600 B */
#define WAIT_MS 50u               /* a scan takes about 15 ms; give up after three */

_Static_assert(PANEL_SDRAM_END == LCD_FRAME_BUFFER + 2u * FRAME_BYTES, "the buffers end where panel.h says");

extern LTDC_HandleTypeDef LtdcHandler; /* owned by the BSP LCD driver */

static uint16_t rgb565[SHOW_PALETTE_SIZE];
static uint32_t back; /* the buffer the LTDC does not scan: 0 or 1 */

/** @brief Address of buffer i. */
static uint32_t buffer(uint32_t i)
{
    return LCD_FRAME_BUFFER + i * FRAME_BYTES;
}

/** @brief Starts the display (see panel.h). */
void panel_init(void)
{
    /* The Palette, RGB888, cut to its top 5, 6 and 5 bits. */
    for (int i = 0; i < SHOW_PALETTE_SIZE; ++i) {
        const uint32_t c = show_palette[i];
        rgb565[i] = (uint16_t)(((c >> 8) & 0xF800u) | ((c >> 5) & 0x07E0u) | ((c >> 3) & 0x001Fu));
    }
    BSP_LCD_Init();
    /* One layer, full screen and opaque. */
    LTDC_LayerCfgTypeDef cfg = {
        .WindowX1 = SHOW_W,
        .WindowY1 = SHOW_H,
        .PixelFormat = LTDC_PIXEL_FORMAT_RGB565,
        .FBStartAdress = buffer(0),
        .Alpha = 255,
        .BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA,
        .BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA,
        .ImageWidth = SHOW_W,
        .ImageHeight = SHOW_H,
    };
    HAL_LTDC_ConfigLayer(&LtdcHandler, &cfg, 0);
    back = 1;
    BSP_LCD_DisplayOn();
}

/** @brief Shows a frame (see panel.h). */
uint32_t panel_show(const uint8_t *frame)
{
    /* One table lookup per pixel; two pixels go out in one word, since each access to the SDRAM
     * costs far more than the lookup. */
    uint32_t *out = (uint32_t *)buffer(back);
    for (uint32_t i = 0; i < PIXELS; i += 2)
        *out++ = rgb565[frame[i]] | (uint32_t)rgb565[frame[i + 1]] << 16;

    /* Hand over the address; the LTDC takes it at the vertical blank and then clears VBR. */
    HAL_LTDC_SetAddress_NoReload(&LtdcHandler, buffer(back), 0);
    HAL_LTDC_Reload(&LtdcHandler, LTDC_RELOAD_VERTICAL_BLANKING);
    back ^= 1u;
    const uint32_t t0 = HAL_GetTick();
    while ((LtdcHandler.Instance->SRCR & LTDC_SRCR_VBR) && HAL_GetTick() - t0 < WAIT_MS)
        osDelay(1);
    return HAL_GetTick() - t0;
}
