# Log events

Generated from `tools/meshlog/events.tsv`. Do not edit. Write it again with
`python3 -m tools.meshlog doc --write`.

How a line is built and how to read it: [log-format.md](log-format.md).

216 events, 18 of them only in bench firmware (a measurement build).

- Level: `E` error, `W` warning, `I` event, `D` debug.
- Core: `yes` if the promise of stability covers the event
  ([log-format.md](log-format.md), section 7).
- Switch: the console command that must be on before the node writes the line.
- Values: name and type. A line carries only the values that apply, so any of them can
  be missing.
- Types: `int` whole number, `float` number with or without a decimal point, `word` text
  without blanks, `text` free text, `hex` hexadecimal digits (keep it as a string),
  `list` words separated by commas.
- A name ending in `_ms` is in milliseconds, one ending in `_s` in seconds.
- No event repeats the time of the line: the milliseconds since the start are the uptime
  in its head.
- The example lines are invented. Their running numbers have no meaning.

## Phone app connection (`app`)

### `app.auth_fail`

The phone app was refused because the PIN check failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `ip` word, `wait_s` int, `n` int

```text
~1 3812.407 1 W app.auth_fail why=locked ip=192.0.2.10 wait_s=3 n=3
```

### `app.drop`

Data held for the phone app was thrown away.

- Level: W
- Core: no
- Switch: none, always written
- Values: `len` int, `why` word

```text
~1 3812.407 2 W app.drop len=64 why=rx_held
```

### `app.fail`

The network or memory part of the app connection failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `err` int, `text` text

```text
~1 3812.407 3 W app.fail why=keepalive err=3
```

### `app.set`

A setting was received from the phone app.

- Level: D
- Core: no
- Switch: `--bledebug on`
- Values: `key` word, `value` word, `alt` float

```text
~1 3812.407 4 D app.set key=altitude alt=3
```

### `app.state`

The app connection over LAN or Bluetooth changed its state.

- Level: I
- Core: no
- Switch: `--applinkdebug on`
- Values: `event` word, `ip` word, `code` int, `port` int, `to` word, `why` word, `lan` word, `if` word, `by` word

```text
~1 3812.407 5 I app.state ip=192.0.2.10 code=3 to=down if=lan
```

## Automatic firmware update (`au`)

### `au.apply`

The automatic update decided whether to apply a new firmware.

- Level: I
- Core: no
- Switch: none, always written
- Values: `res` word, `why` word, `ver` word

```text
~1 3812.407 6 I au.apply res=refuse why=low_batt
```

### `au.fail`

A step of the automatic firmware update failed or was refused.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word, `src` word, `mode` word, `what` word, `have` int, `min_ver` int, `ifree` int, `iblk` int, `pblk` int, `psram` int, `twobuf` int, `cause` word, `own` word, `total` int, `ilen` int, `dict` int, `mem` int, `at_bytes` int, `live` int, `n` int, `err` int, `text` text

```text
~1 3812.407 7 E au.fail why=lowheap what=refuse ifree=3 iblk=3 pblk=3 psram=3
```

### `au.guard`

The guard that keeps Bluetooth off during an update switched.

- Level: I
- Core: no
- Switch: none, always written
- Values: `to` word, `why` word, `step` word, `n` int, `phone` int

```text
~1 3812.407 8 I au.guard to=on why=due phone=3
```

### `au.heap`

Memory numbers of the automatic firmware update: per step, the heap map and the probe of the update guard.

- Level: D
- Core: no
- Switch: none, always written
- Values: `cycle` int, `heap` int, `blk` int, `resume` int, `ablk` int, `abytes` int, `tasks` int, `tmr` int, `ifree` int, `imin` int, `step` word, `pool` word, `res` word, `free` int, `min` int, `stack_hwm` int, `iblk` int, `lowest` int, `fblk` int, `buf32` int, `took_us` int, `ifree_before` int, `iblk_before` int, `afail` int, `afsz` int, `afcaps` hex, `afmax` int, `affn` word

```text
~1 3812.407 9 D au.heap ifree=3 step=ble iblk=3 ifree_before=3 iblk_before=3
```

### `au.state`

Progress of the automatic firmware update.

- Level: I
- Core: no
- Switch: none, always written
- Values: `step` word, `heap` int, `blk` int, `phone` int, `why` word, `ok` int, `ver` word, `took_ms` int, `what` word, `n` int, `len` int, `zlen` int, `vfy` word, `bytes` int, `newer` int, `ifree_before` int, `ifree` int, `iblk` int, `buf32` int, `live` int, `lent` int, `hit` int, `miss` int, `console` int, `kiss` int, `tft` int, `max_blk_ms` int, `max_gap_ms` int, `idle0max_ms` int, `have` int, `min_ver` int

```text
~1 3812.407 10 I au.state step=erase ok=1 took_ms=120 max_blk_ms=3 max_gap_ms=3 idle0max_ms=3
```

### `au.web`

The web interface asked for an update step.

- Level: I
- Core: no
- Switch: none, always written
- Values: `ble` word, `chain` int

```text
~1 3812.407 11 I au.web chain=3
```

## Sound (`audio`)

### `audio.done`

Playing a sound file has finished.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `file` word

```text
~1 3812.407 12 D audio.done file=beep.wav
```

### `audio.fail`

Sound output failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `err` int, `file` word, `what` word, `req` int

```text
~1 3812.407 13 W audio.fail why=not_found file=beep.wav
```

### `audio.play`

The node starts to play a sound or a Morse character.

- Level: I
- Core: no
- Switch: none, always written
- Values: `kind` word, `file` word, `vol` int, `char` word

```text
~1 3812.407 14 I audio.play kind=file file=beep.wav vol=3
```

## Battery and power chip (`batt`)

### `batt.fail`

The battery gauge chip reported an error.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `line` int, `cfg` int, `sec` int, `devnum` hex

```text
~1 3812.407 15 E batt.fail why=mode what=cfg_enter line=3 cfg=3 sec=3
```

### `batt.pmu`

Status of the power management chip.

- Level: I
- Core: no
- Switch: none, always written
- Values: `chip` word, `board` word, `model` int, `chip_id` int, `res` word, `text` text

```text
~1 3812.407 16 I batt.pmu chip=axp2101 res=not_found
```

### `batt.probe`

The node tested how the battery voltage divider is switched.

- Level: I
- Core: no
- Switch: none, always written
- Values: `high` int, `low` int, `res` word

```text
~1 3812.407 17 I batt.probe high=3 low=3 res=none
```

### `batt.state`

Battery voltage and charge, or a low battery decision.

- Level: D
- Core: yes
- Switch: `--setcont on`
- Values: `raw_v` float, `v` float, `max_v` float, `min_v` float, `factor` float, `filt_v` float, `pct` float, `spread_mv` float, `gauge` word, `why` word, `action` word, `wake_min` int, `sec` int, `line` int, `pmu_pct` int, `text` text

```text
~1 3812.407 18 D batt.state v=4.5 min_v=4.5 why=low_batt action=sleep wake_min=3
```

## Bluetooth (`ble`)

### `ble.adv`

Bluetooth advertising was started again.

- Level: D
- Core: no
- Switch: `--bledebug on`
- Values: `ok` int

```text
~1 3812.407 19 D ble.adv ok=3
```

### `ble.drop`

Data between phone and node over Bluetooth was lost.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `n` int, `len` int, `msg_len` int, `lost` int, `what` word, `text` text

```text
~1 3812.407 20 W ble.drop why=too_long len=64 text="example text"
```

### `ble.fail`

Bluetooth failed to start or to send.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `len` int, `mtu` int, `try` int

```text
~1 3812.407 21 E ble.fail why=tx_retry len=64 try=3
```

### `ble.link`

Parameters of the Bluetooth connection to the phone.

- Level: D
- Core: no
- Switch: `--bledebug on`
- Values: `to` word, `addr` word, `itvl` float, `latency` int, `tmo` int, `mtu` int, `wifi` int, `msys` int

```text
~1 3812.407 22 D ble.link to=up addr=02:00:00:00:00:01 itvl=4.5 latency=3 tmo=3 wifi=3
```

### `ble.passkey`

The phone asked for the Bluetooth pairing code.

- Level: I
- Core: no
- Switch: none, always written
- Values: none

```text
~1 3812.407 23 I ble.passkey
```

### `ble.stat`

Counters of the Bluetooth buffers.

- Level: D
- Core: no
- Switch: `--bledebug on`
- Values: `ring` word, `type` word, `len` int, `unread` int, `lost` int, `hoststack_free` int, `what` word, `text` text

```text
~1 3812.407 24 D ble.stat ring=to_phone type=! len=64 unread=3 lost=3
```

### `ble.state`

The Bluetooth state of the node changed.

- Level: I
- Core: no
- Switch: none, always written
- Values: `to` word, `why` word, `addr` word, `name` word, `enc` word, `dur_ms` int, `enabled` int, `stack` word, `adv` word, `wifi` int, `msys` int, `hci` hex, `what` word, `text` text

