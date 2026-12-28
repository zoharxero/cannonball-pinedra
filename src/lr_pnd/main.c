/* lr_pnd: a generic libretro frontend for Pinedra GPU (MiSTer).
 *
 * Loads a libretro core (.so) with dlopen and calls retro_run() once a frame.
 * Use: lr_pnd <core.so> <content> [system=dir] [save=dir] [log=path] [audio_ms=N] [frames=N]
 *             [fps_log=1] [exit_f12=1] [vthread=1] [gpu=1] [opt.<option>=<value>]
 * Video: an RGB565 texture through SDL2 (the "pinedra" driver), the GPU scales it; with gpu=1 and a core that
 * hands over its sprite list (Cannonball, patches/0002) the sprites are drawn by the GPU from a texture cache.
 * Audio: SDL2's queue. Gamepad: the keys Pinedra makes from PND_PAD_KEYS.
 * The content path need not exist: only its folder is used (where the core finds its ROMs).
 *
 * SDL2 is loaded with dlopen: the core carries its own SDL 1.2 (sdl-libretro) with the same names
 * (SDL_Init...), and linking the real SDL2 here would mix them.
 *
 * Derived from the libretro frontend of rossops/BennuGD_MiSTer (GPL-2.0, github.com/rossops/BennuGD_MiSTer):
 * the same split of the libretro environment and the same way out. This file is under the GPL-2.0 too
 * (COPYING). Comments and log lines from here on are in Spanish in places: they are the author's working language.
 */
#define _GNU_SOURCE
#include "libretro.h"
#include <sys/stat.h>
#include <SDL.h>
#include <dlfcn.h>
#include <errno.h>
#include <libgen.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <ucontext.h>
#include <time.h>
#include <unistd.h>

/* ---- SDL2 por dlopen ------------------------------------------------------------------ */
#define SDL_FUNCS(X) \
    X(SDL_Init) X(SDL_Quit) X(SDL_GetError) X(SDL_SetHint) X(SDL_CreateWindow) X(SDL_DestroyWindow) \
    X(SDL_CreateRenderer) X(SDL_DestroyRenderer) X(SDL_CreateTexture) X(SDL_DestroyTexture) \
    X(SDL_UpdateTexture) X(SDL_RenderClear) X(SDL_RenderCopy) X(SDL_RenderPresent) \
    X(SDL_RenderSetLogicalSize) X(SDL_ShowCursor) X(SDL_PollEvent) X(SDL_OpenAudioDevice) \
    X(SDL_CloseAudioDevice) X(SDL_PauseAudioDevice) X(SDL_QueueAudio) X(SDL_GetQueuedAudioSize) \
    X(SDL_ClearQueuedAudio) X(SDL_InitSubSystem) X(SDL_GameControllerOpen) X(SDL_GameControllerClose) \
    X(SDL_RenderReadPixels) X(SDL_SetRenderTarget) X(SDL_RenderCopyEx) X(SDL_SetTextureBlendMode) X(SDL_RenderSetClipRect)
#define X(n) static __typeof__(&n) p_##n;
SDL_FUNCS(X)
#undef X
static int sdl_load(void)
{
    const char *names[] = { getenv("PND_SDL2"), "libSDL2-2.0.so.0", "libSDL2.so", NULL };
    void *h = NULL;
    for (int i = 0; i < 3 && !h; i++) if (names[i]) h = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (!h) { fprintf(stderr, "no se pudo cargar SDL2: %s\n", dlerror()); return -1; }
#define X(n) if (!(p_##n = (__typeof__(&n))dlsym(h, #n))) { fprintf(stderr, "falta %s en SDL2\n", #n); return -1; }
    SDL_FUNCS(X)
#undef X
    return 0;
}

#define SDL_Init p_SDL_Init
#define SDL_Quit p_SDL_Quit
#define SDL_GetError p_SDL_GetError
#define SDL_SetHint p_SDL_SetHint
#define SDL_CreateWindow p_SDL_CreateWindow
#define SDL_DestroyWindow p_SDL_DestroyWindow
#define SDL_CreateRenderer p_SDL_CreateRenderer
#define SDL_DestroyRenderer p_SDL_DestroyRenderer
#define SDL_CreateTexture p_SDL_CreateTexture
#define SDL_DestroyTexture p_SDL_DestroyTexture
#define SDL_UpdateTexture p_SDL_UpdateTexture
#define SDL_RenderClear p_SDL_RenderClear
#define SDL_RenderCopy p_SDL_RenderCopy
#define SDL_RenderPresent p_SDL_RenderPresent
#define SDL_RenderSetLogicalSize p_SDL_RenderSetLogicalSize
#define SDL_ShowCursor p_SDL_ShowCursor
#define SDL_PollEvent p_SDL_PollEvent
#define SDL_OpenAudioDevice p_SDL_OpenAudioDevice
#define SDL_CloseAudioDevice p_SDL_CloseAudioDevice
#define SDL_PauseAudioDevice p_SDL_PauseAudioDevice
#define SDL_QueueAudio p_SDL_QueueAudio
#define SDL_GetQueuedAudioSize p_SDL_GetQueuedAudioSize
#define SDL_ClearQueuedAudio p_SDL_ClearQueuedAudio
#define SDL_InitSubSystem p_SDL_InitSubSystem
#define SDL_GameControllerOpen p_SDL_GameControllerOpen
#define SDL_GameControllerClose p_SDL_GameControllerClose
#define SDL_RenderReadPixels p_SDL_RenderReadPixels
#define SDL_SetRenderTarget p_SDL_SetRenderTarget
#define SDL_RenderCopyEx p_SDL_RenderCopyEx
#define SDL_SetTextureBlendMode p_SDL_SetTextureBlendMode
#define SDL_RenderSetClipRect p_SDL_RenderSetClipRect


/* ---- nucleo por dlopen ----------------------------------------------------------------- */
#define CORE_FUNCS(X) \
    X(retro_set_environment) X(retro_set_video_refresh) X(retro_set_audio_sample) \
    X(retro_set_audio_sample_batch) X(retro_set_input_poll) X(retro_set_input_state) \
    X(retro_init) X(retro_deinit) X(retro_get_system_info) X(retro_get_system_av_info) \
    X(retro_load_game) X(retro_unload_game) X(retro_run) \
    X(retro_serialize_size) X(retro_serialize) X(retro_unserialize)
#define X(n) static __typeof__(&n) c_##n;
CORE_FUNCS(X)
#undef X
/* extension opcional de Cannonball (nuestra): indices de paleta en bruto, convertidos en el hilo de video */
static int *raw_flag, *mt_flag, *gpu_flag;
/* lista de sprites del nucleo (misma disposicion que sprdraw de hwsprites.h) */
typedef struct sprdraw {
    int32_t top, height, ydelta, vzoom, xpos, xdelta, hzoom, srcrows;
    uint32_t addr; int32_t pitch, bank, flipread, shadow, color, x1, x2;
} sprdraw;
enum { SPR_MAX = 128 };
static const sprdraw *(*spr_get)(int *);
static const uint16_t *(*text_get)(void);
static int (*spr_decode)(const sprdraw *, uint8_t *, int, int, uint16_t *);
static const uint32_t *(*pal_get)(unsigned *count);
static int raw_on;
static int core_load(const char *path)
{
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) { fprintf(stderr, "no se pudo cargar el nucleo %s: %s\n", path, dlerror()); return -1; }
#define X(n) if (!(c_##n = (__typeof__(&n))dlsym(h, #n))) { fprintf(stderr, "falta %s en el nucleo\n", #n); return -1; }
    CORE_FUNCS(X)
