# Quality of Life (`qol`)

Independent live toggles for common DJI Goggles 3 (fw `01.00.1600`) and Goggles N3 (fw `01.00.0900` and `01.00.1500`) annoyances, and a screen to set
the goggles' clock.

## Features

All toggles are live under **More → tinkerglass → Mods → Quality of Life** (Goggles N3: **tinkerglass** in the main menu) (or `tg config qol <key>=0|1`):

| Setting | Default | What it does |
|---|---|---|
| `hide_cal_error` | off | Suppresses persistent camera, vision sensor, and gimbal calibration notices (common after swapping O4 cameras or repairs). Never hides compass, IMU, or RC calibration notices or active calibration progress/results. English/German captions. |
| `hide_geo_warnings` | off | Suppresses advisory caution/warning-zone and FlySafe banners. Never hides Restricted Zone, Altitude Zone, landing, or unable-to-take-off alerts. English/German captions. |
| `hide_sd_warnings` | off | Suppresses No SD Card, slow card, and storage-full banners (handy when recording only on the O4 Air Unit or bench-testing). English/German captions. |
| `hide_low_power` | off | Suppresses the O4 Air Unit pre-arming Low-Power Mode banner. English/German captions. |
| `hide_diopter_popup` | off | Suppresses phantom diopter/IPD adjustment popups that flash when dials are locked. |
| `block_tap_armed` | on | Blocks double-tap Real View while an O4 aircraft is armed (plus 5 s after disarm), while keeping double-tap working on the ground and always allowing you to close Real View. |
| `stay_awake` | off | Prevents DJI's screensaver and auto-sleep while idle (remember to power off the goggles after flying). |
| `reverse_up_down` | off | Swaps up and down on the goggles' joystick, in every menu. |
| `reverse_left_right` | off | Swaps left and right on the goggles' joystick, in every menu. |
| `hide_osd_goggles_bat` | off | Hides DJI's stock goggles battery indicator. |
| `hide_osd_sd` | off | Hides DJI's stock goggles and air-unit SD card icons without affecting REC indicators. |
| `hide_osd_rec` | off | Hides DJI's stock REC, capture, and pano indicators (`DuOSDRecStateGroupWithTime`, `DuOSDCaptureIndicator`, `DuOSDPanoIndicator`, `DuOSDScreenRecordIcon`) without hiding the SD card icons. |
| `hide_osd_link` | off | Hides DJI's stock signal strength, link, and bitrate indicators while leaving `DuOSDLowSignalBottomBorder` and low-signal arrows visible. |
| `hide_osd_aircraft` | off | Hides DJI's stock aircraft battery, flight mode icon (`MxBindableIndexedImage`), HSI (`DuHSIIndicatorView`), telemetry, and obstacle layer so Betaflight Canvas Mode OSD stays clean. |
| `hide_osd_guides` | off | Hides DJI's stock safety frame (`DuSafetyFrameSafetyFrameView`) and auxiliary grid lines (`DuOSDAuxiliaryLineView`) while leaving the low-signal arrows untouched. |
| `log_debug` | off | Logs each unique DJI notification (`src`, `kind`, `code`, `level`, caption) and OSD/dialog class name once to the tinkerglass log for troubleshooting or adding language-independent IDs. |
| `fcc` | Auto | FCC mode **Auto / Off / On**, without touching a file of DJI's. Each time the drone links, the stock UI looks for the marker file `ham_cfg_support` on the card and in `/factory_data` and sends the answer to the radio and the drone; this answers both lookups (On: both are there; Off: neither; Auto: the real answer) and, while Off, turns the "FCC on" that the stock UI still remembers into "off" in its message (a 0 is never made a 1). Auto follows the marker files live: removing one turns FCC off at the next link. Applies when the drone reconnects. **FCC transmit power exceeds CE limits: use it only where your local radio rules allow it.** |
| `rfkill_2g4_gfsk` | off | **Silence DJI remote radio**, for pilots who fly without a DJI remote controller. **DJI remotes stop working while it is on.** The goggles' 2.4 GHz radio for them transmits even when no remote is paired, and slows the goggles' own 2.4 GHz Wi-Fi. This puts it to sleep, as DJI does when the goggles are switched off. It starts a minute after power-on and never while a remote or an O4 aircraft is linked, or while it cannot tell. The radio is back when the setting goes off or tinkerglass stops. While the Analog mod has the radio, it is left to Analog. Goggles 3 only. **Switch it off before a DJI firmware update.** |

### Set clock

