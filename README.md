# Shelly 1 Gen4 Outlet

Firmware that makes a Shelly 1 Gen4 a Matter plug over Thread, for Apple Home and Home Assistant at the same time.

> **Version 0.2.6 is a test version.** It adds the temperature to 0.2.5 and has not run on a real device yet. 0.2.5 passed the hardware check on 12 V DC. Crashes, a Matter hang, a false high temperature and a bad update were caused on purpose there, in test versions with the same safety code. Next is a week on one real light, before 1.0.0.

## What it does

- **Shows up as a plug.** Apple Home lets you display a plug as a light, a fan or an outlet, so one firmware fits whatever is wired to it.
- **Works with both kinds of wall switch.** Set **Switch type** on the device's page in Home Assistant:
  - **Momentary** (the default): a push button that springs back. Every press toggles.
  - **Latching**: a switch that stays put. Every flip toggles.
- **Repeats the Thread signal.** It is always on and can act as a Thread router for other devices.
- **Is off after a power cut or an update.** To change that, set **Power-on behavior** on the device's page in Home Assistant.
- **Shows its temperature** in Home Assistant. It is the temperature of the chip, so it is warmer than the wall box. It is updated when it changes by 1 °C.
- **Keeps working without the network.** The relay stays as it is, and the wall switch and the button still work. They switch the relay directly, so they also work if Matter hangs.
- **Updates through Home Assistant**, without pairing again.

Both settings are per device and survive updates. The switch type also survives a factory reset.

Use it for lights and other small loads of up to 6 A.

## Safety

- The relay is switched off before anything else at every start, before every restart, and at the moment of a crash.
- After a crash or a dip in the power it stays off, whatever **Power-on behavior** says, until you turn it on.
- It is switched off, and stays locked off, when the chip is above 75 °C for 10 seconds or its temperature cannot be read. It unlocks below 65 °C, and then stays off until you turn it on. This works even if Matter hangs. It is the temperature of the chip, not of the relay or the wiring.
- It is also locked off if the relay output cannot be set up at start.
- If the temperature check itself stops, the device restarts. It also does if Matter does not respond for a minute. As after a crash, the relay is then off.
- Presses in the first 2 seconds after power-on do nothing, so a switch that is still settling cannot turn anything on.
- An update that crashes in its first 30 seconds, or cannot start Matter, is undone.

Known gap: a few rare kinds of reset, such as the processor locking up completely, skip the step that switches the relay off. If it was on, it then stays on until the device has restarted a moment later.

## The device

| LED | Meaning |
|---|---|
| Fast blink (0.2 s on, 0.2 s off) | Ready to pair |
| Slow blink (0.5 s on, 1.5 s off) | Paired, looking for the Thread network |
| On | Connected |
| Very fast blink (0.1 s on, 0.1 s off) | Locked off: too hot, no temperature reading, or the relay output cannot be set up |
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