#undef X
    raw_flag = (int *)dlsym(h, "cannonball_raw_output");
    mt_flag = (int *)dlsym(h, "cannonball_mt");
    gpu_flag = (int *)dlsym(h, "cannonball_gpu");
    spr_get = (const sprdraw *(*)(int *))dlsym(h, "cannonball_get_sprites");
    text_get = (const uint16_t *(*)(void))dlsym(h, "cannonball_get_text");
    spr_decode = (int (*)(const sprdraw *, uint8_t *, int, int, uint16_t *))dlsym(h, "cannonball_decode_sprite");
    pal_get = (const uint32_t *(*)(unsigned *))dlsym(h, "cannonball_get_palette");
    return 0;
}

/* ---- estado ---------------------------------------------------------------------------- */
static struct {
    char *core, *game, *log, *sysdir, *savedir;
    int exit_f12, vthread;
    char *prof, *capture, *loadstate;
    int framehash, mt, gpu; long dumpf; char *dumpfile;
    int audio_ms, frames, fps_log;
    struct { char *key, *val; } vars[32];
    int nvars;
} opt = { .audio_ms = 90 };

static FILE *logfile;
static struct retro_system_av_info av;
static char game_dir[1024];
static enum retro_pixel_format pixfmt = RETRO_PIXEL_FORMAT_RGB565;
static volatile sig_atomic_t stop;
static retro_audio_callback_t core_mix;

static void host_log(const char *fmt, ...)
{
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    FILE *f = logfile ? logfile : stderr;
    fprintf(f, "[%6ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fflush(f);
}
static void core_log(enum retro_log_level level, const char *fmt, ...)
{
    if (level == RETRO_LOG_DEBUG) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    size_t n = strlen(buf);
    if (n && buf[n - 1] == '\n') buf[n - 1] = 0;
    host_log("core: %s", buf);
}
static void set_var(const char *k, const char *v)
{
    for (int i = 0; i < opt.nvars; i++) if (!strcmp(opt.vars[i].key, k)) { opt.vars[i].val = strdup(v); return; }
    if (opt.nvars < 32) { opt.vars[opt.nvars].key = strdup(k); opt.vars[opt.nvars].val = strdup(v); opt.nvars++; }
}
static const char *get_var(const char *k)
{
    for (int i = 0; i < opt.nvars; i++) if (!strcmp(opt.vars[i].key, k)) return opt.vars[i].val;
    return NULL;
}

/* ---- video ----------------------------------------------------------------------------- */
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static unsigned tex_w, tex_h; static int gcur_lw;
static unsigned long vframes;
static long present_us;   /* tiempo en SDL_RenderPresent (espera de vsync): no es del nucleo */

static int video_init(void)
{
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, getenv("BGD_SMOOTH") ? "linear" : "nearest");
    win = SDL_CreateWindow("BennuGD", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!win) { host_log("SDL_CreateWindow: %s", SDL_GetError()); return -1; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) { host_log("SDL_CreateRenderer: %s", SDL_GetError()); return -1; }
    SDL_ShowCursor(SDL_DISABLE);
    return 0;
}
static void tex_ensure(unsigned w, unsigned h, enum retro_pixel_format fmt, float ar)
{
    if (w == tex_w && h == tex_h && tex) return;
    if (tex) SDL_DestroyTexture(tex);
    tex = SDL_CreateTexture(ren, fmt == RETRO_PIXEL_FORMAT_XRGB8888 ? SDL_PIXELFORMAT_RGB888 : SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
    if (!tex) { host_log("SDL_CreateTexture %ux%u: %s", w, h, SDL_GetError()); return; }
    tex_w = w; tex_h = h;
    {   int lw = ar > 0.1f ? (int)(h * ar + 0.5f) : (int)w;   /* el nucleo manda: p. ej. 4:3 con pixeles no cuadrados */
        gcur_lw = lw; SDL_RenderSetLogicalSize(ren, lw, (int)h); }           /* franjas negras si la pantalla no es de la misma proporcion */
    host_log("video: textura %ux%u, formato %s, aspecto %.3f", w, h, fmt == RETRO_PIXEL_FORMAT_XRGB8888 ? "XRGB8888" : "RGB565", ar);
}
static void pump_events(void);

/* Con vthread=1 el hilo de video crea la ventana, procesa los eventos y presenta en cada vsync;
 * retro_run solo copia el fotograma. Tres buffers: el que se esta escribiendo, el ultimo listo y el que se sube. */
struct vbuf { unsigned char *p; size_t cap; unsigned w, h; size_t pitch; enum retro_pixel_format fmt; float ar; int raw; unsigned palN; uint16_t pal[16384]; int gpu, nspr; long fno; sprdraw spr[SPR_MAX]; uint16_t *text; size_t textcap; };
static struct vbuf vb[3];
static int vb_latest = -1, vb_busy = -1;
static int gpu_on; static long g_frame; static int dump_done;
static pthread_mutex_t vmx = PTHREAD_MUTEX_INITIALIZER;
static pthread_t vth;
static volatile int vquit, vready, vfail;
static unsigned long v_pres, v_fresh;
static uint32_t fh_chain; static unsigned long fh_frames;
static volatile unsigned long v_tick;      /* +1 cuando vuelve cada vsync: marca el ritmo del hilo principal */

static void video_present(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (opt.vthread) {
        int i;
        if (!data) return;                      /* el juego repite el fotograma: el hilo sigue mostrando el ultimo */
        if (opt.framehash) {   /* FNV-1a de los datos (indices en bruto), encadenado entre fotogramas */
            const uint32_t *q = data; size_t m = (size_t)h * pitch / 4, t;
            static uint32_t chain = 2166136261u;
            for (t = 0; t < m; t++) { chain ^= q[t]; chain *= 16777619u; }
            fh_chain = chain; fh_frames++;
        }
        pthread_mutex_lock(&vmx);
        for (i = 0; i < 3; i++) if (i != vb_latest && i != vb_busy) break;
        pthread_mutex_unlock(&vmx);
        if ((size_t)h * pitch > vb[i].cap) { free(vb[i].p); vb[i].cap = (size_t)h * pitch; vb[i].p = malloc(vb[i].cap); }
        memcpy(vb[i].p, data, (size_t)h * pitch);
        if (raw_on) {   /* instantanea de la paleta (RGB565): puede cambiar en el fotograma siguiente */
            unsigned n, k; const uint32_t *p = pal_get(&n);
            if (n > 16384) n = 16384;
            for (k = 0; k < n; k++) vb[i].pal[k] = (uint16_t)p[k];
            vb[i].palN = n; vb[i].raw = 1;
        } else vb[i].raw = 0;
        if (gpu_on) {
            int n; const sprdraw *sp = spr_get(&n); size_t tb = (size_t)w * h * 2;
            if (n > SPR_MAX) n = SPR_MAX;
            memcpy(vb[i].spr, sp, (size_t)n * sizeof(sprdraw)); vb[i].nspr = n;
            if (tb > vb[i].textcap) { free(vb[i].text); vb[i].text = malloc(tb); vb[i].textcap = tb; }
            memcpy(vb[i].text, text_get(), tb); vb[i].gpu = 1;
        } else vb[i].gpu = 0;
        vb[i].fno = g_frame;
        vb[i].w = w; vb[i].h = h; vb[i].pitch = pitch; vb[i].fmt = pixfmt; vb[i].ar = av.geometry.aspect_ratio;
        pthread_mutex_lock(&vmx); vb_latest = i; pthread_mutex_unlock(&vmx);
        vframes++;
        return;
    }
    tex_ensure(w, h, pixfmt, av.geometry.aspect_ratio);
    if (!tex) return;
    if (data) SDL_UpdateTexture(tex, NULL, data, (int)pitch);   /* data NULL: el juego repite el fotograma */
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    {   struct timespec p0, p1; clock_gettime(CLOCK_MONOTONIC, &p0);
        SDL_RenderPresent(ren);
        clock_gettime(CLOCK_MONOTONIC, &p1);
        present_us += (p1.tv_sec - p0.tv_sec) * 1000000L + (p1.tv_nsec - p0.tv_nsec) / 1000; }
    vframes++;
}

/* ---- sprites en la GPU: cache de texturas decodificadas y composicion en una textura de 398x224 ---- */
struct gtex { int next; int used_f; SDL_Texture *t; int tw, th, w, rows; unsigned long last; uint16_t pmax[512];
              int bank, flipread, shadow, color; uint32_t addr; int32_t pitch; uint16_t pal[16]; };
#define GT_MAX 1600
#define GT_HB 4096
static int gt_head[GT_HB]; static int gt_hinit;
static struct gtex gt[GT_MAX]; static int gt_n; static size_t gt_bytes;
static unsigned long gt_fail;
static long gt_build_us, gt_text_us, gt_text_rows;
static long now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000L + t.tv_nsec / 1000; }
static unsigned long gt_frame, gt_new, gt_rebuild, gt_evict, gt_draws, gt_us, gt_frames;
static SDL_Texture *gtgt, *gttext;
static int pow2(int v) { int p = 8; while (p < v) p <<= 1; return p; }
static uint32_t c565(uint16_t c)
{
    unsigned r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    return 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}
