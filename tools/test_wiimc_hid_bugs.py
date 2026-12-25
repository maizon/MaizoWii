#!/usr/bin/env python3
"""WiiMC+HID bug regressions, executing the real C logic on the host.

Covers: media_hid preference ignored for usbN partitions and browser
mode, playback snapshot ignoring media_hid=0, attach enumeration tax
next to a mounted USB disk, exit detach, WiiMC settings bridge range
clamping, and the honest fallback manifest/gate (LD-06).
NOT hardware evidence: USB/IOS behaviour still needs a real Wii.
"""
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
sys.path.insert(0, str(TOOLS))
from overlay_adapted import overlay  # noqa: E402
from test_bundle import fake_dol  # noqa: E402

GCCORE = r"""
#ifndef STUB_GCCORE_H
#define STUB_GCCORE_H
#include <stdint.h>
typedef int8_t s8; typedef uint8_t u8;
typedef int16_t s16; typedef uint16_t u16;
typedef int32_t s32; typedef uint32_t u32;
#define ATTRIBUTE_ALIGN(x) __attribute__((aligned(x)))
#define PAD_BUTTON_LEFT 0x0001
#define PAD_BUTTON_RIGHT 0x0002
#define PAD_BUTTON_DOWN 0x0004
#define PAD_BUTTON_UP 0x0008
#define PAD_TRIGGER_Z 0x0010
#define PAD_TRIGGER_R 0x0020
#define PAD_TRIGGER_L 0x0040
#define PAD_BUTTON_A 0x0100
#define PAD_BUTTON_B 0x0200
#define PAD_BUTTON_X 0x0400
#define PAD_BUTTON_Y 0x0800
#define PAD_BUTTON_START 0x1000
#endif
"""

USB_H = r"""
#ifndef STUB_USB_H
#define STUB_USB_H
#include <gccore.h>
#define USB_CLASS_HID 3
#define USB_DT_REPORT 0x22
typedef struct { u32 device_id; u16 vid; u16 pid; } usb_device_entry;
typedef struct { u8 bEndpointAddress; u8 bmAttributes; u16 wMaxPacketSize; } usb_endpointdesc;
typedef struct { u8 bInterfaceClass; u8 bInterfaceSubClass; u8 bInterfaceProtocol;
                 u8 bInterfaceNumber; u8 bNumEndpoints;
                 usb_endpointdesc *endpoints; } usb_interfacedesc;
typedef struct { u8 bNumInterfaces; usb_interfacedesc *interfaces; } usb_configurationdesc;
typedef struct { u8 bNumConfigurations; usb_configurationdesc *configurations; } usb_devdesc;
typedef struct { struct { u8 bDescriptorType; u16 wDescriptorLength; } descr[1]; } usb_hiddesc;
extern int stub_list_calls, stub_close_calls, stub_deinit_calls;
static inline s32 USB_Initialize(void){ return 0; }
static inline s32 USB_Deinitialize(void){ stub_deinit_calls++; return 0; }
static inline s32 USB_GetDeviceList(usb_device_entry *l,u8 max,u8 filter,u8 *count){
 (void)l;(void)max;(void)filter; stub_list_calls++; *count=0; return 0; }
static inline s32 USB_OpenDevice(u32 id,u16 vid,u16 pid,s32 *fd){
 (void)id;(void)vid;(void)pid;(void)fd; return -1; }
static inline s32 USB_CloseDevice(s32 *fd){ stub_close_calls++; *fd=-1; return 0; }
static inline s32 USB_GetDescriptors(s32 fd,usb_devdesc *d){ (void)fd;(void)d; return -1; }
static inline void USB_FreeDescriptors(usb_devdesc *d){ (void)d; }
static inline s32 USB_GetHIDDescriptor(s32 fd,u8 i,usb_hiddesc *h,u32 n){
 (void)fd;(void)i;(void)h;(void)n; return -1; }
static inline s32 USB_GetGenericDescriptor(s32 fd,u8 t,u8 idx,u8 i,void *buf,u32 n){
 (void)fd;(void)t;(void)idx;(void)i;(void)buf;(void)n; return -1; }
static inline s32 USB_ReadIntrMsgAsync(s32 fd,u8 ep,u16 len,void *buf,
    s32 (*cb)(s32,void *),void *usr){
 (void)fd;(void)ep;(void)len;(void)buf;(void)cb;(void)usr; return 0; }
#endif
"""

