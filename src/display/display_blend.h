#ifndef DISPLAY_BLEND_H_INCLUDED
#define DISPLAY_BLEND_H_INCLUDED

#include "display.h"

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * Blend a foreground color onto an existing pixel pointer with given alpha (0..255).
 * No bounds checking is performed; caller must ensure dst points inside valid buffer memory.
 *
 * @param dst       Pointer to the destination packed pixel in framebuffer
 * @param fg_color  Foreground color in native display format (COLORPIP_T)
 * @param alpha     Opacity of foreground color (0 = fully transparent, 255 = fully opaque)
 */
void colpip_blend_pixel_unchecked(
	PACKEDCOLORPIP_T * dst,
	COLORPIP_T fg_color,
	uint_fast8_t alpha
	);

/**
 * Blend a foreground color onto a framebuffer pixel at (x, y) with bounds checking.
 *
 * @param db        Target draw buffer descriptor
 * @param x         Horizontal pixel coordinate (0 .. db->dx - 1)
 * @param y         Vertical pixel coordinate (0 .. db->dy - 1)
 * @param fg_color  Foreground color in native display format (COLORPIP_T)
 * @param alpha     Opacity of foreground color (0 = fully transparent, 255 = fully opaque)
 */
void colpip_blend_pixel(
	const gxdrawb_t * db,
	int_fast16_t x,
	int_fast16_t y,
	COLORPIP_T fg_color,
	uint_fast8_t alpha
	);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* DISPLAY_BLEND_H_INCLUDED */
