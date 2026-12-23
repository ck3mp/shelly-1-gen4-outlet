# Shelly 1 Gen4 Outlet

Firmware that makes a Shelly 1 Gen4 a Matter plug over Thread, for Apple Home and Home Assistant at the same time.

> **Version 0.1.0 is a test version.** It builds, and its logic is tested on a computer. It has not run on a real device yet.

## What it does

- **Shows up as a plug.** Apple Home lets you display a plug as a light, a fan or an outlet, so one firmware fits whatever is wired to it.
- **Works with both kinds of wall switch.** Set **Switch type** on the device's page in Home Assistant:
  - **Momentary** (the default): a push button that springs back. Every press toggles.
  - **Latching**: a switch that stays put. Every flip toggles.
- **Repeats the Thread signal.** It is always on and can act as a Thread router for other devices.
- **Is off after a power cut or an update.** To change that, set **Power-on behavior** on the device's page in Home Assistant.
- **Keeps working without the network.** The relay stays as it is, and the wall switch and the button still work.
- **Updates through Home Assistant**, without pairing again.

Both settings are per device and survive updates. The switch type also survives a factory reset.

Use it for lights and other small loads of up to 6 A.

## Safety

- The relay is switched off before anything else at every start, and before every restart.
- It is switched off, and stays locked off, when the chip is above 75 °C for 10 seconds or its temperature cannot be read. It unlocks below 65 °C, and then stays off until you turn it on. This works even if Matter hangs. It is the temperature of the chip, not of the relay or the wiring.
- If the temperature check itself stops, the device restarts.
- An update that crashes in its first 30 seconds is undone.

Known gaps, planned for 0.2.0:

- The wall switch and the button go through Matter, so they do nothing if Matter hangs or in the first moments after power-on.
- Nothing restarts the device if Matter hangs.
- If the relay output cannot be set up at start, that is only logged.
- After a crash the relay can switch on again if **Power-on behavior** says so. It also stays on during the crash itself, until the restart a moment later.

## The device

| LED | Meaning |
|---|---|
| Fast blink (0.2 s on, 0.2 s off) | Ready to pair |
| Slow blink (0.5 s on, 1.5 s off) | Paired, looking for the Thread network |
| On | Connected |
| Very fast blink (0.1 s on, 0.1 s off) | Locked off: too hot, or no temperature reading |
| Short flash every second | A controller asked it to identify itself |
| Off | Not paired, and pairing has timed out. Cut the power for a moment to start again |

| Button | |
|---|---|
| Press | Toggles the relay |
| Hold for 10 seconds, then release | Factory reset: forgets the pairing and restarts. This does not bring back the Shelly firmware |

| Pin | |
|---|---|
| GPIO5 | Relay, active high |
| GPIO4 | Button, active low |
| GPIO10 | SW terminal, high while the switch is closed |
| GPIO15 | LED, active low |

For hardware revision v0.1.2, which is printed on the board.

## Guides

1. [Flash it for the first time](docs/FLASHING.md), after a backup of the Shelly firmware
2. [Pair it](docs/PAIRING.md) with Apple Home, then share it with Home Assistant
3. [Update it](docs/UPDATING.md) through Home Assistant
4. [Build it](docs/BUILDING.md)

## Origin and licence

Based on the [Shelly 1 Gen4 Matter over Thread firmware](https://github.com/automatous-io/shelly-1-gen4-matter-thread) by AUTOMATOUS.IO, cut down to one device and one purpose. Apache License 2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Not made or supported by Shelly, and not certified by the Connectivity Standards Alliance.
