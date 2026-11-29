/*
 * Drawing on the Wii U: the GU-style commands compat/c2d.c sends, drawn with
 * SDL2 into two windows, one on the TV (the 3DS top screen) and one on the
 * GamePad (the touch screen). wiiu_gfx_display() picks the window the next
 * commands go to.
 *
 * Each SDL present copies its window to its display and then swaps the scan
 * buffers of BOTH displays. Two swaps a frame made each display alternate
 * between the new frame and a stale one (the flicker), so the GamePad window
 * has SDL_WINDOW_WIIU_PREVENT_SWAP, is presented first, and the TV's present
 * swaps both at once.
 *
 * Each window has its own renderer, so a texture gets one copy per display,
 * made the first time it is drawn there. Textures are known by the address of
 * their pixels; wiiu_gfx_forget() drops both copies before that memory is
 * freed.
 */
#include <malloc.h>
#include <string.h>
#include <SDL2/SDL.h>

#include "platform.h"

typedef struct {
    float u, v;
    u32 color; // 0xAABBGGRR
    float x, y, z;
} Vertex;

static SDL_Window *windows[WIIU_DISPLAYS];
static SDL_Renderer *renderers[WIIU_DISPLAYS];
static int display;

SDL_Window *platform_gamepad_window(void)
{
    return windows[WIIU_DISPLAY_DRC];
}

static unsigned char scratch[1024 * 1024] __attribute__((aligned(16)));
static size_t scratch_used;

/* ------------------------------------------------------------------------ */
/* setup                                                                    */

void sceGuInit(void)
{
    static const int sizes[WIIU_DISPLAYS][2] = {
        [WIIU_DISPLAY_DRC] = { WIIU_DRC_W, WIIU_DRC_H },
        [WIIU_DISPLAY_TV] = { WIIU_TV_W, WIIU_TV_H },
    };
    static const Uint32 flags[WIIU_DISPLAYS] = {
        [WIIU_DISPLAY_DRC] = SDL_WINDOW_WIIU_GAMEPAD_ONLY | SDL_WINDOW_WIIU_PREVENT_SWAP,
        [WIIU_DISPLAY_TV] = SDL_WINDOW_WIIU_TV_ONLY,
    };

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        platform_boot_error("Could not start the graphics.", SDL_GetError());
        sceKernelExitGame();
    }
    for (int d = 0; d < WIIU_DISPLAYS; d++) {
        windows[d] = SDL_CreateWindow("Geometry Dash", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                      sizes[d][0], sizes[d][1], flags[d]);
        renderers[d] = windows[d] ? SDL_CreateRenderer(windows[d], -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
        if (!renderers[d]) {
            platform_boot_error("Could not open a display.", SDL_GetError());
            sceKernelExitGame();
        }
        SDL_SetRenderDrawBlendMode(renderers[d], SDL_BLENDMODE_BLEND);
    }
}

void sceGuTerm(void)
{
    // closing: SDL_Quit tears the windows down (the GPU may be the system's
    // already, and a renderer destroyed now could wait on it forever)
    if (platform_closing())
        return;
    for (int d = 0; d < WIIU_DISPLAYS; d++) {
        if (renderers[d]) SDL_DestroyRenderer(renderers[d]);
        if (windows[d]) SDL_DestroyWindow(windows[d]);
    }
}

void wiiu_gfx_display(int which)
{
    if (which >= 0 && which < WIIU_DISPLAYS)
        display = which;
}

// Levels: what is drawn on the TV is drawn on the GamePad too, moved by
// x * a + bx, y * a + by (the top screen's place on the GamePad from its
// place on the TV)
static bool mirror;
static float mirror_a = 1, mirror_bx, mirror_by;

void wiiu_gfx_mirror(bool on, float a, float bx, float by)
{
    mirror = on;
    mirror_a = a;
    mirror_bx = bx;
    mirror_by = by;
}

// what the next draws go to: both displays (0), the TV only (1), the
// GamePad only (2) (compat/c2d.c's PSP_DisplayOnly)
static int only;

void wiiu_gfx_only(int which) { only = which; }

static bool mirroring(void) { return mirror && display == WIIU_DISPLAY_TV && only != 1; }
// the TV's own copy of what is drawn for it (not with the GamePad only)
static bool on_tv(void) { return !(display == WIIU_DISPLAY_TV && only == 2); }

/* ------------------------------------------------------------------------ */
/* frames                                                                   */

void sceGuStart(int mode, void *list) { (void)mode; (void)list; scratch_used = 0; }
int sceGuCheckList(void) { return (int)scratch_used; }

