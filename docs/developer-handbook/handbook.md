# Prakiva 0.1.0 — Developer & User Handbook
Prepared 17 December 2026, Asia/Kolkata.

## 02. Find your next step
Follow the quick start, or jump directly to the tool you need.

| Chapter | Pages |
| --- | --- |
| Start here | 3-4 |
| Quick start | 5-10 |
| App essentials | 11-13 |
| Sensors | 14-16 |
| Actuators | 17-20 |
| Hardware | 21 |
| Functions | 22-25 |
| Lua reference | 26-29 |
| Events | 30-32 |
| Procedures | 33-36 |
| Endpoints | 37-40 |
| BLE workshop | 41-43 |
| BLE reference | 44 |
| Debugger | 45-46 |
| Operations | 47-49 |
| Product development | 50-53 |
| Build reference | 54 |
| Release engineering | 55-57 |
| Troubleshooting | 58-61 |
| Reference | 62-63 |
| Current tools | 64-65 |
| MQTT workshop | 66-68 |
| Current tools | 69-70 |
### Read by task
Follow Quick Start, then Controls and Resources. Page numbers match the PDF; bookmarks open each topic.

### Use the examples
Use examples/ with matching IDs, dependencies and permissions. Screenshots show real app controls with synthetic data.

Sources: ../prakiva_app/src/App.tsx, products/START_HERE.md

## 03. Build your first local automation
A practical field guide for app users, product builders and Lua developers.

![Actual app view, synthetic data](assets/screens/home.png)
### What you can build
Use one ESP32-S3 controller and an Android phone to configure local sensors, actuators, schedules, calculations and cooperative sequences. Add HTTP or BLE endpoints when another device needs to exchange data. The running controller needs neither a cloud account nor an additional server.

### Choose a route
New user: follow First installation, First reading and First output. App designer: continue through Controls, Resources, Events and Debugger. Firmware developer: use Product workspace and Release engineering. References and troubleshooting are grouped at the end.

### A concrete workshop
The examples use a simulated environment feed, a GPIO LED, heater.output as an LED-only example channel, and an optional second Prakiva controller. Permanent IDs in code must match your own declarations; display names are free to change.

### About the pictures
Screenshots show the actual 0.1.0 app with synthetic workshop responses. They illustrate layout and navigation, not measurements or benchmark results from your hardware. Themes change materials and color, while configuration meaning stays the same.

Sources: products/START_HERE.md, ../prakiva_app/src/App.tsx

## 04. Understand the pieces once
Six object types are enough to follow the rest of the handbook.

Source → Function / sensor → Event / policy → Channel → Destination
### Observe and calculate
A sensor has a display name, presentation and source. A function reads declared inputs and returns named values. An endpoint exchanges and caches typed data. IN means an external caller initiates; OUT means the controller initiates. Either direction can exchange business data.

### Decide and act
An event reports an occurrence for the current control cycle. An actuator channel applies a policy and sends a command to a destination. A procedure runs a cooperative sequence with channel ownership and no return values. Functions cannot write outputs; procedures can.

### Why a sensor is still useful
A function result becomes a measurement with units, range, visualization and history when used by a sensor. Do not create a second calculation-specific sensor type; bind an ordinary custom sensor to the relevant function field.

### Declaration before execution
Objects can exist without consumers. Creating a function is not a command to run it continuously. Declared consumers and dependencies make it active. An endpoint cache can be read many times without making another request.

Sources: docs/scripting.md, docs/events.md, docs/procedures.md

## 05. Prepare the board and the app
First decide whether you are using the supplied aquarium or the empty board-builder product.

| Profile | Product | Default serial |
| --- | --- | --- |
| esp32-s3-board | Bare platform | COM3 |
| esp32-s3-devkitc-1 | Aquarium | COM4 |
| esp32-s3-devkitc-1-dev | Aquarium + logs | COM4 |
### You need
ESP32-S3-N16R8, a working USB data cable and an Android phone/tablet. Development builds need Windows, PlatformIO and the two source repositories. The supplied profiles assume 16 MiB flash and 8 MiB OPI PSRAM; another board needs a reviewed product/profile.

### Pick one firmware
Bare board: esp32-s3-board, COM3, products/bare. Aquarium: esp32-s3-devkitc-1, COM4, products/aquarium. The developer aquarium profile adds detailed logging. Check Windows Device Manager: COM numbers in these examples are local defaults, not universal identities.

### Install the app
If you have the Android APK from your build, install that on the phone. Otherwise follow the App build page. Runtime automation works without internet; the first development build may need internet to download pinned toolchains and dependencies.

### Before wiring outputs
Use a low-voltage LED and series resistor for the exercises. Connect grounds. GPIO is a control signal, not a power supply for a relay coil or load. Select a developer-approved pin. Keep existing aquarium hardware separate from the empty-board exercise.

Sources: platformio.ini, products/BOARD_BUILDER.md

## 06. Build and flash on Windows
Run these commands in the firmware repository, with the serial monitor closed before upload.

```
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe"
& $pio run -e esp32-s3-board
& $pio run -e esp32-s3-board -t upload
& $pio device monitor --port COM3 --baud 115200

# Only for first filesystem installation on a blank board:
& $pio run -e esp32-s3-board -t buildfs
& $pio run -e esp32-s3-board -t uploadfs
```

### Firmware only
The first two commands build and upload the bare board. Substitute esp32-s3-devkitc-1 for aquarium. Use --upload-port COMx when Windows assigns a different port. Explicit -e avoids accidentally building the default bare product for your aquarium.

### Filesystem installation
For a genuinely blank board, buildfs/uploadfs prepares LittleFS. It replaces filesystem contents: do not run it for routine upgrades or merely to switch firmware profiles on a configured controller. Keep a backup before any deliberate filesystem replacement.

### Expected result
The serial monitor shows Prakiva startup and product initialization. A bare product has no built-in sensors or actuators. You add those in the app. If the wrong product appears, verify the selected profile and uploaded serial port before editing configuration.

Sources: platformio.ini, products/BOARD_BUILDER.md

## 07. Connect, discover and adopt
The controller keeps its identity when its network address changes.

![Actual app view, synthetic data](assets/screens/home.png)
### 1 / Join the controller network
For factory setup, join Prakiva WiFi using PrakivaSetup. The factory AP address is 192.168.10.1; the HTTP API port is 8080. These are stock firmware defaults. Allow the phone to remain connected even if Android reports that this Wi-Fi has no internet.

### 2 / Add a controller
On the landing page choose Add controller, discover the device and open its details. Assign a recognizable phone-local name and continue the setup/adoption flow. Discovery uses local UDP; both devices must be reachable on the same local network.

### 3 / Know what is remembered
The app saves the permanent device ID and last-known address, not just an IP string. Open returns to an adopted controller. Removing its landing card removes phone-side adoption/session information; it is not a factory reset of the hardware.

### If discovery is empty
Check the phone Wi-Fi, local network isolation and controller serial output. A guest network may prevent peer access. Use the app’s available direct connection details if appropriate; do not treat the cellular network as a route to a private Wi-Fi address.

Sources: src/core/prakiva_wifi.cpp, ../prakiva_app/src/pages/ControllerDiscovery.tsx, ../prakiva_app/src/services/controller-store.ts

## 08. Secure ownership and sign in
Credentials belong to one controller; phone biometrics are a convenience for unlocking them.

![Actual app view, synthetic data](assets/screens/owner.png)
### Claim once
Create the owner user ID, password and ten-digit reset PIN. Password length is 8-64 UTF-8 bytes; keep the PIN as a string so leading zeros survive. Confirm both secrets. Store the reset PIN somewhere you can recover independently of the phone.

### Sign in later
Use owner ID/password or enable supported phone biometrics. The app shows progress while the controller verifies credentials and prepares the dashboard. Reveal controls show one secret field at a time. Do not paste credentials into Lua, endpoint URLs or screenshots.

### Session behavior
Returning Home or switching between adopted controllers can reuse a valid session. A controller reboot invalidates its RAM session; a new login can replace the previous active token. Biometric availability depends on the Android device and secure vault, not on a fingerprint sensor attached to the ESP32.

### Recovery
Change Password is a normal owner operation. Reset with the PIN and factory-reset workflows have different consequences from removing a phone card or resetting a local draft. Read the displayed confirmation; back up configuration before destructive controller maintenance.

Sources: ../prakiva_app/src/pages/ControllerClaim.tsx, ../prakiva_app/src/pages/ControllerLogin.tsx, docs/authentication.md

## 09. Join Wi-Fi and set the clock
Local network and schedule time are two separate settings.

![Actual app view, synthetic data](assets/screens/wifi.png)
### Wi-Fi
From the dashboard gear menu open Wi-Fi, choose Join WiFi and provide SSID/password. When the controller leaves its setup AP, reconnect the phone to the same LAN and rediscover/reopen the controller. Its device ID stays the same even though the address changes.

### Time
Open Time and synchronize from the phone, or use NTP when the network provides internet/time access. Phone synchronization does not require cloud service. Set the scheduling offset deliberately: UTC +330 minutes is India. The offset changes schedule interpretation, not the underlying UTC clock.

### Without an RTC
The bare product declares no battery-backed RTC. After power loss, synchronize time again before relying on calendar events. A valid timestamp is also needed for configuration records. Do not diagnose a missed schedule before checking clock validity and offset.

### Expected result
Time status shows a valid clock and the intended local schedule time. System Timing continues using the controller’s current network address. If the app still cannot reach it, return to discovery rather than repeatedly applying settings against an old setup-AP address.

Sources: ../prakiva_app/src/pages/WifiConfiguration.tsx, ../prakiva_app/src/pages/TimeConfiguration.tsx, src/core/prakiva_time.cpp

## 10. Your first reading in minutes
Create a function, then give it a sensor to display.

Create function → Bind sensor → Save locally → Apply → Reboot if required
```
-- Return: value float. No dependencies.
return { value = 25.0 }
```

### 1 / Create a value
Open gear > Resources > Functions > Add function. ID constant_temperature. Declare one return, value of type float. Enter the two-line example below. It needs no dependencies. Accept Changes, then Save Locally.

### 2 / Create the sensor
Open Controls > Sensors and add a custom resource-backed sensor. Choose an ID such as workshop_temperature and a clear display name. Choose function:constant_temperature, field value as its source. Set unit C, min 0, max 50 and select a gauge or digital display.

### 3 / Apply and activate
Save Locally, return to the dashboard and Apply Configuration. A new sensor changes topology, so reboot separately from Maintenance when requested. Sign in again after reboot. Open the sensor: the expected value is 25.0.

### 4 / Prove live editing
Change the function’s constant to 26.0, Accept Changes, Save Locally and Apply. With no topology change, this should activate live. Wait for a completed controller cycle. A tile status refresh alone does not execute an unused function.

Sources: ../prakiva_app/src/pages/ResourcesPage.tsx, ../prakiva_app/src/pages/ControlsConfigurationPage.tsx, docs/scripting.md

## 11. Accept, save, apply, reboot
Four actions with deliberately different meanings.

