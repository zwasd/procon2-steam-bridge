
# ProCon2 Steam Bridge — Technical Decisions

## 1. Project status

Status: Bluetooth input and rumble work. The virtual controller works with our test client, but has not been
tried with Steam. There is no driver of our own.

All unverified assumptions must be investigated.

## 2. Confirmed project decisions

| Decision | Selection |
|---|---|
| Project name | ProCon2 Steam Bridge; Switch2Windows until 2026-12-27 |
| Distribution | Public |
| Source policy | Open source |
| OS | Windows 11 x64 |
| Main language | C++23 |
| Driver language | C |
| GUI | C++ / WinUI 3 |
| IDE | Visual Studio |
| AI assistant | Claude Code |
| Source hosting | GitHub |
| Build | CMake + MSBuild |
| Unit tests | GoogleTest |
| Bluetooth | Windows BLE / GATT APIs |
| Driver framework | KMDF |
| Virtual USB investigation | UDE / UdeCx |
| Release signing | Microsoft-supported signing |

## 3. Decisions requiring investigation

### Decision A: Virtual USB framework

Preferred investigation: Microsoft UDE / UdeCx.

Questions:
- Can UDE expose the required virtual USB device?
- Can it support the required interface arrangement?
- Can it implement required control transfers?
- Can it support required endpoint types?
- Can it provide the behavior expected by Steam?
- What additional kernel components are necessary?

Status: Unverified.

### Decision B: Steam identification

Questions:
- What USB descriptors are required?
- What device initialization behavior is required?
- What vendor-specific requests are expected?
- Which input and output reports are necessary?
- What is the difference between basic recognition and full functionality?

Status: Unverified.

### Decision C: Bluetooth protocol

Questions:
- Which GATT services are exposed?
- Which characteristics are used?
- How is input reporting initialized?
- How is rumble transmitted?
- How are motion and battery reports represented?
- What happens during sleep and reconnection?

Status: Mostly answered. See `BLUETOOTH_PROTOCOL.md`.

### Decision D: GUI communication

Preferred approach: Restricted local IPC between the GUI and controller service.

Evaluate named pipes or another suitable Windows IPC mechanism.

Status: Proposed.

### Decision E: Production signing

Preferred approach: Microsoft Hardware Developer Program and applicable production dashboard signing, with HLK testing where required.

Status: Requires confirmation against the final driver package and current Microsoft requirements.

### Decision F: Virtual USB for the Steam test

- Date: 2026-12-26
- Problem: Steam needs a USB device, and we have no driver.
- Alternatives: wait for the next `usbip-win2`; write our own UDE driver first; use a virtual machine.
- Selected: `usbip-win2` 0.9.8.1, the official installer unchanged, attached in low-latency mode.
- Reasoning: Pad2Link works this way, and the user approved the same for this PC.
- Security impact: a third-party kernel driver, signed by Microsoft. Any program on the PC can use it, and
  it can crash Windows. Secure Boot and Memory Integrity stay on.
- Evidence: the review in `STEAM_TEST_PLAN.md`.
- Status: installed on 2026-12-26; the Steam test passed the same day.

### Decision G: What the virtual controller sends

- Date: 2026-12-26
- Selected: build report 0x09 from the controller's report 0x05. Answer the host's commands ourselves and pass
  on only rumble and player lights.
- Reasoning: over Bluetooth, the controller's own report 0x09 mostly has motion data that SDL ignores. A host
  can never write to the real controller.
- Alternatives: forwarding report 0x09 unchanged, still available as `--native-input` for testing.
  Pad2Link passes commands on and blocks the known dangerous ones. We allow only known
  safe ones, because an unknown command can crash the controller.
- Status: both ways tried with the real controller, neither with Steam.

### Decision H: A text menu before the GUI

- Date: 2026-12-26
- Problem: the goal, a wireless controller in Steam, works, but only through command line options.
- Alternatives: the planned WinUI app and background service.
- Selected: a menu in `Switch2VirtualController`, shown when it starts without options. It only listens until
  the user picks a controller by number. Only that full address is then accepted.
