#ifndef MAIZO_VIDEO_GX_H
#define MAIZO_VIDEO_GX_H
#include <ogc/video.h>

int maizo_video_gx_init(GXRModeObj*,void*,void*);
void maizo_video_gx_configure(GXRModeObj*);
void maizo_video_gx_rect(float,float,float,float,unsigned,unsigned,unsigned);
void maizo_video_gx_cover(const unsigned char*,unsigned,unsigned,float,float,float,float);
void maizo_video_gx_cover_uv(const unsigned char*,unsigned,unsigned,float,float,float,float,float,float,float,float);
void maizo_video_gx_cover_uv_alpha(const unsigned char*,unsigned,unsigned,float,float,float,float,float,float,float,float,unsigned);
void maizo_video_gx_cover_tilt(const unsigned char*,unsigned,unsigned,
                               float,float,float,float,float,unsigned);
void maizo_video_gx_icon(const unsigned char*,unsigned,unsigned,float,float,float,float);
void maizo_video_gx_present(void*,int*);
void maizo_video_gx_finish(void);
void maizo_video_gx_forget(const void*);
#endif