Edit → Accept → Save locally → Apply → Activate
### Accept Changes
Accepts a modal editor into its containing page. It does not itself send configuration to the controller. Closing an edited dialog may ask whether you want to discard that unaccepted work.

### Save Locally
Stores the per-controller draft on the phone. You can move between configuration pages without losing that draft. Draft storage is scoped to the selected controller; it is not a global template silently shared between all boards.

### Apply Configuration
Prepares and validates the assembled draft, checks the saved revision and sends it to the controller. Review the result and byte budget. A rejected Apply preserves the draft so you can fix it. If connection is lost after Apply, reconnect and inspect the saved/active state before assuming nothing was written.

### Reboot explicitly
Structural additions, removals, endpoint and connection changes can need reboot to replace the boot-owned registry. The app distinguishes saved from active configuration. Policy-only edits can be live. Reboot from Maintenance when required; do not keep applying the same pending topology and expect it to initialize itself.

Reset Local Configuration reloads the controller-side declaration into phone drafts; it is not a controller factory reset. Read the confirmation before discarding unsent edits.
Sources: ../prakiva_app/src/services/configuration-apply.ts, src/core/prakiva_config.cpp, src/product/prakiva_product_runtime.cpp

## 12. Find the right screen
Dashboard tiles are for inspection; the gear menu is for configuration.

![Actual app view, synthetic data](assets/screens/dashboard.png)
### Controls
Use Actuators to enable equipment and configure channels, policy and destination. Use Sensors for names, widgets, ranges and sources. Built-in local bindings can be read-only. Open the individual actuator policy editor for curves, values or event associations.

### Resources
Four tabs hold Endpoints, Functions, Events and Procedures. Add, edit and delete there. Expand a foldable object card to inspect its definition and references. A referenced object cannot be removed until its consumers are changed or removed.

### Controller services
Connectivity manages BLE peers; Wi-Fi remains its own screen. System Timing sets controller cycle and endpoint flood control. Time sets synchronization and schedule offset. Network Monitor, Diagnostics & Alerts, Debugger and Reports support observation.

### Maintenance and identity
Maintenance contains backup/device management, explicit reboot and the firmware update route. Change Password manages owner credentials. Logout invalidates the active owner session. Home is where you choose another adopted controller or change application presentation.

Sources: ../prakiva_app/src/components/controller-dashboard/ControllerMenu.tsx, ../prakiva_app/src/pages/ResourcesPage.tsx

## 13. Tiles, lists, graphs and themes
Choose a view for the task, without changing the automation model.

![Actual app view, synthetic data](assets/screens/home-instrument.png)
### Dashboard views
Tiles give a compact instrument overview. List is useful for scanning. Graph shows declared dependency connections between sensors, endpoints, functions, events, procedures and actuators where applicable. It is a model view, not an event animation or a live electrical schematic.

### Graph interaction
Move nodes and use the available arrangement tools to improve readability. Inspect highlighted connections to trace dependencies. Local shows the phone configuration; Controller shows controller-saved declarations. Moving a graph node changes diagram presentation, not source or destination wiring.

### Theme choice
Default is restrained and light/dark-aware; Analog uses physical instrument styling; Digital uses an electronic console treatment; Aurora uses warm charcoal, amber actions and mint telemetry. A control’s meaning does not change with theme.

### On a phone
Fold sections you are not inspecting. Open tile details to refresh runtime status rather than expecting every resource tile to poll continually. Values and diagnostics are snapshots; note their displayed update time before concluding a recent edit has failed.

Sources: ../prakiva_app/src/pages/ControllerDashboard.tsx, ../prakiva_app/src/services/dashboard-diagram.ts, ../prakiva_app/docs/aurora-theme.md

## 14. Design a useful sensor
Name, presentation and source should tell one coherent story.

![Actual app view, synthetic data](assets/screens/controls-sensors.png)
### Display and identity
Use a clear display name and a stable machine ID. Lua reads the component ID advertised in the script reference, not the display name. Renaming the visible caption is different from deleting and recreating an object with another permanent identity.

### Source
For a resource-backed sensor choose an endpoint/local resource/function and one return field. Numeric sensor bindings accept float/int/bool, with bool displayed as 0/1. A string field remains available to scripts but is not a numeric gauge source. Native built-ins with fixed source show Local / built-in.

### Unit and range
Set the custom sensor unit and minimum/maximum in its component editor. These define display scale and percentage interpretation; they do not change the physical measurement automatically. Keep max greater than min. Prefer plain C or deg C when distributing a product across editors with uncertain encoding.

### Enable and apply
Enable the sensor, choose its widget, save and Apply. New component topology requires a reboot. Open the detail page to inspect quality and history. No resource binding should require re-acquisition merely because you open its screen.

Sources: ../prakiva_app/src/pages/ControlsConfigurationPage.tsx, ../prakiva_app/src/components/SensorSourceEditor.tsx, products/BOARD_BUILDER.md

## 15. Read the instrument, not just its digits
A plausible number is useful only when it is a usable measurement.

![Actual app view, synthetic data](assets/screens/sensor-instrument.png)
### Widgets
Linear and circular gauges show a reading against a range. Digital display changes material with the selected theme: vintage red segments, OLED-like text or modern LCD styling. Percentage display normalizes the value across the configured sensor range and shows a segmented horizontal bar.

### Quality
Check measurement validity, update time and stale indication. A transport response can be successful while a measurement is invalid. Zero is a legitimate reading; do not use value != 0 as a validity test. A displayed old value during a read error is not proof of a current good sample.

### History
History is aggregated on the controller, not every app refresh. Select a time range to inspect the trend. Missing points can indicate unavailable data. The supplied product history window is five minutes with 288 retained rows, so a new installation needs time to accumulate a meaningful trace.

### Percentage example
For range 20-80, a reading of 50 is 50% of that display range: (50-20)/(80-20). That percentage is a visualization choice, not automatically the normalized command for a remote output. Use an explicit function when the same conversion governs control.

Sources: ../prakiva_app/src/pages/SensorDetailPage.tsx, ../prakiva_app/src/components/sensor-widgets/SensorWidgetRenderer.tsx, src/core/prakiva_history.cpp

## 16. Calibrate against a real reference
Separate measurement correction from decorative scale settings.

![Actual app view, synthetic data](assets/screens/sensor-default.png)
### Collect reference points
Open the sensor’s detail/calibration controls. Compare stable raw readings with known reference values across the working range. Enter the measured raw value and its correct reference rather than guessing an offset from a changing signal.

### Inspect both values
The platform retains raw and calibrated readings separately. Calibration changes the sensor-facing value. The local:<component> raw alias remains useful to developers and calibration workflows; do not accidentally calibrate an already corrected value a second time.

### Verify after saving
Recheck at more than one reference point. Clear calibration only when you intend to return to native values. Calibration support and input limits are advertised by the controller; this release supports up to 16 sensors and 16 user points per sensor.

### Simulated inputs
The supplied aquarium pH and distance implementations are simulated. Their lively trend is not a physical probe measurement. Replace the product driver before using them as a real-world control input; editing a gauge range does not turn a simulator into hardware.

Sources: ../prakiva_app/src/components/SensorCalibrationEditor.tsx, src/core/prakiva_calibration_service.cpp, products/START_HERE.md

## 17. Configure the channel, then the policy
The command belongs to a channel, not to an undifferentiated actuator.

![Actual app view, synthetic data](assets/screens/controls.png)
### Identity and channels
Give the actuator a useful display name. Inspect each channel: its value type, allowed policy types and destination. A lighting fixture can have white/red/green/blue channels; a heater example has output. The capability and channel IDs are the pair used by ctrl.set.

### Destination
Local hardware writes a product-approved driver/pin. OUT endpoint sends its command argument to another system. Procedure is available for trigger-style operation, not as an analog state sink. If Procedure is disabled, check that the actuator value type and channel command support triggering.

### Normalized values
Analog state commands are 0.0-1.0. Binary state commands are clamped to that range, with zero OFF and any positive value ON. Choose a safe value deliberately. A physical PWM driver maps normalized intent to its hardware range once; scripts should not apply the same scaling twice.

### Direct source or function
A Resource value policy follows a declared float field. For bool/int sources or business rules, create a function that validates and converts the input. The endpoint command argument is a separate destination field, not the source selected by the policy.

Sources: docs/actuator-channels.md, ../prakiva_app/src/components/RemoteActuatorEditor.tsx, include/product/prakiva_channel_contract.h

## 18. Curves and fixed values
A daily shape and a constant are two presentations of channel intent.

![Actual app view, synthetic data](assets/screens/curve.png)
### Choose the channel
Open the actuator’s curve editor. The overview combines channels for comparison. The individual editor’s dropdown selects the channel you are changing; the adjacent two-position switch changes Knob/Graph presentation for that channel.

### Knob or graph
Use Knob for a fixed setting; use Graph to define a daily curve. In Analog the switch resembles a physical slider. The handle reveals the other view’s icon; accessibility labels remain Knob and Graph. Switching channels retains their independent presentation choice.

### Shape and color
Edit the supported time/value points and inspect the resulting curve, including the day boundary. The preview uses normalized output shown as percentage. Open the foldable color palette to choose an actual swatch; color affects presentation, not policy semantics.

### Reuse carefully
Profiles save reusable control configurations. Check channel identity and destination assumptions before reusing one on another actuator. Save Locally and Apply after editing; moving the presentation switch alone should not be confused with an acknowledgement from physical hardware.

Sources: ../prakiva_app/src/pages/ControlEditorPage.tsx, ../prakiva_app/src/components/control-editors/CurvePresentationSwitch.tsx, src/scheduler/prakiva_curve_evaluators.cpp

## 19. Edit one curve precisely
Use the overview for comparison and the individual editor for changes.

![Actual app view, synthetic data](assets/screens/curve-switch.png)
### Choose a channel and view
The dropdown beside Individual channel editor selects White, Red, Green or Blue in this example. The adjacent slider chooses a fixed Knob setting or editable Graph. Its exposed icon offers the other view; selected state also has accessible Knob/Graph labels.

### Select before adding
In Graph, tap an interior point first. The editor previews where the next point can be added. Use Add point or Delete selected point when enabled, or drag the selected point to edit. The midnight boundary is handled separately; do not treat it as an ordinary removable interior point.

### Check the whole day
Compare the new channel shape with the read-only overview. Inspect both the ramp and the late-evening return. Values shown as percentage are normalized intent; a remote destination can still fail delivery even when this preview is correct.

### Finish the workflow
Keep channel edits and fixed-value modes deliberate, then Save Locally and Apply Configuration. Switching the presentation does not send an immediate physical command. If you leave with unsaved policy edits, use the Save/Discard prompt for that editor.

Sources: ../prakiva_app/src/pages/ControlEditorPage.tsx, ../prakiva_app/src/components/CurveEditor.tsx, ../prakiva_app/src/components/control-editors/CurvePresentationSwitch.tsx

## 20. Manual, resource and event control
Choose the least complex policy that expresses the intended behavior.

