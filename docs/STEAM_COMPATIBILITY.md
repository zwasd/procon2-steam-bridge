
# ProCon2 Steam Bridge — Steam Compatibility Specification

## 1. Objective

Steam must identify the virtual device as a Nintendo Switch 2 Pro Controller rather than merely a generic HID gamepad or Xbox controller.

The project must investigate and reproduce the required supported device behavior.

## 2. Compatibility levels

### Level 1: Windows enumeration

- Windows detects the virtual device.
- Device interfaces enumerate.
- Device starts successfully.
- Device survives reconnection.

### Level 2: Generic HID functionality

- Buttons work.
- Analog sticks work.
- D-pad works.
- Input reports are valid.

### Level 3: Native Steam identification

- Steam detects the device.
- Steam selects its Switch 2 controller implementation.
- Steam displays the appropriate controller identity.
- Steam Input receives controller input.

### Level 4: Advanced functionality

- GL/GR buttons.
- Motion sensors.
- HD Rumble.
- Battery information where supported.
- Player indicators where supported.

A higher compatibility level must not be claimed based only on a lower level passing.

## 3. Research requirements

Investigate:
- Steam's public Switch 2 controller support.
- Steam Input device classification.
- Publicly documented device identifiers.
- USB device descriptors.
- Interface descriptors.
- HID report descriptors.
- Vendor-specific communication.
- Initialization behavior.
- Input reports.
- Output reports.
- Motion functionality.
- Rumble functionality.

Use publicly available documentation and independently verified hardware observations.

Do not assume a device name or VID/PID alone is sufficient.

## 4. Hardware validation

Test using:
- Actual Nintendo Switch 2 Pro Controller.
- Windows 11 x64.
- Current stable Steam client.
- Bluetooth connection to the physical controller.
- Virtual USB device presented to Windows.

Record:
- Windows device enumeration.
- Steam device classification.
- Input results.
- Output results.
- Error logs.
- Steam client version.
- Application version.
- Driver version.

## 5. Compatibility test cases

- Initial device enumeration.
- Steam startup with controller connected.
- Controller connection after Steam startup.
- Controller disconnect.
- Controller reconnection.
- Steam restart.
- Bluetooth adapter reset.
- Button input.
- Analog stick input.
- GL/GR input.
- Motion input.
- Rumble output.
- Battery reporting.

## 6. Acceptance criteria

Minimum native Steam compatibility:

1. Steam detects the device.
2. Steam identifies it as a Switch 2 Pro Controller.
3. Basic controller input works.
4. The device remains stable during normal use.

Advanced compatibility must be tested separately.

## 7. Important distinction

A virtual HID gamepad is not automatically a native Switch 2 controller.

A virtual USB device with matching descriptors is also not automatically compatible.

The required protocol and behavior must be verified against the actual Steam implementation and physical controller.
