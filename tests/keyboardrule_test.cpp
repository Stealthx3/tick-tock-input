// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The rule "a real keyboard is connected" (src/core/keyboardrule.h) against
// udev property sets: what `udevadm info` lists for each /dev/input/eventN,
// with the parent inputN's KEY, PRODUCT and NAME, from 64-bit machines.
//
// Read from real devices (KEY, bus, vendor and product, and the ID_INPUT
// flags; the input and event numbers in DEVPATH and the version in PRODUCT
// are placeholders):
//   - the four Steam Deck OLED nodes (deck*), on Fedora 45;
//   - the wireless mouse with a keyboard on its node (its vendor and product
//     numbers are placeholders too).
// Every other set is written by hand after typical udevadm output, not
// recorded from one machine; their names are generic and their vendor and
// product numbers, other than Valve's, made up.

#include <keyboardrule.h>

#include <QTest>

using namespace ticktock::input;

namespace
{
// A full keyboard's key bitmap (codes 1 to 63 and more).
const std::string fullKeys = "1000000000007 ff9f207ac14057ff febeffdfffefffff fffffffffffffffe";

const DeviceProperties usbKeyboard = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:14.0/usb1/1-2/1-2:1.0/usb-hid/input/input12/event5"},
    {"DEVNAME", "/dev/input/event5"},
    {"SUBSYSTEM", "input"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"ID_BUS", "usb"},
    {"ID_VENDOR_ID", "1a2b"},
    {"ID_MODEL_ID", "3c4d"},
    {"PRODUCT", "3/1a2b/3c4d/110"},
    {"NAME", "\"Generic USB Keyboard\""},
    {"KEY", fullKeys},
};

const DeviceProperties laptopKeyboard = {
    {"DEVPATH", "/devices/platform/i8042/serio0/input/input3/event3"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"ID_BUS", "i8042"},
    {"PRODUCT", "11/1/1/ab41"},
    {"NAME", "\"AT Translated Set 2 keyboard\""},
    {"KEY", "402000000 3803078f800d001 feffffdfffefffff fffffffffffffffe"},
};

// Steam Deck OLED: its built-in keyboard port reports a laptop's full key
// map, though the machine has no keyboard there.
const DeviceProperties deckBuiltInPort = {
    {"DEVPATH", "/devices/platform/i8042/serio0/input/input0/event0"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "11/1/1/0"},
    {"NAME", "\"AT Translated Set 2 keyboard\""},
    {"KEY", "402000007 ff803078f800d001 feffffdfffcfffff fffffffffffffffe"},
};

// Steam Deck OLED: the built-in controller in its default mouse-and-keyboard
// mode; its keyboard node has letter and number keys.
const DeviceProperties deckControllerKeys = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:08.1/0000:04:00.4/usb3/3-3/3-3:1.0/usb-hid/input/input8/event8"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"ID_BUS", "usb"},
    {"PRODUCT", "3/28de/1205/0"},
    {"NAME", "\"Valve Software Steam Controller\""},
    {"KEY", "e080ffdf01cfffff fffffffffffffffe"},
};

// Steam Deck OLED: the controller's mouse node.
const DeviceProperties deckControllerMouse = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:08.1/0000:04:00.4/usb3/3-3/3-3:1.0/usb-hid/input/input9/event9"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_MOUSE", "1"},
    {"PRODUCT", "3/28de/1205/0"},
    {"NAME", "\"Valve Software Steam Controller\""},
    {"KEY", "30000 0 0 0 0"},
};

// Steam Deck OLED: the gamepad node.
const DeviceProperties deckGamepad = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:08.1/0000:04:00.4/usb3/3-3/3-3:1.2/usb-hid/input/input10/event10"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_JOYSTICK", "1"},
    {"PRODUCT", "3/28de/1205/0"},
    {"NAME", "\"Steam Deck\""},
};

