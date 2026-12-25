
# Switch2Windows — Technical Decisions

## 1. Project status

Status: Architecture planning.

No complete Bluetooth implementation or virtual USB driver is assumed to exist.

All unverified assumptions must be investigated.

## 2. Confirmed project decisions

| Decision | Selection |
|---|---|
| Project name | Switch2Windows |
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

Status: Requires hardware investigation.

### Decision D: GUI communication

Preferred approach: Restricted local IPC between the GUI and controller service.

Evaluate named pipes or another suitable Windows IPC mechanism.

Status: Proposed.

### Decision E: Production signing

Preferred approach: Microsoft Hardware Developer Program and applicable production dashboard signing, with HLK testing where required.

Status: Requires confirmation against the final driver package and current Microsoft requirements.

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
| Bluetooth protocol | Investigation required |
| Protocol implementation | Not started |
| UDE feasibility | Investigation required |
| Steam compatibility | Not proven |
| GUI | Not started |
| Driver signing | Planning |
| Security review | Not started |
