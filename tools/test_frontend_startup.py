#!/usr/bin/env python3
"""Source-level regression checks for Wii frontend startup (not hardware tests)."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

def source(p):
    return (ROOT / p).read_text(encoding="utf-8")

class WiiFrontendBootSafety(unittest.TestCase):
    def test_video_before_storage_or_usb(self):
        main = source("source/main.c")
        boot = main[main.index("int main(int argc,char**argv){"):]
        self.assertLess(boot.index("ui_init()"), boot.index("mount_storage(1)"))
        self.assertLess(boot.index('ui_boot_message("VIDEO PREPARADO")'),
                        boot.index("mount_storage(1)"))
        self.assertLess(boot.index("ui_draw(&state"), boot.index("input_poll(&in)"))
        self.assertIn('fatMountSimple("usb",&__io_usbstorage)',main)
        self.assertIn('input_storage_ready(media_ready)',main)
        self.assertIn('fatMountSimple("sd",&__io_wiisd)',main)

    def test_software_framebuffer_rendering(self):
        video=source("source/video_sw.c")
        self.assertIn("MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode))",video)
        self.assertIn("VIDEO_SetNextFramebuffer(buffers[back])",video)
        self.assertIn("VIDEO_SetBlack(FALSE)",video)
        self.assertIn("VIDEO_GetPreferredMode(NULL)",video)
        self.assertIn("yuyv_pair(",video)
        self.assertIn("set_pair(dest,pair,x0,x1",video)
        self.assertIn("maizo_video_cover(",video)
        self.assertIn("if(gx_active)",video)
        self.assertNotIn("GX_",source("source/ui.c"))
        self.assertNotIn("GX_",source("source/covers.c"))
        present=video.split("void maizo_video_present(void){",1)[1]
        self.assertLess(present.index("VIDEO_SetNextFramebuffer(buffers[back])"),
                        present.index("VIDEO_SetBlack(FALSE)"))

    def test_no_disk_probing_from_draw_loop(self):
        launch=source("source/launch.c")
        ui=source("source/ui.c")
        self.assertIn("void module_refresh_available(void)",launch)
        self.assertIn("modules_present[sys]",launch)
        self.assertNotIn("fopen(",ui)

    def test_usb_hid_has_delayed_safe_mode(self):
        inp=source("source/input.c")
        self.assertIn("input_frames>90",inp)
        self.assertIn("disable-hid.flag",inp)
        self.assertIn("if(hid_started)maizo_hid_shutdown()",inp)

    def test_cover_cache_decodes_gx_tiles_without_gpu(self):
        covers=source("source/covers.c")
        video=source("source/video_sw.c")
        self.assertIn("cache[j].system==(int)g->system",covers)
        self.assertIn("maizo_video_cover((const unsigned char*)c->pixels",covers)
        self.assertIn("((ty/4)*32+tx/4)*64",video)
        self.assertIn("source[base+32]",video)
        self.assertIn("source[base+33]",video)
        self.assertNotIn("GX_InitTexObj",covers)

    def test_cover_gx_tile_offsets_never_exceed_image(self):
        width=128
        for height in (160,176):
            data_size=width*height*4
            for y in range(height):
                for x in range(width):
                    base=((y//4)*32+x//4)*64+(((y&3)*4+(x&3))*2)
                    self.assertLess(base+33,data_size)

    def test_ui_effects_use_bounded_alpha_blending_on_vi(self):
        video=source("source/video_sw.c")
        ui=source("source/ui.c")
        self.assertIn("void maizo_video_rect_alpha(",video)
        self.assertIn("uint32_t overlay=yuyv_pair(",video)
        self.assertIn("if(left>=x0&&left<x1)",video)
        self.assertIn("if(right>=x0&&right<x1)",video)
        self.assertIn("ambient_background(u,c,target);",ui)
        self.assertIn("page_transition(u);",ui)
        self.assertIn("rounded_alpha(x,y,w,h,fill,226)",ui)
        self.assertIn("static void shelf_dashboard(const State*u,const Library*l,const Config*c)",ui)
        self.assertIn("if(home&&layout_of(c)==2){shelf_dashboard(u,l,c);return;}",ui)
        # Fanart backdrop stays GX-only; VI gets the eased veil instead of
        # a full-screen software blend it cannot afford.
        self.assertIn("if(c->video_backend&&g){",ui)
        self.assertIn("cover_draw_fill_alpha(g,0,0,640,480",ui)
        self.assertIn("if(!c->video_backend&&t<1.0f)",ui)
        self.assertIn("maizo_video_fade_out(8)",ui)
        self.assertNotIn("GX_",ui)

    def test_gx_renderer_is_default_persistent_and_falls_back_to_vi(self):
        config=source("source/config.c")
        settings=source("source/settings.c")
        main=source("source/main.c")
        video=source("source/video_sw.c")
        gx=source("source/video_gx.c")
        self.assertIn("c->video_backend=1",config)
        self.assertIn('"video_backend"))c->video_backend=val<=1?val:1',config)
        self.assertIn("video_backend_v2",config)
        self.assertIn("if(!backend_v2)c->video_backend=1;",config)
        self.assertIn('video_backend=%u',config)
        self.assertIn("case SYSTEM_COUNT:return 23",settings)
        self.assertIn('GX (PADRÃO)',settings)
        self.assertIn("MZ_STR_GRAPHICS_RENDERER",settings)
        self.assertIn("maizo_video_backend_select(requested)",main)
        self.assertIn("config.video_backend=0;",main)
        self.assertIn("media_ready&&module_available(SYSTEM_GC)",main)
        self.assertIn("if(config.video_backend&&in.back)",main)
        self.assertIn("if(config.video_backend&&in.back&&in.settings)",main)
        self.assertIn("maizo_video_backend_select(unsigned backend)",video)
        self.assertIn("if(!maizo_video_gx_init(mode,buffers[0],buffers[1]))",video)
        self.assertIn("GX_Init(fifo,GX_FIFO_SIZE)",gx)
        self.assertIn("GX_CopyDisp(xfb,GX_FALSE)",gx)

    def test_module_handoff_releases_frontend_resources_before_storage(self):
        main=source("source/main.c")
        launch=source("source/launch.c")
        release=main.split("void frontend_release_resources(void){",1)[1].split("\n}",1)[0]
        self.assertIn("maizo_cover_download_cancel();",release)
        self.assertIn("library_end(&library_state);",release)
        self.assertIn("cover_reset();",release)
        self.assertIn("ui_shutdown();",release)
        self.assertLess(launch.index("frontend_release_resources();"),
                        launch.index("fatUnmount(\"sd\");",launch.index("int module_launch(")))
        self.assertLess(launch.index("input_shutdown();",launch.index("int module_launch(")),
                        launch.index("fatUnmount(\"sd\");",launch.index("int module_launch(")))

if __name__ == "__main__":
    unittest.main()