```text
~1 3812.407 25 I ble.state to=disconnected dur_ms=3 wifi=3 msys=3 hci=1A2B text="example text"
```

### `ble.tx`

Data was sent to the phone over Bluetooth.

- Level: D
- Core: no
- Switch: `--bledebug on`
- Values: `len` int, `rc` int, `msys` int, `unread` int, `what` word, `text` text

```text
~1 3812.407 26 D ble.tx what=write
```

## Time (`clock`)

### `clock.cet`

Handling of a time beacon heard on the air or sent by the node.

- Level: I
- Core: no
- Switch: none, always written
- Values: `res` word, `why` word, `src` word, `age_s` int, `trusted` int, `hops` int, `path_n` int, `where` word, `by` word, `held_s` int, `delta_s` int, `back_s` int, `quorum` int, `wait_ms` int, `prio` int, `old_age_s` int, `airtime_ms` int, `rank` int, `since_s` int, `what` word

```text
~1 3812.407 27 I clock.cet src=DK5EN-91 age_s=3 trusted=3 hops=3 path_n=3 what=rx
```

### `clock.fail`

The node could not get or keep the time.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `ip` word, `fails` int, `what` word

```text
~1 3812.407 28 W clock.fail why=timeout ip=192.0.2.10 fails=3 what=ntp
```

### `clock.ntp`

Time request to a network time server.

- Level: I
- Core: no
- Switch: `--setinfo on` (`--loradebug on` sets it too)
- Values: `res` word, `utc` word, `epoch` int, `rtt_ms` int

```text
~1 3812.407 29 I clock.ntp res=ok epoch=3 rtt_ms=3
```

### `clock.set`

The node clock was set.

- Level: D
- Core: no
- Switch: none, always written
- Values: `src` word, `res` word, `utc` word, `local` word, `saved` int, `mh_time` int, `msg_time` int

```text
~1 3812.407 30 D clock.set src=saved saved=3 mh_time=3
```

### `clock.skip`

A time value was ignored.

- Level: W
- Core: no
- Switch: none, always written
- Values: `src` word, `why` word, `text` text

```text
~1 3812.407 31 W clock.skip src=softser text="example text"
```

## Display (`disp`)

### `disp.backlight`

The display backlight was switched.

- Level: I
- Core: no
- Switch: none, always written
- Values: `to` word, `why` word, `level` int, `auto` int, `mode` word, `elev` word, `day` int, `night` int

```text
~1 3812.407 32 I disp.backlight level=3 auto=3 day=3 night=3
```

### `disp.fail`

The display failed to start.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word

```text
~1 3812.407 33 E disp.fail why=no_psram what=drawbuf
```

### `disp.frame`

Timing of one display redraw.

- Level: D
- Core: no
- Switch: `--oledlog on`
- Values: `us` int, `n` int, `page` int, `last` int, `lines` int, `crc` hex, `skipped` int, `skip` word

```text
~1 3812.407 34 D disp.frame n=3 page=3 crc=1A2B skip=1
```

### `disp.init`

The display was detected and started.

- Level: I
- Core: no
- Switch: none, always written
- Values: `panel` word, `sda` int, `scl` int, `clock` int, `busy` int, `idle` word, `id` hex, `what` word, `buf` word, `acked` int, `res` word, `bytes` int, `free` int, `blk` int

```text
~1 3812.407 35 I disp.init panel=ssd1306
```

### `disp.rotate`

The stored display rotation is not 0, 90, 180 or 270 and was ignored.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `offset` int

```text
~1 3812.407 36 W disp.rotate offset=3
```

### `disp.state`

The display state changed.

- Level: I
- Core: no
- Switch: none, always written
- Values: `to` word, `why` word, `was_sleeping` int, `idle_ms` int

```text
~1 3812.407 37 I disp.state to=on was_sleeping=3
```

## Ethernet (`eth`)

### `eth.debug`

More detail about a change that eth.state reports.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `ip` word

```text
~1 3812.407 38 I eth.debug what=got_ip ip=192.0.2.10
```

### `eth.fail`

The Ethernet connection failed.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `mode` word

```text
~1 3812.407 39 E eth.fail why=config
```

### `eth.reset`

The Ethernet chip was restarted or reconfigured.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `rc` int, `took_ms` int, `ip` word, `mode` word, `stalled` int, `gap` int, `n` int, `link` word, `has_ip` int

```text
~1 3812.407 40 W eth.reset mode=reapply_begin stalled=3 gap=3 has_ip=3
```

### `eth.stat`

Periodic Ethernet counters.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `link_age_s` int, `ip` word, `dest` word, `hb_age_s` int, `got_ip_n` int, `downs` int, `renews` int, `hw` int, `busy` int, `last_got_ip_ms` int, `stall_ms` int, `has_ip` int, `state` word, `phy_up` int, `renew_fail` int, `resets` int, `rx_n` int, `rx_max_ms` int, `txfail` int, `tx_max_ms` int

```text
~1 3812.407 41 I eth.stat link_age_s=3 ip=192.0.2.10 hb_age_s=3 got_ip_n=3 downs=3 phy_up=3
```

### `eth.state`

The Ethernet link or address changed.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `link` word, `mode` word, `ip` word, `gw` word, `dns` word, `mask` word, `what` word, `rc` int, `linkst` int, `line` int, `has_ip` int

```text
~1 3812.407 42 I eth.state ip=192.0.2.10 what=clear rc=3 linkst=3 line=3
```

## External UDP interface and APRS upload (`ext`)

### `ext.aprsis`

Result of an upload to the APRS internet system.

- Level: W
- Core: no
- Switch: none, always written
- Values: `res` word, `why` word

```text
~1 3812.407 43 W ext.aprsis res=warn
```

### `ext.drop`

A frame for the external UDP interface was thrown away.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `msg` hex, `status` hex, `total` int, `len` int, `src` word, `dst` word, `max` int, `what` word

```text
~1 3812.407 44 W ext.drop why=full msg=E9F11102 status=1A2B total=3
```

### `ext.fail`

The external UDP interface failed or rejected input.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `host` word, `err` int, `port` int, `target` word, `len` int, `dst_len` int, `got` int, `what` word, `text` text

```text
~1 3812.407 45 W ext.fail why=bad_target what=refused text="example text"
```

### `ext.rx`

A request arrived on the external UDP interface.

- Level: I
- Core: no
- Switch: none, always written
- Values: `len` int, `stack_hwm` int, `text` text

```text
~1 3812.407 46 I ext.rx len=64 stack_hwm=3
```

### `ext.state`

The state of the external UDP interface changed.

- Level: I
- Core: no
- Switch: none, always written
- Values: `to` word, `why` word, `host` word, `ip` word, `peer` word, `port` int, `what` word

```text
~1 3812.407 47 I ext.state to=up ip=192.0.2.10 port=1234
```

### `ext.tele`

Telemetry values were received from an external program.

- Level: D
- Core: no
- Switch: none, always written
- Values: `temp` float, `hum` float, `press` float, `temp2` float, `qnh` float, `gasres` float, `co2` float, `wind` float, `gust` float, `wdir` float, `rain1h` float, `rain24h` float, `beacon` word, `text` text

```text
~1 3812.407 48 D ext.tele beacon=deferred
```

### `ext.tx`

A frame was sent on the external UDP interface.

- Level: I
- Core: no
- Switch: none, always written
- Values: `kind` word, `len` int, `stack_hwm` int, `text` text

```text
~1 3812.407 49 I ext.tx kind=tele len=64 text="example text"
```

## Settings memory (`flash`)

### `flash.clear`

Stored settings were cleared or reset.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `size` int, `expect` int, `ok` int, `legacy` int, `rmnodes` int, `defaults` int, `n` int, `old_layout` int, `layout` int, `step` word, `keyed` int

```text
~1 3812.407 50 W flash.clear why=fallback legacy=3 rmnodes=3 defaults=3 keyed=3
```

### `flash.fail`

Reading or writing the settings memory failed.

- Level: E
- Core: no
- Switch: none, always written
- Values: `what` word, `why` word, `wanted` int, `written` int, `cap` int, `bytes` int, `read_ok` int, `fields` int, `unknown` int, `bad` int, `call_empty` int, `n` int

```text
~1 3812.407 51 E flash.fail what=settings why=sanity read_ok=3 fields=3 unknown=3 bad=3
```

### `flash.fix`

A stored setting was invalid and was corrected.

- Level: W
- Core: no
- Switch: none, always written
- Values: `field` word, `name` word, `old` word, `new` word, `why` word, `strings` int, `gpio` int, `n` int

```text
~1 3812.407 52 W flash.fix why=string
```

### `flash.fs`

Listing of the file system.

