# Quality of Life (`qol`)

Independent live toggles for common DJI Goggles 3 (fw `01.00.1600`) and Goggles N3 (fw `01.00.0900`) annoyances.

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
| `race_mode_exit` | Off | What the recording format does when you turn O4 race mode off. **Off**: it stays at 1080p/100fps, as DJI leaves it, and qol shows nothing. **Previous**: it goes back to the resolution, frame rate and FOV (Ultra Wide, Wide or Normal) you had when you turned race mode on (race mode itself allows only Wide or Normal). **4K60**: it goes to 4K 4:3 at 60fps with the Wide FOV, the one the camera records gyro data with. Either is set a few seconds after the goggles report race mode off, never while armed or recording; a resolution, frame rate or FOV chosen in between is kept. With either, DJI's toast shows the format and the FOV for 5 s each time the aircraft arms, and for 5 s as well that the format or the FOV was not changed when the camera has not taken it after two tries. |

## Safety & Limits

- **Goggles N3:** symbols and the notification layout were checked against firmware `01.00.0900`. Tested on the goggles: `hide_osd_sd`, and the FCC lookup on Auto. The other toggles are not tested there yet.
- **Critical safety warnings are never hidden:** Highest-severity notifications (`NOTE_LEVEL >= 3`), overheating/temperature, low/critical battery, compass/IMU/RC calibration, active calibration progress/results, Restricted/Altitude Zone enforcement (`Landing`, `Unable to take off`, `Move away`), failsafe, RTH, and motor/ESC alerts are explicitly allowlisted in `rules.h` and always shown.
- **Language note:** Notification caption matching currently targets English and German strings and defaults to off. `rules.h` already supports exact `(source, kind, code)` matching (`NOTE_SOURCE` at `+0x7c`); language-independent IDs can be added as they are captured with `log_debug=1` on hardware.
- **Opacity-only OSD suppression:** Hidden OSD views and diopter overlays only have their opacity set to `0` (`bgsupp.h`), never their visibility, so DJI's focus tree stays intact and turning a toggle off restores the exact stock opacity.
- **Coexistence:** Leaves `analog`'s connection/no-signal notifications (`(6, 16)` and `(8, 12)`) untouched and chains cleanly onto `core.display`'s `double_tap` GOT hook. Note that if both `qol` and `analog` suppress the same view or hold `stay_awake` simultaneously, turning one off while the other holds it may require a tick to re-apply.
- **FCC:** the setting is the only thing that decides; the marker files are never created, changed or removed. Not yet tried on the goggles by this change (the hooks are tested on the host against pretended DJI functions).
- **After race mode:** only your own race mode switch starts it (qol wraps `DeviceVTSettings_OnSetRacingMode`, which the stock menu calls); race mode that the goggles' radio reports at boot or after a reconnect is never acted on. The format is set the way the stock resolution menu sets it (`DeviceCameraVideoFormat_Post`), and the FOV, after the format, the way the stock FOV menu does (`DeviceCameraDigitalLens_OnSetStatus`), only when the resolution menu would allow it, at most twice each and not later than 60 s after race mode is turned off; when it is given up, the toast says so (also in flight, if you stayed armed all that time). A format is only set over race mode's own 1080p/100fps, an FOV only over the one the camera has with the new format. 4K60 needs an aircraft that records 4K 4:3 at 60fps with the Wide FOV: on another, the camera does not take it and the toast says so. Previous remembers one format and FOV for all aircraft: the one from the last aircraft whose race mode you turned on, so turning race mode off with another aircraft linked sets those. It is kept in memory only: after the goggles or their UI restart with race mode on, turning it off leaves 1080p/100fps.
- **Notes on arming and the warning:** they use DJI's own toast with a notification of qol's, as `analog` does, and only while DJI has nothing of its own to show there; a DJI notification coming in takes the toast back. The format is written as `4K 4:3 60fps`; the FOV's name is DJI's own, in the goggles' language.
- **Graceful fallback:** Each subsystem resolves its symbols independently; if a symbol is missing on another firmware, only that toggle stays inactive without affecting `dji_glasses`.

## Build and test

From a sibling `tinkerglass` checkout:

```sh
./tg dev pack --dir=../tinkerglass-mod-qol
# all tests: with this checkout in tinkerglass's mods-external/qol
pnpm exec tsx --test mods-external/qol/test/*.test.ts
cc -O1 -Wall -Wextra -Werror -std=gnu11 -o /tmp/qol_rules ../tinkerglass-mod-qol/test/rules_driver.c && /tmp/qol_rules
```
