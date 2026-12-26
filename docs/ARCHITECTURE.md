
# Switch2Windows — System Architecture

## 1. Architectural goals

- Native Windows implementation.
- Minimal kernel-mode code.
- Independent user-mode components.
- Clear separation of responsibilities.
- Testable modules.
- Secure communication.
- Steam-compatible virtual device.

## 2. High-level architecture

```text
Nintendo Switch 2 Pro Controller
              |
              | Bluetooth LE
              v
+-------------------------------+
| Switch2BluetoothService       |
| C++23 / User Mode             |
|                               |
| - Discovery                   |
| - GATT                        |
| - Connection management       |
| - Notifications               |
+-------------------------------+
              |
              v
+-------------------------------+
| Switch2Protocol               |
| C++23 / User Mode             |
|                               |
| - Input parsing               |
| - Motion                      |
| - Battery                     |
| - Rumble                      |
+-------------------------------+
              |
              v
+-------------------------------+
| Switch2ControllerCore         |
| C++23 / User Mode             |
|                               |
| - Controller state            |
| - Input events                |
| - Synchronization             |
+-------------------------------+
              |
              v
+-------------------------------+
| Switch2DriverCommunication    |
| User Mode                     |
|                               |
| - Restricted IPC              |
| - Validated IOCTL interface   |
+-------------------------------+
              |
              v
+-------------------------------+
| Switch2UdeDriver              |
| C / KMDF / UdeCx              |
|                               |
| - Virtual USB device          |
| - Device lifecycle            |
| - USB interfaces              |
| - Transfer handling           |
+-------------------------------+
              |
              v
       Windows USB / HID
              |
              v
          Steam Input
```

The GUI operates separately:

```text
Switch2ControllerManager
           |
           v
    Application Service
           |
           v
 Bluetooth / Controller Core
```

## 3. Component responsibilities

### Switch2BluetoothService

Owns Bluetooth communication.

The discovery and GATT code is a separate library, `src/Switch2Bluetooth`, which the service will host.
The diagnostic tool uses the same library.

Responsibilities:
- Discovery
- Connection management
- GATT communication
- Input notifications
- Output communication

### Switch2Protocol

A hardware-independent library.

Responsibilities:
- Raw report parsing
- Button decoding
- Stick decoding
- Motion decoding
- Battery processing
- Rumble encoding

### Switch2ControllerCore

Provides unified controller state.

Suggested state:
- Connection state
- Button states
- Stick positions
- Motion values
- Battery information
- Supported capabilities
- Error status

### Switch2DriverCommunication

Provides restricted communication with the virtual device.

Requirements:
- Explicit message structures
- Versioned protocol
- Input validation
- Access control
- Error handling

### Switch2UdeDriver

Implements virtual USB functionality if UDE proves suitable.

Responsibilities:
- Device lifecycle
- USB configuration
- Interface and endpoint lifecycle
- Transfer handling
- Cancellation
- Power management
- Device removal

Keep protocol interpretation out of kernel mode wherever possible.

### Switch2ControllerManager

Native WinUI 3 application.

Responsibilities:
- Dashboard
- Bluetooth management
- Controller visualization
- Configuration
- Diagnostics
- Driver installation status

### What exists today

The service, our own driver and the WinUI application are postponed. Until then:

- `src/Switch2Tray`: the icon next to the clock and its panel. Only what the user sees and clicks.
- `src/Switch2Sessions`: finds, connects and remembers controllers, and serves each one through USB/IP. It knows nothing
  about the user interface.
- `src/Switch2Emulation`: the virtual controller as a USB host sees it.
- `src/Switch2Audio`: the PC's sound for the headphone jack.
- `src/Switch2Common`: what the programs and `Switch2Sessions` share.
- `tools`: command line programs for testing, and `check.ps1`.

Every build puts the three programs in its `bin` folder, such as `build\release\bin`.

## 4. Threading


Separate:
- Bluetooth event handling
- Report processing
- Controller state management
- Driver communication
- GUI updates

Use asynchronous Windows APIs for Bluetooth.

Avoid blocking the UI thread and unnecessary shared mutable state.

## 5. Logging

Use structured logging.

Log:
- Application startup
- Bluetooth discovery
- Connection state
- Protocol initialization
- Driver state
- USB enumeration
- Errors
- Disconnects

Do not log secrets or signing credentials.

## 6. Failure handling

Handle:
- Bluetooth unavailable
- Controller not found
- GATT communication failure
- Malformed reports
- Driver unavailable
- USB enumeration failure
- Steam not running
- Controller sleep
- Bluetooth adapter reset
- Application termination

Malformed input must never cause a kernel crash.

## 7. Architectural constraints

- No custom kernel Bluetooth implementation.
- No unnecessary third-party kernel dependencies.
- No unverified USB emulation assumptions.
- No hardcoded undocumented controller protocol.
- No unsupported Steam integration assumptions.

## 8. Verification

Before full implementation, demonstrate:
1. Bluetooth connection.
2. Successful report reception.
3. Protocol parsing.
4. Virtual USB feasibility.
5. Steam identification.
