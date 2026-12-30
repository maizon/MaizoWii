#ifndef MAIZO_VIDEO_SW_H
#define MAIZO_VIDEO_SW_H
/* Shared frontend drawing API. GX is the default renderer; VI/YUYV is the safe fallback. */
int maizo_video_init(void);
int maizo_video_backend_select(unsigned backend); /* 0 VI fallback, 1 GX (default) */
int maizo_video_backend_active(void); /* PF-04: 0 VI, 1 GX actually running */
int maizo_video_frontend_select(unsigned selection); /* frontend only */
void maizo_video_frontend_tv_select(unsigned standard); /* AUTO/NTSC/PAL50/PAL60/MPAL */
void maizo_video_clear(void);
void maizo_video_rect(float,float,float,float,unsigned,unsigned);
void maizo_video_rect_alpha(float,float,float,float,unsigned,unsigned);
void maizo_video_cover(const unsigned char *,unsigned,unsigned,float,float,float,float);
void maizo_video_cover_uv(const unsigned char *,unsigned,unsigned,float,float,float,float,float,float,float,float);
void maizo_video_cover_uv_alpha(const unsigned char *,unsigned,unsigned,float,float,float,float,float,float,float,float,unsigned);
void maizo_video_cover_tilt(const unsigned char *,unsigned,unsigned,
                            float,float,float,float,float,unsigned);
void maizo_video_icon(const unsigned char *,unsigned,unsigned,float,float,float,float);
void maizo_video_present(void);
void maizo_video_fade_out(unsigned);
void maizo_video_forget_texture(const void*);
void maizo_video_shutdown(void);
#endif
