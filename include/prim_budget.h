#ifndef MAIZO_PRIM_BUDGET_H
#define MAIZO_PRIM_BUDGET_H
#include <stddef.h>
/* PF-04: countable per-frame primitive budget for the VI (software
 * YUYV) backend, where glass/glow/particles/reflection are CPU
 * rects, and for GX. Every primitive the video layer emits is
 * counted with its pixel area; frame end compares against the
 * backend budget and yields a degradation tier the UI honours
 * (decor/particles first, then glass/glow/reflection; essential
 * content is never dropped). Frametime ring gives avg/p95/max so
 * "contagem de primitivas e frametime por pagina" is a number, not
 * a feeling. Budgets are declared constants, tunable in one place.
 * Host-testable, no gccore. GPL-2.0-or-later. */
enum { MZ_PRIM_RECT=0, MZ_PRIM_ALPHA, MZ_PRIM_COVER, MZ_PRIM_ICON,
       MZ_PRIM_CLEAR, MZ_PRIM_CATS };
enum { MZ_PRIM_TIER_FULL=0, MZ_PRIM_TIER_REDUCED, MZ_PRIM_TIER_MINIMAL };
enum { MZ_PRIM_FEAT_ESSENTIAL=0, MZ_PRIM_FEAT_PARTICLES,
       MZ_PRIM_FEAT_REFLECTION, MZ_PRIM_FEAT_GLOW, MZ_PRIM_FEAT_GLASS };
typedef struct {
 unsigned vi_prims,gx_prims;
 unsigned long long vi_pixels,gx_pixels;
 unsigned frame_us; /* 480i/60Hz frame budget */
} MzPrimBudget;
#define MZ_PRIM_RING 120
typedef struct {
 int page,backend; /* backend 0=VI, 1=GX */
 unsigned frames,over_frames;
 unsigned cur_prims,last_prims,max_prims;
 unsigned long long cur_pixels,last_pixels,max_pixels;
 unsigned cur_cats[MZ_PRIM_CATS];
 unsigned long long total_prims,total_pixels;
 unsigned ring[MZ_PRIM_RING];int ring_count,ring_pos;
 unsigned frametime_max_us;
 unsigned long long frametime_total_us;
 int last_tier;
} MzPrimStats;
MzPrimBudget mz_prim_default_budget(void);
void mz_prim_stats_init(MzPrimStats *s);
void mz_prim_frame_begin(MzPrimStats *s,int page,int backend);
void mz_prim_count(MzPrimStats *s,int category,float w,float h);
/* frametime_us = measured draw time for the frame just ended.
 * Returns the degradation tier for the NEXT frame. */
int mz_prim_frame_end(MzPrimStats *s,unsigned frametime_us,
                      const MzPrimBudget *budget);
int mz_prim_allow(int tier,int feature);
unsigned mz_prim_frametime_avg_us(const MzPrimStats *s);
unsigned mz_prim_frametime_p95_us(const MzPrimStats *s);
void mz_prim_format(const MzPrimStats *s,const MzPrimBudget *budget,
                    char *buf,size_t cap);
/* Global instance wired into video_sw.c (count) and ui.c (frame
 * begin/end + tier). Single-threaded frontend: no locking needed. */
void mz_prim_global_begin(int page,int backend);
void mz_prim_global_count(int category,float w,float h);
int mz_prim_global_end(unsigned frametime_us);
int mz_prim_global_tier(void);
const MzPrimStats *mz_prim_global_stats(void);
#endif
