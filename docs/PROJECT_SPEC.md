
# ProCon2 Steam Bridge — Project Specification

## 1. Overview

ProCon2 Steam Bridge is an independent, open-source Windows 11 application and virtual device driver project.

Its purpose is to connect a Nintendo Switch 2 Pro Controller over Bluetooth and expose a compatible controller device to Windows and Steam.

## 2. Target platform

| Requirement | Target |
|---|---|
| Operating system | Windows 11 |
| Architecture | x64 |
| Application | Native desktop |
| Main language | C++23 |
| Driver language | C |
| GUI | WinUI 3 |
| Bluetooth | BLE / GATT |
| Virtual USB | KMDF / UdeCx investigation |
| Distribution | Public |
| Source | Open source |

## 3. Controller features

### Input
- A, B, X and Y
- D-pad
- L and R
- ZL and ZR
- Left and right analog sticks
- Stick clicks
- Plus and Minus
- Home and Capture
- GL and GR
- Additional supported buttons discovered during protocol research

### Motion
- Gyroscope
- Accelerometer
- Sensor calibration where supported
- Motion data reporting
- Sensor diagnostics

### Rumble
- HD Rumble
- Vibration output
- Rumble testing
- Output synchronization

### Battery
- Battery percentage
- Charging status where available
- Battery notifications
- Battery diagnostics

## 4. Bluetooth service

Use Windows Bluetooth LE and GATT APIs.

Responsibilities:
- Discover the controller.
- Pair and connect.
- Discover GATT services.
- Discover characteristics.
- Subscribe to notifications.
- Receive controller reports.
- Send supported output commands.
- Handle disconnections.
- Support reconnection.

Do not assume protocol details before examining hardware and reliable documentation.

## 5. Protocol engine

Implement a separate C++ library.

Responsibilities:
- Parse raw reports.
- Decode buttons.
- Decode analog sticks.
- Decode motion data.
- Decode battery information.
- Encode rumble output.
- Handle protocol initialization.
- Validate report sizes and contents.

Requirements:
- Bounds checking.
- Unit tests.
- Diagnostic logging.
- Documented protocol structures.
- Safe handling of malformed reports.

## 6. Virtual USB driver

Investigate Microsoft UDE and UdeCx.

Research:
- Virtual USB host-controller integration.
- Device enumeration.
- USB descriptors.
- Composite interfaces.
- HID functionality.
- Vendor-specific requests.
- Control transfers.
- Interrupt transfers.
- Endpoint lifecycle.
- Device removal and reconnection.

Do not begin full driver development until a proof of concept demonstrates the required capabilities.

If UDE cannot satisfy the requirements, investigate supported alternatives.

## 7. Windows GUI

Application name: Switch2ControllerManager.

Use C++ and WinUI 3.

### Dashboard
- Connection status
- Battery status
- Driver status
- Steam compatibility status
- Bluetooth information

### Controller page
- Button visualization
- D-pad visualization
- Analog stick visualization
- Live input display

### Motion page
- Gyroscope values
- Accelerometer values
- Motion graphs
- Sensor calibration

### Rumble page
- Vibration test
- Intensity controls
- Rumble diagnostics

### Settings page
- Bluetooth management
- Automatic reconnection
- Application preferences
- Driver configuration
- Startup behavior

### Diagnostics page
- Connection logs
- Protocol logs
- USB enumeration information
- Driver diagnostics
- Error reports

## 8. Steam integration

The finished device must be recognized by Steam as a Nintendo Switch 2 Pro Controller.

Verify:
- Steam detects the device.
- Correct controller type is selected.
- Buttons work.
- Sticks work.
- GL/GR buttons work.
- Motion works where supported.
- Rumble works.
- Reconnection works.

Generic gamepad recognition does not count as successful native Switch 2 integration.

## 9. Installation and removal

The final product should provide:
- Signed application installer.
- Properly signed driver package.
- Device installation.
- Driver installation status.
- Clean uninstallation.
- Device removal.
- Service cleanup.
- Configuration cleanup.
- Recovery and rollback.

## 10. Acceptance criteria

Version 1.0 must demonstrate:

1. Stable Bluetooth connection.
2. Correct controller input.
3. Verified motion functionality.
4. Verified rumble output.
5. Battery reporting where available.
6. Correct virtual USB enumeration.
7. Steam Switch 2 identification.
8. Reliable installation.
9. Reliable removal.
10. Production driver signing.
11. Security review.
12. Public documentation.