// A wireless mouse with a keyboard on its node: extra buttons sent as keys.
const DeviceProperties mouseWithKeyboardNode = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:14.0/usb1/1-6/1-6:1.2/usb-hid/input/input20/event10"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_MOUSE", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"ID_BUS", "usb"},
    {"PRODUCT", "3/1a2b/9c8d/0"},
    {"NAME", "\"Wireless mouse\""},
    {"KEY", "3f00733fff 0 0 483ffff17aff32d bfd4444600000000 ffff0001 130ff38b17d007 ffff7bfad9415fff ffbeffdfffefffff fffffffffffffffe"},
};

// A keyboard with a touchpad on the same node (written by hand): counts.
const DeviceProperties keyboardWithTouchpadNode = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:14.0/usb1/1-7/1-7:1.0/usb-hid/input/input22/event12"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"ID_INPUT_TOUCHPAD", "1"},
    {"PRODUCT", "3/1a2b/4e5f/111"},
    {"KEY", fullKeys},
};

const MachineInfo deckOled{"Valve", "Galileo"};
const MachineInfo deckLcd{"Valve", "Jupiter"};
const MachineInfo someLaptop{"Example Vendor", "Example Laptop 14"};

// The same vendor seen only through PRODUCT (no USB parent properties).
const DeviceProperties valveByProduct = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:14.0/usb1/1-4/1-4:1.2/usb-hid/input/input20/event15"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "3/28DE/1142/111"},
    {"KEY", fullKeys},
};

const DeviceProperties powerButton = {
    {"DEVPATH", "/devices/LNXSYSTM:00/LNXPWRBN:00/input/input2/event2"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "19/0/1/0"},
    {"NAME", "\"Power Button\""},
    {"KEY", "10000000000000 0"},
};

const DeviceProperties videoBus = {
    {"DEVPATH", "/devices/LNXSYSTM:00/LNXSYBUS:00/PNP0A08:00/LNXVIDEO:00/input/input4/event4"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "19/0/6/0"},
    {"NAME", "\"Video Bus\""},
    {"KEY", "3e000b00000000 0 0 0"},
};

const DeviceProperties lidSwitch = {
    {"DEVPATH", "/devices/LNXSYSTM:00/LNXSYBUS:00/PNP0C0D:00/input/input1/event1"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_SWITCH", "1"},
    {"PRODUCT", "19/0/5/0"},
    {"NAME", "\"Lid Switch\""},
};

const DeviceProperties uinputKeyboard = {
    {"DEVPATH", "/devices/virtual/input/input40/event21"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "3/1234/5678/1"}, // uinput may claim any bus
    {"NAME", "\"Software keyboard\""},
    {"KEY", fullKeys},
};

const DeviceProperties virtualBusKeyboard = {
    {"DEVPATH", "/devices/platform/some-driver/input/input41/event22"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "6/0/0/0"},
    {"KEY", fullKeys},
};

// Steam's virtual gamepad (uinput, Valve).
const DeviceProperties steamVirtualGamepad = {
    {"DEVPATH", "/devices/virtual/input/input30/event20"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_JOYSTICK", "1"},
    {"PRODUCT", "3/28de/11ff/1"},
    {"NAME", "\"Microsoft X-Box 360 pad 0\""},
};

// A gamepad that also says it is a keyboard.
const DeviceProperties gamepadWithKeys = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:14.0/usb1/1-3/1-3:1.0/usb-hid/input/input14/event7"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_JOYSTICK", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "3/e0f/101/111"},
    {"KEY", fullKeys},
};

// A Bluetooth LE keyboard comes through uhid, under /devices/virtual/misc.
const DeviceProperties bluetoothLeKeyboard = {
    {"DEVPATH", "/devices/virtual/misc/uhid/bt-hid/input/input25/event9"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"ID_BUS", "bluetooth"},
    {"PRODUCT", "5/1a2b/5e6f/1"},
    {"NAME", "\"Generic Bluetooth Keyboard\""},
    {"KEY", fullKeys},
};

