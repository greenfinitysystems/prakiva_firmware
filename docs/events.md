# Sampled events

Events describe occurrences; they do not dispatch commands themselves. They may exist
without any policy using them. The configuration contains an `events` object keyed by
permanent identifiers (letters/digits/underscores, start with a letter/underscore,
maximum 64 bytes). Maximum 24 events; reserved JavaScript prototype names are rejected.
All declarations, runtime state and snapshot JSON use the existing PSRAM allocator.
No event task, occurrence queue or procedure-emission API is introduced.

Example declarations and policy (other configuration fields omitted):

```json
{
  "events": {
    "water_cold": {
      "kind": "threshold", "name": "Water cold",
      "source": {"kind": "sensor", "id": "water_temperature_sensor_driver", "field": "value"},
      "condition": "below", "threshold": 24.0, "rearm": 24.5,
      "fire_initial": true
    },
    "water_warm": {
      "kind": "threshold",
      "source": {"kind": "sensor", "id": "water_temperature_sensor_driver", "field": "value"},
      "condition": "above", "threshold": 26.0, "rearm": 25.5,
      "fire_initial": true
    },
    "feeding_requested": {"kind": "in_received", "endpoint_id": "feeding_request"},
    "every_third_cycle": {"kind": "cycles", "every": 3},
    "month_end": {"kind": "schedule", "conditions": [{"minute": 0, "hour": 12, "day_of_month": 31, "clamp_to_month_end": true}]},
    "ready": {"kind": "function", "source": {"kind": "function", "id": "check_ready", "field": "ok"}}
  },
  "app_configuration": {
    "controls": {
      "heater": {
        "channelPolicies": {"output": "event_control"},
        "inlineConfigurations": {
          "output": {
            "flip_event": "water_cold", "flip_value": 1.0,
            "flop_event": "water_warm", "flop_value": 0.0,
            "initial_value": 0.0
          }
        }
      }
    }
  }
}
```

Use actual discovery IDs. `feeding_request` must be a declared IN endpoint. Optional
display names are at most 80 UTF-8 bytes. The normal configuration record budget applies.

## Cycle and condition semantics

The acquisition owner publishes once per configured controller cycle (CC): native
readings and endpoint caches, dependency-ordered functions/derived sensors, then events.
The scheduler uses that completed image once. Every consumer sees the same read-only
flag for the whole cycle; API reads neither clear it nor evaluate an event again.
Changes between snapshots are deliberately discarded for threshold evaluation.

Threshold sources are `sensor`, `function` or `endpoint`. Sensor IDs are component IDs
and their field is `value`; function/endpoint fields must be declared `float` or `int`.
No implicit boolean conversion. Sources are validated against proposed declarations,
not resident objects awaiting reboot. Event-only function dependencies are execution roots.

* Above: fire while armed if value **> threshold**; rearm at **<= rearm**.
  Rearm must be <= threshold.
* Below: fire while armed if value **< threshold**; rearm at **>= rearm**.
  Rearm must be >= threshold.
* Equal thresholds disable the hysteresis band but still require a sampled rearm before
  another firing. Remember the armed condition, never the previous event flag.
* Invalid/stale/nonfinite input neither fires nor rearms; the event reports `valid:false`.
* `fire_initial` defaults true. False establishes a baseline if the first usable reading
  already satisfies the condition, requiring a rearm before firing.

Each IN-received event names exactly one endpoint, and an IN endpoint has at most one
received event. Accepted calls are detected using a private per-endpoint sequence copied
under the same cache lock. Repeated identical payloads still fire; multiple accepted calls
between CCs coalesce into one flag. Action-only endpoints also fire. Authentication,
validation, flood-control or retirement rejection does not generate an occurrence.
`data` carries the latest usable business payload when available, otherwise null/absent.
It is not a queue or an exactly-once physical-action guarantee.

Cycle events fire every N evaluations since that declaration starts.

Schedules contain 1-16 `conditions`, combined with OR. Within each row all supplied
fields must match: `minute` is required (0-59), `hour` optional (0-23),
`day_of_week` optional (Monday=1, Sunday=7), `day_of_month` optional (1-31).
Day of week and day of month are mutually exclusive within a row. Omitted means Any;
null, fractional numbers, booleans and unknown fields are rejected.
`clamp_to_month_end` is an optional Boolean, allowed only with day of month.
False/omitted skips months without that date. True uses min(selected day, days in
month), including Gregorian leap-year rules (2100 is not leap, 2000 is).
Day 31 with clamping therefore means each month's last day. With no hour, a monthly
row still matches each hour at its specified minute on the chosen date.

