# HyperX Pulsefire Haste 2 Wireless: vendor HID protocol

Reverse-engineered from USB captures of HyperX NGENUITY 3.2.0 and from experiments on the hardware.
Values are hex. Everything marked **verified** was tested on a real mouse; the rest is noted as such.

## Transport

- Receiver (dongle) `03f0:0f98`, USB interface 2. On Linux, it's the `hidraw` node whose report descriptor
  starts with `06 00 ff` (Usage Page 0xFF00).
- **Host → mouse:** interrupt OUT (endpoint 0x04), 64-byte reports. Byte 0 is the command. Unused bytes are 00.
  On Linux, `write()` 64 bytes to the hidraw node.
- **Windows:** the same interface is one HID collection (Usage Page 0xFF00, Usage 1). Byte 0 is the report ID and
  equals the command byte; every input/output report is 64 bytes. `WriteFile`/`ReadFile` on that collection work with
  the built-in HID driver.
- **Mouse → host:** interrupt IN (endpoint 0x83), 64-byte reports.
- Commands `10`, `44` and `52` are answered by the receiver itself. Everything else is relayed over the radio and is
  silently dropped while the mouse is asleep, so check `52 01` first and ask the user to move the mouse.

## Replies

- **ACK:** `FF 01 b9 89 f7 6c 9d a5 14 61 81 14 a9 88 <cmd> <sub>`. The 12-byte token is constant.
- **Unsupported:** the same ACK with an extra `01` after `<cmd> <sub>`.
- Some writes (`22 07`, `20 01`, `42 01`, `46 xx`) get no reply at all.

## Onboard memory

The mouse has **one onboard profile**. For commands `32`, `36` and `42`, byte 2 selects where the setting goes:
`00` = RAM only (lost at power-off), `01` = onboard profile (flash). **Verified:** settings written with `01` survive a
power cycle and work on another PC with no software running. NGENUITY 3.x sends `00` for this mouse, so its settings
never stick.

`20 05` must be sent before `32 01` / `36 01`, otherwise they are acked but ignored. NGENUITY's startup sequence is
`40 01 00 00 ff`, `20 05`, `22 07`. haste2-control sends the same before writing.

**Factory reset:** hold the scroll-wheel button and the DPI button for about 5 seconds (the mouse also reports it to the host; NGENUITY calls it `FactoryResetNotification`). This restores 400/800/1600/3200 DPI
(level 5 = 26000, switched off) and the rainbow LED effect.

## Commands

### `32 01`: DPI levels and polling rate (verified)

| Byte | Meaning |
|---|---|
| 0–3 | `32 01 <profile> 00` |
| 4 | Polling rate: `08` = 1000 Hz, `10` = 500, `20` = 250, `40` = 125 |
| 5 | Enabled-levels bitmask (`1f` = all five). The DPI button cycles only enabled levels. |
| 6 | Active level, 0-based |
| 7 + 5n, 8 + 5n | Level n DPI, little-endian. Value = DPI ÷ 50 − 1 (400 → `07 00`, 26000 → `07 02`) |
| 9 + 5n … 11 + 5n | Level n colour R, G, B, flashed on the LED when the DPI button selects the level |

Example: `32 01 01 00 08 1f 02 07 00 ff 00 00 0f 00 00 00 ff 1f 00 ff ff 00 3f 00 00 ff 00 7f 00 ff ff ff`
= onboard, 1000 Hz, five levels on, level 3 active, 400 red / 800 blue / 1600 yellow / 3200 green / 6400 white.

**Read-back:** `32 02` → `33 02 <poll> <mask> <active> [dpi_lo dpi_hi R G B] × 5`.

### `36 01`: sensor

`36 01 <profile> 00 <angle snap 0|1> 00 00 <lift> 01`, where `lift` is `00` = 1 mm and `02` = 2 mm (from NGENUITY captures).
Bytes 5–6 are probably angle tune (NGENUITY's values: 0, 15, 30, 226 = −30, 246 = −10) and its enable flag; untested.
Byte 8 is always `01`. Persistence with profile `01` is assumed but not verified. `36 02` → `37 02 …` (all zero so far).

### `42 02`: stored LED effect (verified)

`42 02 <profile lo> <profile hi> <mode> <b5 b6> <b7 b8> <R G B>`, with profile `01 00`.

- Mode `01` = solid colour, `00` = off. Other modes (probably NGENUITY's `LightingPresetMode`: 2 breathing, 3 wave,
  4 colour cycle, …) are untested. haste2-control sends `b5 b6 = e8 03` (probably a duration of 1000 ms) and `b7 b8 = 00 00`.
- The colour position was found by sliding `ff ff ff` across bytes 7–14. The LED showed red, yellow, white (byte 9), cyan, blue, then dark.
- Reply: ACK plus `43 02 <bytes 2–3 echoed>`. **This is not a read-back:** sending `42 02 01` writes "profile 1, mode 0" and
  turns the LED off.
- The mouse has a single LED. It shows this effect, and a DPI-button press briefly shows the selected level's colour.

### `44 01` / `44 02`: live LED colour (not stored)

`44 01 01 00` then `44 02 00 00 R G B`. Answered by the receiver; each `44 02` gets `45 02 00 00 1a 00 9d 0e 01`, which has the
battery reply's layout but a level byte of 00, so it is not a battery reading. NGENUITY streams this pair about 30 times a second to
animate software effects. The LED returns to the stored effect shortly after the stream stops.

### Other commands

| Command | Reply | Meaning |
|---|---|---|
| `10 01` | `11 01 …` | Device info (firmware versions, VID/PIDs) |
| `52 01` | `53 01 <c>` | Mouse connected over RF (`c` = 1) |
| `50 02` | `51 02 <pct> <charging> <temp?> 00 <mV lo> <mV hi> 01` | Battery, e.g. `51 02 32 00 18 00 9e 0e 01` = 50 %, 3742 mV |
| `40 01 00 00 <b>` | ACK | LED brightness (NGENUITY sends `ff`). `40 01 01 …` is dropped. |
| `40 02` | `41 02 <b>` | Read brightness |
| `20 05`, `20 02` | ACK | Settings of unknown meaning. `20 05` unlocks DPI/sensor writes. |
| `20 03`, `20 04`, `42 03` | `21 03`, `21 04`, `43 03` | Reads with empty payloads |
| `20 00`; `48`, `4a`, `4c`, `4e` (subs 00/01/03/04) | ACK + `01` | Unsupported |
| `20 01`, `46 xx` | none | Never answered |

`10 01` reports the receiver's VID/PIDs as `f0 03 99 01 …` and `98 0f …`.

NGENUITY's full startup order: `10 01`, `52 01`, `52 01`, `50 02`, `40 01 00 00 ff`, `20 05`, `22 07`, `32 01 …`, `36 01 …`,
then it streams `44` lighting frames.

## Notifications (mouse → host, report `FB`)

| Frame | Meaning |
|---|---|
| `fb 08 <level> <raw dpi lo>` | DPI level changed (button, or echo of a `32 01` write) |
| `fb 01 <buttons> 00 01` / `fb 01 <buttons>` | Button down / up (`01` left, `20` DPI button). Type 1 = KeyPress in NGENUITY's notification enum |
| `fb 0a` / `fb 0a 01` | Mouse going to sleep / woke up |