- Reasoning: the user asked for a simpler milestone. It adds no new dependency.
- Security impact: a full address prevents mix-ups, but addresses can be faked and the link is not encrypted.
- Status: worked with a real controller in Steam on 2026-12-26. Replaced by Decision L, and removed the same day.

### Decision I: Several controllers from one page

- Date: 2026-12-26
- Problem: the menu disappeared after a choice, forgot controllers, and allowed only one.
- Selected: each controller gets its own Bluetooth connection, USB/IP server and virtual controller. Number N in the
  menu uses port 3240 + N and made-up serial numbers that end in N or N - 1. The number is saved, so Steam sees
  the same controller again.
- Reasoning: `usbip-win2` tells devices apart by address, port and bus ID (read in its source). SDL takes the serial
  number from the controller's memory, so two equal ones could be confused.
- One scan serves all. It pauses while a controller connects, because we have only tried connecting without a scan.
  Since Decision J it also stops while a controller is in use, unless the user asks for it.
- Security impact: every port accepts connections from this PC only. See "Saved controllers" in
  [SECURITY.md](SECURITY.md).
- Unknown: how many controllers a Bluetooth adapter can handle, and whether scanning or a second controller slows
  input. The information page shows the report rate, so that this can be measured.
- Status: passes the automated checks. With one real controller on 2026-12-26, the page showed it waiting,
  connecting and connected, saved it, and showed its firmware and battery; Steam opened it. While the scan went
  on, input averaged about 246 reports per second (182 to 345), no lower than before.
  Disconnecting by number worked later that day. Not tried: two controllers at once.

### Decision J: Pass on input at once, and search only when needed

- Date: 2026-12-26
- Problem: a new report waited up to 4 ms for the next regular one to the host, and the scan went on during play.
- Selected: new input is sent to the host as soon as it arrives. Without any, the last state is still repeated every
  4 ms. The scan runs until a controller connects, and while a chosen one is awaited. After that S starts it for up to
  a minute.
- Not used: a 7.5 ms Bluetooth interval, as in Pad2Link. It needs pairing, administrator rights and undocumented
  registry values. The 15 ms interval remains the largest delay that we know of.
- `Switch2VirtualController` prints the longest gap between reports, and the average delay inside this program. Neither
  includes the delay over Bluetooth or in Steam.
- Native mode is unchanged: its reports queue up, and must not be skipped.
- Measured on 2026-12-26 with one real controller, for about 15 s in each case: the average delay inside this program
  fell from 1.3 ms to 0.2 ms at about 300 reports per second, and from 2.1 ms to 0.2 ms at about 70.
- Searching made no clear difference: 256 reports per second with it and 273 without, and longest gaps near 25 ms in
  both. So stopping it is a matter of taste, not a proven gain.
- Unknown: why the report rate sometimes drops to about 70 per second. It happened with the old and the new version.
- Changed on 2026-12-27: a user felt delays of over 1 s in a Steam game, and none with a cable. We promise the host
  at most one report every 4 ms (250 per second), but replaying a recording shows that this sent 275 to 404. A host
  that reads at the promised speed would fall behind. Now reports are at least 4 ms apart and carry the newest input,
  and old input is only repeated after 16 ms. The recording showed no such delay before our program.
- Confirmed in the game the same day by one user: better, though quick presses in a row still feel slightly late.
- Replaying a recording with 322 button presses passed on all of them. The 4 ms limit adds about 1 ms on average, so
  the rest is most likely the Bluetooth interval and its gaps.
- The thread that sends input has a priority above normal. In a test program on 2026-12-27, with other threads keeping
  its only core busy, up to 37 of 280 wakes were over 4 ms late at normal priority (204 ms at most), and none above
  normal. With a free core it made no difference, so it only helps when the whole PC is busy. Not measured in a game.
- Status: passes the automated checks. The user confirmed buttons, sticks and rumble in Steam before the change of
  2026-12-27. Motion and rumble were not reported on since.

### Decision K: Play the PC's sound through the headphone jack

- Date: 2026-12-26
- Problem: over Bluetooth, Windows does not offer the controller's headphone jack as a sound device.
- Selected: an option, off at first, that copies what the default sound device plays (WASAPI loopback), compresses it
  with Opus, and sends it as described in [BLUETOOTH_PROTOCOL.md](BLUETOOTH_PROTOCOL.md). Volume 4 of 10, or -24 dB,
  at first. The sound itself is never stored; only its volume and whether it is on are, for each controller.
