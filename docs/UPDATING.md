# Update it through Home Assistant

An update goes over Thread to the device, which keeps its pairing and settings.

**Enable test-net DCL usage** must be on in the Matter Server add-on, see [Pair it](PAIRING.md#home-assistant).

1. Copy `shelly-1-gen4-outlet-vX.Y.Z.ota` and the `.json` file of the same name to `/addon_configs/core_matter_server/updates/` on the Home Assistant machine, for example with the Samba share add-on. Create the `updates` folder if it does not exist. Do not rename the files.
2. Restart the Matter Server add-on. It only looks in the folder when it starts.
3. Open the device in Home Assistant and install the update there. Home Assistant warns that it does not come from the official source, which is right.

If no update shows up, cut the device's power for a moment: it asks for updates when it starts.

- Home Assistant offers the highest version in the folder. Remove the files of a version that you do not want.
- The version has to be higher than the one on the device. Going back to an older one needs USB.
- The same file is for all your devices. Update one first and use it for a while before the others.
- The device restarts at the end. What is connected goes off, and **Power-on behavior** decides what happens next, as after a power cut. By default it stays off.
- Leave the power on for 2 minutes after the restart. The device only keeps the new version once it has worked for a minute and a half. If you cut the power before that, it goes back to the old one.
- It also goes back if the new version crashes in that time, or if Matter or the temperature sensor still does not work 3 minutes later.
- An update never replaces the bootloader or the partition table. Those only change over USB.

With this firmware, the update from 0.1.0 to 0.2.0 worked with both files. The Python Matter Server finds an update by its `.json` file. The original project used version 9.0.2 of the add-on, which needs only the `.ota`: its log says `Imported OTA file`, and the file disappears from the folder.
