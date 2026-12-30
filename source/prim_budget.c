/* PF-04 primitive budget. See include/prim_budget.h. */
#include "prim_budget.h"
#include <stdio.h>
#include <string.h>

MzPrimBudget mz_prim_default_budget(void){
 /* VI software YUYV at 640x480: a full-screen alpha veil alone is
  * 307200 px of blending; three of them plus glass/glow is the
  * practical ceiling before the frame slips in 480i. Primitive
  * count caps the per-rect setup cost (font pixels, particles,
  * disc bands). GX moves blending to hardware, so its budget is
  * about vertex submission, an order of magnitude roomier.
  * Declared, countable, tunable here -- measured on Wii later. */
 MzPrimBudget b;
 b.vi_prims=2500;b.gx_prims=20000;
 b.vi_pixels=3ull*640*480;b.gx_pixels=24ull*640*480;
 b.frame_us=16667;
 return b;
}
void mz_prim_stats_init(MzPrimStats *s){
 if(s)memset(s,0,sizeof(*s));
}
void mz_prim_frame_begin(MzPrimStats *s,int page,int backend){
 if(!s)return;
 s->page=page;s->backend=backend?1:0;
 s->cur_prims=0;s->cur_pixels=0;
 memset(s->cur_cats,0,sizeof(s->cur_cats));
}
void mz_prim_count(MzPrimStats *s,int category,float w,float h){
 if(!s)return;
 if(category<0||category>=MZ_PRIM_CATS)category=MZ_PRIM_RECT;
 s->cur_prims++;
 s->cur_cats[category]++;
 if(w>0&&h>0){
  double area=(double)w*(double)h;
  if(area>4.0*640*480)area=4.0*640*480; /* clamp hostile geometry */
  s->cur_pixels+=(unsigned long long)(area+0.5);
 }
}
static int tier_for(unsigned prims,unsigned long long pixels,
                    unsigned frametime_us,int backend,
                    const MzPrimBudget *b){
 unsigned prim_cap=backend?b->gx_prims:b->vi_prims;
 unsigned long long pixel_cap=backend?b->gx_pixels:b->vi_pixels;
 int over_prims=prims>prim_cap;
 int over_pixels=pixels>pixel_cap;
 int over_time=frametime_us>b->frame_us;
 if(!over_prims&&!over_pixels&&!over_time)return MZ_PRIM_TIER_FULL;
 /* Minimal only when badly over: >2x any budget, or two budgets
  * blown at once. Otherwise shed decor and keep the glass look. */
 if(prims>prim_cap*2u||pixels>pixel_cap*2ull||
    frametime_us>b->frame_us*2u||
    (over_prims+over_pixels+over_time)>=2)
  return MZ_PRIM_TIER_MINIMAL;
 return MZ_PRIM_TIER_REDUCED;
}
int mz_prim_frame_end(MzPrimStats *s,unsigned frametime_us,
                      const MzPrimBudget *budget){
 if(!s)return MZ_PRIM_TIER_FULL;
 MzPrimBudget def=mz_prim_default_budget();
 if(!budget)budget=&def;
 s->frames++;
 s->last_prims=s->cur_prims;
 s->last_pixels=s->cur_pixels;
 if(s->cur_prims>s->max_prims)s->max_prims=s->cur_prims;
 if(s->cur_pixels>s->max_pixels)s->max_pixels=s->cur_pixels;
 s->total_prims+=s->cur_prims;
 s->total_pixels+=s->cur_pixels;
 s->ring[s->ring_pos]=frametime_us;
 s->ring_pos=(s->ring_pos+1)%MZ_PRIM_RING;
 if(s->ring_count<MZ_PRIM_RING)s->ring_count++;
 if(frametime_us>s->frametime_max_us)s->frametime_max_us=frametime_us;
 s->frametime_total_us+=frametime_us;
 int tier=tier_for(s->cur_prims,s->cur_pixels,frametime_us,
                   s->backend,budget);
 /* Hysteresis: shedding decor makes the next frame pass, which
  * would re-enable decor and oscillate every other frame. Stay
  * reduced until a frame lands under 70% of both budgets. */
 if(tier==MZ_PRIM_TIER_FULL&&s->last_tier>MZ_PRIM_TIER_FULL){
  unsigned prim_cap=s->backend?budget->gx_prims:budget->vi_prims;
  unsigned long long pixel_cap=s->backend?budget->gx_pixels:
                                          budget->vi_pixels;
  if(s->cur_prims>prim_cap*7u/10u||s->cur_pixels>pixel_cap*7ull/10ull)
   tier=MZ_PRIM_TIER_REDUCED;
 }
 s->last_tier=tier;
 if(s->last_tier!=MZ_PRIM_TIER_FULL)s->over_frames++;
 return s->last_tier;
}
int mz_prim_allow(int tier,int feature){
 if(feature==MZ_PRIM_FEAT_ESSENTIAL)return 1;
 if(tier<=MZ_PRIM_TIER_FULL)return 1;
 if(tier==MZ_PRIM_TIER_REDUCED)
  return feature!=MZ_PRIM_FEAT_PARTICLES&&
         feature!=MZ_PRIM_FEAT_REFLECTION;
 return 0; /* minimal: no glass/glow/decor, content only */
}
unsigned mz_prim_frametime_avg_us(const MzPrimStats *s){
 if(!s||!s->frames)return 0;
 return (unsigned)(s->frametime_total_us/s->frames);
}
unsigned mz_prim_frametime_p95_us(const MzPrimStats *s){
 if(!s||!s->ring_count)return 0;
 unsigned sorted[MZ_PRIM_RING];
 memcpy(sorted,s->ring,sizeof(unsigned)*(size_t)s->ring_count);
 for(int i=1;i<s->ring_count;i++){ /* insertion sort, n<=120 */
  unsigned v=sorted[i];int j=i-1;
  while(j>=0&&sorted[j]>v){sorted[j+1]=sorted[j];j--;}
  sorted[j+1]=v;
 }
 int idx=(int)((s->ring_count*95+99)/100)-1;
 if(idx<0)idx=0;
 return sorted[idx];
}
void mz_prim_format(const MzPrimStats *s,const MzPrimBudget *budget,
                    char *buf,size_t cap){
 if(!buf||!cap)return;
 if(!s){snprintf(buf,cap,"PF04 sem dados");return;}
 MzPrimBudget def=mz_prim_default_budget();
 if(!budget)budget=&def;
 snprintf(buf,cap,
  "PF04 page=%d backend=%s prims=%u/%u pixels=%llu/%llu "
  "avg_us=%u p95_us=%u max_us=%u over=%u/%u tier=%d",
  s->page,s->backend?"GX":"VI",s->last_prims,
  s->backend?budget->gx_prims:budget->vi_prims,
  s->last_pixels,s->backend?budget->gx_pixels:budget->vi_pixels,
  mz_prim_frametime_avg_us(s),mz_prim_frametime_p95_us(s),
  s->frametime_max_us,s->over_frames,s->frames,s->last_tier);
}
/* ---- global instance for video_sw.c / ui.c ---- */
static MzPrimStats global_stats;
static int global_ready=0;
void mz_prim_global_begin(int page,int backend){
 if(!global_ready){mz_prim_stats_init(&global_stats);global_ready=1;}
 mz_prim_frame_begin(&global_stats,page,backend);
}
void mz_prim_global_count(int category,float w,float h){
 if(!global_ready){mz_prim_stats_init(&global_stats);global_ready=1;}
 mz_prim_count(&global_stats,category,w,h);
}
int mz_prim_global_end(unsigned frametime_us){
 MzPrimBudget b=mz_prim_default_budget();
 return mz_prim_frame_end(&global_stats,frametime_us,&b);
}
int mz_prim_global_tier(void){
 return global_ready?global_stats.last_tier:MZ_PRIM_TIER_FULL;
}
const MzPrimStats *mz_prim_global_stats(void){return &global_stats;}