- Level: W
- Core: no
- Switch: none, always written
- Values: `op` word, `file` word, `size` int, `files` int, `dirs` int, `bytes` int, `why` word, `blocks` int, `used` int, `max` int, `skipped` int

```text
~1 3812.407 53 W flash.fs why=root_read
```

### `flash.load`

Which settings store was loaded at start.

- Level: I
- Core: no
- Switch: none, always written
- Values: `fields` int, `unknown` int, `bad` int, `lines` int, `store` word

```text
~1 3812.407 54 I flash.load fields=3 unknown=3 bad=3 lines=3 store=keyed
```

### `flash.save`

A problem while saving the settings that is no failed save: why=rename, the first attempt failed; else saved all the same.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `bytes` int

```text
~1 3812.407 55 W flash.save why=rename_false bytes=3
```

## GPS receiver (`gps`)

### `gps.debug`

More detail about a position that gps.fix reports: filter values, altitude, receiver counters.

- Level: D
- Core: no
- Switch: `--gpsdebug on`
- Values: `raw_lat` float, `raw_lon` float, `kf_lat` float, `kf_lon` float, `lat` float, `lon` float, `alt` float, `hdop` float, `sig_m` float, `rej` int, `spd_ms` float, `heading` float, `mode` word, `n_moving` int, `p` float, `kf_m` float, `baro_m` float, `what` word, `text` text

```text
~1 3812.407 56 D gps.debug alt=4.5 kf_m=4.5 baro_m=4.5 what=alt_fused
```

### `gps.detect`

A GPS receiver was detected or configured.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `why` word, `baud` int, `rx_pin` int, `tx_pin` int, `chars` int, `took_ms` int, `text` text

```text
~1 3812.407 57 I gps.detect what=nmea why=found baud=3
```

### `gps.fail`

The GPS receiver does not answer or is unknown.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `n` int, `took_ms` int, `text` text

```text
~1 3812.407 58 E gps.fail why=no_nmea n=3
```

### `gps.fix`

Position and time from the GPS receiver.

- Level: D
- Core: yes
- Switch: `--gpsdebug on`
- Values: `fix` word, `sats` int, `hdop` float, `lat` float, `lon` float, `alt` float, `speed` float, `utc` word, `date` word, `pos` word, `vsat` word, `spd` word, `what` word

```text
~1 3812.407 59 D gps.fix what=time
```

### `gps.power`

The power supply of the GPS receiver was switched.

- Level: I
- Core: no
- Switch: none, always written
- Values: `rail` word, `on` int, `to` word, `how` word

```text
~1 3812.407 60 I gps.power rail=aldo3 on=3
```

### `gps.reject`

A GPS position was rejected, or with why=date only its date and time (once per boot, always written).

- Level: W
- Core: no
- Switch: `--gpsdebug on`
- Values: `why` word, `lat` float, `lon` float, `date` word, `n` int, `pos` word

```text
~1 3812.407 61 W gps.reject why=range lat=48.0 lon=11.0 n=3
```

### `gps.state`

Whether the GPS receiver has a fix.

- Level: D
- Core: no
- Switch: `--gpsdebug on`
- Values: `what` word

```text
~1 3812.407 62 D gps.state what=invalid
```

## Gateway (`gw`)

### `gw.conf`

The gateway server set the callsign of the node.

- Level: I
- Core: no
- Switch: none, always written
- Values: `call` word, `short` word

```text
~1 3812.407 63 I gw.conf call=DK5EN-90
```

### `gw.debug`

More detail about a frame that gw.pkt reports.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `dir` word, `path` list, `len` int, `type` word, `text` text

```text
~1 3812.407 64 D gw.debug dir=down len=64 type=!
```

### `gw.fail`

Traffic with the gateway server failed or was rejected.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `ip` word, `size` int, `call` word, `host` word, `len` int

```text
~1 3812.407 65 W gw.fail why=source ip=192.0.2.10 host=example.org
```

### `gw.hold`

The gateway holds a message back.

- Level: I
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `res` word, `cap` int, `held` int, `dur_s` int, `drop_full` int, `drop_age` int, `n` int, `replayed` int, `total` int, `text` text

```text
~1 3812.407 66 I gw.hold what=replay res=done held=3 drop_full=3 drop_age=3 replayed=3
```

### `gw.keep`

The keep alive message to the gateway server was sent.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `ok` int, `text` text

```text
~1 3812.407 67 D gw.keep ok=3
```

### `gw.pkt`

The gateway's own note about a frame passing between radio and server; the frame itself is rx.pkt or tx.pkt with via=udp.

- Level: I
- Core: yes
- Switch: `--setinfo on` (`--loradebug on` sets it too)
- Values: `dir` word, `msg` hex, `type` word, `hop` hex, `why` word, `src` word, `text` text

```text
~1 3812.407 68 I gw.pkt dir=down msg=E9F11102 type=! hop=1A2B src=DK5EN-91
```

### `gw.rx`

A packet arrived from the gateway server.

- Level: I
- Core: no
- Switch: `--debug on`
- Values: `kind` word, `len` int

```text
~1 3812.407 69 I gw.rx kind=OTHER len=64
```

### `gw.server`

Which gateway server the node uses.

- Level: I
- Core: no
- Switch: none, always written
- Values: `server` word, `ip` word, `host` word, `net` word, `what` word, `why` word, `ntp` word, `text` text

```text
~1 3812.407 70 I gw.server server=example host=example.org what=dest
```

### `gw.state`

The gateway state of the node changed; way=phone is the gateway over the phone.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `role` word, `port` int, `res` word, `to` word, `way` word, `op` word, `session` int, `host` word, `code` int, `reason` int, `ip` word

```text
~1 3812.407 71 I gw.state port=1234 to=up
```

## HEY beacon (`hey`)

### `hey.shot`

A HEY beacon outside the normal schedule was held back or sent.

- Level: I
- Core: no
- Switch: none, always written
- Values: `state` word, `since_ms` int, `min_ms` int, `suppressed` int

```text
~1 3812.407 72 I hey.shot state=suppressed since_ms=3 min_ms=3
```

### `hey.trickle`

Decision of the scheduler for HEY beacons.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `neighbors` int, `old_neighbors` int, `consistent` int, `k` int, `interval_ms` int, `action` word

```text
~1 3812.407 73 D hey.trickle neighbors=3 consistent=3 k=3 interval_ms=3 action=suppress
```

## Frame capture (`instr`)

### `instr.frame`

Raw bytes of a radio frame, or how much of the capture was lost (why=dropped).

- Level: I
- Core: no
- Switch: `--loradebug on` (received), `--txcapture on` (sent); not in the E22_XML-DevKitC build
- Values: `dir` word, `len` int, `rssi` float, `snr` float, `dropped` int, `hex` hex, `why` word, `serial_bytes` int

```text
~1 3812.407 74 I instr.frame dir=rx len=64 rssi=-112 snr=-7 hex=1A2B
```

## Inputs, outputs and consoles (`io`)

### `io.analog`

Setup of the analog input.

- Level: W
- Core: no
- Switch: none, always written
- Values: `gpio` int, `why` word

```text
~1 3812.407 75 W io.analog gpio=12 why=default
```

### `io.console`

The network console started, stopped or refused a client.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `port` int, `free` int, `rc` int, `err` int, `why` word

```text
~1 3812.407 76 I io.console what=auth_ok port=1234 free=101234
```

### `io.fail`

An input or output device failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `what` word, `rc` int, `why` word

```text
~1 3812.407 77 W io.fail what=mcp23017 why=not_found
```

### `io.softser`

The software serial port for external sensors.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `baud` int, `n` int, `lost` int, `why` word, `rx_pin` int, `tx_pin` int, `text` text

```text
~1 3812.407 78 I io.softser what=rx lost=3 why=full
```

### `io.state`

An input or output pin changed.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `to` word, `why` word, `value` word, `io_dir` hex, `out` hex

```text
~1 3812.407 79 I io.state what=mcp_set io_dir=1A2B out=1A2B
```

## KISS server (a protocol for radio modem programs) (`kiss`)

### `kiss.fail`

The KISS network server could not start.

- Level: E
- Core: no
- Switch: none, always written
- Values: `why` word

```text
~1 3812.407 80 E kiss.fail why=bind
```

### `kiss.reject`

A frame from a KISS program was refused.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `why` word, `wait_s` int, `src` word, `type` word

```text
~1 3812.407 81 D kiss.reject why=bad_type type=!
```

### `kiss.skip`

A received frame was not passed to the KISS program.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `src` word, `dst` word

```text
~1 3812.407 82 W kiss.skip why=pm_filter src=DK5EN-91 dst=9999
```

### `kiss.state`

State of the KISS network server and its client.

- Level: I
- Core: no
- Switch: none, always written
- Values: `to` word, `port` int, `ip` word, `why` word, `auth` word, `text` text

```text
~1 3812.407 83 I kiss.state to=up port=1234 text="example text"
```

### `kiss.tx`