void *sceGuGetMemory(size_t size)
{
    size = (size + 15) & ~(size_t)15;
    if (scratch_used + size > sizeof(scratch))
        scratch_used = 0; // drawn already: SDL copies vertices when they're submitted
    void *p = scratch + scratch_used;
    scratch_used += size;
    return p;
}

void sceGuFinish(void) {}
void sceGuSync(int mode, int what) { (void)mode; (void)what; }
void sceGuDisplay(int enabled) { (void)enabled; }
void sceGuSwapBuffers(void) {}

// the end of a frame: both displays show what was drawn, in one swap (the
// GamePad's present only copies; the TV's copies and swaps both)
void platform_queue_frame_copy(void)
{
    SDL_RenderPresent(renderers[WIIU_DISPLAY_DRC]);
    SDL_RenderPresent(renderers[WIIU_DISPLAY_TV]);
}

/* ------------------------------------------------------------------------ */
/* state                                                                    */

static bool textured = true;
static SDL_BlendMode blend = SDL_BLENDMODE_BLEND;
static Uint8 clear_rgba[4];
static bool clip_empty[WIIU_DISPLAYS];

void sceGuEnable(int state) { if (state == GU_TEXTURE_2D) textured = true; }
void sceGuDisable(int state) { if (state == GU_TEXTURE_2D) textured = false; }

static void set_display_clip(int d, const SDL_Rect *clip)
{
    const SDL_Rect bounds = {
        0, 0,
        d == WIIU_DISPLAY_DRC ? WIIU_DRC_W : WIIU_TV_W,
        d == WIIU_DISPLAY_DRC ? WIIU_DRC_H : WIIU_TV_H,
    };
    SDL_Rect visible;
    clip_empty[d] = !SDL_IntersectRect(&bounds, clip, &visible);
    // Empty menu clips are possible during transitions. Skip their draws
    // without giving SDL/GX2 an empty or out-of-bounds scissor.
    SDL_RenderSetClipRect(renderers[d], clip_empty[d] ? NULL : &visible);
}

void sceGuScissor(int left, int top, int width, int height)
{
    SDL_Rect r = { left, top, width, height };
    set_display_clip(display, &r);
    if (mirroring()) {
        int x0 = (int)(left * mirror_a + mirror_bx), y0 = (int)(top * mirror_a + mirror_by);
        int x1 = (int)((left + width) * mirror_a + mirror_bx + 0.999f);
        int y1 = (int)((top + height) * mirror_a + mirror_by + 0.999f);
        SDL_Rect m = { x0, y0, x1 - x0, y1 - y0 };
        set_display_clip(WIIU_DISPLAY_DRC, &m);
    }
}

static SDL_BlendFactor blend_factor(int factor, unsigned constant)
{
    switch (factor) {
    case GU_SRC_ALPHA: return SDL_BLENDFACTOR_SRC_ALPHA;
    case GU_ONE_MINUS_SRC_ALPHA: return SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case GU_DST_ALPHA: return SDL_BLENDFACTOR_DST_ALPHA;
    case GU_ONE_MINUS_DST_ALPHA: return SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case GU_SRC_COLOR: return SDL_BLENDFACTOR_SRC_COLOR;
    case GU_DST_COLOR: return SDL_BLENDFACTOR_DST_COLOR;
    case GU_ONE_MINUS_SRC_COLOR: return SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case GU_ONE_MINUS_DST_COLOR: return SDL_BLENDFACTOR_ONE_MINUS_DST_COLOR;
    default: return constant ? SDL_BLENDFACTOR_ONE : SDL_BLENDFACTOR_ZERO;
    }
}

void sceGuBlendFunc(int op, int src, int dst, unsigned sf, unsigned df)
{
    SDL_BlendFactor s = blend_factor(src, sf), d = blend_factor(dst, df);
    SDL_BlendOperation o = op == GU_REVERSE_SUBTRACT ? SDL_BLENDOPERATION_REV_SUBTRACT
                         : op == GU_SUBTRACT ? SDL_BLENDOPERATION_SUBTRACT : SDL_BLENDOPERATION_ADD;
    // the usual two first: every renderer has them
    if (o == SDL_BLENDOPERATION_ADD && s == SDL_BLENDFACTOR_SRC_ALPHA && d == SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA)
        blend = SDL_BLENDMODE_BLEND;
    else if (o == SDL_BLENDOPERATION_ADD && s == SDL_BLENDFACTOR_SRC_ALPHA && d == SDL_BLENDFACTOR_ONE)
        blend = SDL_BLENDMODE_ADD;
    else
        blend = SDL_ComposeCustomBlendMode(s, d, o, s, d, o);
}

