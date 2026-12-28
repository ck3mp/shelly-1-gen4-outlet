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
- [esptool](https://github.com/espressif/esptool) 5 or newer: `pip install esptool`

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

### 3. Back up the Shelly firmware and flash

```bash
python3 scripts/flash.py
```

This does all of it, with the newest version in `dist/`:

1. It reads the MAC address.
2. It saves the Shelly firmware to `flash_backups/shelly-1-gen4-stock-<MAC>.bin` and compares that with the chip. This takes about 15 minutes. If there is already a backup of this device, it keeps that one. If there is other firmware on it too, such as after an install from the web UI, the file is called `mixed` instead of `stock`. It then still holds the keys, but may not be a way back.
3. It asks before it erases anything. Type `ERASE` to go on.
4. It erases the chip and flashes the new firmware.

If it stops half way, run it again. If there is more than one serial port, choose one with `--port`. For another version, use `--image`.

**Keep a copy of the backup somewhere safe.** It is the only way back. It contains keys that are different for each device and that Shelly Cloud and Shelly's updates need, so every device needs its own.

Then go on with [step 4](#4-start-it).

<details>
<summary>The same by hand</summary>

Replace `<PORT>` with the serial port, such as `/dev/cu.usbserial-0001`. The first command shows the MAC address to use in the file name: the long one after `MAC:`, without the colons.

```bash
esptool --chip esp32c6 --port <PORT> --baud 115200 chip-id
```

```bash
esptool --chip esp32c6 --port <PORT> --baud 115200 read-flash 0x0 ALL flash_backups/shelly-1-gen4-stock-<MAC>.bin
```

```bash
esptool --chip esp32c6 --port <PORT> --baud 115200 verify-flash 0x0 flash_backups/shelly-1-gen4-stock-<MAC>.bin
```

Go on only if the last command says it verified **8388608 bytes** and ends with **Verification successful (digest matched)**.

```bash
esptool --chip esp32c6 --port <PORT> --baud 115200 erase-flash
```

```bash
esptool --chip esp32c6 --port <PORT> --baud 115200 write-flash 0x0 dist/shelly-1-gen4-outlet-vX.Y.Z.bin
```

</details>

### 4. Start it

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
esptool --chip esp32c6 --port <PORT> --baud 115200 erase-flash
```

```bash
esptool --chip esp32c6 --port <PORT> --baud 115200 write-flash 0x0 flash_backups/shelly-1-gen4-stock-<MAC>.bin
```

Then remove the bridge and cut the power for a moment. The original project has tested this on three devices: Shelly Cloud and Shelly's own updates worked again.
