#!/usr/bin/env python3
"""Compile the production input mapping header with host GCC.

Covers Wiimote/Nunchuk/Classic/GameCube/keyboard translation, analog
deadzone and the repeat state machine. Hardware/IOS behaviour is NOT
established here; that needs the physical Wii.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r"""
#include <assert.h>
#include "input_map.h"
int main(void){
 /* GameCube */
 assert(mz_map_gc(MZ_PAD_A)==MZ_ACT_ACCEPT);
 assert(mz_map_gc(MZ_PAD_B)==MZ_ACT_BACK);
 assert(mz_map_gc(MZ_PAD_X)==MZ_ACT_SEARCH);
 assert(mz_map_gc(MZ_PAD_Y)==MZ_ACT_DETAIL);
 assert(mz_map_gc(MZ_PAD_START)==MZ_ACT_SETTINGS);
 assert(mz_map_gc(MZ_PAD_Z)==MZ_ACT_REFRESH);
 assert(mz_map_gc(MZ_PAD_L)==MZ_ACT_TAB_PREV);
 assert(mz_map_gc(MZ_PAD_R)==MZ_ACT_TAB_NEXT);
 /* Wiimote core: HOME is home, -/+ switch system */
 assert(mz_map_wpad(MZ_WPAD_HOME,0)==MZ_ACT_HOME);
 assert(mz_map_wpad(MZ_WPAD_MINUS,0)==MZ_ACT_TAB_PREV);
 assert(mz_map_wpad(MZ_WPAD_PLUS,0)==MZ_ACT_TAB_NEXT);
 assert(mz_map_wpad(MZ_WPAD_1,0)==MZ_ACT_SEARCH);
 assert(mz_map_wpad(MZ_WPAD_2,0)==MZ_ACT_DETAIL);
 /* Classic expansion bits (the old frontend ignored these) */
 assert(mz_map_wpad(MZ_CLASSIC_A,2)==MZ_ACT_ACCEPT);
 assert(mz_map_wpad(MZ_CLASSIC_B,2)==MZ_ACT_BACK);
 assert(mz_map_wpad(MZ_CLASSIC_X,2)==MZ_ACT_SEARCH);
 assert(mz_map_wpad(MZ_CLASSIC_Y,2)==MZ_ACT_DETAIL);
 assert(mz_map_wpad(MZ_CLASSIC_PLUS,2)==MZ_ACT_SETTINGS);
 assert(mz_map_wpad(MZ_CLASSIC_MINUS,2)==MZ_ACT_REFRESH);
 assert(mz_map_wpad(MZ_CLASSIC_HOME,2)==MZ_ACT_HOME);
 assert(mz_map_wpad(MZ_CLASSIC_L,2)==MZ_ACT_TAB_PREV);
 assert(mz_map_wpad(MZ_CLASSIC_ZR,2)==MZ_ACT_TAB_NEXT);
 /* Same <<16 bits mean Nunchuk C/Z when a Nunchuk is attached */
 assert(mz_map_wpad(MZ_NUNCHUK_C,1)==MZ_ACT_DETAIL);
 assert(mz_map_wpad(MZ_NUNCHUK_Z,1)==MZ_ACT_SEARCH);
 /* Keyboard */
 assert(mz_map_key_usage(0x28)==MZ_ACT_ACCEPT); /* Enter */
 assert(mz_map_key_usage(0x29)==MZ_ACT_BACK);   /* Esc */
 assert(mz_map_key_usage(0x52)==MZ_ACT_UP);
 assert(mz_map_key_usage(0x14)==MZ_ACT_TAB_PREV); /* Q */
 assert(mz_map_key_usage(0x08)==MZ_ACT_TAB_NEXT); /* E */
 assert(mz_map_key_usage(0x3a)==MZ_ACT_SETTINGS); /* F1 */
 assert(mz_key_char(0x04,0)=='a'&&mz_key_char(0x04,1)=='A');
 assert(mz_key_char(0x1e,0)=='1'&&mz_key_char(0x27,0)=='0');
 assert(mz_key_char(0x2c,0)==' '&&mz_key_char(0x2d,0)=='-');
 assert(mz_key_char(0x28,0)==0);
 /* Analog deadzone */
 assert(mz_axis_dirs(10,-10,45)==0);
 assert(mz_axis_dirs(90,0,45)==MZ_ACT_RIGHT);
 assert(mz_axis_dirs(0,90,45)==MZ_ACT_UP);
 assert(mz_axis_dirs(0,-90,45)==MZ_ACT_DOWN);
 assert(mz_cstick_dirs(-90,0,60)==MZ_ACT_TAB_PREV);
 assert(mz_cstick_dirs(0,-90,60)==MZ_ACT_PAGE_DOWN);
 /* Repeat: press once, silence during delay, then repeats */
 MzRepeat r={0,0};
 assert(mz_repeat_step(&r,MZ_ACT_DOWN,22,6)==MZ_ACT_DOWN);
 for(int f=0;f<21;f++)assert(mz_repeat_step(&r,MZ_ACT_DOWN,22,6)==0);
 assert(mz_repeat_step(&r,MZ_ACT_DOWN,22,6)==MZ_ACT_DOWN);
 int repeats=0;
 for(int f=0;f<120;f++)
  if(mz_repeat_step(&r,MZ_ACT_DOWN,22,6))repeats++;
 assert(repeats>10&&repeats<60); /* accelerates but stays sane */
 assert(mz_repeat_step(&r,0,22,6)==0);
 assert(mz_repeat_step(&r,MZ_ACT_DOWN,22,6)==MZ_ACT_DOWN);
 /* Non-repeatable buttons never repeat */
 MzRepeat r2={0,0};
 assert(mz_repeat_step(&r2,MZ_ACT_ACCEPT,22,6)==MZ_ACT_ACCEPT);
 for(int f=0;f<60;f++)assert(mz_repeat_step(&r2,MZ_ACT_ACCEPT,22,6)==0);
 /* Direction change presses immediately */
 MzRepeat r3={0,0};
 assert(mz_repeat_step(&r3,MZ_ACT_LEFT,22,6)==MZ_ACT_LEFT);
 assert(mz_repeat_step(&r3,MZ_ACT_RIGHT,22,6)==MZ_ACT_RIGHT);
 return 0;
}
"""


class InputMapTests(unittest.TestCase):
    def test_production_mapping(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "harness.c"
            exe = Path(td) / "harness"
            src.write_text(HARNESS)
            subprocess.run(
                [cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "include"), str(src), "-o", str(exe)],
                check=True, capture_output=True, text=True)
            subprocess.run([str(exe)], check=True,
                           capture_output=True, text=True)


if __name__ == "__main__":
    unittest.main()