void sceGuClearColor(unsigned color)
{
    clear_rgba[0] = color & 0xff;
    clear_rgba[1] = (color >> 8) & 0xff;
    clear_rgba[2] = (color >> 16) & 0xff;
    clear_rgba[3] = (color >> 24) & 0xff;
}

// fills the scissor rectangle (SDL_RenderClear would ignore it)
static void clear_on(int d)
{
    if (clip_empty[d]) return;
    SDL_Renderer *r = renderers[d];
    SDL_Rect clip;
    SDL_RenderGetClipRect(r, &clip);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, clear_rgba[0], clear_rgba[1], clear_rgba[2], clear_rgba[3]);
    if (SDL_RectEmpty(&clip))
        SDL_RenderFillRect(r, NULL);
    else
        SDL_RenderFillRect(r, &clip);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

void sceGuClear(int flags)
{
    (void)flags;
    if (on_tv())
        clear_on(display);
    if (mirroring())
        clear_on(WIIU_DISPLAY_DRC);
}

/* ------------------------------------------------------------------------ */
/* textures                                                                 */

typedef struct {
    const void *pixels;
    const void *clut;
    int width, height, format, swizzled;
    SDL_Texture *copy[WIIU_DISPLAYS];
} Texture;

#define MAX_TEXTURES 512
static Texture textures[MAX_TEXTURES];
static int texture_count;

static int tex_format, tex_swizzled, tex_filter = GU_LINEAR;
static const void *tex_clut;
static Texture *current;

void sceGuTexMode(int format, int mip, int a, int swizzled)
{
    (void)mip; (void)a;
    tex_format = format;
    tex_swizzled = swizzled;
}

void sceGuClutLoad(int blocks, void *palette)
{
    (void)blocks;
    tex_clut = palette;
}

void platform_invalidate_textures(void) {}

void wiiu_gfx_forget(const void *pixels)
{
    if (platform_closing())
        return; // closing: SDL_Quit frees the textures with their renderers
    for (int i = 0; i < texture_count; i++) {
        if (textures[i].pixels != pixels)
            continue;
        for (int d = 0; d < WIIU_DISPLAYS; d++)
            if (textures[i].copy[d])
                SDL_DestroyTexture(textures[i].copy[d]);
        if (current == &textures[i])
            current = NULL;
        textures[i] = textures[--texture_count];
        if (current == &textures[texture_count])
            current = &textures[i];
        i--;
    }
}

void sceGuTexImage(int level, int width, int height, int stride, void *pixels)
{
    (void)level; (void)stride;
    for (int i = 0; i < texture_count; i++) {
        Texture *t = &textures[i];
        if (t->pixels == pixels && t->width == width && t->height == height &&
            t->format == tex_format && (tex_format != GU_PSM_T8 || t->clut == tex_clut)) {
            current = t;
            return;
        }
    }
    if (texture_count == MAX_TEXTURES) {
        current = NULL;
        return;
    }
    current = &textures[texture_count++];
    *current = (Texture){ pixels, tex_clut, width, height, tex_format, tex_swizzled, { NULL } };
}

void sceGuTexFilter(int min, int mag)
{
    (void)min;
    tex_filter = mag;
}

// texel (x, y) of a page stored in 16-byte x 8-line blocks
static inline size_t swizzled_offset(int x_bytes, int y, int width_bytes)
{
    int bx = x_bytes / 16, by = y / 8;
    return ((size_t)by * (width_bytes / 16) + bx) * 128 + (y % 8) * 16 + x_bytes % 16;
}

// the page as RGBA8 bytes, whatever its format
static Uint8 *to_rgba(const Texture *t)
{
    int w = t->width, h = t->height;
    int bpp = t->format == GU_PSM_T8 ? 1 : t->format == GU_PSM_4444 ? 2 : 4;
    const Uint8 *src = t->pixels;
    Uint8 *out = malloc((size_t)w * h * 4);
    if (!out)
        return NULL;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t o = t->swizzled ? swizzled_offset(x * bpp, y, w * bpp) : ((size_t)y * w + x) * bpp;
            Uint8 *d = out + ((size_t)y * w + x) * 4;
            if (bpp == 4) {
                memcpy(d, src + o, 4);
            } else if (bpp == 2) {
                // RGBA4444, big-endian: rrrrgggg bbbbaaaa
                Uint8 hi = src[o], lo = src[o + 1];
                d[0] = (hi >> 4) * 17; d[1] = (hi & 15) * 17;
                d[2] = (lo >> 4) * 17; d[3] = (lo & 15) * 17;
            } else {
                const Uint8 *c = (const Uint8 *)t->clut + src[o] * 4;
                memcpy(d, c, 4);
            }
        }
    }
    return out;
}

