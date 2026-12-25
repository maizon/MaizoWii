#!/usr/bin/env python3
"""Add isolated Microsoft Xbox 360 wired XInput support to MaizoGameCube."""
from pathlib import Path
import sys

ENTRY = """\t{ 0x045e, 0x028e, 1, 0, 0xffff, 1, 0, 0,
\t{0x0, 0x0}, {0x3, 0x10}, {0x3, 0x20}, {0x3, 0x40}, {0x3, 0x80}, {0x0, 0x0}, {0x2, 0x20},
\t{0x3, 0x01}, {0x3, 0x02}, {0x2, 0x10},
\t{0x2, 0x04}, {0x2, 0x02}, {0x2, 0x08}, {0x2, 0x01},
\t{0x0, 0x0}, {0x0, 0x0}, {0x0, 0x0}, {0x0, 0x0},
\t{0x7, 0x0, 0x320}, {0x9, 0x0, 0x320}, {0xb, 0x0, 0x320}, {0xd, 0x0, 0x320}, 0x4, 0x5 },
"""

def replace_once(text, old, new, label):
    if old not in text:
        raise SystemExit(f"Xbox360 integration anchor missing: {label}")
    return text.replace(old, new, 1)

def apply(root: Path):
    header = root / "kernel/HID_controllers.h"
    h_raw = header.read_text()
    h_eol = "\r\n" if "\r\n" in h_raw else "\n"
    h = h_raw.replace("\r\n", "\n")
    if "0x045e, 0x028e" not in h:
        anchor = "\n};\n\nu8 RumbleDataOn_0079_0006"
        h = replace_once(h, anchor, "\n" + ENTRY + "};\n\nu8 RumbleDataOn_0079_0006", "DefControllers")
        header.write_text(h.replace("\n", h_eol))
 
    pad = root / "loader/source/ppc/PADReadGC/source/PADReadGC.c"
    p_raw = pad.read_text()
    p_eol = "\r\n" if "\r\n" in p_raw else "\n"
    p = p_raw.replace("\r\n", "\n")
    p = replace_once(
        p,
        "\t\tif( HID_CTRL->DigitalLR == 1)\t//digital trigger buttons only",
        "\t\tif ((HID_CTRL->VID == 0x045E) && (HID_CTRL->PID == 0x028E))\n"
        "\t\t{\n"
        "\t\t\t/* LB/RB and analog LT/RT both assert the GC trigger bits. */\n"
        "\t\t\tif ((HID_Packet[3] & 0x01) || HID_Packet[4] >= 30) button |= PAD_TRIGGER_L;\n"
        "\t\t\tif ((HID_Packet[3] & 0x02) || HID_Packet[5] >= 30) button |= PAD_TRIGGER_R;\n"
        "\t\t}\n"
        "\t\telse if( HID_CTRL->DigitalLR == 1)\t//digital trigger buttons only",
        "XInput digital triggers",
    )

    p = replace_once(
        p,
        "\t\t/* then triggers */\n\t\tif( HID_CTRL->DigitalLR == 1)",
        "\t\t/* then triggers */\n"
        "\t\tif ((HID_CTRL->VID == 0x045E) && (HID_CTRL->PID == 0x028E))\n"
        "\t\t{\n"
        "\t\t\tPad[chan].triggerLeft = HID_Packet[4];\n"
        "\t\t\tPad[chan].triggerRight = HID_Packet[5];\n"
        "\t\t}\n"
        "\t\telse if( HID_CTRL->DigitalLR == 1)",
        "XInput analog triggers",
    )

    p = replace_once(
        p,
        "\t\tif ((HID_CTRL->VID == 0x044F) && (HID_CTRL->PID == 0xB303))\t//Logitech Thrustmaster Firestorm Dual Analog 2",
        "\t\tif ((HID_CTRL->VID == 0x045E) && (HID_CTRL->PID == 0x028E))\n"
        "\t\t{\n"
        "\t\t\t/* XInput axes are signed 16-bit LE; Nintendont stores the high byte. */\n"
        "\t\t\tstickX = (s8)HID_Packet[HID_CTRL->StickX.Offset];\n"
        "\t\t\tstickY = ((s8)HID_Packet[HID_CTRL->StickY.Offset] == -128) ? 127 : -(s8)HID_Packet[HID_CTRL->StickY.Offset];\n"
        "\t\t\tsubstickX = (s8)HID_Packet[HID_CTRL->CStickX.Offset];\n"
        "\t\t\tsubstickY = ((s8)HID_Packet[HID_CTRL->CStickY.Offset] == -128) ? 127 : -(s8)HID_Packet[HID_CTRL->CStickY.Offset];\n"
        "\t\t}\n"
        "\t\telse if ((HID_CTRL->VID == 0x044F) && (HID_CTRL->PID == 0xB303))\t//Logitech Thrustmaster Firestorm Dual Analog 2",
        "XInput signed axes",
    )
    pad.write_text(p.replace("\n", p_eol))

    hid = root / "kernel/HID.c"
    hid_raw = hid.read_text()
    hid_eol = "\r\n" if "\r\n" in hid_raw else "\n"
    source = hid_raw.replace("\r\n", "\n")
    source = replace_once(
        source,
        "else if(!HIDControllerConnected &&\n\t\t\t\t((bInterfaceProtocol != USB_PROTOCOL_KEYBOARD &&\n\t\t\t\t  bInterfaceProtocol != USB_PROTOCOL_MOUSE) ||\n\t\t\t\t (DeviceVID == 0x045E && DevicePID == 0x028E &&\n\t\t\t\t  bInterfaceClass == 0xFF && bInterfaceSubClass == 0x5D && bInterfaceProtocol == 0x01)))\n\t\t\t{",
        "else if(!HIDControllerConnected &&\n\t\t\t\t((bInterfaceProtocol != USB_PROTOCOL_KEYBOARD &&\n\t\t\t\t  bInterfaceProtocol != USB_PROTOCOL_MOUSE) ||\n\t\t\t\t (DeviceVID == 0x045E && DevicePID == 0x028E &&\n\t\t\t\t  bInterfaceClass == 0xFF && bInterfaceSubClass == 0x5D && bInterfaceProtocol == 0x01)))\n\t\t\t{\n"
        "\t\t\t\t/* Do not claim a different vendor protocol under this VID/PID. */\n"
        "\t\t\t\tif (DeviceVID == 0x045E && DevicePID == 0x028E &&\n"
        "\t\t\t\t    (bInterfaceClass != 0xFF || bInterfaceSubClass != 0x5D || bInterfaceProtocol != 0x01))\n"
        "\t\t\t\t\tcontinue;",
        "XInput interface signature",
    )
    if "Xbox 360 XInput sends short status packets" not in source:
        source = replace_once(
            source,
            "void HIDIRQRead()\n{\n\tu8 controllerNumber;\n",
            "void HIDIRQRead()\n{\n\tu8 controllerNumber;\n"
            "\t/* Xbox 360 XInput sends short status packets during startup. */\n"
            "\tif ((HID_CTRL->VID == 0x045E) && (HID_CTRL->PID == 0x028E) &&\n"
            "\t    (Packet[0] != 0x00 || Packet[1] != 0x14))\n"
            "\t\tgoto dohidirqread;\n",
            "XInput short-packet filter",
        )
    hid.write_text(source.replace("\n", hid_eol))

def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: integrate_x360.py <MaizoGameCube source root>")
    apply(Path(sys.argv[1]))

if __name__ == "__main__":
    main()