**Quality of Life → Set clock** shows the goggles' time and sets it: LEFT and RIGHT pick the hour, minute, second, day, month, year or time zone,
UP and DOWN change it, OK sets the clock, BACK leaves. The fields keep running while you edit them. The time zone is a plain offset
(`UTC+1`) in whole hours, as DJI's clock service keeps it; it has no daylight saving time, so in summer pick the offset of your summer time.
Unless you change the zone, the goggles keep theirs.

## Safety & Limits

- **Goggles N3:** symbols and the notification layout were checked against firmware `01.00.0900` and `01.00.1500`. Tested on the goggles with `01.00.1500`: `hide_osd_goggles_bat`, `hide_osd_sd`, `hide_osd_link` and `hide_osd_aircraft`. The other toggles are not tested there yet.
- **Clock:** set with tinkerglass's `tg_clock_set` (SDK 1.10, core.hub 1.1), which sends DJI's own message and reads the clock back. Tested on the Goggles N3 (fw `01.00.0900`): time set ahead and behind, the zone changed and kept, also after a restart, and the dates of recordings follow the clock. With fw `01.00.1500`: time set ahead and back from the screen, the zone kept. On a Goggles 3 (fw `01.00.1600`, by a tester of pull request #5): time and zone set, the zone kept when only the minute changed, the dates of two recordings right, and both still right after a restart; a night switched off is not reported yet. Don't set the clock while recording or flying: the time jumps, and nobody has tried it. The Goggles 3 keep a newly set time over a power-off only if DJI's 2.4 GHz service ran after the set. With Silence DJI remote radio on, the radio is woken for about 10 s for that (after a change of 2 s or more); while the Analog mod has the radio it is not, and that time is lost if the goggles are switched off before Analog gives the radio back.
- **Critical safety warnings are never hidden:** Highest-severity notifications (`NOTE_LEVEL >= 3`), overheating/temperature, low/critical battery, compass/IMU/RC calibration, active calibration progress/results, Restricted/Altitude Zone enforcement (`Landing`, `Unable to take off`, `Move away`), failsafe, RTH, and motor/ESC alerts are explicitly allowlisted in `rules.h` and always shown.
- **Language note:** Notification caption matching currently targets English and German strings and defaults to off. `rules.h` already supports exact `(source, kind, code)` matching (`NOTE_SOURCE` at `+0x7c`); language-independent IDs can be added as they are captured with `log_debug=1` on hardware.
- **Opacity-only OSD suppression:** Hidden OSD views and diopter overlays only have their opacity set to `0` (`bgsupp.h`), never their visibility, so DJI's focus tree stays intact and turning a toggle off restores the exact stock opacity.
- **Coexistence:** Leaves `analog`'s connection/no-signal notifications (`(6, 16)` and `(8, 12)`) untouched and chains cleanly onto `core.display`'s `double_tap` GOT hook. Note that if both `qol` and `analog` suppress the same view or hold `stay_awake` simultaneously, turning one off while the other holds it may require a tick to re-apply.
- **FCC:** the setting is the only thing that decides; the marker files are never created, changed or removed. Not yet tried on the goggles by this change (the hooks are tested on the host against pretended DJI functions).
- **Silence DJI remote radio:** a small program (`qol_rfkill`) stops DJI's `dji_gfsk_agent` and sends the module the sleep command the Analog mod uses; nothing of DJI's is written to. The module keeps the goggles' time while they are off, which is why it sleeps instead of being held in reset. A module that does not confirm the sleep stays on and is never held in reset: that would lose the time (seen once under Analog: the goggles started 4 days behind). DJI's service saves a newly set time to the module through the agent, so after a clock change of 2 s or more the module is on again for about 10 s, and a setting just switched on waits 10 s. Measured on a Goggles 3 (01.00.1600), four clock sets: the module was back within 1 s, for about 10 s, and the last time set was there after a reboot. Analog started 1 s after the module fell asleep, twice: no reset, the clock right after a reboot. Whether a remote is linked is read from the agent's log reports, **not tried with a real remote**. What the program did is in `run/qol/rfkill.log`.
- **Graceful fallback:** Each subsystem resolves its symbols independently; if a symbol is missing on another firmware, only that toggle stays inactive without affecting `dji_glasses`.

## Build and test

From a sibling `tinkerglass` checkout:

```sh
./tg dev pack --dir=../tinkerglass-mod-qol
# all tests: with this checkout in tinkerglass's mods-external/qol
pnpm exec tsx --test mods-external/qol/test/*.test.ts
cc -O1 -Wall -Wextra -Werror -std=gnu11 -o /tmp/qol_rules ../tinkerglass-mod-qol/test/rules_driver.c && /tmp/qol_rules
```