static void gt_build(struct gtex *e, const sprdraw *d, const uint16_t *pal, unsigned palN)
{
    static uint8_t idx[512 * 512]; static uint32_t px[512 * 512];
    int stride = 512, rows = e->th, x, y, w;
    uint32_t col[16];
    for (x = 0; x < 16; x++) { unsigned k = (unsigned)d->color + x; col[x] = k < palN ? c565(pal[k]) : 0xFF000000u; e->pal[x] = k < palN ? pal[k] : 0; }
    {   uint16_t rl[512]; int r, m = 0;
        sprdraw dd = *d; dd.srcrows = rows;   /* toda la altura de la textura: la cache sirve tambien cuando el sprite se pide mas alto */
        spr_decode(&dd, idx, stride, rows, rl);
        for (r = 0; r < rows; r++) { if (rl[r] > m) m = rl[r]; e->pmax[r] = (uint16_t)m; }
        w = m > e->tw ? e->tw : m; }
    e->w = w;
    for (y = 0; y < rows; y++) {
        const uint8_t *r = idx + (size_t)y * stride; uint32_t *o = px + (size_t)y * e->tw;
        for (x = 0; x < w; x++) {
            unsigned p = r[x];
            uint32_t c = (p == 0 || p == 15) ? 0 : (d->shadow && p == 10) ? 0x5E000000u : col[p];
            o[x] = c;
        }
        for (; x < e->tw; x++) o[x] = 0;
    }
    SDL_UpdateTexture(e->t, NULL, px, e->tw * 4);
}
static void gt_evict1(int v)
{
    struct gtex *x = &gt[v];
    unsigned hb = (x->addr * 2654435761u ^ (unsigned)x->bank * 40503u ^ (unsigned)x->pitch * 9973u ^ (unsigned)x->color * 7919u ^ (unsigned)(x->flipread * 2 + x->shadow) * 131u) % GT_HB;
    int *pp = &gt_head[hb];
    while (*pp >= 0 && *pp != v) pp = &gt[*pp].next;
    if (*pp == v) *pp = x->next;
    gt_bytes -= (size_t)x->tw * x->th * 4; if (x->t) SDL_DestroyTexture(x->t); x->t = NULL; x->used_f = 0; gt_evict++;
}
static struct gtex *gt_get_(const sprdraw *d, const uint16_t *pal, unsigned palN);
static struct gtex *gt_get(const sprdraw *d, const uint16_t *pal, unsigned palN)
{ long t = now_us(); struct gtex *e = gt_get_(d, pal, palN); gt_build_us += now_us() - t; return e; }
static struct gtex *gt_get_(const sprdraw *d, const uint16_t *pal, unsigned palN)
{
    int i, free_i = -1; struct gtex *e = NULL;
    int rows = d->srcrows > 512 ? 512 : d->srcrows;
    unsigned hb = (d->addr * 2654435761u ^ (unsigned)d->bank * 40503u ^ (unsigned)d->pitch * 9973u ^ (unsigned)d->color * 7919u ^ (unsigned)(d->flipread * 2 + d->shadow) * 131u) % GT_HB;
    if (!gt_hinit) { for (i = 0; i < GT_HB; i++) gt_head[i] = -1; gt_hinit = 1; }
    for (i = gt_head[hb]; i >= 0; i = gt[i].next) {
        struct gtex *c = &gt[i];
        if (c->addr == d->addr && c->bank == d->bank && c->pitch == d->pitch && c->flipread == d->flipread &&
            c->shadow == d->shadow && c->color == d->color) { e = c; break; }
    }
    for (i = 0; i < gt_n && free_i < 0; i++) if (!gt[i].used_f) free_i = i;
    if (e) {
        int stale = 0, x;
        for (x = 0; x < 16; x++) { unsigned k = (unsigned)d->color + x; if (e->pal[x] != (k < palN ? pal[k] : 0)) { stale = 1; break; } }
        if (rows > e->th) {   /* hace falta mas alto: se rehace */
            gt_bytes -= (size_t)e->tw * e->th * 4; SDL_DestroyTexture(e->t); e->t = NULL;
            e->th = pow2(rows);
            {   static uint8_t tmp2[512 * 512]; uint16_t rl2[512]; int r2, m2 = 0; sprdraw dd2 = *d; dd2.srcrows = e->th;
                spr_decode(&dd2, tmp2, 512, e->th, rl2);
                for (r2 = 0; r2 < e->th; r2++) if (rl2[r2] > m2) m2 = rl2[r2];
                e->tw = pow2(m2 > 0 ? m2 : 8); }
            e->t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, e->tw, e->th);
            if (!e->t) { e->used_f = 0; return NULL; }
            SDL_SetTextureBlendMode(e->t, SDL_BLENDMODE_BLEND);
            gt_bytes += (size_t)e->tw * e->th * 4; stale = 1;
        }
        if (stale) { gt_build(e, d, pal, palN); gt_rebuild++; }
        e->last = gt_frame; return e;
    }
    /* nueva: hace sitio si la cache pesa demasiado (se expulsa la menos reciente que no sea de este fotograma) */
    while (gt_bytes > (size_t)28 << 20) {
        int v = -1; unsigned long best = ~0ul;
        for (i = 0; i < gt_n; i++) if (gt[i].used_f && gt[i].last < gt_frame && gt[i].last < best) { best = gt[i].last; v = i; }
        if (v < 0) break;
        gt_evict1(v);
        if (free_i < 0) free_i = v;
    }
    if (free_i < 0 && gt_n >= GT_MAX) {   /* tabla llena: expulsa la menos reciente que no sea de este fotograma */
        int v = -1; unsigned long best = ~0ul;
        for (i = 0; i < gt_n; i++) if (gt[i].used_f && gt[i].last < gt_frame && gt[i].last < best) { best = gt[i].last; v = i; }
        if (v < 0) return NULL;
        gt_evict1(v); free_i = v;
    }
    if (free_i < 0) free_i = gt_n++;
    e = &gt[free_i]; memset(e, 0, sizeof *e);
    e->addr = d->addr; e->bank = d->bank; e->pitch = d->pitch; e->flipread = d->flipread; e->shadow = d->shadow; e->color = d->color;
    e->th = pow2(rows);
    e->tw = 512;                       /* se ajusta tras decodificar: primero un ancho provisional */
    {   /* ancho real: decodifica una vez con el ancho maximo para medirlo */
        static uint8_t tmp[512 * 512]; uint16_t rl[512]; int r, m = 0;
        sprdraw dd = *d; dd.srcrows = e->th;
        spr_decode(&dd, tmp, 512, e->th, rl);
        for (r = 0; r < e->th; r++) if (rl[r] > m) m = rl[r];
        e->tw = pow2(m > 0 ? m : 8);
    }
    e->t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, e->tw, e->th);
    if (!e->t) { host_log("gpu: textura %dx%d: %s", e->tw, e->th, SDL_GetError()); gt_fail++; return NULL; }
    SDL_SetTextureBlendMode(e->t, SDL_BLENDMODE_BLEND);
    gt_bytes += (size_t)e->tw * e->th * 4;
    e->used_f = 1; e->last = gt_frame; e->next = gt_head[hb]; gt_head[hb] = free_i;
    gt_build(e, d, pal, palN); gt_new++;
    return e;
}
static void dump_ppm(const uint32_t *argb, int w, int h)
{
    FILE *f = fopen(opt.dumpfile, "wb"); int k;
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (k = 0; k < w * h; k++) { unsigned char c[3] = { (argb[k] >> 16) & 255, (argb[k] >> 8) & 255, argb[k] & 255 }; fwrite(c, 1, 3, f); }
    fclose(f); dump_done = 1; host_log("volcado del fotograma en %s", opt.dumpfile);
}
static void gpu_compose(struct vbuf *b)
{
    struct timespec t0, t1; int k, w = (int)b->w, h = (int)b->h;
    const uint16_t *pal = b->pal; unsigned palN = b->palN; SDL_Rect clip; size_t n, q;
    static uint32_t *tpx; static uint16_t *tprev; static size_t tcap; static int tforce = 1; static uint32_t tpal_hash;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    gt_frame++;
    {   static int gt_w, gt_h;   /* el nucleo cambia de 398x224 a 320x224 (panoramico <-> 4:3): rehacer las texturas */
        if (gtgt && (gt_w != w || gt_h != h)) {
            SDL_DestroyTexture(gtgt); SDL_DestroyTexture(gttext); gtgt = NULL; gttext = NULL; tforce = 1;
            host_log("gpu: cambio de tamano %dx%d -> %dx%d, texturas de composicion nuevas", gt_w, gt_h, w, h);
        }
        gt_w = w; gt_h = h;
    }
    if (!gtgt) {
        gtgt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        gttext = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!gtgt || !gttext) { host_log("gpu: sin texturas de composicion: %s", SDL_GetError()); gtgt = NULL; return; }
        SDL_SetTextureBlendMode(gttext, SDL_BLENDMODE_BLEND);
        host_log("gpu: composicion en textura %dx%d", w, h);
    }
    {   long tt = now_us();
    /* capa de texto: indices -> ARGB (0 = transparente) */
    n = (size_t)w * h;
    if (n > tcap) { free(tpx); free(tprev); tpx = malloc(n * 4); tprev = calloc(n, 2); tcap = n; tforce = 1; }
    {   /* solo las filas que cambian: el texto casi nunca se mueve */
        uint32_t hsh = 2166136261u; unsigned u; int y, y0 = -1;
        for (u = 0; u < palN; u++) { hsh ^= pal[u]; hsh *= 16777619u; }
        if (hsh != tpal_hash) { tpal_hash = hsh; tforce = 1; }
        for (y = 0; y <= h; y++) {
            int dirty = 0;
            if (y < h) {
                const uint16_t *row = b->text + (size_t)y * w; uint16_t *pr = tprev + (size_t)y * w;
                if (tforce || memcmp(row, pr, (size_t)w * 2)) {
                    uint32_t *o = tpx + (size_t)y * w; int x;
                    for (x = 0; x < w; x++) { unsigned v = row[x]; o[x] = (v && v < palN) ? c565(pal[v]) : 0; }
                    memcpy(pr, row, (size_t)w * 2); dirty = 1;
                }
            }
            if (dirty && y0 < 0) y0 = y;
            if (!dirty && y0 >= 0) {
                SDL_Rect r; r.x = 0; r.y = y0; r.w = w; r.h = y - y0;
                SDL_UpdateTexture(gttext, &r, tpx + (size_t)y0 * w, w * 4); gt_text_rows += y - y0; y0 = -1;
            }
        }
        tforce = 0;
    }
    gt_text_us += now_us() - tt; }
    SDL_RenderSetLogicalSize(ren, 0, 0);
    SDL_SetRenderTarget(ren, gtgt);
    SDL_RenderCopy(ren, tex, NULL, NULL);                         /* fondo (sin sprites ni texto) */
    clip.x = 0; clip.y = 0; clip.w = w; clip.h = h;
    SDL_RenderSetClipRect(ren, &clip);
    for (k = 0; k < b->nspr; k++) {
        const sprdraw *d = &b->spr[k]; struct gtex *e = gt_get(d, pal, palN);
        SDL_Rect src, dst; int flip = 0, wd, hz = d->hzoom;
        int sr, sw;
        if (!e) continue;
        if (d->x1 != clip.x || d->x2 != clip.x + clip.w) { clip.x = d->x1; clip.w = d->x2 - d->x1; SDL_RenderSetClipRect(ren, &clip); }
        sr = d->srcrows > e->th ? e->th : d->srcrows;
        sw = e->pmax[sr - 1];
        if (sw > e->tw) sw = e->tw;
        if (sw <= 0) continue;
        wd = (sw * 512 + hz - 1) / hz;
        src.x = 0; src.y = 0; src.w = sw; src.h = sr;
        dst.w = wd; dst.h = d->height;
        dst.x = d->xdelta > 0 ? d->xpos : d->xpos - wd + 1;
        dst.y = d->ydelta > 0 ? d->top : d->top - d->height + 1;
        if (d->xdelta < 0) flip |= 1;           /* SDL_FLIP_HORIZONTAL */
        if (d->ydelta < 0) flip |= 2;           /* SDL_FLIP_VERTICAL */
        if (flip) SDL_RenderCopyEx(ren, e->t, &src, &dst, 0.0, NULL, (SDL_RendererFlip)flip);
        else SDL_RenderCopy(ren, e->t, &src, &dst);
        gt_draws++;
    }
    SDL_RenderSetClipRect(ren, NULL);
    SDL_RenderCopy(ren, gttext, NULL, NULL);
    if (opt.dumpfile && !dump_done && b->fno >= opt.dumpf) {
        uint32_t *rb = malloc((size_t)w * h * 4);
        if (rb && SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, rb, w * 4) == 0) dump_ppm(rb, w, h);
        else host_log("volcado: %s", SDL_GetError());
        free(rb);
    }
    SDL_SetRenderTarget(ren, NULL);
    SDL_RenderSetLogicalSize(ren, gcur_lw, h);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    gt_us += (t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000; gt_frames++;
    if (gt_frames % 300 == 0) {
        host_log("gpu: (por fotograma) texto %ld us (%ld filas), texturas %ld us (incluye busqueda), total %lu us; %lu sprites dibujados, texturas nuevas %lu rehechas %lu expulsadas %lu, fallos %lu, cache %zu KB",
                 gt_text_us / 300, gt_text_rows / 300, gt_build_us / 300, gt_us / 300, gt_draws / 300, gt_new, gt_rebuild, gt_evict, gt_fail, gt_bytes >> 10);
        gt_us = 0; gt_draws = 0; gt_text_us = 0; gt_text_rows = 0; gt_build_us = 0;
    }
}
static void *video_worker(void *arg)
{
    (void)arg;
    if (SDL_Init(SDL_INIT_VIDEO) < 0) { host_log("SDL_Init: %s", SDL_GetError()); vfail = 1; vready = 1; return NULL; }
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0) host_log("mando analogico: %s", SDL_GetError());
    if (video_init() < 0) { vfail = 1; vready = 1; return NULL; }
    vready = 1;
    while (!vquit) {
        int i = -1;
        pump_events();
        {   /* hasta ~14 ms para que llegue el fotograma de este periodo: asi se muestra en el vsync siguiente */
            struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
            for (;;) {
                if (vb_latest >= 0 || vquit) break;
                clock_gettime(CLOCK_MONOTONIC, &t1);
                if ((t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000 > 14000) break;
                usleep(300);
            }
        }
        pthread_mutex_lock(&vmx);
        if (vb_latest >= 0) { i = vb_latest; vb_busy = i; vb_latest = -1; }
        pthread_mutex_unlock(&vmx);
        if (i >= 0) {
            tex_ensure(vb[i].w, vb[i].h, vb[i].fmt, vb[i].ar);
            if (tex && vb[i].raw) {
                static uint16_t *conv; static size_t conv_cap;
                size_t npx = (size_t)vb[i].w * vb[i].h, k;
                const uint16_t *src = (const uint16_t *)vb[i].p, *pal = vb[i].pal;
                unsigned N = vb[i].palN;
                if (npx > conv_cap) { free(conv); conv = malloc(npx * 2); conv_cap = npx; }
                for (k = 0; k < npx; k++) { unsigned v = src[k]; if (v >= N) v %= N; conv[k] = pal[v]; }
                SDL_UpdateTexture(tex, NULL, conv, (int)(vb[i].w * 2));
                if (opt.dumpfile && !dump_done && !vb[i].gpu && vb[i].fno >= opt.dumpf) {
                    uint32_t *rb = malloc(npx * 4); size_t q;
                    for (q = 0; q < npx; q++) rb[q] = c565(conv[q]);
                    dump_ppm(rb, (int)vb[i].w, (int)vb[i].h); free(rb);
                }
            } else if (tex) SDL_UpdateTexture(tex, NULL, vb[i].p, (int)vb[i].pitch);
            if (tex && vb[i].gpu) gpu_compose(&vb[i]);
            pthread_mutex_lock(&vmx); vb_busy = -1; pthread_mutex_unlock(&vmx);
            v_fresh++;
        }
        if (tex) { SDL_RenderClear(ren); SDL_RenderCopy(ren, (gpu_on && gtgt) ? gtgt : tex, NULL, NULL); SDL_RenderPresent(ren); v_pres++; }
        else usleep(2000);
        v_tick++;
    }
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    return NULL;
}

