# Switch2Windows — Coding Standards

## Language

- User-mode code is C++23, built with `/std:c++23` and MSVC 14.52 or later.
- Do not use `/std:c++latest`. Use only C++23 features that pass the checks below.
- The kernel driver is C and follows Microsoft's WDK conventions, not this document's C++ rules.

## Checks

Run everything, in parallel:

```powershell
.\tools\check.ps1
```

Run one check with `-Step`, or reformat the code with `-Fix`:

```powershell
.\tools\check.ps1 -Step asan
.\tools\check.ps1 -Fix
```

- `format`: clang-format makes no changes.
- `debug`, `release`: builds with `/W4 /WX`, then runs the unit tests.
- `asan`: runs the unit tests with AddressSanitizer.
- `analyze`: MSVC static analysis (`/analyze`).
- `tidy`: clang-tidy, with every finding treated as an error.
- `fuzz`: feeds changing input to the parsers for 20 seconds, with AddressSanitizer. Use `-FuzzSeconds` for longer.

Logs are in `build\logs`. There is no CI for now, so run this before every merge.

## Errors

- Expected failures, such as malformed data or a missing controller, return `std::expected`.
- Windows APIs throw `winrt::hresult_error`. Catch it inside `Switch2Bluetooth` and return a
  `BluetoothError` instead.
- Do not ignore an error silently. If there is nothing useful to do, say why in a comment.

## Data from outside the program

- Treat Bluetooth, USB, file and IPC data as untrusted.
- Pass it as `std::span<const std::byte>`, and check its length before reading.
- Every parser needs tests for valid, truncated and unexpected input.
- Every parser also needs to be called from a fuzz target in `fuzz/`. If fuzzing finds a crash, fix it and copy the
  input from `build\fuzz\crashes` to `fuzz/corpus/<target>` with a name that says what it shows. The unit
  tests replay that folder. Seeds must be made up: no real addresses, serial numbers or keys.
- Standard library bounds checks (`_MSVC_STL_HARDENING`) stay on in every build. They are a
  safety net, not a replacement for checking lengths.
- Do not log Bluetooth addresses in full unless the user asks.

## Ownership

- Use RAII. Avoid `new`, `delete` and owning raw pointers.
- Data used by a Windows callback must be owned by a `std::shared_ptr`, because a callback can
  still be running after it is unregistered.

## Names

- Types, functions and enum values: `PascalCase`
- Variables and parameters: `camelCase`
- Private members: `camelCase_`
- Constants: `kPascalCase`
- Namespaces and file names: `lower_case`
- Each folder has its own namespace, such as `switch2::sessions` for `src/Switch2Sessions`. A test uses the
  namespace of the code it tests.

## Turning off a check

- Keep it as narrow as possible: one line, then one folder, then the whole project.
- Always write the reason next to it.
