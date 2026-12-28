# Build it

Everything the build needs is in a container, with every version fixed. You need [Docker](https://docs.docker.com/get-docker/).

In VS Code, with the Dev Containers extension, run **Dev Containers: Reopen in Container**. Or in a terminal:

```bash
docker build -t shelly-gen4-builder:idf-v5.5.2-matter-2cb668c9 .devcontainer
docker run --rm -it -v "$PWD":/work -w /work shelly-gen4-builder:idf-v5.5.2-matter-2cb668c9 bash
```

The first time takes about 25 minutes and 18 GB. Then, in the container:

```bash
idf.py build
python3 scripts/package.py
```

The files for each way onto a device are now in `dist/`:

| File | For |
|---|---|
| `….bin` | [First install over USB](FLASHING.md#usb) |
| `…-webui.zip` | [First install from the Shelly web UI](FLASHING.md#shelly-web-ui) |
| `….ota` and `….json` | [Update through Home Assistant](UPDATING.md) |

## Test it

```bash
tests/run.sh
```

This runs the firmware's own code on your computer, against a simulated device, and needs only a C++ compiler. GitHub does the same on every push. It covers the switch, the button, when an update is kept, and everything that switches the relay off or keeps it off. It does not cover the hardware, Matter itself, or the bootloader, which is what puts the old version back.

## Make a new version

Raise the version in [main/CHIPProjectConfig.h](../main/CHIPProjectConfig.h): the text and the number, where 1.2.3 is `0x00010203`. The build stops if they do not agree. Then build and package.

After a change to `sdkconfig.defaults`, run `idf.py set-target esp32c6` first. The build warns if you forget.

## What is where

| File | |
|---|---|
| `main/app_main.cpp` | Start-up order, Matter events |
| `main/relay.*` | The only code that switches the relay. Read the rules in `relay.h` before changing anything |
| `main/thermal.*` | Overheating protection |
| `main/outlet.*` | The Matter plug, and its link to the relay |
| `main/switch_input.*`, `main/switch_type.*` | The wall switch, and the setting for its type |
| `main/button.*`, `main/status_led.*` | Button and LED |
| `main/board.h` | Pins |
| `main/CHIPProjectConfig.h` | Names and version |
| `tests/` | The tests. `device.*` is the simulated device, `fakes/` stands in for ESP-IDF and Matter |
| `bootloader_components/` | Switches the relay off in the bootloader. An update through Home Assistant does not replace it |
| `sdkconfig.defaults` | Settings for Thread, Matter and the chip |
| `partitions.csv` | Flash layout, the same as the Shelly firmware's |
| `dependencies.lock` | Versions of the libraries the build downloads |