// A media remote's receiver: a keyboard by udev, with no letter keys.
const DeviceProperties mediaKeys = {
    {"DEVPATH", "/devices/pci0000:00/0000:00:14.0/usb1/1-5/1-5:1.1/usb-hid/input/input16/event11"},
    {"ID_INPUT", "1"},
    {"ID_INPUT_KEY", "1"},
    {"ID_INPUT_KEYBOARD", "1"},
    {"PRODUCT", "3/1a2b/7a8b/110"},
    {"KEY", "1f 0 0 0 0 0 0 0 0 0 0 0 7fff0000 0 0 0 1c000000000000 0"},
};

DeviceProperties without(DeviceProperties p, int code)
{
    // A full keyboard with one key missing from its lowest word.
    std::string bitmap = p["KEY"];
    const auto last = bitmap.rfind(' ');
    unsigned long long low = std::strtoull(bitmap.substr(last + 1).c_str(), nullptr, 16);
    low &= ~(1ULL << code);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%llx", low);
    p["KEY"] = bitmap.substr(0, last + 1) + buf;
    return p;
}
}

class KeyboardRuleTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void bitmap()
    {
        QVERIFY(bitmapHasKey("10000000000000 0", 116, 64)); // KEY_POWER
        QVERIFY(!bitmapHasKey("10000000000000 0", 115, 64));
        QVERIFY(!bitmapHasKey("10000000000000 0", 2, 64));
        QVERIFY(bitmapHasKey(fullKeys, 30, 64));
        QVERIFY(!bitmapHasKey(fullKeys, 0, 64));
        QVERIFY(!bitmapHasKey("", 30, 64));
        QVERIFY(!bitmapHasKey("zz", 1, 64));
        QVERIFY(!bitmapHasKey(fullKeys, 4000, 64)); // past the last word
        // 32-bit words: the same keys, written in more words.
        QVERIFY(bitmapHasKey("100000 0 0 0", 116, 32));
    }

    void devices_data()
    {
        QTest::addColumn<DeviceProperties>("device");
        QTest::addColumn<bool>("counts");
        QTest::addColumn<QString>("reason");
        QTest::newRow("usb keyboard") << usbKeyboard << true << QStringLiteral("keyboard with letter");
        QTest::newRow("laptop keyboard") << laptopKeyboard << true << QStringLiteral("keyboard with letter");
        QTest::newRow("bluetooth le keyboard (uhid)") << bluetoothLeKeyboard << true << QStringLiteral("keyboard with letter");
        QTest::newRow("deck controller keys") << deckControllerKeys << false << QStringLiteral("Valve");
        QTest::newRow("deck controller mouse") << deckControllerMouse << false << QStringLiteral("not a keyboard");
        QTest::newRow("deck gamepad") << deckGamepad << false << QStringLiteral("not a keyboard");
        QTest::newRow("mouse with a keyboard on its node") << mouseWithKeyboardNode << false << QStringLiteral("a mouse that also reports keys");
        QTest::newRow("keyboard with a touchpad on its node") << keyboardWithTouchpadNode << true << QStringLiteral("keyboard with letter");
        // With no machine known, the built-in port is a laptop's keyboard.
        QTest::newRow("built-in port, no machine") << deckBuiltInPort << true << QStringLiteral("keyboard with letter");
        QTest::newRow("valve by PRODUCT only") << valveByProduct << false << QStringLiteral("Valve");
        QTest::newRow("power button") << powerButton << false << QStringLiteral("lacks number keys");
        QTest::newRow("video bus") << videoBus << false << QStringLiteral("lacks number keys");
        QTest::newRow("lid switch") << lidSwitch << false << QStringLiteral("not a keyboard");
        QTest::newRow("uinput keyboard") << uinputKeyboard << false << QStringLiteral("virtual device");
        QTest::newRow("BUS_VIRTUAL keyboard") << virtualBusKeyboard << false << QStringLiteral("virtual device");
        QTest::newRow("steam virtual gamepad") << steamVirtualGamepad << false << QStringLiteral("not a keyboard");
        QTest::newRow("gamepad with keys") << gamepadWithKeys << false << QStringLiteral("joystick");
        QTest::newRow("media keys") << mediaKeys << false << QStringLiteral("lacks number keys");
        QTest::newRow("no KEY_5") << without(usbKeyboard, 6) << false << QStringLiteral("lacks number keys");
        QTest::newRow("no KEY_T") << without(usbKeyboard, 20) << false << QStringLiteral("lacks letter keys (KEY_Q to KEY_P)");
        QTest::newRow("no KEY_L") << without(usbKeyboard, 38) << false << QStringLiteral("lacks letter keys (KEY_A to KEY_L)");
        QTest::newRow("no KEY_Z is fine") << without(usbKeyboard, 44) << true << QStringLiteral("keyboard with letter");
        DeviceProperties noKey = usbKeyboard;
        noKey.erase("KEY");
        QTest::newRow("no key bitmap") << noKey << false << QStringLiteral("lacks number keys");
    }

    void devices()
    {
        QFETCH(DeviceProperties, device);
        QFETCH(bool, counts);
        QFETCH(QString, reason);
        const KeyboardVerdict v = judgeKeyboard(device, 64);
        QCOMPARE(v.counts, counts);
        QVERIFY2(QString::fromStdString(v.reason).contains(reason), v.reason.c_str());
    }

    // The machine decides for the built-in keyboard port.
    void builtInPortByMachine()
    {
        QVERIFY(!judgeKeyboard(deckBuiltInPort, deckOled, 64).counts);
        QVERIFY(QString::fromStdString(judgeKeyboard(deckBuiltInPort, deckOled, 64).reason).contains(QStringLiteral("Steam Deck (OLED)")));
        QVERIFY(!judgeKeyboard(deckBuiltInPort, deckLcd, 64).counts);
        QVERIFY(judgeKeyboard(deckBuiltInPort, someLaptop, 64).counts);
        QVERIFY(judgeKeyboard(laptopKeyboard, someLaptop, 64).counts);
        // Only the built-in port: a USB keyboard on a Deck still counts.
        QVERIFY(judgeKeyboard(usbKeyboard, deckOled, 64).counts);
        QVERIFY(judgeKeyboard(bluetoothLeKeyboard, deckOled, 64).counts);
        // Exact names only.
        QVERIFY(judgeKeyboard(deckBuiltInPort, MachineInfo{"Valve", "Galileo 2"}, 64).counts);
        QVERIFY(handheldWithoutBuiltInKeyboard(deckOled));
        QVERIFY(!handheldWithoutBuiltInKeyboard(someLaptop));
    }

    void anyOf()
    {
        // A Steam Deck OLED with nothing plugged in: no real keyboard.
        const std::vector<DeviceProperties> deck = {powerButton, videoBus, lidSwitch, deckBuiltInPort, deckControllerKeys, deckControllerMouse, deckGamepad, steamVirtualGamepad};
        QVERIFY(!anyRealKeyboard(deck, deckOled, 64));
        QVERIFY(!anyRealKeyboard(deck, deckLcd, 64));
        // The same with a USB keyboard plugged in.
        std::vector<DeviceProperties> plugged = deck;
        plugged.push_back(usbKeyboard);
        QVERIFY(anyRealKeyboard(plugged, deckOled, 64));
        // The Deck with only the mouse that has a keyboard on its node.
        std::vector<DeviceProperties> mouseOnly = deck;
        mouseOnly.push_back(mouseWithKeyboardNode);
        QVERIFY(!anyRealKeyboard(mouseOnly, deckOled, 64));
        // That mouse alone, and with a USB keyboard.
        QVERIFY(!anyRealKeyboard({mouseWithKeyboardNode}, someLaptop, 64));
        QVERIFY(anyRealKeyboard({mouseWithKeyboardNode, usbKeyboard}, someLaptop, 64));
        // A laptop counts its own keyboard (the same port as the Deck's).
        QVERIFY(anyRealKeyboard({powerButton, lidSwitch, deckBuiltInPort}, someLaptop, 64));
        QVERIFY(!anyRealKeyboard({}, 64));
    }
};

QTEST_GUILESS_MAIN(KeyboardRuleTest)
#include "keyboardrule_test.moc"
