
# ProCon2 Steam Bridge — Development Roadmap

## Current milestone: a simple program for Steam

Chosen on 2026-12-26. An icon next to the clock finds controllers, lets the user pick them, and shows
it to Steam through `usbip-win2`.

- Done: Steam support for buttons, sticks, motion and rumble; reconnection with the sync button; picking a
  controller, tried with a real one.
- Done, tried with one real controller: a list of saved controllers, battery and firmware information, and searching
  on request, all on one page. Written but not tried: several controllers at once.
- Done, tried with one real controller: the battery level next to each controller, and the PC's sound through the
  headphone jack as an option, without pairing. Long sessions with sound are not tried.
- Written but not tried with a real low battery: a warning on the page and a Windows notification at about 11%.
- Done, tried with one real controller: `ProCon2SteamBridge`, an icon next to the clock. It replaced the text menu, which
  is removed.
- Done, tried with one real controller: headphone sound comes back on for a controller that had it on.
- Done, tried with one real controller: a live panel for the tray icon, and an option to start with Windows.
- Done, tried with one real controller: a panel like the Bluetooth one of Windows, with your controllers and
  new ones, names, and a search that can be stopped.
- Optional: reconnecting with any other button. It needs pairing, which is not tried yet and replaces the
  console's pairing. The risks are in [SECURITY.md](SECURITY.md).
- Postponed: the WinUI app, the background service, our own driver and the installer. The phases below are the
  long-term plan.

## Phase 0 — Environment preparation

Tasks:
- Install Visual Studio.
- Install MSVC.
- Install Windows SDK.
- Install matching WDK.
- Install CMake.
- Install Git.
- Install Claude Code.
- Install WinDbg.
- Create GitHub repository.
- Create initial documentation.

Deliverable: Working development environment.

Exit criteria:
- MSVC compiles C++23.
- CMake works.
- Git works.
- WDK tools are available.
- Claude Code can read project documentation.

## Phase 1 — Bluetooth investigation

Tasks:
- Discover controller.
- Inspect Bluetooth advertising.
- Pair with controller.
- Connect using Windows Bluetooth APIs.
- Discover GATT services.
- Discover characteristics.
- Subscribe to notifications.
- Record raw reports.
- Investigate supported output commands.

Deliverable: Switch2BluetoothDiagnostic.

Exit criteria:
- Controller connection works.
- Raw reports are received.
- Connection status is reliable.
- Reports can be saved for analysis.

No kernel driver required.

## Phase 2 — Protocol implementation

Tasks:
- Implement report parsing.
- Decode buttons.
- Decode analog sticks.
- Investigate motion reports.
- Investigate battery information.
- Investigate rumble output.
- Implement unit tests.
- Document verified report formats.

Deliverable: Switch2Protocol.

Exit criteria:
- Valid reports decode correctly.
- Invalid reports are safely rejected.
- Automated tests pass.

## Phase 3 — Virtual USB feasibility

Tasks:
- Study Microsoft UDE architecture.
- Study UdeCx requirements.
- Build a minimal UDE proof of concept.
- Enumerate a virtual USB device.
- Test multiple interfaces.
- Test standard HID behavior.
- Investigate vendor-specific requests.
- Investigate required endpoint behavior.
- Verify Steam requirements.

Deliverable: Switch2UdePrototype.

Exit criteria:
A documented feasibility assessment and working prototype.

Decision gate:
If UDE cannot satisfy the requirements, investigate supported alternatives before proceeding.

## Phase 4 — Steam compatibility

Tasks:
- Study Steam Switch 2 support.
- Identify required device descriptors.
- Investigate interface configuration.
- Investigate required USB requests.
- Implement required input reports.
- Implement output report handling.
- Test with Steam.
- Document unsupported features.

Deliverable: Switch2SteamCompatibilityPrototype.

Exit criteria:
Steam identifies the device as a Switch 2 controller and basic input works.

## Phase 5 — Complete controller functionality

Tasks:
- Full button support.
- Analog stick support.
- Motion support.
- HD Rumble.
- Battery reporting.
- Connection recovery.
- Sleep and wake handling.
- Player indicators where supported.

Deliverable: Feature-complete controller backend.

## Phase 6 — GUI application

Tasks:
- Build WinUI 3 application.
- Dashboard.
- Bluetooth management.
- Controller visualization.
- Motion graphs.
- Rumble testing.
- Battery display.
- Configuration.
- Diagnostics.
- Driver installation status.

Deliverable: Switch2ControllerManager.

## Phase 7 — Installer and security

Tasks:
- Driver package.
- Application installer.
- Uninstaller.
- Driver signing preparation.
- Microsoft Partner Center setup.
- HLK evaluation.
- Dependency auditing.
- SBOM generation.
- Static analysis.
- Driver Verifier.
- Security review.

Deliverable: Release candidate.

## Phase 8 — Public beta

Tasks:
- Publish source.
- Publish documentation.
- Publish signed release candidate.
- Recruit testers.
- Collect diagnostic reports.
- Resolve compatibility problems.
- Track vulnerabilities.

Deliverable: Public beta.

## Phase 9 — Version 1.0

Requirements:
- Verified Steam compatibility.
- Stable Bluetooth.
- Verified controller inputs.
- Verified motion and rumble.
- Battery support where available.
- Secure installation.
- Production driver signing.
- Complete documentation.
- Public vulnerability reporting.
- Reproducible build instructions.

Deliverable: ProCon2 Steam Bridge 1.0.

## Release policy

Do not skip feasibility milestones.

Do not label unverified features as supported.

Do not release development-signed kernel drivers as production releases.