/* ---- audio ----------------------------------------------------------------------------- */
static SDL_AudioDeviceID adev;
static unsigned arate;
static unsigned long aerr;

static int audio_init(unsigned rate)
{
    SDL_AudioSpec want, got;
    memset(&want, 0, sizeof want); memset(&got, 0, sizeof got);
    want.freq = (int)rate; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    adev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    if (!adev) { host_log("audio: %s (sin sonido)", SDL_GetError()); return -1; }
    arate = (unsigned)got.freq;
    host_log("audio: %d Hz, %d canales, buffer %d", got.freq, got.channels, got.samples);
    SDL_PauseAudioDevice(adev, 0);
    return 0;
}
static void audio_push(const int16_t *lr, size_t frames)
{
    if (adev && SDL_QueueAudio(adev, lr, (unsigned)(frames * 4)) < 0) aerr++;
}
static void audio_sample_cb(int16_t l, int16_t r) { int16_t lr[2] = { l, r }; audio_push(lr, 1); }
static size_t audio_batch_cb(const int16_t *d, size_t frames) { audio_push(d, frames); return frames; }
/* milisegundos de sonido en cola (-1 sin audio) */
static long audio_queued_ms(void)
{
    if (!adev || !arate) return -1;
    return (long)SDL_GetQueuedAudioSize(adev) * 1000L / ((long)arate * 4);
}