static SDL_Texture *texture_on_display(Texture *t, int d)
{
    if (t->copy[d])
        return t->copy[d];
    Uint8 *rgba = to_rgba(t);
    if (!rgba)
        return NULL;
    SDL_Texture *tex = SDL_CreateTexture(renderers[d], SDL_PIXELFORMAT_RGBA32,
                                         SDL_TEXTUREACCESS_STATIC, t->width, t->height);
    if (tex)
        SDL_UpdateTexture(tex, NULL, rgba, t->width * 4);
    free(rgba);
    t->copy[d] = tex;
    return tex;
}

/* ------------------------------------------------------------------------ */
/* drawing                                                                  */

#define MAX_BATCH 4096
static SDL_Vertex batch[MAX_BATCH];

// where the vertices land: x * pos_a + pos_bx, y * pos_a + pos_by
static float pos_a = 1, pos_bx, pos_by;

static inline void put(SDL_Vertex *out, const Vertex *v, float us, float vs)
{
    out->position.x = v->x * pos_a + pos_bx;
    out->position.y = v->y * pos_a + pos_by;
    out->color.r = v->color & 0xff;
    out->color.g = (v->color >> 8) & 0xff;
    out->color.b = (v->color >> 16) & 0xff;
    out->color.a = v->color >> 24;
    out->tex_coord.x = v->u * us;
    out->tex_coord.y = v->v * vs;
}

static void draw_on(int d, int primitive, int count, const Vertex *v)
{
    if (clip_empty[d]) return;
    SDL_Renderer *r = renderers[d];
    SDL_Texture *tex = NULL;
    float us = 1, vs = 1;
    int n = 0;

    if (textured && current) {
        tex = texture_on_display(current, d);
        if (tex) {
            us = 1.0f / current->width;
            vs = 1.0f / current->height;
            SDL_SetTextureScaleMode(tex, tex_filter == GU_LINEAR ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
            SDL_SetTextureBlendMode(tex, blend);
        }
    }
    if (!tex)
        SDL_SetRenderDrawBlendMode(r, blend);

    for (int i = 0; i < count; ) {
        if (n + 6 > MAX_BATCH) {
            SDL_RenderGeometry(r, tex, batch, n, NULL, 0);
            n = 0;
        }
        if (primitive == GU_SPRITES) {
            if (i + 1 >= count) break;
            // two corners: top left and bottom right
            const Vertex *a = &v[i], *b = &v[i + 1];
            Vertex tr = *b, bl = *b;
            tr.y = a->y; tr.v = a->v;
            bl.x = a->x; bl.u = a->u;
            put(&batch[n++], a, us, vs); put(&batch[n++], &tr, us, vs); put(&batch[n++], b, us, vs);
            put(&batch[n++], a, us, vs); put(&batch[n++], b, us, vs); put(&batch[n++], &bl, us, vs);
            i += 2;
        } else if (primitive == GU_QUADS) {
            if (i + 3 >= count) break;
            put(&batch[n++], &v[i], us, vs); put(&batch[n++], &v[i + 1], us, vs); put(&batch[n++], &v[i + 2], us, vs);
            put(&batch[n++], &v[i], us, vs); put(&batch[n++], &v[i + 2], us, vs); put(&batch[n++], &v[i + 3], us, vs);
            i += 4;
        } else {
            if (i + 2 >= count) break;
            put(&batch[n++], &v[i], us, vs); put(&batch[n++], &v[i + 1], us, vs); put(&batch[n++], &v[i + 2], us, vs);
            i += 3;
        }
    }
    if (n)
        SDL_RenderGeometry(r, tex, batch, n, NULL, 0);
    if (!tex)
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

void sceGuDrawArray(int primitive, int format, int count, const void *indices, const void *vertices)
{
    (void)format; (void)indices;
    if (on_tv())
        draw_on(display, primitive, count, vertices);
    if (mirroring()) {
        pos_a = mirror_a; pos_bx = mirror_bx; pos_by = mirror_by;
        draw_on(WIIU_DISPLAY_DRC, primitive, count, vertices);
        pos_a = 1; pos_bx = pos_by = 0;
    }
}