Policy input → Normalized intent → Ownership check → Destination → Acceptance
### Manual binary
Use manual control to commission a simple on/off channel. Confirm destination and safe state before testing. A manual desired state can be reasserted after transport recovery; it is not independent physical feedback that the load is energized.

### Resource value
Choose a function or endpoint float return field and a safe fallback. The channel uses the latest usable value, clipped to [0,1]. Cache expiry matters: a permanently valid last remote command can remain active if you deliberately choose freshness zero.

### Event control
Choose a flip event/value and optionally a flop event/value, plus the initial value. For a heater example, cold flips to 1 and warm flops to 0. If both fire in one image, flop wins. One-sided event triggering is useful for procedures that handle their own completion.

### While a procedure owns it
Normal policy dispatch yields to declared procedure ownership. After cleanup/release the current policy is refreshed, even if its desired numeric value did not change. Do not expect a procedure’s final OFF to persist indefinitely if an ordinary policy still demands ON.

Sources: src/scheduler/prakiva_scheduler.cpp, docs/actuator-channels.md, docs/procedures.md

## 21. Add a GPIO component from the app
Use the same resource catalogue that a product developer would declare in JSON.

| Choose | Use it for |
| --- | --- |
| Binary GPIO output | LED / logic-level state |
| PWM output | Normalized duty command |
| Digital input | Logic state |
| ADC input | Raw counts / scaled measurement |
### Local hardware connection
On a bare board, add a sensor or actuator in Controls and choose Local hardware. Select one of the advertised generic drivers and approved GPIO resources. Choose a stable ID, range/unit where relevant and the driver’s typed settings.

### Driver options
Binary output supports active-low. PWM output supports frequency. Digital input supports pull/inversion. ADC is raw 12-bit counts with scale/offset, not automatically calibrated volts. The bare catalogue exposes ADC only on 1, 2 and 4-18; digital/PWM also include 21, 39-42 and 47.

### Sharing
A pin can be shared only with compatible driver/settings; input and output roles cannot share the same pin. The supplied bare product permits shared outputs using the last accepted command. Procedure physical-alias ownership adds a safeguard; you still need to coordinate conflicting normal policies.

### Activation
Save, Apply and reboot separately. The resulting hardware source/destination is local and read-only from its ordinary source/policy editor. Change pin/driver assignment in the component editor. Exporting the complete merged model as a new built-in product JSON is not yet an app feature.

Sources: products/BOARD_BUILDER.md, products/bare/product.json, ../prakiva_app/src/services/hardware-configuration.ts

## 22. Create a reusable calculation
Declare the returns and inputs before writing the body.

![Actual app view, synthetic data](assets/screens/editor-functions.png)
### Open the editor
Resources > Functions > Add function. Choose an ASCII ID starting with a letter/underscore. Add each named return and its type. The return table in Lua must contain exactly those fields: no missing/extra fields and no nested JSON objects.

### Declare what you read
Sensor dependencies name input sensor component IDs. Function dependencies name upstream functions. Endpoint and actuator dependencies authorize their corresponding image reads. They are not lists of consumers. A built-in sensor still needs a dependency declaration.

### Use it
Accept Changes and Save Locally. Bind a sensor, channel Resource value policy, event condition or IN response to activate the function; other functions can consume it through dependencies. An unused definition can remain DORMANT. Refreshing its details does not force execution.

### Avoid hidden fallbacks
Returning 0 when a sensor is invalid produces a valid zero, not an invalid measurement. If zero would mislead, do not manufacture a numeric fallback: reading an unusable value fails evaluation and downstream quality reflects that failure. The standard error() function is not exposed. Use a deliberate valid fallback only when it matches the automation’s intent.

Sources: ../prakiva_app/src/pages/ResourcesPage.tsx, src/scripting/prakiva_functions.cpp, docs/scripting.md

## 23. Example: temperature and humidity
A repeatable simulated feed for commissioning a second controller.

```
-- Returns: temperature float, humidity float
local seed = clock.valid and clock.unix or 0
return {
  temperature = util.random(200, 350, seed) / 10.0,
  humidity = util.random(350, 750, seed + 97) / 10.0
}
```

### Declare
Function ID remote_environment. Returns temperature: float and humidity: float. No sensor, endpoint, actuator or function dependencies. Copy the code exactly, Accept Changes and Save Locally.

### Understand the seed
util.random is deterministic: identical bounds and seed give the same result. clock.unix changes between images when the clock is valid; the humidity seed uses an offset so the two series differ. With invalid time, the seed is zero and the values repeat.

### Consume
Bind two custom sensors to the two return fields, or use this function as an IN endpoint response. That response binding roots the function even when no sensor uses it. The incoming request returns the completed cycle result; it does not generate a fresh random sample.

### Expected result
Temperature is in 20.0-35.0 and humidity in 35.0-75.0. These values are demonstration data, not measurements. Choose sensible units/ranges in the two custom sensor editors.

Sources: products/BOARD_BUILDER.md, src/scripting/prakiva_lua_engine.cpp

## 24. Example: distance to water volume
One hardware value can feed a calculation and a second sensor in the same image.

```
-- Sensor dependency: water_distance_sensor_driver
-- Returns: height float, litres float
local height = 82.36 -
  sensors.water_distance_sensor_driver.value
height = math.clamp(height, 0, 82.36)
return {
  height = height,
  litres = 172.72 * 45.72 * height / 1000.0
}
```

### Declare
Function ID water_volume. Sensor dependency water_distance_sensor_driver. Returns height: float and litres: float. Bind a custom volume sensor to water_volume.litres and give it unit L and an appropriate display range.

### Check the geometry
This example assumes the upstream distance is centimetres and subtracts it from an 82.36 cm tank height. Convert explicitly if your real driver uses another unit: inches *2.54, millimetres /10. Tank dimensions are centimetres; cubic centimetres /1000 gives litres.

### Validity and order
Reading an unusable value fails evaluation instead of silently manufacturing zero. The declared dependency orders the calculation before its consuming sensor. Do not increase controller-cycle time to hide an undeclared source or geometry error.

### Commission
The supplied water-distance driver is simulated. Verify the real unit and reference surface when replacing it. Clamping protects the example’s geometric bounds; it does not prove the transducer is mounted or calibrated correctly.

Sources: docs/scripting.md, src/core/prakiva_data_acquisition.cpp, products/START_HERE.md

## 25. Example: make a command deliberately
Validate business information before turning it into actuator intent.

```
-- Endpoint dependency: led_input
-- Return: command float. led_input.value is float.
if not status.endpoints.led_input.valid then
  return { command = 0.0 }
end
return {
  command = math.clamp(resources.led_input.value, 0, 1)
}
```

### Float input
Declare endpoint dependency led_input and return command: float. This version assumes the endpoint’s cached value field is float. Before the first valid call or after expiry it returns the intentional safe command 0.0.

### Bind the channel
In the actuator’s Resource value policy select function:endpoint_command, field command, and safe fallback 0. The function is active because the policy consumes it. It never writes the actuator itself.

### Boolean alternative
For a bool endpoint value, use the separate boolean_command.lua example. Lua treats numeric zero as truthy, so value and 1 or 0 is correct for a Boolean field only. Use a numeric comparison for numeric data.

### Extend the logic
You may combine this with another sensor’s valid flag or a business enable field. Declare those inputs and keep their types explicit. Clipping out-of-range values is a bound, not a replacement for the business decision about whether a command should be allowed.

The examples folder also contains boolean_command.lua, converting an actual Boolean to a normalized float. Do not apply that Boolean idiom to a number.
Sources: docs/scripting.md, include/product/prakiva_channel_contract.h

## 26. Image namespaces and identity
Property reads use a completed image; none requests another acquisition.

| Read | Meaning |
| --- | --- |
| sensors.id.value / valid / timestamp / unit | Calibrated sensor view |
| functions.id.field | Declared same-image function result |
| resources.endpoint.field | Usable cached endpoint business field |
| status.endpoints.id.received / valid / busy / state | Endpoint status without business access |
| actuators.id.value / state / valid | Captured component readback |
| clock.valid / unix / calendar fields | Image clock and schedule-offset fields |
### Use component IDs
sensors.<component_id> addresses a sensor. functions.<function_id>.<field> addresses a declared upstream result. resources.<endpoint_id>.<field> addresses valid cached business data. Lua identifiers are case-sensitive; use brackets for an ID that is a Lua keyword.

### Status before value
sensors.id.valid can be read even when its value is unavailable. status.endpoints.id.valid gates cached endpoint data. status.endpoints is the implemented status collection; there is no general status.functions or status.sensors namespace in this release.

### Actuator state
actuators.<component_id>.value/state/valid describe captured driver readback. This is not a mutable channel handle. ctrl.set takes capability and channel IDs instead. Those two identifier systems are related by the declared binding, not interchangeable.

### Raw versus corrected
sensors reads calibrated measurements. resources["local:<component_id>"].value/valid/timestamp exposes the raw native alias. Local aliases do not need an endpoint dependency. A missing or invalid business field raises a script error rather than becoming zero.

Sources: docs/scripting.md, src/scripting/prakiva_functions.cpp, src/scripting/prakiva_procedures.cpp

## 27. Clock and endpoint validity
Two common needs: “has anything arrived?” and “what time does this image represent?”

```
-- Endpoint dependency: led_input
local seen = status.endpoints.led_input.received
local usable = status.endpoints.led_input.valid
-- Do not read resources.led_input.value unless usable is true.

-- No os.time() or math.randomseed() is exposed.
local seed = clock.valid and clock.unix or 0
```

### received versus valid
received becomes true after a validated business-data sample has arrived since runtime startup. It can stay true after expiry or a later transport failure. valid says that business data is usable in this image. busy can be true while an earlier sample remains valid. Use valid for ordinary control decisions.

### Action-only endpoint
An endpoint with no business fields does not gain received/valid business data merely because an acknowledgement succeeded. Inspect busy/state for operational status. Invalid keys, rejected payloads and flood-control rejection do not create received samples.

### Clock
clock.valid guards all other clock fields. clock.unix is the image capture time in UTC seconds. year/month/day/hour/minute/second follow the schedule offset; weekday is Monday=1 through Sunday=7. Sensor timestamps can precede clock.unix because a cached sample may be older.

### Function versus procedure
All functions within an image see the same frozen input clock and values. Procedures refresh their read image before each resume, so reads after ctrl.wait can observe a later completed image. A local Lua number saved before waiting stays that old number; read the namespace again when you want the refreshed value.

Sources: docs/scripting.md, src/scripting/prakiva_procedures.cpp, src/scripting/prakiva_lua_engine.cpp

## 28. Math and statistics
Helpers accept finite numbers, not numeric strings or implicit Boolean conversions.

