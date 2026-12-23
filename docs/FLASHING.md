# Flash it for the first time

Two ways:

| | USB | Shelly web UI |
|---|---|---|
| Needs | USB-UART adapter and wiring | Nothing |
| Backup of the Shelly firmware | Yes | **Not possible** |
| Way back to the Shelly firmware | Yes, with the backup | **None**, unless you made a USB backup before |
| File | `shelly-1-gen4-outlet-vX.Y.Z.bin` | `shelly-1-gen4-outlet-vX.Y.Z-webui.zip` |

After the first time, [updates](UPDATING.md) go through Home Assistant.

Either way ends the Shelly warranty.

## USB

> ⚠️ **Never connect the Shelly to mains while the adapter is connected.** The pins are not isolated from mains. It can kill you, and it can destroy the Shelly and the computer. Take the Shelly out of the wall and disconnect everything else from it. It gets its power from the adapter.

### What you need

- A USB-UART adapter that has 3.3 V, such as a CP2102
- A cable or adapter board from the Shelly's 7 small pins (1.27 mm) to jumper wires (2.54 mm)
- [esptool](https://github.com/espressif/esptool): `pip install esptool`

### 1. Connect

| Adapter | Shelly |
|---|---|
| RXD | Pin 2 (TXD) |
| TXD | Pin 3 (RXD) |
| **3.3 V** | Pin 4 (3.3 V) |
| | Pin 6 (GPIO0), see step 2 |
| GND | Pin 7 (GND) |

Pin 1 (ESP_DBG_UART) and pin 5 (RESET) stay unconnected. RXD and TXD cross over, as in the table.

> **Never use the 5 V pin of the adapter.** It destroys the chip.

![The Shelly with an adapter board and a CP2102](images/shelly1gen4-adapter-and-cp2102.jpg)
![The adapter board on the 7 pins](images/shelly1gen4-adapter-mounted.jpg)
![Everything connected. The white wire bridges GPIO0 to GND](images/shelly1gen4-flash-setup-wired.jpg)

### 2. Start it in flash mode

1. Disconnect 3.3 V.
2. Bridge pin 6 (GPIO0) to pin 7 (GND).
3. Connect 3.3 V.

Do this again whenever a command below cannot connect.

### 3. Back up the Shelly firmware

**Do not skip this.** The backup is the only way back. It contains keys that are different for each device and that Shelly Cloud and Shelly's updates need, so make one for every device and keep them apart.

Replace `<PORT>` with the serial port, such as `/dev/cu.usbserial-0001`. The first command shows the MAC address to use in the file name.

```bash
esptool.py --chip esp32c6 --port <PORT> chip_id
```

```bash
esptool.py --chip esp32c6 --port <PORT> --baud 115200 read_flash 0x0 ALL shelly-1-gen4-stock-<MAC>.bin
```

```bash
esptool.py --chip esp32c6 --port <PORT> --baud 115200 verify_flash 0x0 shelly-1-gen4-stock-<MAC>.bin
```

Reading takes 5 to 10 minutes or more. Go on only if the last command says it verified **8388608 bytes** and ends with **verify OK (digest matched)**. Store the file somewhere safe.

### 4. Flash

```bash
esptool.py --chip esp32c6 --port <PORT> --baud 115200 erase_flash
```

```bash
esptool.py --chip esp32c6 --port <PORT> --baud 115200 write_flash 0x0 shelly-1-gen4-outlet-vX.Y.Z.bin
```

### 5. Start it

1. Remove the bridge between GPIO0 and GND.
2. Disconnect 3.3 V, wait two seconds, and connect it again.

The LED blinks fast: it is ready to [pair](PAIRING.md). You can do that while it still gets its power from the adapter.

To see its log, open the port at 115200 baud, for example with `screen <PORT> 115200`.

## Shelly web UI

> ⚠️ **There is no way back**, unless you made a USB backup of this device before. It also leaves a permanent mark in the chip that third-party firmware has been installed.

1. Open the Shelly's IP address in a browser.
2. In the firmware settings, choose to install from a file, and select the `.zip`.
3. Wait until the LED blinks fast. If it does not restart by itself, cut the power for a moment.
4. **Hold the button for 10 seconds, then release it.** Do not skip this. The Shelly firmware leaves data behind that makes updates through Home Assistant fail without any message.
5. [Pair it](PAIRING.md).

## Go back to the Shelly firmware

With the device in flash mode, as in step 2, and with the backup of this same device:

```bash
esptool.py --chip esp32c6 --port <PORT> --baud 115200 erase_flash
```

```bash
esptool.py --chip esp32c6 --port <PORT> --baud 115200 write_flash 0x0 shelly-1-gen4-stock-<MAC>.bin
```

Then remove the bridge and cut the power for a moment. The original project has tested this on three devices: Shelly Cloud and Shelly's own updates worked again.
