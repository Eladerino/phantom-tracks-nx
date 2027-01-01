/* Texture filters for the 3D's textures (texfilter.c): xBR and HQx enlargement on the CPU, once per texture.
 * From LinkFarore's PH-PC-Recomp (runtime/include/texfilter.h, GPL-2.0-or-later), for melonDS's texture format. */
#ifndef NTR_TEXFILTER_H
#define NTR_TEXFILTER_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { TF_OFF, TF_SMOOTH, TF_XBR2, TF_XBR3, TF_XBR4, TF_HQ2, TF_HQ3, TF_HQ4, TF_COUNT };
extern const char *const k_tex_filter_names[TF_COUNT];
int texfilter_scale(int mode);   /* how many times larger the texture is made (1: not at all) */
/* in: w x h texels as melonDS decodes them (RGB6A5: 4 bytes a texel, red, green and blue 0..63, alpha 0..31);
 * hard_alpha: the DS draws this texture's transparency on / off. Out: a buffer (valid until the next call; not
 * thread safe) of *ow x *oh texels in the same form. 0: not enlarged (a mode without enlargement, a soft see-through
 * picture, or out of memory): the caller draws the texture as it is (smoothed, if it likes). */
int texfilter_run(int mode, const uint8_t *in, int w, int h, int hard_alpha, uint8_t **out, int *ow, int *oh);

/* The same filters for a picture with 8 bits a channel (0xAARRGGBB, not premultiplied): out has room for
 * (w x scale) x (h x scale). Edges against see-through parts come out blended (alpha 0..255), and a see-through pixel
 * near them keeps its visible neighbours' colour, so smooth sampling darkens nothing. Nothing is kept between calls:
 * any thread may call it, also while texfilter_run() is at work. 0: nothing made (no enlarging mode, no memory). */
int texfilter_argb(int mode, const uint32_t *in, int w, int h, uint32_t *out);

/* Textures that keep changing (animated ones: water, fire, flashing; the game rewrites the same place in VRAM): an
 * enlarging filter would redo each new picture on the CPU many times a second, which stutters. texfilter_changing()
 * is told each picture a place gets (key: the texture parameters without the repeat and coordinate bits, pltt: the
 * palette base; h: a hash of the picture and its palette; frame: a counter that goes up by one a frame) and answers 1
 * when that place's picture has changed twice or more, each change within 120 frames of the one before: draw it as it
 * is (smoothed). A fixed table of TF_ANIM_SLOTS places (two places that share a slot push each other out); the caller
 * keeps it, zeroed to begin with, and it outlives the texture cache's resets. */
#define TF_ANIM_SLOTS 1024
#define TF_ANIM_FRAMES 120
typedef struct {
    uint32_t key, pltt, at;
    uint64_t h;
    uint8_t n, used;
} tf_anim_slot;
typedef struct {
    tf_anim_slot slot[TF_ANIM_SLOTS];
} tf_anim;
int texfilter_changing(tf_anim *t, uint32_t key, uint32_t pltt, uint64_t h, uint32_t frame);
#ifdef __cplusplus
}
#endif
#endif