A KISS program sent a message through the node.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `kind` word, `src` word, `dst` word, `num` int, `text` text

```text
~1 3812.407 84 D kiss.tx kind=ack dst=9999 num=3 text="example text"
```

## MeshCom 5 frames (`mc5`)

### `mc5.app_tx`

Application data was sent with the MeshCom 5 format.

- Level: I
- Core: no
- Switch: none, always written
- Values: `len` int, `air` int, `res` word, `hex` hex, `why` word

```text
~1 3812.407 85 I mc5.app_tx res=return
```

### `mc5.drop`

A MeshCom 5 frame was thrown away.

- Level: W
- Core: no
- Switch: none, always written
- Values: `msg` hex, `why` word, `len` int, `err` int, `hex` hex, `what` word

```text
~1 3812.407 86 W mc5.drop why=bad_rx len=64 err=3 hex=1A2B
```

### `mc5.fail`

MeshCom 5 handling failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `rc` int, `sent` int

```text
~1 3812.407 87 W mc5.fail why=send rc=3 sent=3
```

### `mc5.route`

Routing decision for a MeshCom 5 frame.

- Level: I
- Core: no
- Switch: none, always written
- Values: `msg` hex, `dir` word, `targeted` int, `relays` int, `res` word, `err` int, `mtype` int, `hops` int

```text
~1 3812.407 88 I mc5.route msg=E9F11102 dir=rx targeted=3 relays=3 mtype=3 hops=3
```

### `mc5.rx`

A MeshCom 5 frame was received.

- Level: I
- Core: no
- Switch: none, always written
- Values: `msg` hex, `len` int, `rssi` float, `snr` float, `res` word, `relays` int, `unknown` int, `gap` int, `hn_dropped` int, `why` word, `len4` int, `sender` word, `hex` hex, `mtype` int, `text` text

```text
~1 3812.407 89 I mc5.rx msg=E9F11102 res=handed relays=3 unknown=3 gap=3 len4=3
```

### `mc5.tx`

A MeshCom 5 frame was sent.

- Level: I
- Core: no
- Switch: none, always written
- Values: `msg` hex, `len4` int, `len5` int, `wait` int, `hex` hex

```text
~1 3812.407 90 I mc5.tx msg=E9F11102 len4=3 len5=3 wait=3 hex=1A2B
```

### `mc5.tx_end`

The end of a MeshCom 5 application transmission.

- Level: I
- Core: no
- Switch: none, always written
- Values: `res` word, `len` int

```text
~1 3812.407 91 I mc5.tx_end res=error len=64
```

## Messages (`msg`)

### `msg.ack`

A message was acknowledged.

- Level: I
- Core: yes
- Switch: `--setinfo on` (`--loradebug on` sets it too)
- Values: `msg` hex, `by` word, `status` hex, `src` word, `flags` hex

```text
~1 3812.407 92 I msg.ack msg=E9F11102 by=udp status=1A2B
```

### `msg.dm_stat`

Counters of direct messages since the last line.

- Level: I
- Core: no
- Switch: `--setlog on`
- Values: `sent` int, `echo` int, `gwack` int, `giveup` int, `giveuph` int, `att` int, `reack` int, `reack_lim` int, `rtt` word, `enq` int, `ovw` int, `acks` int

```text
~1 3812.407 93 I msg.dm_stat sent=3 echo=3 gwack=3 giveup=3 giveuph=3 acks=3
```

### `msg.dup`

A direct message was received a second time.

- Level: I
- Core: no
- Switch: `--setinfo on` (`--loradebug on` sets it too)
- Values: `num` int, `reack` int, `limited` word, `src` word

```text
~1 3812.407 94 I msg.dup num=3 limited=1 src=DK5EN-91
```

### `msg.emc_cap`

The limit for emergency messages was applied.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `src` word

```text
~1 3812.407 95 W msg.emc_cap why=cap src=DK5EN-91
```

### `msg.held`

Another station holds a message for later delivery.

- Level: I
- Core: no
- Switch: `--setinfo on` (`--loradebug on` sets it too)
- Values: `num` int, `by` word

```text
~1 3812.407 96 I msg.held num=3
```

### `msg.mbox`

Counters of the mailbox that holds messages.

- Level: I
- Core: no
- Switch: `--setlog on`
- Values: `mode` word, `used` int, `size` int, `stored` int, `refr` int, `deliv` int, `dropt` int, `dropc` int, `drops` int, `peers` int, `blk` int, `sto` int, `sto_size` int, `tomb` int, `active` int, `acks` int

```text
~1 3812.407 97 I msg.mbox used=3 size=3 stored=3 refr=3 deliv=3 active=3
```

### `msg.mcp`

A remote switch command received by message.

- Level: W
- Core: no
- Switch: none, always written
- Values: `res` word, `why` word, `cmd` word, `port` int, `to` word

```text
~1 3812.407 98 W msg.mcp res=ok cmd=a port=1234
```

### `msg.ping`

A ping to another station or its answer.

- Level: W
- Core: no
- Switch: none, always written
- Values: `kind` word, `why` word, `call` word, `msg` hex, `n` int, `rssi` float, `snr` float, `target` word, `res` word

```text
~1 3812.407 99 W msg.ping kind=pong call=DK5EN-90 msg=E9F11102 rssi=-112 snr=-7
```

### `msg.send_fail`

A message from the user could not be sent.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `res` word, `len` int, `max` int, `hops` int, `parts` int, `sent` int, `total` int, `rc` int, `frame` int, `reserve` int, `num` int

```text
~1 3812.407 100 W msg.send_fail why=too_long max=3 hops=3 frame=3 reserve=3
```

### `msg.send_ok`

A long message was sent in several parts.

- Level: I
- Core: no
- Switch: none, always written
- Values: `num` int, `parts` int

```text
~1 3812.407 101 I msg.send_ok num=3 parts=3
```

### `msg.status`

The delivery status of a message changed.

- Level: I
- Core: no
- Switch: none, always written
- Values: `msg` hex, `what` word, `code` int, `found` int

```text
~1 3812.407 102 I msg.status msg=E9F11102 what=new
```

### `msg.store`

The message store on the device.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `calls` int, `chunks` int, `text` text

```text
~1 3812.407 103 D msg.store calls=3 chunks=3
```

## Neighbour table (`nbr`)

### `nbr.rec`

One record of the neighbour table and its relay decisions.

- Level: D
- Core: yes
- Switch: `--nbrdebug on`
- Values: `kind` word, `up` int, `src` word, `dst` word, `type` word, `rssi` float, `cnt` int, `snr` float, `ntok` int, `kept` int, `why` word, `idx` int, `old` word, `new` word, `call` word, `lat` float, `lon` float, `mesh` hex, `hw` int, `rows` int, `maxrows` int, `cells` int, `rowflags` int, `age` int, `hearers` int, `verdict` word, `meshneed` word, `msg` hex, `class` word, `need` word, `alone` word, `slot` int, `inferred` word, `relayer` word, `before` word, `after` word, `role` word, `stn` word, `ref` word, `res` word, `heard` int, `k` int, `full` int, `applied` int, `set` word, `len` int, `first` word, `second` word, `n` int, `edges` int, `extra` int, `missing` int, `bad` int, `dup_edges` int, `path` list, `text` text

```text
~1 3812.407 104 D nbr.rec kind=EDGE up=3812 src=DK5EN-91 dst=DK5EN-92 rssi=-101 cnt=3
```

## Position beacon (`pos`)

### `pos.invalid`

A position could not be encoded or was corrected.

- Level: W
- Core: no
- Switch: none, always written (the old line needed `--setcont on`)
- Values: `why` word, `lat` float, `lon` float, `symbol` word, `marker` word, `fields` int, `what` word, `text` text

```text
~1 3812.407 105 W pos.invalid why=switch symbol=a what=symbol
```

### `pos.rate`

How often the node sends its position.

- Level: D
- Core: no
- Switch: `--gpsdebug on`
- Values: `why` word, `rate` float, `speed` float, `dist` float, `what` word, `heading` float

```text
~1 3812.407 106 D pos.rate rate=4.5 speed=4.5 dist=4.5 what=calc heading=4.5
```

### `pos.send`

A position beacon was started.

- Level: D
- Core: no
- Switch: `--setinfo on` (`--loradebug on` sets it too)
- Values: `shot` int, `initial` int

```text
~1 3812.407 107 D pos.send shot=3 initial=3
```

### `pos.shot`

A position beacon outside the normal schedule.

- Level: I
- Core: no
- Switch: none, always written
- Values: `state` word, `why` word, `since_ms` int, `min_ms` int, `suppressed` int, `dist` float, `thresh` float, `diff` float, `last_lat` float, `last_lon` float

```text
~1 3812.407 108 I pos.shot why=turn thresh=3 diff=3 last_lat=4.5 last_lon=4.5
```

### `pos.track_on`

Tracking mode is active.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word