| Helper | Contract |
| --- | --- |
| math.abs / floor / ceil / sqrt(x) | sqrt requires x >= 0 |
| math.min(x, ...) / max(x, ...) | 1-64 finite arguments |
| math.round(x, places) | Required places: -9..9 |
| math.clamp(x, lower, upper) | Inclusive ordered limits |
| math.lerp(start, end, fraction) | Fractions outside 0..1 extrapolate |
| math.log(x) / exp(x) | Natural log; x > 0 / finite result |
| stats.sum / mean / median / stddev(x, ...) | 1-64 finite arguments; no implicit skips |
### Arithmetic
Use ordinary Lua +, -, *, /, %, ^ and comparisons. The whitelisted math collection is intentionally smaller than the complete standard Lua library. math.pi is a number, not a call. Wrong argument counts/domains and nonfinite results fail evaluation.

### Rounding and mapping
math.round requires a places argument from -9 to 9; halfway rounds away from zero. math.lerp and util.map can extrapolate. Use math.clamp when the intended output must remain bounded. Reversed map bounds are supported; identical input bounds are not.

### Statistics
stats functions take 1-64 explicit numeric arguments. They do not read sensor history or maintain a moving window. stddev is population standard deviation, dividing by N; one input gives zero. Median averages the two middle values for an even count.

### Installed reference
The Functions reference in the app is populated from the controller builtin catalogue. Use it when firmware extensions add reviewed helpers. Do not assume a function exists merely because standard desktop Lua provides it.

Sources: src/scripting/prakiva_lua_engine.cpp, docs/scripting.md

## 29. Utility methods and script limits
Small, explicit helpers are easier to reason about than hidden mutable state.

```
-- Return: active bool. No dependencies.
local active = false
if clock.valid then
  active = util.inTimeWindow(
    clock.hour, clock.minute, 22, 0, 6, 0)
end
return { active = active }
```

### util.random(min, max, seed)
Inclusive integer output, signed 32-bit ordered bounds, integral seed within +/-9007199254740991. Same arguments always give the same result. It has no shared generator state and is not cryptographic.

### util.map(x, inMin, inMax, outMin, outMax)
Linear mapping; input bounds must differ. It allows reversed bounds and extrapolation. Wrap in math.clamp if the target is a normalized actuator command.

### util.inTimeWindow(h, m, startH, startM, endH, endM)
Start-inclusive/end-exclusive daily window, including midnight crossing. Equal bounds are empty. Validate clock.valid first. The example returns true from 22:00 through 05:59.

### Keep work bounded
Functions: 4096 UTF-8 source bytes, 1-16 named scalar fields and 128-byte strings; up to 16 definitions. Float must be finite; int is signed 32-bit. No os/io/package/load/debug, arbitrary network, filesystem or driver pointers. Engine heap is capped at 128 KiB; instruction/time budgets reject runaway work.

Sources: src/scripting/prakiva_lua_engine.cpp, docs/scripting.md

## 30. Create reusable threshold events
Hysteresis belongs to each event; the actuator chooses what to do with it.

![Actual app view, synthetic data](assets/screens/editor-events.png)
### Cold event
Resources > Events > Add event. ID water_cold, Threshold crossing, source water_temperature_sensor_driver.value, condition Falls below, trigger 24.0, rearm 24.5. Decide whether Fire if initially satisfied should be enabled.

### Warm event
Create water_warm, same source, Rises above 26.0, rearm 25.5. Save Locally. In heater.output Event control choose cold as flip to 1.0 and warm as flop to 0.0, initial 0.0. Save and Apply.

### Rearming
Below fires at value < threshold, rearms at value >= rearm. Above fires at value > threshold, rearms at value <= rearm. Staying in the qualifying region does not fire repeatedly. Invalid/stale input neither fires nor rearms.

### Test the initial condition
Fire if initially satisfied defaults true. When false, an initially qualifying reading establishes a baseline and must rearm before a later firing. Debug values on both sides of trigger and rearm boundaries, not just one ON test.

Sources: include/scripting/prakiva_events.h, ../prakiva_app/src/components/EventResources.tsx, docs/events.md

## 31. Build schedules without surprises
OR between rows; AND between supplied fields in one row.

| Fields in one row | Meaning |
| --- | --- |
| minute: 15 | Every hour at :15 |
| hour: 8, minute: 15 | Daily at 08:15 |
| day_of_week: 1, hour: 8, minute: 15 | Monday at 08:15 |
| day_of_month: 31, hour: 12, minute: 0, clamp | Month-end at noon |
### Create a schedule
Add an event of type Schedule. Minute is required. Hour, weekday and day-of-month are optional Any fields. Weekday and day-of-month are mutually exclusive within a row. Add another row when you need an alternative occurrence.

### Monthly means choose the hour too
Minute 15 alone fires hourly. Hour 8, minute 15 fires daily. Day 31, hour 12, minute 0 with month-end clamping fires at noon on the last day of every month. Without hour, that monthly row would match once each hour on that day.

### Missing dates
Choose skip or clamp-to-last-day for a day-of-month row. Gregorian leap years apply. A February 31 clamp becomes February 28/29. Use this per row rather than making a separate February exception schedule.

### What it does not do
Schedule events fire on observed matching minutes, not on initial startup/clock recovery. They skip missed occurrences and do not replay after clock changes. Use a valid clock and correct offset. An event flag does nothing until a channel policy or other supported consumer uses it.

Sources: docs/events.md, ../prakiva_app/src/components/EventScheduleEditor.tsx

## 32. IN calls, cycles and Boolean functions
Use the occurrence that matches the real intent.

![Actual app view, synthetic data](assets/screens/resources-events.png)
### IN endpoint accepted
Choose exactly one declared IN endpoint. Repeated identical accepted payloads still count. Multiple accepted calls between controller images coalesce into one event flag; it is not a request queue. Wrong key, bad data or flood-control rejection does not generate the event.

### Every N cycles
Use a cycle event for a relative controller cadence. With an eight-second cycle and every=3, occurrence is approximately every 24 seconds of normal completed evaluations. It is not a precise wall-clock alarm and does not reconstruct missed history after reboot.

### Function condition
Select a bool return field. Every completed cycle with a valid true result fires. An always-true function therefore fires every cycle; this event kind does not apply threshold-style rearm. Use the function to express the actual combined condition.

### Shared visibility
All consumers see the same event flag for a complete image; none clears it for another consumer. You can share cold/warm events across multiple channels. Procedures cannot emit events in this release. A new unused event may sit in the catalogue without causing any physical action.

Sources: docs/events.md, include/scripting/prakiva_events.h

## 33. Create a cooperative sequence
A procedure has permissions, a time limit and cleanup—not named returns.

![Actual app view, synthetic data](assets/screens/editor-procedures.png)
### Define before running
Resources > Procedures > Add procedure. Set its ID, maximum run duration and owned channel list. Each channel needs a safe value; completion value is optional. Add read dependencies and explicit OUT action permissions separately.

### Accept and activate
Accept Changes, Save Locally and Apply. Defining a procedure does not start it. Run it from dashboard details or bind a trigger-style actuator destination. Starting an already running procedure is rejected; requests are not queued for later replay.

### Why a channel may be busy
The runtime claims all declared channels together. Normal policies yield while owned. Cancellation/error/timeout requests safe cleanup and may retain ownership until required commands are accepted. A disconnected remote destination can leave SAFE_PENDING or CANCELLING.

### Timing
ctrl.wait yields; normal acquisition, policies and other procedures can continue between resumes. A procedure can span many controller cycles. Reads refresh from the latest completed image on each resume, but a local variable you captured earlier retains its ordinary Lua value.

Sources: docs/procedures.md, src/scripting/prakiva_procedures.cpp

## 34. Example: blink an LED twice
Use a bench LED on the declared output, not a connected heater load.

```
-- Owned channel: heater.output
-- safe_value: 0; completion_value: 0; max_run_ms: 5000
ctrl.set("heater", "output", 1.0)
ctrl.wait(500)
ctrl.set("heater", "output", 0.0)
ctrl.wait(500)
ctrl.set("heater", "output", 1.0)
ctrl.wait(500)
ctrl.set("heater", "output", 0.0)
```

### Declare
ID blink. Owned channel heater.output, safe 0.0, completion 0.0 and max_run_ms 5000. No read dependencies are needed. In the aquarium this capability/channel maps to the heater GPIO; on a bare board use your actual LED actuator IDs instead.

### Run and observe
Accept, Save Locally and Apply. Open its tile and Run procedure. Expect ON for roughly 500 ms, OFF for roughly 500 ms, ON for roughly 500 ms, then OFF. Scheduling and service latency mean this is not precision pulse generation.

### After completion
Normal policy resumes and may reassert ON if that is its desired state. Use a dedicated LED output or a compatible normal policy for the exercise. If Apply reports PROCEDURE_BUSY, allow completion or cancel safely before changing configuration.

### Trigger destination
To schedule or event-trigger blink, use a trigger-style actuator and bind its destination to the procedure. An ordinary binary/analog state destination is a different contract; it is not enough merely to name a procedure.

Sources: docs/procedures.md, products/aquarium/product.json, src/scripting/prakiva_procedures.cpp

## 35. Wait for a value without blocking
Re-read the namespace after a yield when the condition may have changed.

```
-- Own heater.output; safe/completion 0; max_run_ms 10000.
-- Endpoint dependency: led_input. value is float.
while not status.endpoints.led_input.valid do
  ctrl.wait(250)
end
if resources.led_input.value > 0 then
  ctrl.set("heater", "output", 1.0)
  ctrl.wait(500)
end
ctrl.set("heater", "output", 0.0)
```

### Permissions
The example owns heater.output and reads led_input, whose value field is float. Declare led_input under endpoint read dependencies. Set maximum run time 10000 ms and safe/completion 0. The wait ends only when a valid sample becomes visible in a completed image.

### Why not while true without wait
A tight loop exceeds instruction or time budget and fails. ctrl.wait(250) yields to the controller; it does not demand a new acquisition every 250 ms. With an eight-second controller cycle, the incoming value may not reach the procedure until that image is published.

### Timeout is intentional
If no valid sample arrives, the maximum run duration ends the procedure and requests safe cleanup. No invocation is resumed after reboot. Cancellation cannot retract a previously accepted external action.

### Snapshot caution
Copying local value = resources.led_input.value before the wait freezes that local number. Reading resources.led_input.value again after resume uses the refreshed image. Both behaviors are normal Lua semantics; choose explicitly.

Sources: src/scripting/prakiva_procedures.cpp, docs/procedures.md

## 36. ctrl reference and OUT actions
Queue admission, transport acceptance and physical completion are different.

```
-- OUT action permission: notify
-- notify requires value bool; no channel destination uses it.
local accepted, reason = ctrl.invoke("notify", { value = true })
if not accepted then
  ctrl.fail(reason)
end
```

### ctrl.set(capability, channel, number)
Requires a declared owned state channel. Finite numeric commands are clipped to [0,1] and scaled by the shared dispatcher. Use numeric 0.0/1.0, not strings or booleans. Other policies cannot bypass ownership through a physical GPIO alias.

### ctrl.wait(milliseconds)
Integral duration 0-86400000. Yields and resumes on the first eligible service loop at/after the deadline. Never use a blocking native delay to imitate this. ctrl.fail(reason) stops the script with failure and initiates safe cleanup.

