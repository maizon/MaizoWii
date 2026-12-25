"""Frontend HID profiles must consume Nintendont controller.ini semantics."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]

class NintendontHIDCompatibility(unittest.TestCase):
    def test_nintendont_button_order_is_translated_to_frontend_slots(self):
        src = (ROOT / "integrations/maizo_hid.inc").read_text()
        self.assertIn('button_keys[]={"A","B","X","Y","ZL","Z","L","R","S"}', src)
        self.assertIn("%s:/controller.ini", src)
        self.assertIn("%s:/controller.ini.ini", src)
        self.assertIn('static const int slot[]={0,1,2,3,-1,8,4,5,6}', src)
        self.assertIn('mh_profile.power.offset=off', src)
        self.assertIn('maizo_hid_power_held(int port)', src)

    def test_hat_mask_and_axis_deadzone_follow_ini_values(self):
        src = (ROOT / "integrations/maizo_hid.inc").read_text()
        self.assertIn("mh_profile.dpad_mask=same?used:0xFFFF", src)
        self.assertIn("d[b.offset]&mh_profile.dpad_mask", src)
        self.assertIn("mh_profile.axis_deadzone[index]", src)
        self.assertIn("mh_axis(d,mh_profile.stickx,mh_profile.axis_deadzone[0])", src)

    def test_frontend_consumes_nintendont_power_action(self):
        src = (ROOT / "source/input.c").read_text()
        self.assertIn("if(maizo_hid_power_held(port))per_device[DEV_USB]|=MZ_ACT_HOME", src)

if __name__ == "__main__":
    unittest.main()