/* ---- mando ----------------------------------------------------------------------------- */
static volatile uint16_t pad;                    /* bits 1 << RETRO_DEVICE_ID_JOYPAD_x del jugador 1 */
static int f12_frames;                  /* F12 presentada al juego durante estos fotogramas */
static long start_since_ms;             /* Start pulsado desde; 0 si no */
#define BIT(id) (1u << (id))

static const struct { SDL_Keycode key; int id; } keymap[] = {
    { SDLK_UP, RETRO_DEVICE_ID_JOYPAD_UP }, { SDLK_DOWN, RETRO_DEVICE_ID_JOYPAD_DOWN },
    { SDLK_LEFT, RETRO_DEVICE_ID_JOYPAD_LEFT }, { SDLK_RIGHT, RETRO_DEVICE_ID_JOYPAD_RIGHT },
    { SDLK_a, RETRO_DEVICE_ID_JOYPAD_A }, { SDLK_s, RETRO_DEVICE_ID_JOYPAD_B },
    { SDLK_d, RETRO_DEVICE_ID_JOYPAD_X }, { SDLK_f, RETRO_DEVICE_ID_JOYPAD_Y },
    { SDLK_q, RETRO_DEVICE_ID_JOYPAD_L }, { SDLK_w, RETRO_DEVICE_ID_JOYPAD_R },
    { SDLK_ESCAPE, RETRO_DEVICE_ID_JOYPAD_SELECT }, { SDLK_RETURN, RETRO_DEVICE_ID_JOYPAD_START },
};
/* analog: Pinedra's SDL gives the pad as a game controller (sticks arrive after its first button press). The core reads
 * the left stick's X as the wheel and the triggers R2 / L2 as accelerator / brake (0 to 32767); where they are 0 it falls
 * back to the d-pad and the B / Y buttons, which keep working */