- The choice is remembered for each controller, and only the user changes it: a failure turns the sound off until the
  user connects it again or presses H, but not for good.
- Sound starts only if the controller says that headphones are plugged in, and stops when they are taken out.
- Delay: about 155 ms in the controller (published), and 20 to 40 ms in our buffer.
- If the link is busy, packets are left out instead of sent late. After 2 s of that, the sound stops.
- The two sound clocks differ a little, so up to 0.2% more or less sound is used to stay in step.
- Not used: a virtual sound device, which needs a kernel driver. So the PC keeps playing the sound as well.
- Not used: the controller's faster mode (about 68 ms, published), which may break up more easily. Not tried.
- Status: passes the automated checks. On 2026-12-26 one person heard smooth music for about two minutes with one
  real controller, also during rumble, and while the PC was muted. Quitting with the sound on took under a second.
- Unknown: how it sounds for longer or with a weak signal, how large the delay really is, and what it does to the
  battery.

### Decision L: An icon next to the clock

- Date: 2026-12-26
- Problem: the text menu needs a console window that stays open during play.
- Selected: a second program, `ProCon2SteamBridge`. It first shared its code with the text menu, now removed because
  the tray does the same. `Switch2VirtualController` keeps its options for testing, and prints the report rate, the
  longest gap and the delay every 10 s.
- Not used: hiding the console window, because a program cannot do that reliably in Windows Terminal.
- Only one copy runs at a time, because two would compete for controllers, ports and files. A named lock
  for the sign-in session ensures that.
- A click opens a panel that we draw ourselves with Direct2D, because a menu cannot change while it is open. Screen
  readers cannot read it, so a right-click still opens a menu with the same choices.
- Notifications only for a low battery. The panel, the colour of the icon and its tooltip show the rest.
- Start with Windows is off at first. It uses the `Run` key of the current user, with the full path in quotes.
- In the background there is no automatic Bluetooth search. It runs while a chosen controller is awaited,
  and when the panel opens: for a minute if a controller is connected, and never after the panel closes.
- The user can stop any search. This also ends the wait for chosen controllers, because each needs the search. So
  when nothing says that it searches, it does not. The next automatic search is after the panel closes or a
  controller connects.
- The text box for names is an ordinary Windows one inside our panel, so that the clipboard and other keyboards work.
- Security impact: no administrator rights and no new dependency. With Start with Windows on, any program that can
  replace ours is started at each sign-in, so a future installer should use Program Files. It is easier to forget
  that it runs, so the icon and its tooltip show when a controller is connected and when sound is on.
- Status: see the roadmap.

## 4. Architecture alternatives

If UDE cannot satisfy compatibility requirements, investigate:

1. Another Microsoft-supported virtual device architecture.
2. An appropriate existing Windows virtual USB framework after security review.
3. A documented alternative Steam-compatible device presentation.

Do not implement a custom USB host controller without a feasibility and security assessment.

## 5. Constraints

- No disabling Secure Boot.
- No disabling Memory Integrity.
- No production test-signing mode.
- No unreviewed kernel drivers.
- No hardcoded unverified protocol assumptions.
- No unnecessary third-party dependencies.
- No unsupported claims about Steam compatibility.

## 6. Decision record format

Every major decision should document:

- Decision ID
- Date
- Problem
- Alternatives
- Selected approach
- Reasoning
- Security impact
- Compatibility impact
- Evidence
- Status

## 7. Current status summary

| Area | Status |
|---|---|
| Overall architecture | Proposed |
| Development environment | User mode verified; WDK incomplete |
| Bluetooth protocol | Mostly confirmed on hardware |
| Protocol implementation | Input, motion, rumble; pairing not tried |
| UDE feasibility | Investigation required |
| Steam compatibility | Works through `usbip-win2`; long sessions not tested |
| GUI | Tray icon; WinUI app postponed |
| Driver signing | Planning |
| Security review | User-mode code read on 2026-12-27; no independent review |