Schedules use the completed schedule-adjusted clock. They fire once on entering a
matching minute, even if multiple rows match. They do not fire on startup or clock
recovery; missed minutes are skipped, with no catch-up after forward clock jumps
or replay of already observed minutes after backwards adjustments. Controller cycles
longer than one minute can miss scheduled minutes. Existing `minute_of_day`/`weekdays`
declarations remain readable; the app converts them to equivalent condition rows on
load, without changing their meaning. New writes use condition rows.

Function-condition events use `kind:"function"` and a three-field source
`{kind:"function",id:"check_ready",field:"ok"}`. The selected return declaration must
be `bool`. Its function becomes an execution root even when no sensor uses it, and
its dependencies run before the event in the same completed image. Every CC whose
result is exactly true fires; false is a valid non-firing result. Missing/failed
results are invalid and do not fire. There is no implicit numeric conversion or
threshold-style rearm; users implement any additional conditions in Lua. These events
can exist without policy consumers and still evaluate their function.

Unchanged event declarations retain their RAM rearm/sequence/cycle state across ordinary
Apply. Changed declarations restart their state. Reboot restarts all event state; it is
not written to flash every CC.
When adding an IN event to an existing endpoint, the last completed endpoint snapshot
establishes its baseline; old cached calls are not replayed merely by adding the event.
State changes are staged in PSRAM and committed only when the event snapshot succeeds.
Allocation failure invalidates flags and preserves the prior state for the next cycle.

## Channel policies and destinations

`event_control` is supported on analog, binary and procedure-trigger channels. Flip is
required; flop is optional (`""` or absent). All three values are finite normalized
numbers in [0,1]. If both flags fire, **flop wins**, independent of declaration order.

State channels start with `initial_value`, then retain the latest requested value.
Binary zero is OFF and positive is ON; analog scaling remains in the dispatcher.
The desired value survives rejected dispatch and temporary procedure ownership, and
unchanged policy definitions preserve their latch across Apply. Existing endpoint
safe recovery/reassertion still applies. A missing/invalid event does not invent an edge.

Trigger channels send one request per occurrence, even when successive occurrences carry
the same positive value. Positive starts the bound procedure; zero requests its existing
safe cancellation. `initial_value` does not initiate a procedure. Busy/rejected requests
are skipped, without delayed replay. A procedure retains ownership through safe cleanup.

State-setting OUT endpoints remain maintained destinations: they are not automatically
reset after calling HTTP. Procedures remain execution destinations with running/busy
status. These two contracts must not be collapsed into a pretend virtual GPIO state.

Existing `threshold_rules` policies are retained with their failure/grace/safe behavior;
the app labels them Previous threshold rules and only offers that editor when already
selected. New threshold automation uses reusable event declarations and `event_control`.
No existing policy is silently deleted or rewritten.

Events are not continuously enforced safety interlocks. When a load needs continuous
protection, design an appropriate interlock; do not rely only on an edge at startup.

## Acquisition and asynchronous work

ResourceManager receives one periodic acquisition opportunity from the snapshot owner
per CC. OUT workers no longer schedule automatic polling independently. A nonzero
`poll_interval_seconds` enables periodic acquisition and can make it slower than CC;
it cannot cause more than one acquisition opportunity per CC. Busy and flood-control
constraints can skip/delay an attempt; missed opportunities do not accumulate.
Results become visible in a subsequent completed snapshot. Set endpoint freshness to
cover the effective acquisition interval and expected network delay.

Explicit OUT action invocations, IN admission/flood control, driver servicing, procedure
waits, safe cleanup, networking, Wi-Fi and RTC retain their independent service cadence.
Topology changes still require a separate reboot. No registry reload was added.

## App, API and verification

Settings > Resources > Events owns creation/edit/deletion. Controls selects flip/flop
events and command values. Tiles/List/Graph show declarations; details fetch status only
on opening/Refresh. Referenced events and their sources cannot be deleted through Apply.
Drafts are scoped by controller, included in reviewed Apply fingerprints, preserved by
configuration backup/readback and cleared by successful Apply or controller restore.

Authenticated `get_events` returns `data.events.<id>.{flag,valid,data}` and `data.image_id`.
This is the latest completed snapshot, not event history; on-demand refresh may miss an
earlier cycle's true flag. No mutation or emission operation exists in this version.
Event consumption in this version belongs to actuator policies and status inspection;
no new Lua event namespace or event-to-function dependency edges are introduced.

Windows checks, from the firmware directory:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_events.py
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_control_pipeline.py
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_endpoints.py
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1
```

From the app directory run `npm.cmd run validate` (includes `check:events`). Bench-test
threshold/rearm/startup, identical IN calls, schedule time/clock corrections, busy
procedure triggers, state recovery, reboot and long CCs before connecting real loads.