```text
~1 3812.407 109 W pos.track_on
```

## Radio chip and channel (`radio`)

### `radio.cad`

Listening before talking: is the channel free.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `rc` int, `prof` int, `app` word, `attempt` int, `next_ms` int, `age_us` int, `from` word, `to` word, `res` word

```text
~1 3812.407 110 D radio.cad attempt=3 next_ms=3 res=busy
```

### `radio.config`

The settings of the radio chip.

- Level: D
- Core: no
- Switch: none, always written
- Values: `chip` word, `freq` float, `bw` float, `sf` int, `cr` int, `power` float, `preamble` int, `boost` int, `sync` word, `set_dbm` float, `out_dbm` float, `v` float, `mode` word

```text
~1 3812.407 111 D radio.config chip=sx1262_v4
```

### `radio.config_fail`

The radio chip refused a setting.

- Level: E
- Core: no
- Switch: none, always written
- Values: `what` word, `value` word, `rc` int, `action` word, `why` word, `step` word

```text
~1 3812.407 112 E radio.config_fail what=spectrum rc=3
```

### `radio.csma`

Waiting times before a transmission.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `slot` int, `age` int, `stage` int, `hold` int, `est` int, `pen` int, `what` word, `is_ack` int

```text
~1 3812.407 113 D radio.csma slot=3 age=3 stage=3 hold=3 what=aged is_ack=3
```

### `radio.osc`

Which oscillator the radio module has, and how the radio was started (EoRa-S3-400TB).

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `rc` int, `ver` word, `n` int, `mode` word, `mv` float, `err` int, `cal_us` int, `res` word, `by` word, `why` word

```text
~1 3812.407 114 I radio.osc what=probe rc=0 n=1 mode=xtal mv=0 err=0 cal_us=3600 res=ok
```

### `radio.osc_fail`

The oscillator detection found no working mode, or a step of it failed (EoRa-S3-400TB).

- Level: E
- Core: no
- Switch: none, always written
- Values: `what` word, `mode` word, `mv` float, `by` word, `why` word, `step` word, `rc` int

```text
~1 3812.407 115 E radio.osc_fail what=select mode=tcxo mv=1600 by=auto why=both_fail rc=-707
```

### `radio.osc_tx`

After a transmission: oscillator mode and the device errors since the last such line (EoRa-S3-400TB).

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `mode` word, `mv` float, `len` int, `dbm` int, `err` int, `temp` float, `vbat` float

```text
~1 3812.407 116 D radio.osc_tx mode=xtal mv=0 len=118 dbm=22 err=0 temp=41.5 vbat=4.05
```

### `radio.state`

The radio changed between receiving and sending.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `from` word, `to` word, `why` word, `rc` int, `mode_before` word, `what` word, `listen` word, `text` text

```text
~1 3812.407 117 D radio.state to=RX_LISTEN why=timeout rc=3
```

### `radio.util`

How busy the radio channel is.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `rx_ms` int, `tx_ms` int, `util` int, `onrx_max_ms` int, `warn` int, `limit_ms` int

```text
~1 3812.407 118 D radio.util onrx_max_ms=3 warn=3 limit_ms=3
```

## Relaying (`relay`)

### `relay.debug`

More detail about a repeated packet that relay.queue reports.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `msg` hex, `type` word, `len` int, `res` word, `dir` word, `dst` word, `path` list

```text
~1 3812.407 119 D relay.debug msg=E9F11102 type=! len=64 res=queued
```

### `relay.queue`

What happens with a heard packet that may be repeated; res: tx, or why not (loop, pathfull, toolong, gwcap, hop, ...); nomark=1 is written by the converter only.

- Level: D
- Core: yes
- Switch: `--setlog on`
- Values: `msg` hex, `type` word, `hop` hex, `res` word, `prio` int, `slot` int, `src` word, `nomark` int

```text
~1 3812.407 120 D relay.queue msg=E9F11102 type=! hop=02 res=tx prio=3 slot=3
```

## Send queue (`ring`)

### `ring.add`

A frame was put into the send queue.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `slot` int, `type` word, `status` hex, `len` int, `msg` hex, `queued` int, `size` int, `src` word, `prio` int, `rank` int, `timing_prio` int, `retry` int

```text
~1 3812.407 121 D ring.add slot=3 type=! status=1A2B len=64 msg=E9F11102 queued=3
```

### `ring.bp`

The send queue is filling up and the user is told.

- Level: W
- Core: no
- Switch: none, always written
- Values: `state` word, `why` word, `depth` int, `max` int, `dst` word, `text` text

```text
~1 3812.407 122 W ring.bp state=nack dst=9999 text="example text"
```

### `ring.debug`

More detail about a repeat that ring.stop reports.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `why` word, `slot` int, `msg` hex

```text
~1 3812.407 123 D ring.debug why=ack slot=3 msg=E9F11102
```

### `ring.drop`

A frame was removed from the send queue without being sent.

- Level: W
- Core: no
- Switch: `--loradebug on`
- Values: `why` word, `slot` int, `prio` int, `type` word, `msg` hex, `age_s` int, `len` int, `src` word, `old_msg` hex, `new_msg` hex, `by_prio` int, `lost` int, `buf` word, `max` int

```text
~1 3812.407 124 W ring.drop why=prio slot=3 prio=3 type=! msg=E9F11102 by_prio=3
```

### `ring.retx`

A frame is sent again because no answer came.

- Level: I
- Core: no
- Switch: `--setretx on` (`--loradebug on` sets it too)
- Values: `state` word, `why` word, `kind` word, `k` int, `slot` int, `msg` hex, `type` word, `status` hex, `len` int, `retry` int, `after_sec` int

```text
~1 3812.407 125 I ring.retx state=wait slot=3 msg=E9F11102 type=! status=1A2B len=64
```

### `ring.stat`

Periodic counters of the send queue and the channel.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `kind` word, `qmax` int, `qsize` int, `preempt` int, `lat_avg` int, `lat_max` int, `cnt` int, `queue_hwm` int, `csma_hwm` int, `trickle_ms` int, `aged1` int, `aged2` int, `wait_hwm` int, `util` int, `txn` int, `newid` int, `dup` int, `err` int, `txfail` int, `ringmax` int, `ringsize` int, `mh` int, `heap` int, `fw` int, `rx_ms` int, `tx_ms` int, `d1` int, `d2` int, `d3` int, `d4` int, `d5` int, `trickle_s` int, `consistent` int, `fwsub` word, `layout` int, `up_s` int, `onrx_n` int, `onrx_avg_ms` int, `onrx_p95_ms` int, `onrx_p99_ms` int, `onrx_max_ms` int, `onrx_warn` int, `prio` int, `p1` int, `p2` int, `p3` int, `p4` int, `p5` int

```text
~1 3812.407 126 D ring.stat kind=stat util=3 newid=3 dup=3 rx_ms=3 tx_ms=3
```

### `ring.state`

The fill level of the send queue.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `queued` int, `pending` int, `retrying` int, `done` int, `dedup` int, `size` int, `parked` int, `overflow` int, `clamped` int, `in_idx` int, `out_idx` int, `depth` int, `what` word

```text
~1 3812.407 127 D ring.state parked=3 overflow=3 clamped=3 what=rx_park
```

### `ring.stop`

Sending a frame again was stopped. With what=skip nothing was stopped: the answer was for a slot that was not waiting.

- Level: I
- Core: yes
- Switch: `--setretx on` (`--loradebug on` sets it too)
- Values: `why` word, `slot` int, `msg` hex, `status` hex, `len` int, `type` word, `dst` word, `retries` int, `what` word

```text
~1 3812.407 128 I ring.stop why=heard slot=3 msg=E9F11102 status=1A2B len=64 type=!
```

## Remote management (`rm`)

### `rm.chain`

Remote management runs a chain of commands.

- Level: W
- Core: no
- Switch: none, always written
- Values: `dst` word, `what` word, `res` word

```text
~1 3812.407 129 W rm.chain dst=9999 what=sync_first
```

### `rm.exec`

A remote management command was executed or refused.

- Level: I
- Core: no
- Switch: none, always written
- Values: `cmd` word, `res` word, `ctr` int, `why` word

```text
~1 3812.407 130 I rm.exec res=cached ctr=3 why=suppressed
```

### `rm.fail`

Remote management could not save its data.

- Level: E
- Core: no
- Switch: none, always written
- Values: `what` word, `why` word

```text
~1 3812.407 131 E rm.fail what=nodes
```

### `rm.peer`

Remote management knows a new state of another node.

- Level: I
- Core: no
- Switch: none, always written
- Values: `dst` word, `what` word

```text
~1 3812.407 132 I rm.peer dst=9999 what=stale
```

### `rm.reject`

A remote management request was rejected.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word

```text
~1 3812.407 133 W rm.reject why=format
```

### `rm.reply`

The answer to a remote management request.