### ctrl.invoke(endpoint, arguments)
Declare the OUT endpoint under action permissions. The plain table has at most 16 scalar fields, 128-byte strings and 2048 encoded argument bytes. Flood control and one-pending admission still apply. The returned accepted/reason pair concerns admission, not transport delivery or physical action.

### Do not bypass channel ownership
An endpoint used as an actuator destination cannot also be invoked directly by a procedure. Use ctrl.set on its owned channel instead. There is no nested procedure-call API. At most four invocations run concurrently across Lua and native implementations.

Sources: docs/procedures.md, src/scripting/prakiva_lua_engine.cpp, src/scripting/prakiva_procedures.cpp

## 37. Choose IN or OUT, then the data contract
The initiator determines direction; the fields determine how the endpoint can be consumed.

![Actual app view, synthetic data](assets/screens/editor-endpoint.png)
### Create in Resources
Open Endpoints > Add endpoint. Choose ID, direction and protocol. OUT needs a remote HTTP URL or saved BLE connection/path. IN needs a local path and secret. The existing direction is not something to casually flip after consumers depend on it.

### Cached business fields
These are values stored for consumers. For OUT they come from the external response. For IN they come from the external caller’s request. Empty means interaction-only: an acknowledgement is not a measurement. Define exactly the names and types you will send/receive.

### Required invocation arguments
OUT arguments are required fields sent to the remote service. Values can come from caller input, static JSON, enabled sensor mappings or controller-time mapping. Every required argument must be available before a request can run; a spelling mismatch is a contract failure.

### Actuator command argument
Select the OUT argument that a bound actuator supplies. That is independent of cached returns. For a remote LED, value: float is an invocation argument and value is the command argument; you do not need a cached return field merely to send the command.

Sources: ../prakiva_app/src/components/controller-dashboard/ResourceEditor.tsx, docs/endpoints.md

## 38. Example: accept an HTTP LED command
The endpoint caches the value; a channel policy decides what it means.

```
curl -i 'http://192.168.29.13:8080/led' \
  -H 'X-Endpoint-Key: replace-with-your-generated-key' \
  -H 'Content-Type: application/json' \
  --data '{"value":1.0}'

# After the IN cooldown, send OFF:
# use the same command with --data '{"value":0.0}' 
```

### Create the IN endpoint
ID led_input, IN, HTTP-POST, local path /led, a generated secret, and cached business field value: float. Set freshness 60 seconds. Save and Apply, then reboot explicitly for the new route.

### Create its consumer
Create a local binary GPIO actuator or use an appropriate bench output. Set Resource value policy source led_input.value and unavailable/stale safe value 0. A binary channel turns ON for positive normalized values. The endpoint itself never writes the pin.

### Call from Ubuntu
Use the controller’s current reachable IP in place of 192.168.29.13 and your generated key. The POST example sends a number. Calls inside the configured IN cooldown can return 429; wait and retry deliberately.

### Expected result
The accepted request updates cached business data. On the next completed controller cycle, the policy uses it. After 60 seconds without an update it becomes stale and the safe policy value is used. HTTP acknowledgement proves cache acceptance, not independent LED feedback.

Sources: products/BOARD_BUILDER.md, docs/endpoints.md

## 39. GET values and exact types
HTTP query text is parsed against the declared business schema.

```
# IN HTTP-GET; path /heater_1; cached value: bool
curl -i --get 'http://192.168.29.13:8080/heater_1' \
  -H 'X-Endpoint-Key: replace-with-your-generated-key' \
  --data-urlencode 'value=true'

# For a numeric field declared as float, use value=1.0 instead.
# Always use the type actually declared on the receiving endpoint.
```

### A GET Boolean endpoint
If you choose HTTP-GET and declare value: bool, send value=true or value=false. value=1 is not a Boolean in that schema. Do not include an accidental newline inside the field name when copying a multi-line curl command.

### Float is different
For a float field send a valid finite numeric representation. A bool producer cannot directly serve a float-only Resource value channel source: use the Boolean conversion function. The selected declaration, not the shape of an arbitrary earlier payload, is the contract.

### Response versus business data
IN response JSON and the optional response function are data sent back to the caller. They are not the same as incoming cached fields. A read-only temperature feed can have no cached input fields and still return a response function’s temperature/humidity.

### Error diagnosis
INVALID_BUSINESS_DATA means check field names, missing required fields, types and payload shape. Wrong key is a different error. Fix the declared contract and actual request together; do not hide a type error by changing the actuator’s interpretation.

Sources: docs/endpoints.md, src/core/prakiva_wifi.cpp

## 40. OUT requests and pacing
A consumer can read every cycle without flooding an external service.

![Actual app view, synthetic data](assets/screens/timing.png)
### Configure automatic input
For a read endpoint, declare return fields and supply all required arguments through mappings/static values. Set automatic acquisition interval greater than zero. A function or sensor reads its cache; neither can force a new request.

### Three timing controls
Controller cycle publishes the input image. Automatic acquisition interval controls when an OUT endpoint becomes due. Flood-control cooldown supplies a minimum spacing, with the system floor still applying. Freshness is a fourth, separate lifetime for cached business values.

### A practical setting
With CC=8 s, OUT system floor=5 s, endpoint interval=10 s and freshness=60 s, eligible sends follow acquisition opportunities and shared dispatch spacing. Do not expect exactly one HTTP request each ten seconds under all workloads. Keep freshness comfortably above normal request and cycle latency.

### Zero has a meaning
Automatic interval 0 disables automatic acquisition. Endpoint cooldown 0 uses the system default. Freshness 0 never expires. They are not three spellings of “disabled endpoint.” There is no general per-endpoint enable switch in this editor.

Sources: ../prakiva_app/src/pages/SystemTimingPage.tsx, docs/endpoints.md, src/product/prakiva_resource_manager.cpp

## 41. Connect two Prakiva controllers
Keep the familiar endpoint model; add a saved peer connection.

![Actual app view, synthetic data](assets/screens/connectivity.png)
### What you will build
Controller Two serves simulated environment values through /temperature and accepts float LED commands through /led. Controller One reads the feed and sends LED commands. Each controller runs Prakiva; no phone BLE relay or gateway is required after configuration.

### On Controller Two
Install/adopt the bare board. Create remote_environment, then two BLE IN endpoints as described on the next page. Add the local LED actuator and bind it to the cached float command. Save, Apply and reboot separately.

### On Controller One
Open Connectivity > Add connection > Scan nearby devices. Choose Prakiva Two, give the saved connection a stable ID such as peer_two and test it. Save Locally, Apply and reboot if requested. Scanning and testing use the controller’s radio, not the phone’s BLE stack.

### Discovery rule
Prakiva advertises the BLE endpoint service when a BLE IN endpoint exists at boot. A device with no such IN endpoint may not appear as a compatible peer. Save/Apply alone does not activate a newly added boot-owned BLE server.

Sources: products/BOARD_BUILDER.md, docs/ble-endpoints.md, ../prakiva_app/src/pages/ConnectivityPage.tsx

## 42. Controller Two: feed and LED
Use one response-only endpoint and one cached-command endpoint.

BLE request → led_input cache → Next CC → remote_led policy → GPIO16
### Environment function
Create remote_environment with temperature/humidity float returns using the earlier example. Synchronize time. This simulated feed changes with image time, not with every incoming request.

### Temperature IN
ID temperature_feed, BLE-JSON, path /temperature, agreed secret. Choose Reply with function values = remote_environment. Leave cached business fields empty because the caller sends no measurements. Until a valid function result exists, the endpoint may return RESPONSE_UNAVAILABLE.

### LED IN
ID led_input, BLE-JSON, path /led, agreed secret, cached value: float and freshness 60 s. Leave response function unset. Add binary local actuator remote_led on approved GPIO16, active-low unchecked, safe 0; bind Resource value to led_input.value.

### Commission locally
Wire GPIO16 through a suitable series resistor to the LED anode and its cathode to GND. Save, Apply and explicitly reboot. Confirm the BLE server advertises and the local actuator’s source is the intended cached field. Do not invent a response echo field merely to acknowledge the LED.

Sources: products/BOARD_BUILDER.md, products/bare/product.json

## 43. Controller One: consume and deliver
Two OUT endpoints can share one saved connection.

| Controller One OUT | Controller Two IN |
| --- | --- |
| temperature_out /temperature | temperature_feed; response function |
| led_out /led; value float argument | led_input; value float cached field |
| peer_two saved connection | Advertised Prakiva BLE endpoint service |
### Read environment
Create OUT BLE-JSON temperature_out using peer_two, path /temperature and the receiving secret. No invocation arguments. Cached fields temperature: float and humidity: float must match the response function. Bind two sensors to those fields and choose an automatic interval/freshness.

### Send LED state
Create OUT BLE-JSON led_out using peer_two, path /led and the receiving secret. Required invocation argument value: float; actuator command argument value. Cached business fields can be empty. Create a binary resource-backed actuator whose destination is led_out.

### Apply on both sides
Save and Apply on the relevant controller, reboot separately for changed topology. On Controller One, test manual OFF/ON after cooldown. The end-to-end path crosses two controller cycles: remote cache acceptance and physical policy evaluation are not instantaneous.

### Replace a peer
Update the saved connection’s peer settings while preserving its stable connection ID. Endpoints keep referencing that ID. Remove or rebind dependent endpoints before deleting a connection. A connected server can stop advertising; an empty scan does not by itself prove it is down.

Sources: products/BOARD_BUILDER.md, docs/ble-endpoints.md

## 44. Limits, recovery and protocol
Useful when connecting a non-Prakiva companion implementation.

```
Request:
{"v":1,"id":42,"path":"/temperature","key":"...","data":{}}

Response:
{"v":1,"id":42,"code":200,
 "data":{"temperature":24.5,"humidity":50.0}}

# A GATT write ACK is not success until id and code match.
```

### Transport contract
One UTF-8 JSON request per encrypted GATT write and correlated response read. Message limit is 512 bytes including path, key and envelope. Lower ATT MTU uses long read/write support; no application fragmentation is needed. One outstanding exchange per link.

### Fixed profile
Service UUID b7150001-7d61-4a97-8b57-9e4d0ec67b10. Request uses 0002 and response 0003 in the same UUID family. Generic arbitrary third-party characteristics and binary codecs are not supported. Two saved peers and a stack maximum of three links bound the setup.

### Recovery
A state-setting remote actuator invalidates acceptance on disconnect, reconnects subject to backoff and cooldown, establishes safe state then reasserts current intent. The state command must be idempotent. Explicit one-shot endpoint actions are not automatically replayed.

### Memory and security
BLE has internal RAM overhead even with eligible host allocations in PSRAM. Compare like-for-like diagnostics after enabling it. Secure Connections and endpoint secrets are used, but Just Works does not authenticate initial pairing against MITM. Commission on a trusted local setup.

Sources: docs/ble-endpoints.md, examples/ble-companion/README.md

## 45. Debug in four deliberate stages
Freeze input, recompute, evaluate, inspect.

