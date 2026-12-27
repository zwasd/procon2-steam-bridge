
# ProCon2 Steam Bridge — Claude Code Instructions

## Project identity

- Project: ProCon2 Steam Bridge
- Distribution: Public
- Source: Open source
- Target: Windows 11 x64
- Main language: C++23
- Kernel driver language: C
- GUI: C++ / WinUI 3
- AI assistant: Claude Code

## Project mission

Develop a native Windows application that connects a Nintendo Switch 2 Pro Controller over Bluetooth and presents a compatible virtual controller device to Steam.

Required features:

- Bluetooth connectivity
- Buttons and analog sticks
- Motion sensors
- HD Rumble
- Battery reporting
- Automatic reconnection
- Native Steam Switch 2 controller recognition
- Native Windows GUI
- Secure installation and removal

## Technology stack

- Visual Studio
- MSVC
- Windows 11 SDK
- Windows Driver Kit
- C++23
- C++/WinRT
- WinUI 3
- KMDF
- UdeCx (feasibility must be verified)
- CMake
- MSBuild
- GoogleTest
- GitHub Actions

## Main components

### Switch2BluetoothService
- Hosts the `src/Bluetooth` library
- Bluetooth discovery
- GATT communication
- Connection management
- Input notifications
- Output communication
- Reconnection

### Switch2Protocol
- Input report parsing
- Button decoding
- Analog stick decoding
- Motion processing
- Battery reporting
- Rumble encoding

### Switch2ControllerCore
- Unified controller state
- Input events
- State synchronization
- Feature availability

### Switch2DriverCommunication
- Restricted, versioned communication with the driver
- Input validation and access control

### Switch2UdeDriver
- Virtual USB emulation
- USB enumeration
- Interface management
- Endpoint handling
- Transfer processing
- Device lifecycle

Investigate Microsoft KMDF and UdeCx before implementation.

### Switch2ControllerManager
- WinUI 3 GUI
- Controller dashboard
- Bluetooth management
- Motion visualization
- Rumble testing
- Battery monitoring
- Diagnostics
- Settings

## Security requirements

Security is a fundamental requirement.

- Never disable Secure Boot for production.
- Never disable driver signature enforcement for production.
- Never require users to disable Memory Integrity.
- Keep Bluetooth and protocol processing in user mode.
- Minimize kernel-mode code.
- Validate every IOCTL.
- Validate all input buffers.
- Avoid arbitrary kernel memory access.
- Avoid unnecessary administrator privileges.
- Audit dependencies.
- Pin dependency versions.
- Maintain an SBOM.
- Never commit signing keys or credentials.
- Use Microsoft's supported production driver signing process.
- Provide a complete uninstaller.
- Verify application and driver updates.

## Architecture principles

- Prefer Microsoft-supported Windows frameworks.
- Avoid third-party kernel drivers unless independently reviewed.
- Do not assume generic HID emulation is sufficient for Steam compatibility.
- Do not assume UDE supports every required USB behavior.
- Verify protocol assumptions against actual hardware.
- Keep application, service and driver responsibilities separated.
- Make components independently testable.

## Steam compatibility

The ultimate goal is native Switch 2 controller recognition in Steam.

Investigate:

- USB descriptors
- VID/PID requirements
- Interface configuration
- HID report descriptors
- Vendor-specific requests
- Endpoint requirements
- Input reports
- Output reports
- Motion support
- Rumble support

A matching name or VID/PID alone does not prove compatibility.

## Development rules

1. Read project documentation before making changes.
2. Work incrementally.
3. Explain implementation plans before major changes.
4. Keep changes small and reviewable.
5. Build and test frequently.
6. Never invent undocumented protocol details.
7. Distinguish verified facts from assumptions.
8. Document unresolved questions.
9. Avoid unnecessary dependencies.
10. Do not install experimental drivers automatically.
11. Do not change Windows security settings without explicit authorization.

## First development task

Do not implement the kernel driver yet.

First:

1. Inspect the development environment.
2. Verify Visual Studio, MSVC, SDK and WDK.
3. Research Bluetooth connectivity.
4. Create the Visual Studio solution.
5. Create a C++23 Bluetooth diagnostic application.
6. Create protocol unit-test infrastructure.
7. Investigate UDE feasibility.
8. Research Steam Switch 2 compatibility.

Report:
- Environment assessment
- Architecture assessment
- Dependencies
- Project structure
- Build instructions
- Known risks
- Outstanding questions

Wait for approval before implementing the virtual USB kernel driver.
