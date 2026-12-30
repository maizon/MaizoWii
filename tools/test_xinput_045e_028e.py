"""Regression tests for Microsoft Xbox 360 wired XInput (045E:028E)."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

def decode_fixture(report):
    if len(report) < 20 or report[0] != 0 or report[1] != 20:
        return None
    dpad, buttons = report[2], report[3]
    return {
        "up": bool(dpad & 0x01), "down": bool(dpad & 0x02),
        "left": bool(dpad & 0x04), "right": bool(dpad & 0x08),
        "start": bool(dpad & 0x10), "back": bool(dpad & 0x20),
        "l3": bool(dpad & 0x40), "r3": bool(dpad & 0x80),
        "lb": bool(buttons & 0x01), "rb": bool(buttons & 0x02),
        "guide": bool(buttons & 0x04), "a": bool(buttons & 0x10),
        "b": bool(buttons & 0x20), "x": bool(buttons & 0x40),
        "y": bool(buttons & 0x80),
        "lt": report[4], "rt": report[5],
        "lx": int.from_bytes(report[6:8], "little", signed=True),
        "ly": int.from_bytes(report[8:10], "little", signed=True),
        "rx": int.from_bytes(report[10:12], "little", signed=True),
        "ry": int.from_bytes(report[12:14], "little", signed=True),
    }

class Xbox360XInputTests(unittest.TestCase):
    def test_real_wire_layout_and_signed_axes(self):
        # Up + Start; LB + A + Guide; LT=0x90, RT=0x20;
        # LX=+16384, LY=-16384, RX=+32767, RY=-32768.
        report = bytes.fromhex("00 14 11 15 90 20 00 40 00 C0 FF 7F 00 80 00 00 00 00 00 00")
        state = decode_fixture(report)
        self.assertTrue(state["up"] and state["start"])
        self.assertTrue(state["lb"] and state["a"] and state["guide"])
        self.assertEqual((state["lt"], state["rt"]), (0x90, 0x20))
        self.assertEqual((state["lx"], state["ly"], state["rx"], state["ry"]),
                         (16384, -16384, 32767, -32768))

    def test_startup_status_packets_are_rejected(self):
        self.assertIsNone(decode_fixture(bytes.fromhex("00 03 01 02 03")))
        self.assertIsNone(decode_fixture(bytes(20)))

    def test_frontend_has_exact_vendor_protocol_and_home_mapping(self):
        hid = (ROOT / "integrations/maizo_hid.inc").read_text()
        inp = (ROOT / "source/input.c").read_text()
        self.assertIn("vid==0x045E && pid==0x028E", hid)
        self.assertIn("d[0]!=0x00||d[1]!=0x14", hid)
        self.assertIn("d[3]&0x10", hid)
        self.assertIn("d[7]", hid)
        self.assertIn("d[9]", hid)
        self.assertIn("mh_x360_axis(d[7])", hid)
        self.assertIn("mh_x360_axis(d[9])", hid)
        self.assertIn("scaled=(v*96)/127", hid)
        self.assertIn("mh_ry[chan]=-mh_x360_axis(d[13]);", hid)
        self.assertNotIn("mh_ry[chan]=-mh_x360_axis(d[13]);}", hid)
        self.assertIn("mh_report_buttons[chan]=mz_remap_apply_pad(&mh_launch_remap,mask);", hid)  # IN-08: identity in frontend
        self.assertIn("d[4]>=30", hid)
        self.assertIn("d[5]>=30", hid)
        self.assertIn("it->bInterfaceSubClass!=0x5D", hid)
        self.assertIn("packet<20||packet>64", hid)
        self.assertIn("mh_vid==0x045E && mh_pid==0x028E", hid)
        self.assertIn("maizo_hid_power_held(port)", inp)
        self.assertIn("MZ_ACT_HOME", inp)
        self.assertIn("mh_power[chan]=0", hid)

    def test_profile_is_scoped_to_xbox_360_only(self):
        profile = ROOT / "vendor/nintendont-controllers/045E_028E.ini"
        text = profile.read_text()
        self.assertIn("VID=045E", text)
        self.assertIn("PID=028E", text)
        self.assertIn("StickX=7", text)
        self.assertIn("StickY=9", text)
        self.assertIn("CStickX=11", text)
        self.assertIn("CStickY=13", text)

if __name__ == "__main__":
    unittest.main()