- Level: E
- Core: no
- Switch: none, always written
- Values: `res` word, `ctr` int, `verified` int, `rc` int, `why` word, `dst` word

```text
~1 3812.407 134 E rm.reply res=got ctr=3 verified=3 dst=9999
```

### `rm.send`

A remote management command was sent.

- Level: E
- Core: no
- Switch: none, always written
- Values: `ctr` int, `rc` int, `dst` word, `res` word

```text
~1 3812.407 135 E rm.send rc=3 res=send_fail
```

### `rm.stop`

Repeating a remote management frame was stopped.

- Level: I
- Core: no
- Switch: none, always written
- Values: `client` word, `ctr` int, `slot` int

```text
~1 3812.407 136 I rm.stop client=DK5EN-91 ctr=3 slot=3
```

### `rm.sync`

The remote management counter was synchronised.

- Level: I
- Core: no
- Switch: none, always written
- Values: `ctr` int, `res` word, `why` word

```text
~1 3812.407 137 I rm.sync ctr=3 why=suppressed
```

## Reception (`rx`)

### `rx.debug`

More detail about a received frame that rx.pkt or rx.drop reports.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `what` word, `len` int, `hash` hex, `rssi` float, `snr` float, `ferr` float, `src` word, `start` hex, `head` hex, `hex` hex, `text` text

```text
~1 3812.407 138 D rx.debug what=crc len=64 rssi=-112 snr=-7 ferr=4.5
```

### `rx.dedup`

Check whether a received message was already known.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `msg` hex, `slot` int, `size` int, `srv` int, `what` word

```text
~1 3812.407 139 D rx.dedup msg=E9F11102 slot=3 size=3 srv=3 what=add
```

### `rx.done`

A radio reception has finished.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `rssi` float, `snr` float, `ferr` float, `slow` word, `threshold` int, `took_ms` int

```text
~1 3812.407 140 D rx.done slow=1 threshold=3 took_ms=120
```

### `rx.drop`

A received frame was thrown away.

- Level: D
- Core: yes
- Switch: `--loradebug on`
- Values: `why` word, `len` int, `msg` hex, `src` word, `dst` word, `path` list, `rssi` float, `snr` float, `ferr` float, `fw` int, `head` hex, `blocked` word, `dropped` int, `n` int, `hex` hex, `what` word, `start` hex, `flags` hex, `slot` int, `rc` int, `want` hex, `text` text

```text
~1 3812.407 141 D rx.drop why=error len=64 rssi=-112 snr=-7 rc=3
```

### `rx.pkt`

A frame the node heard, with all its fields; via: log, mh (heard list), rf, rf2, udp (from the server).

- Level: I
- Core: yes
- Switch: decided where the line is written, mostly `--setinfo on`
- Values: `via` word, `len` int, `type` word, `msg` hex, `hop` hex, `srv` int, `track` int, `mesh` hex, `src` word, `path` list, `dst` word, `hw` int, `mod` word, `fcs` hex, `fw` int, `fwsub` word, `lh` hex, `ack` hex, `flags` hex, `flags2` hex, `rssi` float, `snr` float, `dupflag` word, `own` word, `hash` hex, `text` text

```text
~1 3812.407 142 I rx.pkt via=rf len=64 type=! msg=E9F11102 hop=02 src=DK5EN-91 path=DK5EN-92 dst=* rssi=-112 snr=-7 text="4800.00N/01100.00E-Test"
```

### `rx.silence`

Nothing was received for a long time.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `dur_s` int, `why` word, `since_cad` word, `since_tx` word, `since_restart` word, `rssi` float, `snr` float, `mode` word, `drv` word, `st` word, `irq` word, `cad_busy` int, `cad_scans` int, `restarts` int, `boost` int, `dev_err` word, `ended` word

```text
~1 3812.407 143 D rx.silence dur_s=3 rssi=-112 snr=-7 ended=1
```

### `rx.state`

Internal state of the receiver.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `what` word, `why` word, `from` word, `to` word, `rc` int, `wait_ms` int, `delta_ms` int, `rssi` float, `cnt` int, `early` word, `src` word, `cad` int, `seen` word

```text
~1 3812.407 144 D rx.state what=irq_early rssi=-112 cnt=3
```

## SD card (`sd`)

### `sd.fail`

The SD card failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `text` text

```text
~1 3812.407 145 W sd.fail why=busy
```

### `sd.state`

The SD card was found.

- Level: I
- Core: no
- Switch: none, always written
- Values: `size` int, `what` word, `card` word

```text
~1 3812.407 146 I sd.state size=3 what=total
```

## Stored data (`store`)

### `store.config`

The configuration was exported or imported.

- Level: I
- Core: no
- Switch: none, always written
- Values: `op` word, `len` int, `crc` hex, `rc` int, `fields` int, `unknown` int, `value` word, `what` word, `n` int

```text
~1 3812.407 147 I store.config op=import rc=3 fields=3 unknown=3
```

### `store.drop`

Stored data was unusable and was dropped.

- Level: W
- Core: no
- Switch: none, always written
- Values: `what` word, `entry` word, `why` word

```text
~1 3812.407 148 W store.drop what=blocked
```

### `store.fail`

A stored value was out of range.

- Level: E
- Core: no
- Switch: none, always written
- Values: `what` word, `why` word

```text
~1 3812.407 149 E store.fail what=spiffs_load why=not_found
```

## System (`sys`)

### `sys.boot`

Facts about the node printed at start.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `reset` int, `wake` int, `chip` word, `rev` int, `pkg` int, `flash` int, `psram` int, `size` int, `build` int, `layout` int, `call` word, `gw_id` hex, `rtc` word, `rng` word, `txbuf` int, `ok` int, `loopstack_words` int, `sd` int, `touch` int, `touch_tries` int, `kb` int, `psram_buf` int, `what` word, `i2c` hex, `resetreas` hex, `cause` word, `why` word, `ver` word, `date` word, `hms` word, `text` text

```text
~1 3812.407 150 I sys.boot reset=1 call=DK5EN-90 cause=POWERON ver=4.40a
```

### `sys.clock`

Wall clock of the node (ISO local time without zone) at boot, after each clock change and hourly; src tells where the time came from.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `time` word, `src` word

```text
~1 3812.407 151 I sys.clock time=2026-12-23T12:00:00 src=ntp
```

### `sys.fail`

A serious internal failure.

- Level: E
- Core: no
- Switch: none, always written
- Values: `what` word, `bytes` int, `site` word, `why` word, `code` int

```text
~1 3812.407 152 E sys.fail what=rxlog bytes=3 why=no_memory
```

### `sys.heap`

Free memory of the node.

- Level: I
- Core: yes
- Switch: written while `--setlog` is off
- Values: `free` int, `min` int, `max_alloc` int, `tag` word, `psram` int

```text
~1 3812.407 153 I sys.heap free=101234 min=88100 max_alloc=65524 tag=mon
```

### `sys.last_loop`

Where the main loop was before the last restart.

- Level: W
- Core: no
- Switch: none, always written
- Values: `text` text

```text
~1 3812.407 154 W sys.last_loop text="example text"
```

### `sys.low_power`

The low power mode of the node.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `on` int, `board` word, `cpu` word, `gps` word, `eth` int, `ble` word, `postime` int, `heymax` int, `rail` word, `uart` int, `mhz` int, `sleeps` int, `slept_ms` int, `dio1` int, `button` int, `timer` int, `reject` int, `gateway` int, `web` int, `extudp` int, `applink` int, `devs` word, `why` word, `light_sleep` int, `sleep_cap_ms` int, `awake_ms` int, `boot_hold_ms` int, `text` text

```text
~1 3812.407 155 I sys.low_power what=profile on=1 board=rak4631 postime=3 heymax=3 light_sleep=3
```

### `sys.mtu`

The packet size of a network interface.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `if` word, `mtu` int

```text
~1 3812.407 156 D sys.mtu mtu=3
```

### `sys.ready`

The start of the node is finished.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `eth` int, `what` word, `why` word, `has_ip` int, `text` text

```text
~1 3812.407 157 I sys.ready what=gateway text="example text"
```

### `sys.reset`

The node restarts on purpose.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `why` word, `gpregret` word

```text
~1 3812.407 158 I sys.reset why=uf2 gpregret=1A2B
```

### `sys.sleep`

The node goes to deep sleep or powers off.

- Level: I
- Core: no
- Switch: none, always written
- Values: `why` word, `board` word

```text
~1 3812.407 159 I sys.sleep why=long_press board=tbeam
```

### `sys.stall`

A part of the firmware blocked for too long.

- Level: W
- Core: no
- Switch: none, always written
- Values: `site` word, `what` word, `task` word, `took_ms` int

```text
~1 3812.407 160 W sys.stall what=eth took_ms=120
```

### `sys.temp`

Temperature of the board and the fan.

- Level: D
- Core: no
- Switch: `--wxdebug on`
- Values: `temp` float, `raw` int, `mv` float, `ohm` float, `fan` word