![Actual app view, synthetic data](assets/screens/debug.jpg)
Capture → Override / recompute → Evaluate policies → Inspect → Exit
### Enter debug mode
Open Debugger from the gear menu. The controller must have a completed image and no conflicting OUT work, procedure, OTA or pending topology. Entry changes the RGB indication. Existing outputs hold; debug entry is not an emergency all-OFF command.

### 1 / Capture; 2 / Prepare
Capture an input snapshot, inspect it and override selected sensor/resource/event values. Recompute inputs to update the downstream functions and derived sensors. Automatic production acquisition and normal policy stepping are paused.

### 3 / Evaluate; 4 / Inspect
Evaluate policies against that prepared input revision. Inspect input conditions, calculated command and destination intent. These are shadow results: policy evaluation does not write physical outputs or start a procedure. Outdated results are labelled until recomputed.

### Leave cleanly
Exit explicitly when finished. The five-minute visible-debug lease also expires if heartbeats stop. The controller resumes with a fresh normal acquisition, not a catch-up replay of every missed event. Overrides are volatile and do not become saved configuration.

Sources: docs/debugger.md, ../prakiva_app/docs/debugger.md, src/core/prakiva_debug.cpp

## 46. A practical input-to-output investigation
Trace one changed value all the way to its downstream command.

![Actual app view, synthetic data](assets/screens/debug-detail.jpg)
### Start with the symptom
Select the sensor, endpoint, function or actuator channel in the object inspector. Read the displayed inputs and outputs, including validity and timestamp. Expand technical details only when needed; folding a card should not erase its data.

### Change upstream
Override ambient temperature or a hardware sensor reading. Recompute inputs. A pure function recalculates from the frozen image; an OUT service is not automatically called merely because its input mapping changed.

### Explicit OUT calculation
For an external dewpoint endpoint, choose the endpoint call/fetch action in input preparation, supply required arguments and execute it deliberately. This is a real external request and can have side effects. Inspect its response, then recompute downstream inputs and evaluate policies.

### Prove the decision
Check the actuator trace: the selected event/source, policy result, normalized value and destination. If the trace is correct but the physical actuator is not, leave debug and investigate ordinary delivery/ownership rather than trying to dispatch from a shadow result.

Sources: docs/debugger.md, src/core/prakiva_debug.cpp

## 47. Timing and freshness that work together
Set a useful control cadence, then bound external traffic and stale data.

![Actual app view, synthetic data](assets/screens/timing.png)
### Controller cycle
Set the smallest useful measurement/policy time scale. Each cycle reads native drivers once and publishes derived data in dependency order. The app may repaint more often; that is not evidence of another physical acquisition.

### OUT floor
Protect external systems from repeated calls. The global minimum dispatch spacing and endpoint cooldown can delay requests beyond a consumer’s read cadence. Automatic OUT results normally enter a later image, not the same image that admitted the request.

### IN floor
Protect the controller from incoming floods. It does not determine when external clients choose to call; it determines admission. The client must handle 429 rather than assuming every rapid request was accepted.

### Freshness choice
Set expiry longer than expected cycle/request latency, but short enough for the process to stop trusting a missing producer. Freshness zero intentionally trusts the last sample indefinitely. For remote actuation, decide whether loss of updates should drive the safe value.

Sources: src/core/prakiva_cycle_settings.cpp, docs/endpoints.md, src/core/prakiva_data_acquisition.cpp

## 48. Diagnostics, alerts and reports
Capture context before resetting a problem away.

![Actual app view, synthetic data](assets/screens/reports.png)
### Diagnostics tabs
Alerts show retained incidents; Boot log explains the last startup; System shows RAM/PSRAM, storage, timing and worker state. Refresh is an explicit snapshot. Empty alerts can simply mean no retained alert, not a broken connection.

### Interpret memory
Use free internal heap, lowest free and largest contiguous block together. PSRAM remaining is not spare internal stack/radio memory. Enabling BLE changes the baseline. Firmware slots are executable capacity, LittleFS is file space and NVS is an entry-based settings store.

### Interpret time
Maximum is the slowest loop since boot; average is across all recorded loops. Network waits, flash writes and yields count as elapsed time. Nested Wi-Fi/API/hash rows overlap. Do not add them or equate them with pure CPU utilization.

### Reports
Reports prepares System Diagnostics (Summary or Detailed) and System Definition PDFs on the phone. Save PDF opens the Android document picker. Verify the saved file is nonzero and opens. Keep generation time with the report when comparing before/after behavior.

Sources: ../prakiva_app/src/pages/ControllerReports.tsx, ../prakiva_app/src/pages/ControllerDiagnostics.tsx, docs/system-diagnostics.md

## 49. Back up before restructuring
Phone drafts, controller storage and signed firmware are different artifacts.

![Actual app view, synthetic data](assets/screens/maintenance.png)
### Backup
Use Maintenance’s configuration export/import workflow and follow its scope shown on screen. Keep a copy before replacing topology, switching products or resetting the controller. Treat backups as sensitive because endpoint secrets can be part of configuration.

### Restore and inspect
Importing a model does not make its GPIOs or driver identities suitable for another product. Review compatibility before confirming Restore and Verify: this writes and reads back controller configuration, replaces the applied model and discards local drafts. Reboot separately if requested. Never assume a backup from aquarium can be applied unchanged to a bare catalogue.

### Local reset versus device reset
Reset Local Configuration discards/reloads phone-side work from the controller. Removing a Home card removes adoption on that phone. Factory reset changes device state. Filesystem upload replaces stored files. These are separate operations with separate confirmations.

### A useful record set
Keep product source/release metadata, the intended configuration backup, a diagnostic report and the matching signed package. Private signing keys need protected external backup; do not bundle them into an app backup or product source archive.

Sources: ../prakiva_app/src/pages/ControllerMaintenance.tsx, ../prakiva_app/src/services/system-backup.ts, products/RELEASING.md

## 50. Your designated workspace
Add product implementations without digging into the platform core.

