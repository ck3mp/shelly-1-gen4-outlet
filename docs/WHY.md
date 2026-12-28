# Why this is a separate project

This firmware started as a copy of [shelly-1-gen4-matter-thread](https://github.com/automatous-io/shelly-1-gen4-matter-thread) by AUTOMATOUS.IO. If you have found both, the obvious question is: why not contribute to that one and use it?

**The short answer:** the original supports several devices, many uses and every major smart home app. I need one device to do one job, in a home that uses Apple Home and Home Assistant together. Getting there meant removing most of the original and changing defaults that its users rely on. That makes sense for me, but not as a contribution to a project that serves everyone else.

The original did the hard part: getting Matter over Thread to run on this hardware at all. For most people it is the better choice, see [Which one should you use?](#which-one-should-you-use)

Comparisons on this page are with version 2.1.0 of the original's Outlet firmware, as it was in December 2026.

## What I needed

- **One firmware for every Shelly 1 Gen4 in the house**, whatever is wired to it and whichever kind of wall switch it has.
- **Settings in Home Assistant**, per device, instead of a different firmware for each behavior.
- **Only the plug in Apple Home**, without a temperature sensor next to it.
- **The temperature in Home Assistant**, as a reading that belongs to the plug.
- **A relay that goes off, and stays off, when something is wrong.** These devices switch mains voltage inside a wall, where nobody sees a problem.

## Why not contribute it?

**It goes against how the original is built.** There, each behavior is its own firmware, and you choose one when you flash the device. Here, there is one firmware and you choose the behavior afterwards. The original's [contribution guide](https://github.com/automatous-io/shelly-1-gen4-matter-thread/blob/main/docs/CONTRIBUTING.md) asks for small, focused changes, and says that changes to its structure or to the variant model are hard to accept. That is reasonable, and this would have been exactly such a change.

**My defaults would be wrong for its users.** Here a wall switch counts as a push button unless you say otherwise, and the separate temperature sensor is gone. An update that did that to existing devices would break wall switches and automations.

**I tried it in a fork first.** I added a firmware for push buttons to [my fork](https://github.com/ck3mp/shelly-1-gen4-matter-thread), then safety fixes, then the same fixes for all the other variants, and then moved the code they share into one place. The result was seven firmwares, of which I needed one. All of them would have needed testing on real hardware before anyone could rely on them.

**A small project is easier to check.** With one device and one purpose, there is little code around the relay to read, and one firmware to test after a change.

### What the original may still get

Some of this has been asked for there too, so check whether it has changed since:

- [#51](https://github.com/automatous-io/shelly-1-gen4-matter-thread/pull/51) adds a choice between a push button and a normal switch to the Outlet firmware, also as a setting in Home Assistant.
- [#49](https://github.com/automatous-io/shelly-1-gen4-matter-thread/issues/49) asks for a way to leave out the temperature sensor.

Both were open in December 2026. With both, the original would cover much of what I wanted, apart from the safety changes.

Those safety changes are not specific to my use. An earlier version of most of them is in my fork, for all variants, but not tested on hardware. I have not proposed them to the original project. Both projects use the Apache License 2.0, so anyone is welcome to take them from here or from there.

## What is different in use

| | Original Outlet | This firmware |
|---|---|---|
| Wall switch | Toggles on every change, so a push button switches on and straight off again | Push button or normal switch, set in Home Assistant |
| Temperature in Apple Home | A separate temperature sensor | Not shown |
| Temperature in Home Assistant | From a separate sensor endpoint, in steps of 0.5 °C | An attribute of the plug itself, in steps of 1 °C |
| Wall switch and button | Go through Matter | Switch the relay directly, so they also work if Matter hangs or cannot start |
| Factory reset | Meant to take 10 seconds, but the setting is out of range and it takes 1.5 | Takes 10 seconds, and the relay goes off to show that it is long enough |
| After removal from the last app | Can be paired again over the network only | Can also be paired again over Bluetooth |
| LED | Shows the connection | Also shows when the relay is locked off |

### Settings in Home Assistant

Both are on the device's page, and are separate for each device. Apple Home does not show them.

| Setting | Choices | Default | |
|---|---|---|---|
| **Switch type** | Momentary, Latching | Momentary | New here. Survives updates and factory resets |
| **Power-on behavior** | What the relay does after a power cut or an update | Off | Also in the original. Here it is ignored after a crash, and the relay stays off |

### The temperature

The chip measures its own temperature for the overheating protection. The original also offers it as a separate temperature sensor, which Apple Home shows as a second accessory. It is the temperature of a chip inside a wall box, so it says nothing about the room.

Here it is an attribute of the plug. Home Assistant still shows it and can record it or use it in automations, which is where I want it. Apple Home shows only the plug. The overheating protection works the same whether or not anything shows the temperature.

## Extra safety

The original already has a good base, and this firmware keeps it: one place that controls the relay, off at every start, off above 75 °C for 10 seconds, and no change when the network is lost. What I added is mostly about what happens when the firmware itself, or a part it depends on, fails.

| When | Original Outlet | This firmware |
|---|---|---|
| **The device starts** | Relay off after the storage and the LED are set up | Relay off before anything else, and already in the bootloader ¹ |
| **It restarts on purpose** | Relay off during the next start | Relay off before the restart, and it cannot be turned on again until after it |
| **The firmware crashes** | Relay off during the next start, then the power-on behavior applies | Relay off at the moment of the crash, and it stays off until someone turns it on |
| **The power dips** | The power-on behavior applies | Relay stays off until someone turns it on |
| **The temperature cannot be read** | The relay keeps working, without overheating protection | Relay locked off, also at the start until the first good reading |
| **It has overheated** | Unlocks at 75 °C | Unlocks below 65 °C. A restart while it is still hot does not unlock it |
| **Matter hangs** | Can hold up the overheating protection, which reports to Matter first | The overheating protection does not wait for Matter. The device restarts after a minute |
| **The temperature check stops** | Not noticed | The device restarts, with the relay off |
| **Matter cannot start** | Keeps restarting if it reports an error | Restarts once, then works with the wall switch and the button only |
| **An update is bad** | Stays installed | Goes back to the old version, unless Matter and the temperature sensor work after a minute and a half ¹ |
| **There is noise on the switch wiring** | A short pulse can toggle the relay | Only a steady change counts. Presses can turn it on 60 times in a row, then once every 30 seconds |
| **The power has just come on** | A press or a settling switch can count | Presses in the first 2 seconds are ignored |
| **The relay output cannot be set up** | Not noticed | Relay locked off |

¹ Needs the bootloader from this project, which only a first install or USB puts on the device. An update through Home Assistant does not replace it. Switching the relay off there needs the one from 0.2.7 or later.

To keep it that way:

- 100 tests run the firmware's own code against a simulated device on every push. They cause crashes, hangs, sensor failures and bad updates, and check that the relay goes off or stays off.
- The build stops if one of the settings that the crash handling, the watchdog or the undoing of updates depends on is missing.
- The debug console on the serial pins is off. In the original it is on.

### What this does not solve

- It measures the temperature of the chip, **not** of the relay, the terminals or the wiring. It does not replace a fuse, correct wiring or staying within the load, which I keep to 6 A.
- A few rare kinds of reset skip the step that switches the relay off. With the bootloader from 0.2.7 or later, the relay goes off a moment later.
- It is not certified, by anyone, for anything. More testing by one person is still testing by one person. The [README](../README.md) says what the current version has and has not been through on real hardware.

## What was left out or changed inside

- **The other devices and variants:** the Shelly 1 Mini Gen4, and the Light, Opener and Light Switch firmwares. A plug can be shown as a light in Apple Home, so I do not need a separate Light firmware.
- **Encrypted updates**, and the libraries that only the parts above needed.
- **Its own name and product ID** (0x8010), so that Home Assistant can never offer an update of one project to a device that runs the other.
- **Damaged storage is erased** if it cannot be used, so that the device can be paired again instead of restarting forever.
- **A `.json` file with each update**, which the Python Matter Server in Home Assistant needs to find it.
- **Shorter guides**, for this one device.

What stayed is much of the foundation: the pins, the flash layout, installing from the Shelly web UI, the build container, acting as a Thread router, and a good part of the code.

## Which one should you use?

**Use the [original](https://github.com/automatous-io/shelly-1-gen4-matter-thread)** if you

- have a Shelly 1 Mini Gen4,
- want to open a garage door or gate, or have a wall switch control other Matter devices,
- use Google Home or Alexa, which I do not test,
- do not have Home Assistant, because you need it to change the settings here, or
- want released firmware with a community around it.

**This one may suit you** if you have a Shelly 1 Gen4, use Home Assistant, perhaps next to Apple Home, and want exactly what is described above. It is made for my own home. You are welcome to use it, but I do not plan to add other devices or uses. For those, the original is the place to ask and to contribute.

## Credit

This project would not exist without the work of AUTOMATOUS.IO and the original's contributors. Files that come from it say so at the top, and [NOTICE](../NOTICE) has the details.