HID_HARNESS = r"""
#include <stdio.h>
#include <string.h>
#include <assert.h>
int stub_list_calls=0, stub_close_calls=0, stub_deinit_calls=0;
char loadedFile[1024];
#include "maizo_hid.inc"
int main(int argc,char **argv){
 const char *mode=argc>1?argv[1]:"";
 if(!strcmp(mode,"configure")){
  snprintf(loadedFile,sizeof(loadedFile),"%s",argv[2]);
  mh_enabled=1;
  maizo_hid_configure_from_launch();
  printf("%d\n",mh_enabled);
  return 0;
 }
 if(!strcmp(mode,"tick-attached")){
  mh_live[0]=1; mh_report_buttons[0]=PAD_BUTTON_A;
  mh_enabled=0; maizo_hid_tick_attached();
  assert(maizo_hid_held(0)==0); /* media_hid=0 must not drive playback */
  mh_enabled=1; maizo_hid_tick_attached();
  assert(maizo_hid_down(0)==PAD_BUTTON_A);
  maizo_hid_tick_attached();
  assert(maizo_hid_down(0)==0 && maizo_hid_held(0)==PAD_BUTTON_A);
  mh_live[0]=0; maizo_hid_tick_attached(); /* unplug during playback */
  assert(maizo_hid_held(0)==0);
  return 0;
 }
 if(!strcmp(mode,"backoff")){
  mh_enabled=1;
  for(int i=0;i<3600;i++)maizo_hid_tick();
  printf("%d\n",stub_list_calls/2); /* two passes per attach scan */
  return 0;
 }
 if(!strcmp(mode,"detach")){
  mh_fd=7; mh_running=1; mh_live[0]=1; mh_report_buttons[0]=PAD_BUTTON_A;
  maizo_hid_register_exit_detach();
  maizo_hid_register_exit_detach(); /* idempotent */
  maizo_hid_detach();
  assert(mh_fd==-1 && !mh_running && !mh_live[0]);
  assert(stub_close_calls==1);
  assert(stub_deinit_calls==0); /* USB disk may still be flushing */
  return 0;
 }
 return 2;
}
"""

SETTINGS_HARNESS = r"""
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
static struct {
 int volume; float videoZoomHor,videoZoomVert;
 int videoXshift,videoYshift,frameDropping,cacheFill;
 float audioDelay; int autoResume,autoPlayNextVideo,skipBackward,skipForward;
 int videoFull,audioNorm,videoDf,viWidth,skipLoop,interlaceHandle;
 int dvdMenu,dvdDisabled,subtitleVisibility; float subtitleDelay,subtitleSize;
 int bold,monofont,doubleStrike,tiledRender,saveExit,hideExtensions;
 int libass,force576p,playOrder,nativeLoops,onlineCacheFill,screensaverArt,rumble;
} WiiSettings;
#include "maizo_wiimc_settings.inc"
int main(void){
 WiiSettings.volume=33; WiiSettings.rumble=7; WiiSettings.cacheFill=44;
 maizo_wiimc_apply_profile();
 printf("vol=%d zoom=%.2f cache=%d skipF=%d order=%d sub=%.1f rumble=%d\n",
  WiiSettings.volume,WiiSettings.videoZoomHor,WiiSettings.cacheFill,
  WiiSettings.skipForward,WiiSettings.playOrder,WiiSettings.subtitleSize,
  WiiSettings.rumble);
 return 0;
}
"""


def compile_c(directory: Path, name: str, source: str, extra=()):
    gcc = shutil.which("cc")
    if gcc is None:
        raise unittest.SkipTest("C compiler absent")
    src = directory / f"{name}.c"
    binary = directory / name
    src.write_text(source, encoding="utf-8")
    subprocess.run(
        [gcc, "-std=c11", "-O2", "-Wall", "-Wextra",
         "-I", str(directory), "-I", str(ROOT / "integrations"),
         str(src), "-o", str(binary), *extra],
        check=True, capture_output=True, text=True)
    return binary


class HidConfigureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        directory = Path(cls.tmp.name)
        (directory / "gccore.h").write_text(GCCORE)
        (directory / "ogc").mkdir()
        (directory / "ogc" / "usb.h").write_text(USB_H)
        cls.binary = compile_c(directory, "hid-harness", HID_HARNESS)

    def configure(self, loaded, records):
        """records: {root: text}; returns mh_enabled after configure."""
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            for root, text in records.items():
                target = base / f"{root}:" / "maizo"
                target.mkdir(parents=True)
                (target / "maizo-launch.txt").write_text(text)
            out = subprocess.run([str(self.binary), "configure", loaded],
                                 cwd=base, check=True, capture_output=True,
                                 text=True)
            return int(out.stdout.strip())

    def test_media_hid_off_honored_on_later_usb_partition(self):
        # Preflight rewrites usb1:/ -> usb3:/ when the file lives there.
        record = ("MAIZO-LAUNCH/3\nsystem=7\nfile=usb:/videos/filme.mp4\n"
                  "media_hid=0\n")
        self.assertEqual(
            self.configure("usb3:/videos/filme.mp4", {"usb": record}), 0)

    def test_media_hid_off_honored_in_browser_mode(self):
        record = "MAIZO-LAUNCH/3\nsystem=7\nfile=sd:/x.mp4\nmedia_hid=0\n"
        self.assertEqual(self.configure("", {"sd": record}), 0)

    def test_stale_or_foreign_record_ignored(self):
        wrong_file = ("MAIZO-LAUNCH/3\nsystem=7\nfile=usb:/other.mp4\n"
                      "media_hid=0\n")
        self.assertEqual(
            self.configure("usb1:/videos/filme.mp4", {"usb": wrong_file}), 1)
        wrong_system = ("MAIZO-LAUNCH/3\nsystem=2\nfile=usb:/videos/filme.mp4\n"
                        "media_hid=0\n")
        self.assertEqual(
            self.configure("usb1:/videos/filme.mp4", {"usb": wrong_system}), 1)
        duplicate = ("MAIZO-LAUNCH/3\nsystem=7\nfile=usb:/videos/filme.mp4\n"
                     "media_hid=1\nmedia_hid=0\n")
        self.assertEqual(
            self.configure("usb1:/videos/filme.mp4", {"usb": duplicate}), 1)

    def test_tick_attached_and_detach(self):
        for mode in ("tick-attached", "detach"):
            subprocess.run([str(self.binary), mode], check=True,
                           capture_output=True, text=True)

    def test_attach_backoff_bounds_enumeration(self):
        out = subprocess.run([str(self.binary), "backoff"], check=True,
                             capture_output=True, text=True)
        attempts = int(out.stdout.strip())
        # Old fixed 120-frame retry: 30 scans in 3600 frames.
        self.assertGreaterEqual(attempts, 3)   # still retries (replug)
        self.assertLessEqual(attempts, 8)      # but no permanent tax


class WiiMCSettingsBridgeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.binary = compile_c(Path(cls.tmp.name), "settings-harness",
                               SETTINGS_HARNESS, extra=("-lm",))

    def apply(self, record):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            target = base / "usb:" / "maizo"
            target.mkdir(parents=True)
            (target / "maizo-launch.txt").write_text(record)
            out = subprocess.run([str(self.binary)], cwd=base, check=True,
                                 capture_output=True, text=True)
            return out.stdout.strip()

    def test_out_of_range_values_clamped_not_trusted(self):
        line = self.apply(
            "MAIZO-LAUNCH/3\nsystem=7\nfile=usb:/v.mp4\nwiimc_apply=1\n"
            "media_volume=250\nwiimc_videoZoomHor=9999\nwiimc_cacheFill=-50\n"
            "wiimc_skipForward=99999\nwiimc_playOrder=77\n"
            "wiimc_subtitleSize=1\nwiimc_rumble=1abc\n")
        # volume 250 rejected (preset 33), rumble junk rejected (preset 7)
        self.assertEqual(
            line, "vol=33 zoom=1.20 cache=5 skipF=120 order=4 sub=1.0 rumble=7")

    def test_bad_header_and_duplicate_system_rejected(self):
        for record in (
                "MAIZO-LAUNCH/3X\nsystem=7\nfile=usb:/v.mp4\nwiimc_apply=1\n"
                "wiimc_cacheFill=90\n",
                "MAIZO-LAUNCH/3\nsystem=7\nsystem=7\nfile=usb:/v.mp4\n"
                "wiimc_apply=1\nwiimc_cacheFill=90\n"):
            self.assertIn("cache=44", self.apply(record))

    def test_bridge_ranges_mirror_frontend_options(self):
        settings = (ROOT / "source/settings.c").read_text()
        frontend = re.findall(
            r'\{"(\w+)","[^"]+",(\d+),(\d+),\d+,\d+,', settings)
        bridge = (ROOT / "integrations/maizo_wiimc_settings.inc").read_text()
        keys = re.findall(r'"(\w+)",', bridge.split("maizo_wiimc_min")[0])
        mins = [int(v) for v in re.search(
            r"maizo_wiimc_min\[35\]=\{\s*([\d,]+)\}", bridge).group(1).split(",")]
        maxs = [int(v) for v in re.search(
            r"maizo_wiimc_max\[35\]=\{\s*([\d,]+)\}", bridge).group(1).split(",")]
        self.assertEqual(keys, [row[0] for row in frontend])
        self.assertEqual(mins, [int(row[1]) for row in frontend])
        self.assertEqual(maxs, [int(row[2]) for row in frontend])


class ManifestGateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.dist = self.root / "dist"
        self.patched = self.root / "patched"
        self.modules = ("maizo", "usbloader_gx", "MaizoGameCube", "WiiSXRX",
                        "WiiSX", "snes9xgx", "fceugx", "vbagx", "WiiMC")
        for name in self.modules:
            dest = self.dist / "apps" / name
            dest.mkdir(parents=True)
            (dest / "boot.dol").write_bytes(fake_dol() + name.encode())
        for rel in ("apps/maizo/meta.xml", "controllers/0079_0006.ini",
                    "maizo/controllers/0079_0006.ini"):
            target = self.dist / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text("test", encoding="utf-8")
        manifest = {"upstream": {n: {"tag": "test"} for n in self.modules}}
        target = self.dist / "maizo/MODULE_MANIFEST.json"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(manifest), encoding="utf-8")

    def verify(self, *extra):
        # Merged contract: MaizoGameCube ships in both locations with
        # declared provenance (package_all does this in real bundles).
        mgc = self.dist / "apps/MaizoGameCube/boot.dol"
        copy = self.dist / "maizo/modules/maizogamecube/boot.dol"
        copy.parent.mkdir(parents=True, exist_ok=True)
        copy.write_bytes(mgc.read_bytes())
        path = self.dist / "maizo/MODULE_MANIFEST.json"
        manifest = json.loads(path.read_text())
        manifest.setdefault("upstream", {})["MaizoGameCube"] = {
            "default_gc_engine": True,
            "dol_sha256": hashlib.sha256(mgc.read_bytes()).hexdigest()}
        path.write_text(json.dumps(manifest))
        return subprocess.run(
            [sys.executable, str(TOOLS / "verify_bundle.py"),
             str(self.dist), *extra],
            capture_output=True, text=True, check=False)

    def test_fallback_package_keeps_official_wiimc_and_warns(self):
        overlay(self.patched, self.dist)
        official = self.dist / "apps/WiiMC-official/boot.dol"
        self.assertEqual(official.read_bytes(),
                         (self.dist / "apps/WiiMC/boot.dol").read_bytes())
        result = self.verify()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("WARNING: official fallback", result.stdout)
        self.assertIn("WiiMC", result.stdout)

    def test_require_adapted_gate_blocks_fallback(self):
        overlay(self.patched, self.dist)
        result = self.verify("--require-adapted")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("release blocked", result.stderr)

    def test_missing_official_hash_passes_vendor_model(self):
        # Vendor model: no official WiiMC download, no recovery copy
        # required. Declared-but-wrong hash still fails (other test).
        override = self.patched / "apps/WiiMC/boot.dol"
        override.parent.mkdir(parents=True)
        override.write_bytes(fake_dol())
        overlay(self.patched, self.dist)
        path = self.dist / "maizo/MODULE_MANIFEST.json"
        manifest = json.loads(path.read_text())
        del manifest["wiimc_official_sha256"]
        path.write_text(json.dumps(manifest))
        result = self.verify()
        self.assertEqual(result.returncode, 0, result.stderr)


class SafeDefaultTests(unittest.TestCase):
    def test_fresh_install_defaults_to_stable_and_labels_experimental(self):
        config = (ROOT / "source/config.c").read_text()
        self.assertIn("c->media_player=1;", config)
        settings = (ROOT / "source/settings.c").read_text()
        self.assertIn("COM HID (EXPERIMENTAL)", settings)
        ui = (ROOT / "source/ui.c").read_text()
        self.assertIn("HID EXPERIMENTAL", ui)
        launch = (ROOT / "source/launch.c").read_text()
        self.assertIn('"%s/maizo/maizo-launch.txt"', launch)


if __name__ == "__main__":
    unittest.main()
