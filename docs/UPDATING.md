# Update it through Home Assistant

An update goes over Thread to the device, which keeps its pairing and settings.

**Enable test-net DCL usage** must be on in the Matter Server add-on, see [Pair it](PAIRING.md#home-assistant).

1. Copy `shelly-1-gen4-outlet-vX.Y.Z.ota` to `/addon_configs/core_matter_server/updates/` on the Home Assistant machine, for example with the Samba share add-on. Create the `updates` folder if it does not exist.
2. Restart the Matter Server add-on. Its log says `Imported OTA file`, and the file disappears from the folder.
3. Open the device in Home Assistant and install the update there. Home Assistant warns that it does not come from the official source, which is right.

If no update shows up, cut the device's power for a moment: it asks for updates when it starts.

- The version has to be higher than the one on the device. Going back to an older one needs USB.
- The same file is for all your devices. Update one first and use it for a while before the others.
- The device restarts at the end. What is connected goes off, and **Power-on behavior** decides what happens next, as after a power cut. By default it stays off.
- If the new version crashes in its first 30 seconds, or cannot start Matter, the device goes back to the old one. It also does if you cut the power in that time.
- An update never replaces the bootloader or the partition table. Those only change over USB.

These steps are the ones the original project tested with version 9.0.2 of the add-on. They have not been tried with this firmware yet.
