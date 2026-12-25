"""Regression checks for the isolated Xbox 360 XInput support."""
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import integrate_x360

class Xbox360GameCubeIntegration(unittest.TestCase):
    def test_patch_adds_only_the_exact_xinput_vid_pid(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "kernel").mkdir()
            (root / "loader/source/ppc/PADReadGC/source").mkdir(parents=True)
            (root / "kernel/HID_controllers.h").write_text(
                "controller DefControllers[] = {\n};\n\nu8 RumbleDataOn_0079_0006[14];\n"
            )
            (root / "kernel/HID.c").write_text(
                "else if(!HIDControllerConnected &&\n"
                "\t\t\t\t(bInterfaceProtocol != USB_PROTOCOL_KEYBOARD) &&\n"
                "\t\t\t\t(bInterfaceProtocol != USB_PROTOCOL_MOUSE))\n"
                "\t\t\t{\n"
            )
            pad = root / "loader/source/ppc/PADReadGC/source/PADReadGC.c"
            pad.write_text(
                "void HIDIRQRead()\n{\n\tu8 controllerNumber;\n"
                "\tswitch( HID_CTRL->MultiIn )\n\t{\n\t}\n"
                "dohidirqread:\n\tHIDInterruptMessage(0, Packet, wMaxPacketSize, "
                "bEndpointAddressController, hidqueue, hidreadcontrollermsg);\n}\n"
                "\t\tif( HID_CTRL->DigitalLR == 1)\t//digital trigger buttons only\n"
                "\t\t/* then triggers */\n\t\tif( HID_CTRL->DigitalLR == 1)\n"
                "\t\tif ((HID_CTRL->VID == 0x044F) && (HID_CTRL->PID == 0xB303))\t"
                "//Logitech Thrustmaster Firestorm Dual Analog 2\n"
            )
            integrate_x360.apply(root)
            h = (root / "kernel/HID_controllers.h").read_text()
            p = pad.read_text()
            self.assertIn("0x045e, 0x028e", h)
            self.assertIn("Packet[1] != 0x14", p)
            self.assertIn("HID_Packet[5] >= 30", p)
            self.assertIn("HID_Packet[4] >= 30", p)
            self.assertIn("Pad[chan].triggerLeft = HID_Packet[4]", p)
            self.assertIn("stickX = (s8)HID_Packet[HID_CTRL->StickX.Offset]", p)
            self.assertIn("== -128) ? 127 :", p)
            self.assertIn("else if( HID_CTRL->DigitalLR == 1)", p)
            hiddrv = (root / "kernel/HID.c").read_text()
            self.assertIn("bInterfaceSubClass != 0x5D", hiddrv)
            self.assertIn("bInterfaceProtocol != 0x01", hiddrv)

    def test_xinput_profile_matches_report_offsets(self):
        profile = (ROOT.parent.parent / "nintendont-controllers/045E_028E.ini")
        if not profile.exists():
            profile = ROOT.parents[2] / "nintendont-controllers/045E_028E.ini"
        data = profile.read_text()
        for item in ("VID=045E", "PID=028E", "A=3,10", "B=3,20",
                     "L=3,01", "R=3,02", "StickX=7", "StickY=9",
                     "CStickX=11", "CStickY=13", "LAnalog=4", "RAnalog=5"):
            self.assertIn(item, data)

if __name__ == "__main__":
    unittest.main()
