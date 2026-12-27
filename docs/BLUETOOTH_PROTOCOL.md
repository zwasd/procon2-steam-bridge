# ProCon2 Steam Bridge — Bluetooth Protocol Notes

Each fact is marked:

- **Published**: documented by someone else, not yet confirmed by us.
- **Observed**: confirmed by us, with the date and conditions.
- **Unknown**: still to be investigated.

Main source: [ndeadly/switch2_controller_research](https://github.com/ndeadly/switch2_controller_research).
We use its facts, not its text or code, because we found no licence for it.

## Connection

- Published: the controller uses Bluetooth LE with its own GATT services, not HID over GATT.
- Published: it disconnects if the host starts standard Bluetooth pairing. Never call the Windows
  pairing API for it.
- Published: Nintendo's own pairing is optional for receiving input, and writes the host address and
  key to the controller's storage.
- Observed (2026-12-25): product ID `0x2069` and the standard and reconnection advertisements match the
  published format on a real Pro Controller 2.
- Observed (2026-12-25, one attempt): a controller sending reconnection advertisements did not answer
  a connection from Windows.
- Observed (2026-12-25): in pairing mode, a real Pro Controller 2 accepts a connection from Windows
  without pairing, and lists its services over a 15 ms link.
- Published by Pad2Link: pairing with a PC replaces the console's pairing, and the other way round. See
  "Pairing" below.
- Published: the controller needs that pairing to reconnect automatically. Once paired with a PC, it
  advertises that PC's address after any button press.
- Published: the console uses a 5 ms connection interval.
- Observed (2026-12-25, Windows 11 build 26300): the fastest preset Windows offers,
  `ThroughputOptimized`, requests exactly 15 ms.
- Observed (2026-12-25): input is not limited to one report per interval. Report 0x05 averaged 226 to
  301 per second while Windows gave the interval as 15 ms.
- Observed (four captures of 2025-12-25, by the controller's own clock): the link kept its 15 ms interval all the
  time, about 66 per second, also while the rate was low. Reports were not lost. The controller sent several in each
  interval, 2 ms apart, or only one, which gives about 70 per second.
- Observed: in the two long captures, the time in each interval in which it sent grew from about 2 to 12 ms over 30 to
  50 s, went back to 2 ms, grew again, and fell to a single report after about 87 s. For part of that time every second
  interval was often cut short. Some patterns repeated every 105 ms (7 intervals).
- Observed (2026-12-26): the rate fell in the same way, from about 300 to 70, with two versions of our program.
- Unknown: whether this PC's radio or the controller ends the sending early. The PC has an Intel AX211, which
  handles both Wi-Fi and Bluetooth.
- Observed (2026-12-27, one 75 s capture): the rate fell from about 330 to 80 after 24 s, while Wi-Fi was on. Turning
  Wi-Fi off 11 s later did not bring it back (about 93 per second), and it varied from 75 to 287 after Wi-Fi was on
  again. So Wi-Fi traffic is not the main cause here. Two or three times a second an interval brought no report, with
  Wi-Fi on or off, which makes a gap of about 30 ms.

## Advertisement

Manufacturer data, company ID `0x0553`. Offsets exclude the company ID. All published.

- 3–4: vendor ID, little-endian, `0x057E`
- 5–6: product ID, little-endian
- 9: `0x81` when asking a console to wake, otherwise `0x00`
- 10–15: address of the host being sought, least significant byte first; zero if none

Product IDs: `0x2066` Joy-Con 2 (R), `0x2067` Joy-Con 2 (L), `0x2069` Pro Controller 2,
`0x2073` GameCube controller.

## Input

Service `ab7de9be-89fe-49ad-828f-118f09df7fd0`. All published.

- Report 0x05, every controller: `ab7de9be-89fe-49ad-828f-118f09df7fd2`
- Report 0x09, Pro Controller 2: `7492866c-ec3e-4619-8258-32755ffcc0f8`
- Observed (2026-12-25): a real Pro Controller 2 has this service and both characteristics, which offer
  read and notify.
- Published layout of report 0x05, little-endian: buttons at 4–7, left stick at 10–12, right stick at
  13–15 (two 12-bit values each), battery millivolts at 31–32, motion at 42–59. The button bits are in
  `input_report.h`.
- Observed (2026-12-25): on a real Pro Controller 2, all 21 buttons, including both stick clicks, match
  the published bits. On the left stick, higher X is right and higher Y is up.
- Observed (2026-12-25): the right stick's directions are the same as the left one's.
- Observed (2026-12-25): bytes 0–3 are a millisecond clock, not the published report counter. They
  matched the PC clock to within 0.1% in two captures.
- Reports match the USB ones, without the leading report ID.
- Observed (2026-12-25): report 0x05 is 63 bytes and starts without a setup command.
- Observed (2026-12-25): bytes 16 to 62 of report 0x05, except byte 31, never changed in two captures.
  Motion data stays off until requested.
- Observed (2026-12-25): the controller accepted the two commands listed below, and motion data was in
  every report after the first. Its clock counts microseconds.
- Observed (2026-12-25): with the controller flat, X points right, Y towards the USB-C edge and Z up. At
  rest the axis pointing up reads about +1 g. Rotation follows the right-hand rule. Quarter turns match
  the published scales (8 g and 2000 degrees per second at 32767), but only roughly.
- Observed (2026-12-25): at rest, rotation read up to 1.2 degrees per second, so it needs calibration.
- Observed (2026-12-25, one capture): report 0x05 averaged 121 per second with motion on, against 226 to
  301 with it off. Unknown: whether motion is the cause.
- Unknown: the temperature scale. The raw value stayed near 1.
- Unknown: whether report 0x09 starts without a setup command.
- Published by Pad2Link: before turning on report 0x09, the console writes `85 00` to the descriptor
  `679d5510-5a24-4dee-9557-95df80486ecb` of that characteristic, which sets the report rate. We do the
  same.
- Observed (2026-12-26): the controller accepted that write, and report 0x09 then started. Button A and both
  sticks arrived in the published places. It averaged 71 to 84 reports per second, and about 240 while the
  motors ran. Unknown: why.
- Observed (2026-12-26): most of its motion data has length 40, not the 30 that USB uses. The first 16 bytes
  of the two forms look different too. SDL ignores length 40 ("only sent over Bluetooth"), and nobody has
  published its layout. In the length 30 form, acceleration was where SDL reads it, about 1 g at rest.
- Observed (2026-12-26): its counter often skipped one or two numbers when reports arrived quickly. Unknown:
  whether the controller, the link or our own limit of four waiting reports causes this.
- The packed motion format in report 0x09 is known only from how SDL reads it. We have not checked it
  against a real controller, and a few fields are unknown.

## Rumble

Pro Controller 2 only: write without response to `cc483f51-9258-427d-a939-630c31f72b05`.

- Published: 42 bytes. Byte 0 is `00`, the left motor is at 1-16, the right one at 17-32, and the rest is
  unused. The USB report is the same with `02` first.
- From SDL's driver: each motor starts with `50` plus a counter from 0 to 15, then five bytes that pack a
  high and a low frequency with their amplitudes. SDL limits the amplitude to 29000.
- Published by switch2-native-bridge: the other ten bytes of each motor are two more entries of the same
  form. We pass all three on, and limit the amplitudes in each. Not tried by us with more than one entry.
- Unknown: what the high four bits of a motor's first byte mean. SDL uses `5`. We accept `4` to `7`.
- Observed (2026-12-26): both motors followed these reports, with no command to turn rumble on. We tried
  10% of SDL's limit, on both motors together.
- Observed (2026-12-26): the motion sensor saw the vibration start and end within about 0.1 s of the
  request. When the host stopped sending without a stop report, it ended about 0.25 s later, as intended.
- Observed (2026-12-26, one test): during the second of two buzzes, about half as many motion samples
  arrived. Unknown: whether rumble slows input in longer use.

## Hardware test

Do not pair the controller in Windows Settings. Close other controller bridge apps, and turn Bluetooth
on. Start `inspect` or `capture` first, then hold the sync button until the lights sweep.
If several controllers are listed, add `--device` and the last two characters of the address.

```powershell
$tool = '.\build\release\bin\Switch2BluetoothDiagnostic.exe'
& $tool scan
& $tool inspect
& $tool capture --seconds 60
```

The tool writes one thing to the controller: the standard setting that turns notifications on or
off for the chosen report. It sends no controller commands unless `capture --motion` is used, and no
rumble unless `rumble` is used. `capture --motion` turns on the reply channel (`c765a961-…`) and sends two to the command channel (`649d4ac9-…`):

- `0c 91 01 02 00 04 00 00 07 00 00 00`: allow buttons, sticks and motion
- `0c 91 01 04 00 04 00 00 07 00 00 00`: turn those on

The format is published. Unknown: whether the setting outlasts the connection.

`ProCon2SteamBridge` and `Switch2VirtualController` send seven commands: the two above, the player lights and firmware version below,
and three that only read the controller's memory:

- `02 91 01 01 00 08 00 00 00 00 00 00 80 30 01 00`: left stick calibration
- `02 91 01 01 00 08 00 00 00 00 00 00 c0 30 01 00`: right stick calibration
- `02 91 01 01 00 08 00 00 00 00 00 00 40 30 01 00`: motion sensor offset

With `--native-input` it forwards the controller's own reports instead. Besides the two feature commands and
the player lights, it then sends the ones below. Observed (2026-12-26): the controller answered all of them.

- the read command above for `0x13000`, `0x13040`, `0x13080`, `0x130C0`, `0x13100`, `0x13140`, `0x1FC040` and
  `0x1FC080`. For example, `02 91 01 01 00 08 00 00 00 00 00 00 40 c0 1f 00` reads `0x1FC040`
- `10 91 01 01 00 00 00 00`: read the firmware version. Ours replied `02 01 04 02 0c 00 00 00 00 02 03 00`.
  Published: the first three bytes are the version, here 2.1.4
- `09 91 01 07 00 08 00 00 0N 00 00 00 00 00 00 00`: player lights, where N is a bit for each light. Observed
  (2026-12-26): N = 1 lit only the first light
- `85 00` to the report rate descriptor

Every 60 s, while there is nothing more urgent to send, it also turns report 0x09 on for a moment, for the
battery level. If that fails, it tries again after 5 minutes, and gives up after three failures in a row.
See "Battery" below.

The reads give the host the calibration that belongs to the forwarded reports. They include the serial
number, which the program never prints.

It never passes a host's command on to the controller. It answers them itself, and only the player lights
have an effect. Commands that would change memory, firmware or pairing get no answer.

## Battery

- Published: byte 1 of report 0x09 holds external power (bit 0), charging (bit 1) and a level from 0 to 9
  (bits 2 to 5). We use this level.
- Observed (2026-12-26): in one session a real controller on battery reported level 8 in report 0x09, and 3560 mV in
  report 0x05. A typical lithium battery curve would make that about 11%, so we do not turn the voltage into a
  percentage. Unknown: what the voltage really measures.
- Observed (2026-12-26): the characteristic of report 0x09 claims that it can be read, but the controller answered
  a read with a protocol error. So we turn its notifications on until one report has arrived.
- Observed (2026-12-26): that works while report 0x05 arrives. It took 308 ms the first time and 46 ms after that, and
  gave level 8 each time, at 3561 mV. The longest gap in report 0x05 was 34 to 43 ms while asking, and 30 ms before.
  This was one short session with only 75 to 116 reports per second, so a small effect on input is possible.
- Unknown: how the level changes as the battery drains or charges. We have only seen level 8.

## Headphone sound

`Switch2BluetoothDiagnostic sound --send` does this, and `ProCon2SteamBridge` if the user turns it on. Observed (2026-12-26): the controller accepted the first
commands below, and bit 28 of the buttons in report 0x05 was set with headphones plugged in. A test sound of 9.5 s
played smoothly, as heard by one person, with a 15 ms connection interval and without pairing. All 473 packets were
sent on time, at most one half packet waited, and report 0x05 kept arriving at 254 per second (275 before). Published by
[Pad2Link](https://github.com/Akkeoss/Pad2Link) and switch2-pico, for firmware 2.0.0 or later:

- `18 91 01 04 00 01 00 00 01`: headphone output on
- `18 91 01 03 00 01 00 00 07`: "stable" mode, about 155 ms of buffering
- `17 91 01 02 00 07 00 00 80 bb 00 00 02 f0 00`: 48 kHz, two channels, 240 bytes
- then a stereo Opus packet of 240 bytes every 20 ms, without response, to `cc483f51-9258-427d-a939-630c31f72b06`:
  `00 04 78` and the first half, and 5 ms later `00 02 78` and the second half
- `18 91 01 04 00 01 00 00 00`: headphone output off

Published: other audio commands without the right data crash the controller, so never try others.
Published: sound worked with a 7.5 ms connection interval and broke up at 15 ms. Windows gives us 15 ms without
pairing, and our short test did not break up. Unknown: why theirs did, and whether longer or louder sound, rumble at
the same time, or a weaker signal changes that.

The controller has no speaker that we know of. Published: packets with an odd second byte make its body buzz.

## Pairing

**Not tried by us yet.** Only `Switch2BluetoothDiagnostic pair` does this. Without `--replace-console` it
only reads which hosts the controller knows:

- `02 91 01 04 00 08 00 00 0e 7e 00 00 00 a0 1f 00`: read 14 bytes at `0x1FA000`, the number of hosts and the
  first address
- `02 91 01 04 00 08 00 00 06 7e 00 00 30 a0 1f 00`: read 6 bytes at `0x1FA030`, the second address, if there
  is one

Published: the secret keys are at `0x1FA01A` and `0x1FA042`, 16 bytes each. The link is not encrypted, so these
reads leave them out. Do not read this area in 64-byte blocks, because the first block holds a key. We have not
tried this shorter read on a controller.

With `--replace-console` it then sends these four, and reads the hosts again:

- `15 91 01 01 00 0e 00 00 00 02`, then this PC's Bluetooth address twice, least significant byte first
- `15 91 01 04 00 11 00 00 00`, then 16 random bytes
- `15 91 01 02 00 11 00 00 00`, then 16 more random bytes
- `15 91 01 03 00 01 00 00 00`: store the pairing

The last one is sent only if the controller gave its published key and then encrypted the second random
number correctly. Published: nothing is stored before it. If its reply is lost, the tool says that the pairing
may or may not have been stored; run `pair` again to check.

The controller then belongs to this PC. To use it with a console again, pair it there again. We do not
keep the key, because our connection does not use it. So the link stays unencrypted, and anyone nearby
could fake the controller's address. See "Bluetooth pairing risks" in [SECURITY.md](SECURITY.md).

Unknown: whether a paired controller accepts our unencrypted connection when it reconnects.

Sources: ndeadly's research for the commands, and [Pad2Link](https://github.com/Akkeoss/Pad2Link) (MIT licence)
for their exact framing and for how a console's pairing is replaced.

Observed (2026-12-26): the controller answered both stick reads with believable values. After scaling with
them, the sticks rested within 33 of the virtual centre, 2048, compared with about 90 before. We do not
read the calibration that a user can make on the console, which is stored elsewhere.

Observed (2026-12-26): the stored motion offset was -0.40, -0.07 and 0.15 degrees per second, but at rest
the sensor then read about -1.3, -0.9 and 0.2. A day earlier it read 0.1, -1.2 and 0.3. The offset changes
between sessions, so we also measure it whenever the controller lies still. That cut the drift
from about 0.9 to less than 0.1 degrees per second.

`capture` keeps the PC awake while it runs. It fails if the link drops, reports stop arriving or the
PC cannot keep up. Stopping with Ctrl+C is not a failure; the output says how the capture ended.

Observed (2026-12-25): captures of 20 s and 124.5 s, the second stopped by hand, had no disconnects,
dropped reports or gaps of 50 ms or more.

Unknown: whether the link stays up for longer sessions. Test this once the service can run in the
background.

Record here: date, Windows build, Bluetooth adapter and driver, controller firmware if known,
report rate, connection interval, and any disconnects.