| Edit here | Purpose |
| --- | --- |
| products/my_product/product.json | Declared product / approved user resources |
| drivers/*.h + *.cpp | Custom hardware implementation |
| drivers/catalog.json / build.json | Custom factories / selected capabilities |
| registration.cpp | Native procedure registration |
| procedures/*.cpp | Cooperative native actions |
| release.json / ota_public.pem | Product release / public trust |
### Start with a product
Copy the supplied bare product into products/my_product and create an explicit PlatformIO environment selecting custom_product_dir = products/my_product. Change product ID and hardware declarations. Keep shared platform code under src/include; do not copy it into the product.

### Files you own
product.json defines resources/components/capabilities. build.json selects drivers/transports; drivers/catalog.json describes custom factories. registration.cpp registers native procedures. drivers and procedures contain your implementations. release.json owns product version and sequence. ota_public.pem owns public trust. Shared instructions and signing tool remain directly under products.

### Compilation
All .cpp files beneath the selected product’s drivers/procedures, including subdirectories, compile automatically with its registration file. Unwanted .cpp copies there also compile. Repository examples are scaffolding and excluded until copied into an active product.

### Keep IDs stable
Driver names match registered factories exactly, including case. Component IDs identify bindings and retained history. Display labels are separate. New hardware libraries belong in the chosen environment’s dependencies; they should not burden unrelated bare products.

Sources: products/START_HERE.md, scripts/build_product.py, platformio.ini

## 51. Add a custom sensor driver
Copy the scaffold, register the factory, then bind a declared instance.

```
// products/my_product/drivers/catalog.json
{
  "ExampleSensor": {
    "header": "drivers/ExampleSensor.h",
    "factory": "new ExampleSensor()",
    "sources": ["drivers/ExampleSensor.cpp"]
  }
}
// build.json: drivers.product = ["ExampleSensor"]
```

### 1 / Copy and implement
Copy both files from examples/sensor into your product drivers directory and rename the files/class. configure resolves named resource ports and copies settings. begin initializes hardware; update advances bounded conversion work; get returns an honest valid/invalid sample.

### 2 / Register
Add ExampleSensor to your product drivers/catalog.json, then select it under drivers.product in build.json. The build generates its factory registration and includes only selected source/library dependencies. Do not modify platform startup.

### 3 / Declare
Add a component with driver name ExampleSensor, component_type sensor and resources.data naming an approved input resource. Add a public sensor capability/channel binding to that component, with unit/min/max. These are entries merged into existing arrays, not a replacement product document.

### 4 / Validate
Run product checks and build your selected profile before upload. The untouched scaffold reports INVALID instead of fake good zero. Verify disconnection and timeout behavior as well as the successful reading. Long delays or interrupt-masked waits can stall the entire owner loop.

Sources: examples/sensor/ExampleSensor.h, examples/sensor/ExampleSensor.cpp, products/START_HERE.md

## 52. Component and capability declarations
The resource ID is not a GPIO literal embedded in driver code.

```
// Component entry in components[] (JSON, remove this comment):
{
  "id": "example_sensor_driver", "driver": "ExampleSensor",
  "component_type": "sensor",
  "resources": {"data": "your_input_resource"},
  "source_editable": false
}

// Capability entry in capabilities[]:
{
  "id": "example_sensor", "name": "Example measurement", "kind": "sensor",
  "channels": [{"id": "value", "label": "Measurement",
    "valueType": "analog", "unit": "cm", "min": 0, "max": 100,
    "supportedPolicies": [],
    "binding": {"component_id": "example_sensor_driver"}}]
}
```

### Resource resolution
Declare your_input_resource as an input GPIO in resources, using an electrically suitable unclaimed pin. The component maps its data port to that ID. setup.gpio("data", "input", pin) resolves it. Do not declare a duplicate pin to evade ownership rules.

### Public capability
The capability exposes one or more channels to the app. Channel binding selects the component ID. Its min/max/unit are presentation metadata; actual sensor acquisition remains the driver’s responsibility. A fixed native source uses source_editable false.

### Upgrade implications
Changing identities or resource topology can invalidate saved user references and needs deliberate migration/recommissioning. Validate the assembled product and user declarations together. Do not hand-edit generated embedded headers or .pio build outputs.

Sources: products/START_HERE.md, docs/product-definition.md

## 53. Outputs, native actions and helpers
Use the existing lifecycle instead of inventing a parallel execution engine.

Product implementation → Registration → JSON declaration → Build / validate → Common runtime
### Generic output first
For GPIO/PWM, use the platform BinaryActuatorDriver or PwmActuatorDriver directly in the product. A custom actuator begins in its declared safe electrical state before reporting Ready, handles bounded set/update work and retires safely. Commands are already normalized/scaled by the dispatcher.

### Native procedure
Start with examples/native_procedure. Use a small invocation-owned POD state and return wait/complete from each step. Register it from the existing registerProductProcedures and declare the matching entry_point/permissions. Keep exactly one implementation of that registration function.

### Do not block C++
A native callback budget is observed after it returns; the runtime cannot preempt arbitrary blocking native code. Use the common procedure runtime for timeouts, channel ownership, safe cleanup and status. Do not recreate VirtualActuator as a second sequence scheduler.

### Lua helper extensions
A reviewed ScriptBuiltin callback can extend util with a declared signature/description. The app reference discovers the catalogue automatically. Validate scalar arguments, keep work bounded and preserve read-only function semantics. Acquisition, network and actuator writes do not belong in a function helper.

Sources: examples/actuator/ExampleActuator.cpp, examples/native_procedure/ExampleProcedure.cpp, docs/native-procedures.md, src/scripting/prakiva_lua_engine.cpp

## 54. Build and install the Android app
Run from the app repository; the firmware repository has a separate toolchain.

```
# PowerShell, app root:
npm.cmd ci
npm.cmd run build
npx.cmd cap sync android
Set-Location android
.\gradlew.bat :app:testDebugUnitTest :app:assembleDebug

# Optional install with Android adb already on PATH:
adb install -r app/build/outputs/apk/debug/app-debug.apk

# From app root, development/checks:
# npm.cmd run dev
# npm.cmd run validate
```

### Web build
npm.cmd ci installs the lockfile dependencies. npm.cmd run dev starts browser development; npm.cmd run build checks TypeScript and builds web assets. Browser development is useful for UI work but does not provide every native Android feature.

### Native build
Use JDK 21, Android SDK and the repository Android project. After web build, synchronize Capacitor, then assemble from android. Install the resulting APK. Native bridge/export/biometric changes require a native rebuild, not just copying web files.

### Verify appropriately
npm.cmd run validate runs the project’s build/lint and contract checks. Optional browser suites need Playwright and a browser plus synthetic fixtures. They do not replace physical biometric, BLE, LED or Android document-picker acceptance.

### Paths
The debug APK is android/app/build/outputs/apk/debug/app-debug.apk. Keep a matching app/firmware source baseline while commissioning a new schema. The app’s package.json version is not the controller’s product or platform firmware identity.

Sources: ../prakiva_app/package.json, ../prakiva_app/docs/reports.md

## 55. Keep product and platform identity separate
A version label describes a release; the sequence authorizes update order.

| File | Owns |
| --- | --- |
| firmware_identity.json | Shared platform version/build/family |
| products/my_product/release.json | Product version / OTA sequence |
| products/my_product/product.json | Product ID / hardware revision |
| products/my_product/ota_public.pem | Public verification key |
| External protected storage | Private signing key and backup |
### Platform identity
Root firmware_identity.json owns firmware_version, firmware_build and hardware_family. Change it for shared platform releases. A product-only change can keep the platform version the same.

### Product identity
products/<name>/release.json owns product_version and release_sequence. product.json owns product_id and physical hardware_revision. OTA compatibility requires matching product/hardware identity; changing hardware_revision is not a workaround for release ordering.

### Sequence
Each OTA release must use a sequence strictly greater than the running image. The stock products start at 11632; builds do not auto-increment it. Choose the next release deliberately, rebuild, then sign the binary. Editing JSON after a build does not update that binary.

### Two products
Bare and aquarium have independent selected product directories and release files. They initially contain copies of the same existing public key; separate files do not magically create separate trust pairs. Choose independent keys before first installation if that is your product policy.

Sources: products/RELEASING.md, firmware_identity.json

## 56. First key and first USB installation
Generate a key pair only for a new product, never casually for deployed devices.

```
$openssl = 'C:\Program Files\Git\usr\bin\openssl.exe'
$keyDirectory = Join-Path $env:USERPROFILE 'prakiva-signing/my_product'
New-Item -ItemType Directory -Force -Path $keyDirectory | Out-Null
$privateKey = Join-Path $keyDirectory 'ota_private.pem'
if (Test-Path -LiteralPath $privateKey) { throw 'Keep the existing key.' }
& $openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 `
  -aes-256-cbc -out $privateKey
if ($LASTEXITCODE -ne 0) { throw 'Key generation failed.' }
& $openssl pkey -in $privateKey -pubout `
  -out products/my_product/ota_public.pem
if ($LASTEXITCODE -ne 0) { throw 'Public key export failed.' }
```

### Public versus private
The public EC P-256 key is compiled into firmware. Initial USB flashing installs it as part of the image; no separate NVS key installation is required. The private key stays external and is used only by the signer.

### New product example
The commands below export a public key into products/my_product only after you have created that new product. They deliberately refuse to overwrite an existing private key. Git for Windows commonly supplies the OpenSSL executable at this path.

### Protect future updates
Use an encrypted private key and protected backup; let OpenSSL prompt for its passphrase. Do not put passphrases in shell arguments, firmware or the app. This is a key pair, not an X.509 certificate, so there is no certificate expiration date.

### Existing boards
Keep their current matching private/public pair. A new unrelated public key in your source tree cannot authorize OTA to old installed firmware. USB recovery can install another trusted image when the old private key is lost.

Sources: products/RELEASING.md, products/prakiva_sign_release.py

## 57. Sign, stage and activate OTA
A .prkfw archive goes to the app; the private key never does.

```
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe"
$python = "$env:USERPROFILE\.platformio\penv\Scripts\python.exe"
& $pio run -e esp32-s3-board
& $python products/prakiva_sign_release.py `
  .pio/build/esp32-s3-board/firmware.bin `
  --product-dir products/bare `
  --key 'C:\keys\bare_private.pem' `
  --output .pio/releases/bare-next/update.prkfw
```

### Build then sign
Increase the selected product’s sequence and version as appropriate. Build the matching environment. Run products/prakiva_sign_release.py with --product-dir, --key and a fresh output path. It checks key agreement and embedded image identity before producing the package.

### Update in the app
From Maintenance open Firmware Update and select the local .prkfw package. Review compatibility, transfer/stage, then explicitly activate. Do not substitute a raw .bin for the signed package flow. Wait for reboot/reconnect and verify platform/product identity.

### Trial and recovery
The pending image performs startup health checks and trial acceptance; failure uses the rollback path when the bootloader supports it. Cancel/finish running procedures before configuration or OTA. An interrupted transfer is not a committed boot target.

### Rotate deliberately
For key rotation, build the image containing public key B and sign the transition with private key A, explicitly giving both public keys to the signer. Retain A for devices not yet migrated or rolled back. The full command and failure cases are in products/RELEASING.md.

Sources: products/RELEASING.md, ../prakiva_app/src/pages/ControllerFirmwareUpdate.tsx

## 58. Connection and login problems
Start with identity and reachability, then inspect credentials.

| Symptom | First useful evidence |
| --- | --- |
| Old setup IP | Current discovery address / phone network |
| Biometric succeeds, wait follows | Login progress / controller authentication status |
| No BLE name/service | IN declaration active after reboot |
| Lost ownership credentials | Reset PIN / deliberate recovery workflow |
### No controller discovered
Confirm the phone’s Wi-Fi and that the controller booted. Factory AP is Prakiva WiFi; after Join WiFi, both devices should be on the same reachable LAN. Guest/client isolation can block UDP discovery and peer HTTP. The setup AP address does not remain its LAN address.

### Repeated sign-in
A reboot or replaced controller session legitimately invalidates a token. Returning Home alone should not. Try password login if biometrics are unavailable, confirm you selected the intended controller and check whether firmware is rebooting in the serial log.

### Blank or unexpected page
Use Back to the dashboard and open the target from its gear menu so controller context is present. Update the installed APK after native changes. If reproducible, retain app version, controller identity, steps and a screenshot rather than resetting everything first.

### BLE not found
Create/Apply/reboot a BLE IN endpoint on the serving controller first. Check whether it is already connected and no longer advertising. Scan/test run on the selected controller. Replacing a peer connection is different from deleting an endpoint that still references it.

Sources: ../prakiva_app/src/pages/ControllerLogin.tsx, src/core/prakiva_wifi.cpp, docs/ble-endpoints.md

## 59. Apply, references and activation
Fix the proposed model, not merely what happens to remain in RAM.

| Error family | Action |
| --- | --- |
| Missing/removed reference | Rebind the consumer in the current draft |
| Type mismatch | Match the field or add explicit conversion function |
| Reboot required | Reboot separately after acknowledged save |
| Configuration conflict | Reload/reconcile revision before Apply |
| Procedure busy | Finish or safely cancel; check cleanup state |
### Prepare rejected
Read the complete validation reason. A removed actuator policy, missing sensor dependency, incompatible return type or destination binding can be retained in the local draft. Correct those references; if intentionally discarding local work, use Reset Local Configuration and inspect the result.

### Saved but inactive
Check reboot_required and active versus saved revision. New components/endpoints/BLE connections need explicit restart. A function can be dormant if unused; bind a consumer. A details refresh is not a command to execute every function.

### Cannot delete
The declaration is still referenced by a sensor, policy, function, event, procedure or endpoint response. Rebind/remove consumers first. A removed endpoint’s old worker may remain allocated until reboot; deletion checks use the proposed declaration graph.

### Conflict or busy
CONFIGURATION_CONFLICT means reload/reconcile with the latest saved revision. PROCEDURE_BUSY/CHANNEL_BUSY means finish/cancel the owning action safely. If response delivery fails after Apply, reconnect and read saved/active state before retrying blindly.

Sources: src/core/prakiva_config.cpp, src/product/prakiva_product_runtime.cpp, ../prakiva_app/src/services/configuration-references.ts

## 60. Unexpected values or actions
Follow the chain: source quality, calculation, policy, delivery.

Valid source? → Correct function? → Correct event/policy? → Owned channel? → Delivery accepted?
### Zero or yellow sensor
Inspect raw/native quality, endpoint freshness and function error before changing the gauge. Confirm declared dependencies and units. A valid fallback zero may be your own script output. Built-in pH/distance in the example aquarium are simulated.

### Endpoint queued or stale
Check all required argument names, static mappings and the selected command argument. requests and request are different IDs. busy describes work; valid describes usable cache. Confirm peer reachability, secret, cooldown and return schema. Never require a business field the receiver does not return.

### LED did not change
Check normalized command, local pin, active-low setting and procedure ownership. For remote LED, inspect sender admission, receiver cache and its next policy image separately. After a peer restarts, safe-first/reassert applies to state-setting destinations; a one-shot action is not guaranteed replay.

### Repeated/missed event
Thresholds require sampled rearm. Boolean function events fire every valid-true cycle. IN calls coalesce per cycle. Schedules skip startup and missed minutes; check clock/offset/month-end/hour. Debugging is the quickest way to separate input errors from a policy decision.

Sources: docs/scripting.md, docs/events.md, docs/ble-endpoints.md, docs/debugger.md

## 61. Performance, memory and fault reports
Preserve enough evidence to reproduce the boundary that failed.

![Actual app view, synthetic data](assets/screens/diagnostics-system.png)
### A large loop maximum
Compare last, average, maximum and slow-stage details. A rare request can dominate maximum since boot. HTTP elapsed time includes waits, not only CPU. A source that fails often should not spam logs or block interrupts until the watchdog trips.

### Heap changed after BLE
Compare the same product with the same initialized services and links after reboot. Record free internal heap, lowest free and largest block plus PSRAM. Host PSRAM support does not eliminate radio/controller or task-stack overhead.

### Useful incident bundle
Record firmware/platform/product versions, product ID, controller cycle, active configuration, exact reproduction steps, recent serial reset/backtrace and diagnostic PDF. Include the smallest relevant Lua snippet and dependency declarations. Remove passwords, tokens and endpoint keys.

### Before starting again
Do not factory-reset just to erase an unexplained problem. Capture the boot reason and last failure first. Then test the smallest chain on a bench LED, with known-good networking and one clear source. Keep the architecture book alongside this guide for deeper ownership and lifecycle analysis.

Sources: docs/system-diagnostics.md, docs/performance-tuning.md, docs/memory.md

## 62. A commissioning walkthrough
A useful completion criterion is repeatable behavior, not merely a successful upload.

| Exercise | Expected observation |
| --- | --- |
| Unused function | DORMANT until a declared consumer roots it |
| Function-only edit | Live activation when topology is unchanged |
| New endpoint or GPIO component | Saved, then explicit reboot activation |
| Invalid or stale source | Visible quality / deliberate safe or hold behavior |
| Procedure wait | Other runtime service continues |
| Debug policy evaluation | Shadow result, no physical dispatch |
### Local path
Start from a valid clock and known product. Confirm a constant function displays through a custom sensor. Confirm one local LED uses an approved pin and responds to a manual command. Save/Apply/reboot behavior should be understood before adding remote dependencies.

### Automation path
Add a threshold pair and observe rearm, initial condition and invalid-input behavior. Run the two-blink procedure, cancel it safely, then verify policy refresh after release. Inspect one full source-to-output chain in the debugger.

### Connectivity path
For HTTP or BLE, test first valid sample, exact types, normal request spacing, expiry, disconnected peer and recovery. Confirm that the remote IN cache does not operate hardware until its consumer evaluates. Reboot both controllers and confirm the intended declarations restore.

### Keep the record
Export configuration and a dated diagnostic/definition report. Preserve the matching product/release source and signed package where applicable. The current milestone is development software; commissioning your actual drivers, circuits and failure behavior is part of making your own product.

Sources: products/START_HERE.md, products/BOARD_BUILDER.md, docs/debugger.md

## 63. Example index and further reading
Keep executable examples separate from explanatory fragments.

### Copyable Lua
The examples directory contains constant.lua, remote_environment.lua, water_volume.lua, endpoint_command.lua, boolean_command.lua, working_window.lua, combine_sensors.lua, blink.lua, wait_for_request.lua and notify.lua. Set the matching return types, dependencies, channel permissions and limits before running.

### IDs are part of setup
heater.output and the aquarium sensor component IDs are examples, not magical builtins. A bare board may use your own capability/component IDs. Changing a caption does not rename those IDs. All examples use canonical util and ctrl namespaces.

### Source guides
products/START_HERE.md covers product driver scaffolding; BOARD_BUILDER.md covers the two-controller hardware workshop; RELEASING.md covers keys/signing/rotation. Firmware docs/scripting.md, procedures.md, events.md, endpoints.md, ble-endpoints.md and debugger.md provide implementation references; current owning source resolves older prose.

### Companion documents
Use the executive presentation for platform adoption discussion and the architecture PDF for task, image, ownership, persistence and trust details. This handbook describes the 0.1.0 plus the 17 December development update; new firmware should refresh both screenshots and installed builtin references.

Revised 17 December 2026, Asia/Kolkata. Actual app screenshots use synthetic workshop data. No live controller was changed while preparing this handbook.
Sources: products/START_HERE.md, products/RELEASING.md, docs/architecture/README.md

## 64. Start with a guided workflow
Create ordinary platform objects with fewer setup decisions.

![Actual app view, synthetic data](assets/screens/quick-start.png)
### Choose a goal
Open Quick Start from the dashboard. Choose a supported common scenario such as a reading, derived value, event-controlled output or sequence. The helper uses the controller catalogue rather than assuming particular drivers or GPIOs.

### Inspect the result
Review generated names, dependencies, source/destination and policy. The wizard prepares local configuration; it does not bypass validation or operate physical outputs. Existing declarations are retained.

### Save and apply deliberately
Save Locally, Apply Configuration, then reboot separately when topology changes require it. Verify the actual reading/output before expanding the model.

### Use normal editors afterward
The generated objects remain editable through Controls and Resources. Quick Start is assistance, not a parallel automation language.

Sources: ../prakiva_app/docs/quick-start.md, ../prakiva_app/src/services/quick-start.ts

## 65. Read the physical big picture
Hardware is the fourth dashboard view, alongside Tiles, List and Graph.

![Actual app view, synthetic data](assets/screens/hardware.png)
### Read labels and pins
Sensor/actuator capsules use controller-saved display names. Their lines show declared GPIO, PWM, SDA and SCL numbers where published. The board shows the published hardware family and memory declarations; it does not infer a manufacturer module SKU.

### Keep physical and logical separate
IN endpoints appear above the schematic and OUT below, detached from GPIO. Components without physical resources remain in a foldable section. Select a capsule for full driver/channel/resource details.

### Use the right scale
Fit overview gives the whole schematic. Readable size expands it for phone scrolling. Pin placement is illustrative, not a board wiring diagram.

### Fast view switching
A memory-only schematic cache avoids repeated definition reads across view switches. Refresh explicitly reloads it; Apply/reconnect/session changes invalidate it. Pending phone drafts do not replace running hardware.

Sources: ../prakiva_app/docs/hardware-view.md, ../prakiva_app/src/services/hardware-schematic.ts

## 66. Connect a local broker
Optional integration; standalone automation remains local.

![Actual app view, synthetic data](assets/screens/mqtt.png)
### Compile the option
Set transports.mqtt to true in your product build.json. Both supplied full profiles enable it; HTTP-only omits MQTT and BLE. Rebuild and reconnect the app to refresh its advertised capabilities.

### Add the connection
Open Connectivity / MQTT brokers. Choose a stable connection ID, display name, DNS or IPv4 host and port. Use optional username/password and broker topic ACLs. Replace broker settings under the same ID to preserve endpoint references.

### Enable verified TLS when needed
Enable TLS, normally port 8883, and paste the trusted CA PEM. The controller verifies certificate/hostname and needs valid time. Plain TCP, normally 1883, does not encrypt data or credentials.

### Activate and inspect
Save Locally, Apply Configuration and reboot separately. Refresh MQTT status shows the active broker state. The first version supports two brokers and MQTT 3.1.1 / QoS 0; it does not provide a broker itself.

Sources: docs/mqtt-endpoints.md, ../prakiva_app/src/components/MqttConnectionsPanel.tsx

## 67. Receive typed JSON through IN
Subscriptions fill a cache; consumers do not perform network acquisition.

![Actual app view, synthetic data](assets/screens/mqtt-in.png)
```
Publish to workshop/environment:
{"temperature":24.5,"humidity":58.0}
```

### Declare the endpoint
In Resources / Endpoints select MQTT-JSON, direction IN, a saved broker and an exact topic such as workshop/environment. Wildcards are not supported. One IN endpoint owns a topic/broker; many objects can share its fields.

### Declare business fields
For a message with temperature and humidity, declare both as float. Publish exactly those JSON fields with matching scalar types. Bind sensors or functions to the resulting endpoint values through the existing resource selectors.

### Decide on retained data
Accept retained input is off by default. Retained data may predate the subscription; freshness is measured from receipt. Include business timestamp/status fields and process them if measurement age matters.

### Check status before use
Use status.endpoints.environment.received and valid in Lua. Flood control, debug freeze and OTA admission can drop a frame; QoS 0 is not an application acknowledgement. Choose cache freshness and safe behavior deliberately.

Sources: docs/mqtt-endpoints.md, ../prakiva_app/src/components/controller-dashboard/ResourceEditor.tsx

## 68. Publish commands through OUT
Command delivery and physical feedback are different things.

![Actual app view, synthetic data](assets/screens/mqtt-out.png)
```
-- Declare led_command under action permissions.
local accepted, reason = ctrl.invoke(
  "led_command", {value = 1.0})
```

### Define the topic and arguments
Choose MQTT-JSON, OUT, the broker and workshop/led. Declare value as float and select it as the actuator command argument. Bind an actuator channel to this OUT endpoint, or grant it as a procedure action.

### Publish, do not poll
OUT sends JSON and has no business return fields or automatic acquisition in this version. A procedure can call ctrl.invoke with its declared arguments; functions remain read-only. Use a separate IN topic for feedback.

### Make replay intentional
Retain published state is off by default. Use it for desired state only when a new subscriber should apply that state. Do not retain one-shot commands. QoS 0 publications have no offline replay.

### Verify the real result
A successful local publication is not proof that a broker delivered it or a relay moved. Use idempotent state commands, feedback and stale/failure policies. Reconnect and actual TLS/OTA coexistence require bench testing.

Sources: docs/mqtt-endpoints.md, src/transports/mqtt/prakiva_mqtt_provider.cpp

## 69. Build only the required capabilities
The catalogue is available in source; the selected image stays deliberate.

```
"transports": {"ble": true, "mqtt": true},
"drivers": {
  "platform": ["DigitalInputDriver", "BinaryActuatorDriver"],
  "product": []
}
```

### Select platform or product drivers
build.json uses drivers.platform and drivers.product. Reusable platform drivers live in the platform catalogue; custom product code lives in the selected product drivers folder. Library dependencies follow selected catalogue entries.

### Select optional transports
transports.ble and transports.mqtt are independent Boolean options. HTTP and RTC/time remain mandatory. MQTT uses the framework ESP-IDF client, while BLE includes the pinned NimBLE library only when selected.

### Repair invalid configurations
An excluded driver/transport or invalid boot declaration stops automation in Recovery Mode while owner HTTP remains available. Use the explicit repair/export path; reboot remains separate. Do not silently clear user configuration.

### Distinguish build selection from locking
This selects compiled capabilities, not a restricted production-only permissions profile. The proposed locked runtime build and general safe hot reload are still future work.

Sources: products/BUILD_AND_RECOVERY.md, src/transports/catalog.json

## 70. Write scripts with assistance
Completion and syntax colouring help you express the model accurately.

![Actual app view, synthetic data](assets/screens/scripting.png)
### Use declared names
The editor suggests controller-specific sensor, endpoint, function and channel references, plus available util/ctrl operations. Declare dependencies and permissions explicitly; completion does not invent them or acquire values.

### Read colours and hints
Lua syntax colouring distinguishes strings, comments and keywords. Source budgets and return declarations remain visible. Static checks catch common mistakes, but they cannot prove arbitrary Lua logic correct.

### Test the right boundary
A function reads the local process image and returns declared named fields. Isolated function inspection does not replace the prepared policy image. Procedures are cooperative action sequences with permissions and ownership, not functions with returns.

### Inspect actual results
Use the four-stage debugger to capture, prepare, evaluate and inspect. The guided inspector distinguishes declared inputs from recorded reads and can follow upstream dependencies without initiating acquisition on navigation.

Sources: ../prakiva_app/docs/scripting-assistance.md, ../prakiva_app/docs/debugger.md, ../prakiva_app/src/services/debug-inspection.ts
