# BLE companion bench firmware

Standalone PlatformIO project; not compiled into Prakiva. It simulates temperature and
humidity and switches an external LED on GPIO16 (series resistor, 3.3 V logic).
Change `TEST_LED_GPIO` in platformio.ini for your board. Do not attach real loads.
It also returns an accepted-request counter so you can observe acquisition/pacing.

Select the environment that matches your **second** board. No flash command below
chooses a port automatically: replace COMx with that board's port, not Prakiva's.

```powershell
Set-Location 'C:\Users\Bibhas\Documents\Projects\prakiva\prakiva_firmware\examples\ble-companion'
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3
# For an original ESP32 DevKit, use -e esp32 instead.
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3 -t upload --upload-port COMx
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device monitor --port COMx --baud 115200
```

The default bench endpoint key in src/main.cpp is `change-me`. Use that key in both
Prakiva OUT endpoints, or change it in both places. BLE links are encrypted using
Just Works; initial pairing has no active MITM protection. Use a trusted bench network.

1. Update Prakiva firmware/app and reconnect. Connectivity > Add connection > Scan.
2. Select **Prakiva BLE Companion**, Test device and Accept connection.
3. Create an OUT **BLE-JSON** endpoint named `remote_temperature`, select the connection,
   remote path `/temperature`, key `change-me`, returns `temperature:float`,
   `humidity:float`, `requests:int`. No invocation arguments. Disable controller time.
   Choose acquisition interval 8 s and freshness 30 s. Save.
4. Create another OUT BLE-JSON endpoint `remote_led`, same connection/key, path `/led`.
   Declare required argument `value:float`, select it as actuator command argument,
   and optionally declare returns `value:float`, `requests:int`. No automatic polling.
5. Bind a user sensor to remote_temperature.temperature. Bind a user binary actuator's
   destination to remote_led and give it a manual policy. Save, Apply, reboot separately.
6. Watch the sensor change and turn the LED on/off from the actuator. A queued command
   may wait for the configured OUT flood-control interval. The serial counter increments
   only for valid accepted exchanges. Duplicate idempotent state commands are safe.
7. Power off the companion: readings must expire and the rest of Prakiva must keep
   operating. Power it on: automatic reconnect and acquisition should recover.
8. Enter debug, override a source if appropriate, select an OUT endpoint > Real OUT
   request > Call endpoint. Recompute inputs separately. Automatic control stays paused.

The companion is a test responder, not another complete automation controller. Its
LED route performs physical work intentionally. A real Prakiva IN endpoint only caches
data; its policies/procedures perform actuation at the normal process-image boundary.
For the later two-Prakiva stage, see [BLE architecture and payloads](../../docs/ble-endpoints.md).
