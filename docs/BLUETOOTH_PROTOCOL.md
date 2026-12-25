# Switch2Windows — Bluetooth Protocol Notes

Each fact is marked:

- **Published**: documented by someone else, not yet confirmed by us.
- **Observed**: confirmed by us, with the date and conditions.
- **Unknown**: still to be investigated.

Nothing about the controller itself is marked *observed* yet: we have not tested with hardware.

Main source: [ndeadly/switch2_controller_research](https://github.com/ndeadly/switch2_controller_research).
We use its facts, not its text or code, because we found no licence for it.

## Connection

- Published: the controller uses Bluetooth LE with its own GATT services, not HID over GATT.
- Published: it disconnects if the host starts standard Bluetooth pairing. Never call the Windows
  pairing API for it.
- Published: Nintendo's own pairing is optional for receiving input, and writes the host address and
  key to the controller's storage.
- Unknown: whether that pairing displaces an existing Switch 2 pairing. We do not perform it.
- Published: the controller needs that pairing to reconnect to a console automatically.
- Unknown: whether it can reconnect to Windows without it.
- Published: the console uses a 5 ms connection interval.
- Observed (2026-12-25, Windows 11 build 26300): the fastest preset Windows offers,
  `ThroughputOptimized`, requests exactly 15 ms. That allows about 67 reports per second.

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
- Reports match the USB ones, without the leading report ID.
- Unknown: whether reports start without a setup command.
- Unknown: the packed motion format in report 0x09.

## Hardware test

Do not pair the controller in Windows Settings. Close other controller bridge apps, turn Bluetooth
on, and hold the sync button until the lights sweep before each command.
If several controllers are listed, add `--device` and the last two characters of the address.

```powershell
$tool = '.\build\release\tools\Switch2BluetoothDiagnostic\Switch2BluetoothDiagnostic.exe'
& $tool scan
& $tool inspect
& $tool capture --seconds 600
```

The tool writes one thing to the controller: the standard setting that turns notifications on or
off for the chosen report. It sends no controller commands.

`capture` keeps the PC awake while it runs. It fails if the link drops, reports stop arriving or the
PC cannot keep up, so an exit code of 0 means the recording is complete.

Record here: date, Windows build, Bluetooth adapter and driver, controller firmware if known,
report rate, connection interval, and any disconnects.