```text
~1 3812.407 161 D sys.temp temp=4.5 raw=3 mv=4.5 ohm=4.5
```

## Transmission (`tx`)

### `tx.debug`

More detail about a transmission that tx.start, tx.done or tx.fail reports (the TX-APRS and LO-APRS texts need --setinfo on only).

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `what` word, `kind` word, `slot` int, `prio` int, `type` word, `status` hex, `len` int, `msg` hex, `retry` int, `queued` int, `size` int, `lat_ms` int, `qlen` int, `rc` int, `text` text

```text
~1 3812.407 162 D tx.debug what=ring_read slot=3 prio=3 type=! status=1A2B len=64
```

### `tx.done`

A radio transmission has finished.

- Level: D
- Core: yes
- Switch: `--loradebug on`
- Values: `rc` int, `from` word, `to` word

```text
~1 3812.407 163 D tx.done
```

### `tx.ext`

A transmission handled by an external radio bridge.

- Level: I
- Core: no
- Switch: `--setretx on` (`--loradebug on` sets it too)
- Values: `state` word, `slot` int, `msg` hex, `token` int, `tries` int, `max` int

```text
~1 3812.407 164 I tx.ext state=busy slot=3 tries=3 max=3
```

### `tx.fail`

A radio transmission failed or was refused.

- Level: E
- Core: yes
- Switch: none, always written
- Values: `why` word, `rc` int, `kind` word, `slot` int, `tries` int, `after_ms` int, `src` word, `leaked` int, `refused` int, `what` word

```text
~1 3812.407 165 E tx.fail why=busy slot=3 tries=3 what=ext
```

### `tx.gate`

A frame waits to be sent.

- Level: D
- Core: no
- Switch: `--loradebug on`
- Values: `qlen` int, `cad_attempt` int, `flags` hex, `rc` int, `from` word, `to` word, `why` word

```text
~1 3812.407 166 D tx.gate flags=1A2B why=rx_irq
```

### `tx.pkt`

A frame the node sends or has just made; via: rf, udp, new_txt, new_pos, new_hey, new_ping, new_pong, new_ack, new_tmy, kiss_pos.

- Level: I
- Core: yes
- Switch: decided where the line is written, mostly `--setinfo on`
- Values: `via` word, `len` int, `type` word, `msg` hex, `hop` hex, `srv` int, `track` int, `mesh` hex, `src` word, `path` list, `dst` word, `hw` int, `mod` word, `fcs` hex, `fw` int, `fwsub` word, `lh` hex, `ack` hex, `flags` hex, `flags2` hex, `rssi` float, `snr` float, `dupflag` word, `own` word, `hash` hex, `text` text

```text
~1 3812.407 167 I tx.pkt via=rf len=30 type=@ msg=E9F11103 hop=04 src=DK5EN-90 dst=HG text="R6;"
```

### `tx.start`

A radio transmission starts.

- Level: D
- Core: yes
- Switch: `--loradebug on`
- Values: `rc` int, `kind` word, `msg` hex, `type` word, `hop` hex, `prio` int, `src` word, `wait` int, `q` int, `cad` int, `len` int, `free_ms` int, `tx_ms` int, `qlen` int, `slot` int, `status` hex, `retry` int, `queued` int, `size` int, `lat_ms` int, `from` word, `to` word, `cad_at_us` int, `free_us` int, `tx_us` int, `text` text

```text
~1 3812.407 168 D tx.start msg=E9F11102 type=! hop=1A2B prio=3 src=DK5EN-91 wait=3
```

## UDP network traffic (`udp`)

### `udp.fail`

Network traffic over UDP failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `len` int, `max` int, `link` word, `port` int, `rc` int, `lost` int, `what` word, `age_s` int, `got` int, `n` int

```text
~1 3812.407 169 W udp.fail why=too_long len=64 got=3
```

### `udp.heartbeat`

The heartbeat to the server was sent.

- Level: D
- Core: no
- Switch: `--setcont on`
- Values: none

```text
~1 3812.407 170 D udp.heartbeat
```

### `udp.rx`

A UDP packet was received.

- Level: D
- Core: no
- Switch: `--udplog on`
- Values: `ip` word, `port` int, `len` int, `head` hex

```text
~1 3812.407 171 D udp.rx ip=192.0.2.10 port=1234 len=64 head=1A2B
```

### `udp.state`

The state of the UDP connection.

- Level: I
- Core: no
- Switch: none, always written
- Values: `port` int, `ip` word, `unread` int, `busy` int, `why` word, `what` word, `to` word

```text
~1 3812.407 172 I udp.state port=1234 ip=192.0.2.10 to=up
```

### `udp.tx`

A UDP packet was sent.

- Level: D
- Core: no
- Switch: `--udplog on`
- Values: `ip` word, `port` int, `len` int, `ok` int, `what` word, `text` text

```text
~1 3812.407 173 D udp.tx what=buf text="example text"
```

## Buttons, keys, touch screen and map (`ui`)

### `ui.ball`

The trackball of the device was moved.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `x` int, `y` int, `btn` int, `steps` int

```text
~1 3812.407 174 D ui.ball x=3 y=3 btn=3 steps=3
```

### `ui.button`

A button was pressed or set up.

- Level: D
- Core: no
- Switch: `--setcont on`
- Values: `gpio` int, `action` word

```text
~1 3812.407 175 D ui.button gpio=12 action=inactive
```

### `ui.fail`

The user interface or its input device failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `what` word, `why` word, `rc` int, `text` text

```text
~1 3812.407 176 W ui.fail what=backlight why=write rc=3
```

### `ui.key`

A key was pressed.

- Level: D
- Core: no
- Switch: `--debug on`; key repeat: the keyboard debug switch of T-Deck devices
- Values: `what` word, `held_ms` int, `why` word, `src` word, `keystate` int, `layer` int

```text
~1 3812.407 177 D ui.key what=repeat held_ms=3
```

### `ui.map`

The map view on the display.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `n` int, `name` word, `by` word, `zoom` int, `tiles` int, `missing` int, `width` int, `height` int, `took_ms` int, `read_ms` int, `kb` int, `decode_ms` int, `hits` int, `misses` int, `zmin` int, `zmax` int, `why` word, `home_x` int, `home_y` int, `view_x` int, `view_y` int, `pos_x` int, `pos_y` int, `err_x` int, `err_y` int, `vzoom` int

```text
~1 3812.407 178 I ui.map what=built zoom=3 tiles=3 missing=3 width=3 height=3
```

### `ui.map_fail`

The map view failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `file` word, `what` word, `n` int, `zmin` int, `zmax` int, `err` int, `text` text

```text
~1 3812.407 179 W ui.map_fail why=not_found file=beep.wav what=tile zmin=3 zmax=3
```

### `ui.pos_view`

The position view on the display.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `what` word, `call` word, `row` int

```text
~1 3812.407 180 D ui.pos_view what=add call=DK5EN-90 row=3
```

### `ui.reject`

An action on the device was refused.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `what` word, `call` word, `text` text

```text
~1 3812.407 181 W ui.reject why=too_long what=call call=DK5EN-90
```

### `ui.tab_trim`

Old content of a display tab was removed.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `name` word, `bubbles` int, `n` int, `ifree` int, `pfree` int

```text
~1 3812.407 182 I ui.tab_trim what=evict bubbles=3
```

### `ui.touch`

A touch on the screen.

- Level: D
- Core: no
- Switch: the keyboard debug switch of T-Deck devices
- Values: `x` int, `y` int, `what` word

```text
~1 3812.407 183 D ui.touch x=3 y=3
```

## Web interface (`web`)

### `web.auth`

Login or logout at the web interface.

- Level: I
- Core: no
- Switch: `--debug on`
- Values: `res` word, `ip` word, `why` word

```text
~1 3812.407 184 I web.auth res=fail ip=192.0.2.10
```

### `web.client`

A web browser connected or left.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `what` word, `ip` word, `heap` int

```text
~1 3812.407 185 D web.client what=ip ip=192.0.2.10
```

### `web.fail`

The web interface failed.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `why` word, `sent` int, `errno` int, `ip` word, `what` word, `took_ms` int

```text
~1 3812.407 186 D web.fail why=no_memory what=head
```

### `web.param`

A setting was sent through the web interface.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `what` word, `name` word, `text` text

```text
~1 3812.407 187 D web.param what=param text="example text"
```

### `web.state`

The web server started or stopped.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `to` word

```text
~1 3812.407 188 D web.state to=up
```

### `web.tx`

Timing of data sent by the web server.

- Level: W
- Core: no
- Switch: none, always written
- Values: `what` word, `max_ms` int, `at_bytes` int, `eagain` int, `sent` int, `flushes` int, `n` int, `tx` int, `max_gap_ms` int, `took_ms` int, `res` word

