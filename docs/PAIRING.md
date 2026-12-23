# Pair it

Pair one device at a time: every device has the same setup code until it is paired.

![Pairing QR code](images/pairing-qr-code.png)

Setup code: **3497-011-2332**

## Apple Home

1. The LED must blink fast. If not, cut the power for a moment.
2. In the Home app, tap **+**, then **Add Accessory**, and scan the code above.
3. It is not a certified accessory. Tap **Add Anyway**.
4. In the accessory's settings, set **Display As** to light, fan or outlet.

## Home Assistant

Once per Home Assistant: in the Matter Server add-on's configuration, turn on **Enable test-net DCL usage** and restart the add-on. Updates need this too.

1. In the Home app, open the accessory's settings and tap **Turn On Pairing Mode**. It shows a new code.
2. In Home Assistant, add a Matter device, say that it is already in use, and enter that new code. Not the one above.
3. On the device's page, set **Switch type** to the kind of wall switch that is connected.

Both now control the same device over the same Thread network. The LED stays on throughout.

If Home Assistant keeps saying that it is setting up the device, restart the Matter Server add-on, wait a minute, and try again.

## Start over

Remove the device from Apple Home and Home Assistant. If it does not blink fast then, hold the button for 10 seconds and release it.
