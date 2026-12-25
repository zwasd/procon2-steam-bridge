
# Switch2Windows — Build and Development Guide

## 1. Required software

### Core

- Windows 11 x64
- Visual Studio 2026 Community
- Desktop development with C++
- WinUI application development workload
- MSVC C++ x64/x86 tools
- Matching Windows 11 SDK
- Matching Windows Driver Kit
- C++ CMake tools
- Windows App SDK
- Git for Windows
- Claude Code

### Additional tools

- WinDbg
- GoogleTest
- Wireshark
- USB Device Tree Viewer
- Steam
- CMake

Verify Visual Studio, SDK and WDK compatibility before installing.

## 2. Repository setup

Create:

C:\Projects\Switch2Windows

Initialize Git:

```powershell
cd C:\Projects\Switch2Windows
git init
```

Create project directories:

```powershell
mkdir docs, src, driver, gui, tests, packaging
```

## 3. Environment verification

Open a Visual Studio Developer PowerShell terminal.

Run:

```powershell
cl
cmake --version
git --version
```

Verify:
- MSVC compiler is available.
- CMake is available.
- Git is available.
- Windows SDK is installed.
- WDK tools are available.
- WinUI 3 development is configured.

## 4. Build system

Use:
- CMake for user-mode C++ libraries and tests.
- Visual Studio/MSBuild for Windows application projects.
- WDK/MSBuild for kernel driver projects.

Do not force the kernel driver into CMake if the WDK project system is more appropriate.

## 5. First project

Create Switch2BluetoothDiagnostic.

The first application should:

1. Start successfully.
2. Initialize Windows Bluetooth APIs.
3. Discover Bluetooth devices.
4. Allow selection of a controller.
5. Display connection status.
6. Connect to the selected device.
7. Discover GATT services.
8. Discover characteristics.
9. Subscribe to supported notifications.
10. Log received reports.

Do not implement unsupported protocol assumptions.

## 6. Testing

Use GoogleTest for:
- Protocol parsing.
- Button decoding.
- Stick decoding.
- Motion processing.
- Battery processing.
- Invalid report handling.

Use hardware tests for:
- Bluetooth connection.
- Controller sleep.
- Reconnection.
- Rumble.
- USB enumeration.
- Steam compatibility.

## 7. Development workflow

For each milestone:

1. Read relevant documentation.
2. Define acceptance criteria.
3. Create an implementation plan.
4. Implement a small feature.
5. Build.
6. Run automated tests.
7. Perform hardware tests where necessary.
8. Document results.
9. Commit working changes.

## 8. First Claude Code command

After creating CLAUDE.md and the documentation files:

```powershell
cd C:\Projects\Switch2Windows
claude
```

Then ask Claude Code:

"Read CLAUDE.md and all documents in docs/. Inspect my installed development environment. Assess the architecture and identify missing dependencies. Do not write the kernel driver yet. Prepare a complete Visual Studio solution structure and implement the first C++20 Bluetooth diagnostic application only after presenting the plan."

## 9. Build verification

Every successful milestone should document:
- Build command.
- Compiler version.
- SDK version.
- WDK version where applicable.
- Test results.
- Hardware used.
- Known limitations.

## 10. Development principle

Never move to the next major milestone simply because code compiles.

The feature must pass relevant tests and meet documented acceptance criteria.