```text
~1 3812.407 189 W web.tx what=gap max_ms=3 at_bytes=3 eagain=3 sent=3 took_ms=120
```

## Wi-Fi (`wifi`)

### `wifi.dns`

A name lookup.

- Level: I
- Core: no
- Switch: none, always written
- Values: `host` word, `ip` word, `err` int, `what` word, `took_ms` int

```text
~1 3812.407 190 I wifi.dns ip=192.0.2.10 what=override
```

### `wifi.fail`

A Wi-Fi function failed.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `rc` int, `what` word, `power` float

```text
~1 3812.407 191 W wifi.fail what=tx_power power=3
```

### `wifi.scan`

A Wi-Fi network was found or the scan was skipped.

- Level: W
- Core: no
- Switch: none, always written
- Values: `ssid` word, `chan` int, `rssi` float, `bssid` word, `why` word, `what` word

```text
~1 3812.407 192 W wifi.scan what=skip
```

### `wifi.smartconfig`

Wi-Fi setup by the smartphone method.

- Level: I
- Core: no
- Switch: none, always written
- Values: `what` word, `ssid` word

```text
~1 3812.407 193 I wifi.smartconfig what=ssid ssid=ExampleNet
```

### `wifi.state`

The Wi-Fi connection changed its state.

- Level: I
- Core: yes
- Switch: none, always written
- Values: `step` word, `to` word, `why` word, `enabled` int, `what` word, `ssid` word, `bssid` word, `chan` int, `rssi` float, `phy` word, `pmf` int, `reason` int, `ip` word, `sta` int, `down_s` int, `age_s` int, `got_ip_n` int, `rc` int, `wpa3` int, `live` int, `authmode` int, `code` int

```text
~1 3812.407 194 I wifi.state to=assoc ssid=ExampleNet bssid=02:00:00:00:00:02 chan=6 rssi=-112 authmode=3
```

### `wifi.watchdog`

The node repairs a stuck Wi-Fi connection.

- Level: W
- Core: no
- Switch: none, always written
- Values: `what` word, `rounds` int, `down_s` int, `stage` int, `why` word

```text
~1 3812.407 195 W wifi.watchdog what=wait down_s=3 stage=3
```

## Weather sensors (`wx`)

### `wx.fail`

A weather sensor is missing or could not be read.

- Level: W
- Core: no
- Switch: none, always written
- Values: `why` word, `rc` int, `chip` word, `err` int, `what` word, `i2c` hex, `model` int, `imax` float, `shunt` float, `max_a` float, `cal_err` hex, `t_c` float, `press_hpa` float

```text
~1 3812.407 196 W wx.fail why=chip_id chip=bme680 i2c=1A2B
```

### `wx.read`

One reading of a weather sensor.

- Level: D
- Core: no
- Switch: `--debug on`
- Values: `chip` word, `t_c` float, `hum` float, `press_hpa` float, `alt_m` float, `gas_kohm` float, `co2` float, `tvoc` float, `uvi` float, `raw` int, `uvindex` float, `wind` float, `gust` float, `n` int, `pulses` int, `hz` float, `kmh` float, `secs` int, `what` word, `span_s` float, `rc` int

```text
~1 3812.407 197 D wx.read chip=bme680 t_c=4.5 hum=4.5 press_hpa=4.5 alt_m=4.5 gas_kohm=4.5
```

### `wx.sensor`

A weather sensor was found and is active.

- Level: I
- Core: no
- Switch: none, always written
- Values: `chip` word, `gpio` int, `i2c` hex, `model` int, `shunt` float, `max_a` float, `samples` int

```text
~1 3812.407 198 I wx.sensor chip=ina226 shunt=4.5 max_a=4.5 samples=3
```

## Bench firmware only

### `ext.reg`

A program registered at the external UDP interface.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `res` word, `why` word

```text
~1 3812.407 199 I ext.reg res=drop why=busy
```

### `instr.clock_set`

Bench build only: the clock was set.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `src` word, `delta_ms` int, `old_s` int, `new_s` int

```text
~1 3812.407 200 I instr.clock_set src=DK5EN-91 delta_ms=3 old_s=3 new_s=3
```

### `instr.clock_stat`

Bench build only: accuracy of the software clock.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `epoch` int, `ticks` int, `late_sum_ms` int, `late_max_ms` int, `lost_ms` int, `src` word

```text
~1 3812.407 201 I instr.clock_stat epoch=3 ticks=3 late_sum_ms=3 late_max_ms=3 lost_ms=3 src=DK5EN-91
```

### `instr.disp_clock`

Bench build only: the clock on the display was drawn or skipped.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `hms` word, `why` word, `action` word, `model` int

```text
~1 3812.407 202 I instr.disp_clock action=draw model=3
```

### `instr.heap`

Bench build only: memory report.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `up_s` int, `ifree` int, `imin` int, `iblk` int, `dfree` int, `dblk` int, `pfree` int, `pblk` int, `afail` int, `afsz` int, `afcaps` hex, `affn` word, `pmsgs` int, `tabs` int, `tabmsgs` int, `wifi` int, `rssi` float, `ps` int

```text
~1 3812.407 203 I instr.heap up_s=3 ifree=3 imin=3 iblk=3 dfree=3 dblk=3
```

### `instr.heap_step`

Bench build only: memory after one start step.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `step` word, `at_ms` int, `ifree` int, `iblk` int, `dfree` int, `dblk` int, `task` word, `site` word, `size` int, `op` word, `own` word

```text
~1 3812.407 204 I instr.heap_step at_ms=3 ifree=3 iblk=3 size=3
```

### `instr.loop_gap`

Bench build only: the main loop was blocked for some time.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `gap_ms` int, `in` word, `section_ms` int, `sections_ms` int

```text
~1 3812.407 205 I instr.loop_gap gap_ms=3 section_ms=3 sections_ms=3
```

### `instr.loratx`

Bench build only: an injected radio transmission.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `q` int, `msg` hex, `res` word, `done` int, `total` int

```text
~1 3812.407 206 I instr.loratx done=3 total=3
```

### `instr.onrx`

Bench build only: time spent in the receive handler.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `kind` word, `seq` int, `total_us` int, `print_us` int, `bytes` int, `len` int, `irq_us` int, `uart_us` int, `tcp_us` int, `lost` int, `txbuf` int, `ok` int, `text` text

```text
~1 3812.407 207 I instr.onrx seq=3 total_us=3 print_us=3 bytes=3 len=64 irq_us=3
```

### `instr.onrx_ready`

Bench build only: the receive handler measurement is ready.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `txbuf` int, `ok` int

```text
~1 3812.407 208 I instr.onrx_ready txbuf=3 ok=3
```

### `instr.prev_boot`

Bench build only: loop timing saved from the previous run.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `valid` int, `gaps` int, `loop_max_us` int, `loop_n` int, `up_ms` int, `threshold_ms` int, `worst_ms` int, `in` word

```text
~1 3812.407 209 I instr.prev_boot valid=1 gaps=3 loop_max_us=3 loop_n=3 up_ms=3 threshold_ms=3
```

### `instr.raw_tx`

Bench build only: a raw frame was transmitted.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `len` int, `rc` int

```text
~1 3812.407 210 I instr.raw_tx len=64 rc=3
```

### `instr.redraw`

Bench build only: display redraw time.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `what` word, `n` int, `obj` hex, `cls` word, `x1` int, `y1` int, `x2` int, `y2` int, `ra` hex, `bt` word, `name` word

```text
~1 3812.407 211 I instr.redraw what=dropped n=3
```

### `instr.refr`

Bench build only: display refresh time.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `what` word, `n` int, `px` int, `took_ms` int, `text` text

```text
~1 3812.407 212 I instr.refr what=done px=3 took_ms=120
```

### `instr.relay_noise`

Bench build only: artificial relay delay.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `n0` int, `n1` int, `n2` int, `n3` int, `n4` int

```text
~1 3812.407 213 I instr.relay_noise n0=3 n1=3 n2=3 n3=3 n4=3
```

### `instr.sensor`

Bench build only: time needed to read the sensors.

- Level: D
- Core: no
- Switch: bench firmware only
- Values: `took_ms` int, `name` word

```text
~1 3812.407 214 D instr.sensor took_ms=120
```

### `instr.spi`

Bench build only: SPI bus measurement.

- Level: I
- Core: no
- Switch: bench firmware only
- Values: `what` word, `seq` int, `tft_n` int, `sd_n` int, `lora_n` int, `user` hex, `ctrl` hex, `clk` hex, `chg` list, `text` text

```text
~1 3812.407 215 I instr.spi what=flush seq=3 tft_n=3 sd_n=3 lora_n=3 user=1A2B
```

### `instr.wdt_fail`

Bench build only: the watchdog test failed.

- Level: W
- Core: no
- Switch: bench firmware only
- Values: `what` word, `rc` int

```text
~1 3812.407 216 W instr.wdt_fail rc=3
```