static SDL_GameController *gc;
static volatile int ax_lx, ax_ly, tr_l, tr_r;
static volatile int coin_frames;        /* Insert coin chosen in the OSD (osd.txt): Select for a few frames */
static int (*osd_pressed)(const char *);
static long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000; }

static void pump_events(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) { stop = 2; continue; }
        if (e.type == SDL_CONTROLLERDEVICEADDED) {
            if (!gc && (gc = SDL_GameControllerOpen(e.cdevice.which))) host_log("mando: abierto el controlador %d", e.cdevice.which);
            continue;
        }
        if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
            if (gc) { SDL_GameControllerClose(gc); gc = NULL; ax_lx = ax_ly = tr_l = tr_r = 0; host_log("mando: quitado"); }
            continue;
        }
        if (e.type == SDL_CONTROLLERAXISMOTION) {
            int v = e.caxis.value;
            static int seen[8];
            if (e.caxis.axis < 8 && abs(v) > 8000 && !seen[e.caxis.axis]++) host_log("mando: primer movimiento del eje %d (%d)", e.caxis.axis, v);
            switch (e.caxis.axis) {
            case SDL_CONTROLLER_AXIS_LEFTX: ax_lx = v; break;
            case SDL_CONTROLLER_AXIS_LEFTY: ax_ly = v; break;
            case SDL_CONTROLLER_AXIS_TRIGGERLEFT: tr_l = v < 0 ? 0 : v; break;
            case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: tr_r = v < 0 ? 0 : v; break;
            }
            continue;
        }
        if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) continue;
        if (e.key.repeat) continue;
        int down = e.type == SDL_KEYDOWN;
        for (unsigned i = 0; i < sizeof keymap / sizeof *keymap; i++)
            if (keymap[i].key == e.key.keysym.sym) {
                if (down) pad |= BIT(keymap[i].id); else pad &= ~BIT(keymap[i].id);
            }
    }
}
static void input_poll(void)
{
    if (!opt.vthread) pump_events();
    /* the OSD's Insert coin (osd.txt): the driver says once when it was chosen. Not a GL call: a read of the core's memory */
    static long osd_try;
    if (!osd_pressed && now_ms() - osd_try > 2000) {
        osd_try = now_ms();
        void *h = dlopen("libGL.so.1", RTLD_NOW | RTLD_NOLOAD);
        if (h) osd_pressed = (int (*)(const char *))dlsym(h, "pnd_gl_osd_pressed");
    }
    if (coin_frames > 0) coin_frames--;
    if (osd_pressed && osd_pressed("coin") == 1) { coin_frames = 8; host_log("OSD: moneda"); }
    int sel_down = !!(pad & BIT(RETRO_DEVICE_ID_JOYPAD_SELECT));
    int start_down = !!(pad & BIT(RETRO_DEVICE_ID_JOYPAD_START));
    /* salida: Select+Start, o Start 3 s. El juego solo guarda al salir con su F12 */
    if (!f12_frames) {
        if (start_down) { if (!start_since_ms) start_since_ms = now_ms(); } else start_since_ms = 0;
        if ((sel_down && start_down) || (opt.exit_f12 && start_since_ms && now_ms() - start_since_ms >= 3000)) {
            start_since_ms = 0;
            if (opt.exit_f12) { f12_frames = 20; host_log("salida pedida: se le pulsa F12 al juego para que guarde"); }
            else { host_log("salida pedida"); stop = 2; }
        }
    }
}
static int16_t input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port != 0) return 0;
    if (device == RETRO_DEVICE_JOYPAD) {
        if (f12_frames) return 0;               /* mientras sale, el mando calla */
        uint16_t m = pad | (coin_frames > 0 ? BIT(RETRO_DEVICE_ID_JOYPAD_SELECT) : 0);   /* the exit test above reads pad alone */
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)m;
        return (m & BIT(id)) ? 1 : 0;
    }
    if (device == RETRO_DEVICE_ANALOG && !f12_frames) {
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) return id == RETRO_DEVICE_ID_ANALOG_X ? (int16_t)ax_lx : id == RETRO_DEVICE_ID_ANALOG_Y ? (int16_t)ax_ly : 0;
        if (index == RETRO_DEVICE_INDEX_ANALOG_BUTTON) return id == RETRO_DEVICE_ID_JOYPAD_R2 ? (int16_t)tr_r : id == RETRO_DEVICE_ID_JOYPAD_L2 ? (int16_t)tr_l : 0;
        return 0;
    }
    if (device == RETRO_DEVICE_KEYBOARD && id == RETROK_F12 && f12_frames) return 1;
    return 0;
}

/* ---- entorno libretro ------------------------------------------------------------------ */
static bool env_cb(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
    {   enum retro_pixel_format f = *(enum retro_pixel_format *)data;
        if (f != RETRO_PIXEL_FORMAT_RGB565 && f != RETRO_PIXEL_FORMAT_XRGB8888) { host_log("env: formato de pixel %d rechazado", (int)f); return false; }
        pixfmt = f; return true; }
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool *)data = true; return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)data)->log = core_log; return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = opt.sysdir ? opt.sysdir : game_dir; return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)data = opt.savedir ? opt.savedir : game_dir; return true;
    case RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY: *(const char **)data = game_dir; return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE: host_log("mensaje del nucleo: %s", ((struct retro_message *)data)->msg); return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: host_log("mensaje del nucleo: %s", ((struct retro_message_ext *)data)->msg); return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK: return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: { struct retro_variable *v = data; v->value = get_var(v->key); return v->value != NULL; }
    case RETRO_ENVIRONMENT_SET_VARIABLES:
        if (opt.fps_log) for (const struct retro_variable *v = data; v->key; v++) host_log("env: opcion del nucleo %s = %s", v->key, v->value);
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)data = false; return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)data = 0; return true;
    case RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE: *(float *)data = 60.0f; return true;
    case RETRO_ENVIRONMENT_SET_AUDIO_CALLBACK: core_mix = ((const struct retro_audio_callback *)data)->callback; return core_mix != NULL;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
        av = *(struct retro_system_av_info *)data;
        host_log("env: av %ux%u @ %.3f fps, %.0f Hz", av.geometry.base_width, av.geometry.base_height, av.timing.fps, av.timing.sample_rate);
        return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
        av.geometry = *(struct retro_game_geometry *)data;
        host_log("env: geometria %ux%u", av.geometry.base_width, av.geometry.base_height);
        return true;
    case RETRO_ENVIRONMENT_SHUTDOWN: stop = 1; return true;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: return true;
    default: return false;
    }
}
static void video_cb(const void *d, unsigned w, unsigned h, size_t p) { video_present(d, w, h, p); }
static void on_signal(int s) { (void)s; stop = 2; }
static void on_crash(int sig, siginfo_t *si, void *ctx)
{
    (void)ctx;
    host_log("CRASH: senal %d en %p", sig, si->si_addr);
    signal(sig, SIG_DFL); raise(sig);
}


