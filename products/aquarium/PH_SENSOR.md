# Analogue pH module

The aquarium now selects `PhSensorDriver`, preserving `ph_sensor_driver` and the
`ph.value` capability. GPIO **1** (ADC1) is its input, through `ph_adc_gpio`.
The bare-board product does not include this driver. No additional library is needed.

## Wiring and module identification

- Electrode BNC -> module BNC socket.
- Module GND -> ESP32 GND.
- Module **PO/P0 analogue output** -> GPIO 1, only after checking its voltage.
- Do not connect the module's digital threshold output to this input.

An illuminated power LED at 3.3 V does not establish the module's specified supply
or measurement accuracy. Check the board model/datasheet before relying on it.
Do not supply 5 V to PO or connect a potentially 5 V output directly to the ESP32.
If the module needs 5 V power, use a suitable voltage divider/buffer on PO and
measure/calibrate at GPIO 1 after that divider. The driver uses calibrated ADC
millivolts and pin-specific 11 dB attenuation; it accepts 10 < mV < 3000 to avoid
rail readings. See the [Espressif ADC reference](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html)
for calibrated millivolt reads and the ESP32-S3 attenuation ranges.
Software range checks cannot protect a pin from overvoltage.
A floating/disconnected electrode is not reliably detectable from ADC voltage alone.

## Initial two-buffer calibration (required)

No generic voltage-to-pH slope is assumed. The shipped settings intentionally have
`calibrated: false`: the sensor reports invalid until real calibration is supplied.
The rest of the controller still runs.

1. With the verified module supply and final wiring, put the rinsed electrode into
   fresh pH 7 buffer. Let the reading settle; measure GPIO 1 against GND in millivolts.
2. Rinse the probe and repeat in pH 4 buffer (pH 10 is also supported). Use the
   buffer's stated pH at its actual temperature.
3. In `product.json`, component `ph_sensor_driver`, enter the measured voltages as
   `settings.buffer_1_mv` and `settings.buffer_2_mv`; enter the corresponding pH as
   `buffer_1_ph` and `buffer_2_ph`. Set `calibrated` to `true`.
   The two voltages must differ by at least 20 mV and both be inside the accepted
   ADC range. Either slope polarity is supported. Do not copy somebody else's voltages.
4. Build/upload the aquarium firmware and verify both buffers, then a third buffer
   if available. Recalibrate after changing module trimmers, supply, divider or probe.

```powershell
& "$env:USERPROFILE/.platformio/penv/Scripts/python.exe" -m platformio run -e esp32-s3-devkitc-1
& "$env:USERPROFILE/.platformio/penv/Scripts/python.exe" -m platformio run -e esp32-s3-devkitc-1 --target upload --upload-port COM4
```

Do not upload the filesystem or factory-reset just for this change. Existing app
sensor calibration is applied after this hardware conversion; clear an obsolete
pH correction from the former random source before verifying the new readings.

Each controller acquisition takes one 12-read ADC burst and averages the middle
eight samples. There are no sleeps or independent polling loops. Values outside
pH 0..14 and sustained ADC rail readings are invalid, never clipped into plausible
measurements. There is no automatic temperature compensation in this driver.
