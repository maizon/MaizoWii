#!/usr/bin/env python3
"""Regression guards for the real 0x80003F00 DOLs from CI #166."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class WiiRealBootRegressions(unittest.TestCase):
    def test_422_integration_and_nintendont_native_geometry(self):
        package = (ROOT / "tools/package_all.py").read_text()
        launch = (ROOT / "source/launch.c").read_text()
        settings = (ROOT / "source/settings.c").read_text()
        # WiiSX 4.2.2-era source now lives in vendor/WiiSX (pinned ref
        # in vendor/MANIFEST.json); package_all downloads no DOL.
        manifest = (ROOT / "vendor/MANIFEST.json").read_text()
        self.assertIn("emukidid/pcsxgc", manifest)
        self.assertNotIn("urllib", package)
        self.assertIn("resolve_ps1_wiisx", launch)
        self.assertIn("n.VideoScale=", launch)
        self.assertIn("n.VideoOffset=", launch)
        self.assertIn("MZ_STR_CALIBRATE", settings)

    def test_wad_mounts_usb_independently(self):
        fw = (ROOT / "forwarder/main.c").read_text()
        front = (ROOT / "source/main.c").read_text()
        self.assertIn("IOS_ReloadIOS(58)", fw)
        self.assertIn('fatMountSimple("usb",&__io_usbstorage)', front)
        self.assertIn("__io_usbstorage.shutdown()",fw)
        self.assertIn("a->argvMagic=ARGV_MAGIC",fw)
        self.assertIn('storage_root("usb:/")', front)

    def test_devkitpro_3f00_entry_supported_in_both_loaders(self):
        # Frente F: frontend DOL validation moved to the shared
        # host-tested core; the 0x80003F00 floor lives there now and
        # is exercised behaviourally in test_frenteF_*.
        launch = (ROOT / "source/hostile_guard.c").read_text()
        forwarder = (ROOT / "forwarder/main.c").read_text()
        self.assertIn("0x80003F00u", launch)
        self.assertIn("0x80003f00u", forwarder.lower())
        self.assertNotIn("addr<0x80004000", launch)
        self.assertIn("entry_in_text", launch)
        self.assertIn("mz_dol_parse",
                      (ROOT / "source/launch.c").read_text())

    def test_forwarder_diagnostics_and_usb_mount_recovery(self):
        fw = (ROOT / "forwarder/main.c").read_text()
        for marker in ("DOL invalido/entrada sobreposta", "leitura incompleta",
                       'fatMountSimple(name,disk)', 'mount_one("usb",&__io_usbstorage)',
                       "sd:/apps/maizo/boot.dol", "usb:/apps/maizo/boot.dol"):
            self.assertIn(marker, fw)

    def test_storage_unsafe_mkdir_paths_are_guarded(self):
        config = (ROOT / "source/config.c").read_text()
        launch = (ROOT / "source/launch.c").read_text()
        cover = (ROOT / "source/cover_download.c").read_text()
        main = (ROOT / "source/main.c").read_text()
        self.assertIn("DIR*d=opendir(root);if(!d)return 0", config)
        self.assertIn("DIR*d=opendir(mounted);if(!d)return 0", launch)
        self.assertIn("DIR*d=opendir(mounted);if(!d){finish_game", cover)
        self.assertIn("config.video_backend=0;", main)
        self.assertIn("media_ready&&module_available(SYSTEM_GC)", main)

    def test_start_opens_options_menu_with_general_and_system(self):
        main = (ROOT / "source/main.c").read_text()
        # START opens the options menu; general + per-system + per-game
        # are all reachable from it (general was unreachable before).
        self.assertIn("open_menu();", main)
        self.assertIn("state.settings_global=1;", main)
        self.assertIn("state.settings_global=0;", main)
        self.assertIn("MZ_STR_GENERAL_OPTIONS",
                      (ROOT / "source/settings.c").read_text())

    def test_bootstub_clears_header_bss(self):
        stub = (ROOT / "bootstub/stub.c").read_text()
        self.assertIn("clear_bytes", stub)
        self.assertIn("if(h->bss_size){", stub)
        self.assertIn("clear_bytes((void *)(uintptr_t)h->bss,h->bss_size)", stub)

    def test_gx_hid_no_wiimote_input_guard(self):
        patch=(ROOT/"tools/patch_upstreams.py").read_text()
        self.assertIn("USBLoader no-Wiimote input guard", patch)
        self.assertIn("if(maizo_remote)memcpy", patch)
        argv=(ROOT/"source/launch_args.c").read_text()
        self.assertIn('!append(out,"-sdmode=1")',argv)

    def test_forwarder_log_and_bss_cache(self):
        stub=(ROOT/"bootstub/stub.c").read_text()
        fw=(ROOT/"forwarder/main.c").read_text()
        self.assertIn('asm volatile("dcbst',stub)
        self.assertIn('"%s/forwarder.log"',fw)
        self.assertIn('save_failure();',fw)

    def test_ps1_fail_closed_and_wiimc_avoids_autoboot_exit(self):
        patch = (ROOT / "tools/patch_upstreams.py").read_text()
        self.assertIn("WiiSXRX exact autoboot filename", patch)
        self.assertIn("Autoboot = false;", patch)
        # Restore original WiiMC's GUI/video/MPlayer while making no-Wiimote
        # HID operation and argv media failures safe.
        self.assertIn("WiiMC no-Wiimote NULL guard", patch)
        self.assertIn("WiiMC refresh live Wiimote pointers safely", patch)
        self.assertIn("WiiMC missing argv media falls back to stock browser", patch)
        self.assertIn('PAD_ControlMotor(0, i);', patch)
        self.assertIn("WiiMC libass aligned allocator prototype", patch)
        self.assertIn("WiiMC ORIGINAL 3.0 media engine retained", patch)
        self.assertNotIn("WiiMC cap dead startup/unsupported codec", patch)
        self.assertNotIn("WiiMC 3.0 HID control during tiled video", patch)
        workflow = (ROOT / ".github/workflows/build-adapted-modules.yml").read_text()
        # Vendor model: build_all.py removes the prebuilt DOL, verifies
        # the original engine byte-for-byte and refuses silent fallback;
        # the workflow compiles WiiMC only from vendor/.
        build_all = (ROOT / "tools/build_all.py").read_text()
        self.assertIn("verify_wiimc_engine.py", build_all)
        self.assertIn('src / "wiimc.dol"', build_all)
        self.assertIn("build_all.py --only ${{ matrix.module }}", workflow)
        self.assertNotIn("git clone", workflow)


if __name__ == "__main__":
    unittest.main()