/* ---- muestreador de PC (prof=fichero): 1 kHz de CPU; guarda (fotograma, PC) y el tiempo de cada fotograma ---- */
#define PROF_MAX 600000
#define PROF_FRAMES 120000
static struct { unsigned frame; unsigned pc; } prof_s[PROF_MAX];
static volatile unsigned prof_n, prof_frame;
static unsigned prof_run_us[PROF_FRAMES];
static void on_prof(int sig, siginfo_t *si, void *ctx)
{
    (void)sig; (void)si;
    ucontext_t *uc = ctx;
    if (prof_n < PROF_MAX) { prof_s[prof_n].frame = prof_frame; prof_s[prof_n].pc = (unsigned)uc->uc_mcontext.arm_pc; prof_n++; }
}
static void prof_start(void)
{
    struct sigaction sa; struct itimerval it;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_prof; sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPROF, &sa, NULL);
    it.it_interval.tv_sec = 0; it.it_interval.tv_usec = 1000;
    it.it_value = it.it_interval;
    setitimer(ITIMER_PROF, &it, NULL);
}
static void prof_dump(const char *path, const char *core_path)
{
    struct itimerval off; FILE *f;
    unsigned n = prof_n, nf = prof_frame < PROF_FRAMES ? prof_frame : PROF_FRAMES;
    memset(&off, 0, sizeof off); setitimer(ITIMER_PROF, &off, NULL);
    f = fopen(path, "w");
    if (!f) return;
    /* mapas: para pasar PC absolutos a desplazamientos de cada biblioteca */
    {   FILE *m = fopen("/proc/self/maps", "r"); char line[512];
        while (m && fgets(line, sizeof line, m)) if (strstr(line, " r-xp ")) fprintf(f, "M %s", line);
        if (m) fclose(m); }
    fprintf(f, "C %s\n", core_path);
    for (unsigned i = 0; i < nf; i++) fprintf(f, "F %u %u\n", i, prof_run_us[i]);
    for (unsigned i = 0; i < n; i++) fprintf(f, "S %u %08x\n", prof_s[i].frame, prof_s[i].pc);
    fclose(f);
    host_log("prof: %u muestras, %u fotogramas -> %s", n, nf, path);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "uso: lr_pnd <nucleo.so> <contenido> [system=dir] [save=dir] [log=ruta] [audio_ms=N] [frames=N] [fps_log=1] [exit_f12=1] [opt.<opcion>=<valor>]\n"); return 2; }
    {   char *rc = realpath(argv[1], NULL);
        opt.core = rc ? rc : strdup(argv[1]);
        char *rp = realpath(argv[2], NULL);   /* absoluta: despues hay chdir. Si no existe (p. ej. un .game ficticio) se deja tal cual */
        if (rp) opt.game = rp;
        else if (argv[2][0] == '/') opt.game = strdup(argv[2]);
        else {   /* no existe: se une al directorio actual (sin ./) */
            char cwd[1024], full[2048];
            if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
            const char *rel = argv[2]; if (!strncmp(rel, "./", 2)) rel += 2;
            snprintf(full, sizeof full, "%s/%s", cwd, rel);
            opt.game = strdup(full);
        }
    }
    for (int i = 3; i < argc; i++) {
        char *a = strdup(argv[i]), *eq = strchr(a, '=');
        if (!eq) continue;
        *eq = 0;
        if (!strcmp(a, "log")) opt.log = strdup(eq + 1);
        else if (!strcmp(a, "system")) opt.sysdir = strdup(eq + 1);
        else if (!strcmp(a, "save")) opt.savedir = strdup(eq + 1);
        else if (!strcmp(a, "audio_ms")) opt.audio_ms = atoi(eq + 1);
        else if (!strcmp(a, "frames")) opt.frames = atoi(eq + 1);
        else if (!strcmp(a, "fps_log")) opt.fps_log = atoi(eq + 1);
        else if (!strcmp(a, "exit_f12")) opt.exit_f12 = atoi(eq + 1);
        else if (!strcmp(a, "vthread")) opt.vthread = atoi(eq + 1);
        else if (!strcmp(a, "prof")) opt.prof = strdup(eq + 1);
        else if (!strcmp(a, "capture")) opt.capture = strdup(eq + 1);
        else if (!strcmp(a, "loadstate")) opt.loadstate = strdup(eq + 1);
        else if (!strcmp(a, "framehash")) opt.framehash = atoi(eq + 1);
        else if (!strcmp(a, "mt")) opt.mt = atoi(eq + 1);
        else if (!strcmp(a, "gpu")) opt.gpu = atoi(eq + 1);
        else if (!strcmp(a, "dumpf")) opt.dumpf = atol(eq + 1);
        else if (!strcmp(a, "dumpfile")) opt.dumpfile = strdup(eq + 1);
        else if (!strncmp(a, "opt.", 4)) set_var(a + 4, eq + 1);
    }
    if (opt.log) logfile = fopen(opt.log, "a");
    char *tmp = strdup(opt.game);
    snprintf(game_dir, sizeof game_dir, "%s", dirname(tmp));
    free(tmp);
    if (chdir(game_dir) < 0) host_log("chdir %s fallo", game_dir);
    host_log("lr_pnd: nucleo %s, contenido %s", opt.core, opt.game);

    signal(SIGINT, on_signal); signal(SIGTERM, on_signal);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_crash; sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL); sigaction(SIGILL, &sa, NULL);

    if (sdl_load() < 0 || core_load(opt.core) < 0) return 1;
    if (opt.vthread) {
        pthread_create(&vth, NULL, video_worker, NULL);
        while (!vready) usleep(1000);
        if (vfail) return 1;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) host_log("SDL_Init audio: %s", SDL_GetError());
        host_log("video en su propio hilo");
    } else if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) { host_log("SDL_Init: %s", SDL_GetError()); return 1; }
    else if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0) host_log("mando analogico: %s", SDL_GetError());

    c_retro_set_environment(env_cb);
    c_retro_set_video_refresh(video_cb);
    c_retro_set_audio_sample(audio_sample_cb);
    c_retro_set_audio_sample_batch(audio_batch_cb);
    c_retro_set_input_poll(input_poll);
    c_retro_set_input_state(input_state);
    if (opt.vthread && raw_flag && pal_get && !getenv("LR_NO_RAW")) { *raw_flag = 1; raw_on = 1; host_log("nucleo: indices de paleta en bruto, conversion en el hilo de video"); }
    if (opt.gpu && opt.vthread && raw_on && gpu_flag && spr_get && text_get && spr_decode) { *gpu_flag = 1; gpu_on = 1; host_log("nucleo: sprites y texto como capas, sprites en la GPU"); }
    if (opt.mt && mt_flag) { *mt_flag = 1; host_log("nucleo: sprites repartidos entre dos hilos"); }
    c_retro_init();

    struct retro_system_info si; c_retro_get_system_info(&si);
    host_log("nucleo: %s %s (need_fullpath=%d)", si.library_name, si.library_version, si.need_fullpath);
    struct retro_game_info gi;
    memset(&gi, 0, sizeof gi);
    gi.path = opt.game;
    if (!c_retro_load_game(&gi)) { host_log("retro_load_game fallo"); return 1; }
    c_retro_get_system_av_info(&av);
    host_log("av: %ux%u @ %.3f fps, %.0f Hz", av.geometry.base_width, av.geometry.base_height, av.timing.fps, av.timing.sample_rate);

    if (!opt.vthread && video_init() < 0) return 1;
    audio_init((unsigned)av.timing.sample_rate);

    if (opt.loadstate) {
        FILE *sf = fopen(opt.loadstate, "rb");
        if (!sf) host_log("loadstate: no se puede abrir %s", opt.loadstate);
        else {
            size_t sz = c_retro_serialize_size(); void *buf = malloc(sz);
            size_t got = fread(buf, 1, sz, sf); fclose(sf);
            host_log("loadstate: %zu de %zu bytes, %s", got, sz, c_retro_unserialize(buf, got) ? "cargado" : "FALLO");
            free(buf);
        }
    }
    if (opt.prof) prof_start();
    double fps = av.timing.fps > 1.0 ? av.timing.fps : 60.0;
    long period_us = (long)(1e6 / fps);
    struct timespec next; clock_gettime(CLOCK_MONOTONIC, &next);
    long tot_sum = 0;
    long frame = 0, run_sum = 0, run_max = 0, present_us_sum = 0, qmin = 1000000;
    unsigned long p_pres = 0, p_fresh = 0;
    while (!stop && (opt.frames == 0 || frame < opt.frames)) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        g_frame = frame;
        c_retro_run();
        if (opt.dumpfile && frame == opt.dumpf) { int n; for (n = 0; n < 400 && !dump_done; n++) usleep(1000); }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        long run_us = (t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000;
        if (frame < 3) host_log("fotograma %ld: retro_run %ld us, video_cb %lu veces", frame, run_us, vframes);
        run_us -= present_us;
        if (opt.prof) { if (prof_frame < PROF_FRAMES) prof_run_us[prof_frame] = (unsigned)run_us; prof_frame++; } present_us_sum += present_us; present_us = 0;
        if (opt.capture) {
            /* anillo de estados (uno cada 30 fotogramas) y de tiempos; se guarda el estado del COMIENZO de la
             * ventana de 120 fotogramas con mayor media de toda la sesion: el tramo lento sostenido */
            enum { CR_SLOTS = 24, CR_STEP = 30, CR_WIN = 120 };
            static unsigned char *slot[CR_SLOTS]; static size_t slot_sz[CR_SLOTS]; static long slot_frame[CR_SLOTS];
            static long hist[CR_WIN]; static long sum, best;
            long old = hist[frame % CR_WIN];
            hist[frame % CR_WIN] = run_us; sum += run_us - old;
            if (frame % CR_STEP == 0) {   /* estado ANTES de este fotograma ya consumido: es el estado tras el anterior */
                int k = (int)((frame / CR_STEP) % CR_SLOTS);
                size_t sz = c_retro_serialize_size();
                if (!slot[k] || slot_sz[k] != sz) { free(slot[k]); slot[k] = malloc(sz); slot_sz[k] = sz; }
                if (slot[k] && c_retro_serialize(slot[k], sz)) slot_frame[k] = frame; else slot_frame[k] = -1;
            }
            if (frame >= CR_WIN + 60 && sum / CR_WIN > best) {
                long want = ((frame - CR_WIN) / CR_STEP) * CR_STEP;   /* estado guardado justo antes de la ventana */
                int k = (int)((want / CR_STEP) % CR_SLOTS);
                if (slot[k] && slot_frame[k] == want) {
                    char path[1024]; FILE *cf;
                    snprintf(path, sizeof path, "%s_start.state", opt.capture);
                    cf = fopen(path, "wb");
                    if (cf) { fwrite(slot[k], 1, slot_sz[k], cf); fclose(cf); best = sum / CR_WIN;
                              host_log("captura: ventana %ld..%ld media %ld us -> estado del fotograma %ld", frame - CR_WIN, frame, best, want); }
                }
            }
        }
        tot_sum += run_us;
        run_sum += run_us; if (run_us > run_max) run_max = run_us;
        if (f12_frames && --f12_frames == 0) host_log("F12 soltada; esperando a que el juego cierre");
        frame++;
        { long q = audio_queued_ms(); if (q >= 0 && q < qmin) qmin = q; }
        if (opt.fps_log && frame % 300 == 0) {
            host_log("stats: fotograma %ld, retro_run sin vsync medio %ld us max %ld us (espera de vsync media %ld us), audio en cola %ld ms (min %ld), errores %lu, vsync %lu nuevos %lu", frame, run_sum / 300, run_max, present_us_sum / 300, audio_queued_ms(), qmin, aerr, v_pres - p_pres, v_fresh - p_fresh);
            p_pres = v_pres; p_fresh = v_fresh; qmin = 1000000;
            run_sum = run_max = present_us_sum = 0;
        }
        /* ritmo */
        if (opt.vthread) {
            /* el vsync marca el ritmo: un fotograma por vsync. El audio solo corrige la deriva entre
             * los dos relojes: cola casi vacia, un fotograma extra sin esperar; cola llena, un vsync de mas */
            long q = audio_queued_ms();
            unsigned long t0w = 0; struct timespec w0, w1; clock_gettime(CLOCK_MONOTONIC, &w0); (void)t0w;
            if (!(q >= 0 && q < opt.audio_ms * 2 / 3)) {
                int waits = (q >= 0 && q > opt.audio_ms * 3 / 2) ? 2 : 1;
                while (waits--) {
                    unsigned long t = v_tick;
                    for (;;) {
                        if (v_tick != t || stop) break;
                        clock_gettime(CLOCK_MONOTONIC, &w1);
                        if ((w1.tv_sec - w0.tv_sec) * 1000L + (w1.tv_nsec - w0.tv_nsec) / 1000000 > 60) break;
                        usleep(300);
                    }
                }
            }
        } else if (adev) {
            while (!stop && audio_queued_ms() > opt.audio_ms) usleep(1000);
        } else {
            next.tv_nsec += period_us * 1000L;
            while (next.tv_nsec >= 1000000000L) { next.tv_nsec -= 1000000000L; next.tv_sec++; }
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        }
    }
    if (opt.prof) prof_dump(opt.prof, opt.core);
    host_log("total: %ld fotogramas, retro_run sin vsync medio %ld us", frame, frame ? tot_sum / frame : 0);
    if (opt.framehash) host_log("framehash: %lu fotogramas, cadena %08x", fh_frames, fh_chain);
    host_log("lr_pnd: parada tras %ld fotogramas (stop=%d)", frame, (int)stop);
    c_retro_unload_game();
    c_retro_deinit();
    sync();
    if (adev) SDL_CloseAudioDevice(adev);
    if (opt.vthread) { vquit = 1; pthread_join(vth, NULL); }
    else {
        if (tex) SDL_DestroyTexture(tex);
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
    }
    SDL_Quit();
    return 0;
}
