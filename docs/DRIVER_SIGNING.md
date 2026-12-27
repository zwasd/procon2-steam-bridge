
# ProCon2 Steam Bridge — Driver Signing and Distribution

## 1. Objective

Provide a publicly distributable Windows 11 driver package without requiring users to weaken Windows security.

## 2. Development environment

During development:

- Use an isolated test PC or VM where practical.
- Use development signing for internal testing only.
- Keep production Windows security settings enabled.
- Never distribute development-signed drivers as stable releases.
- Never commit private signing credentials.

## 3. Production signing

Investigate and follow Microsoft's current driver submission and signing requirements.

Preferred process:

1. Establish publisher identity.
2. Register for Microsoft Hardware Developer Program.
3. Prepare the driver package.
4. Perform applicable HLK testing.
5. Submit through Partner Center.
6. Obtain the appropriate Microsoft production signature.
7. Verify the signed package.
8. Publish the signed release.

An EV certificate alone should not be assumed sufficient for production kernel driver signing.

## 4. Application signing

The GUI and installer need their own signing strategy.

Requirements:
- Authenticode signing.
- Trusted publisher identity.
- Timestamped signatures.
- Signed release artifacts.
- SHA-256 checksums.

Application signing does not replace kernel driver signing.

## 5. Signing key protection

- Keep private keys outside the source repository.
- Use hardware-backed storage where practical.
- Restrict signing permissions.
- Maintain signing logs.
- Never expose signing secrets to Claude Code.
- Never expose signing secrets in GitHub Actions logs.

## 6. Release package

A public release should include:

- Application installer.
- Driver package.
- Source code revision.
- Build instructions.
- SHA-256 checksums.
- SBOM.
- License information.
- Security notes.
- Known limitations.
- Uninstallation instructions.

## 7. Windows compatibility

Test:
- Secure Boot enabled.
- Memory Integrity enabled.
- Current supported Windows 11 configurations.
- Normal driver signature enforcement.
- Driver installation.
- Driver updates.
- Driver removal.

## 8. Distribution policy

Never instruct ordinary users to:
- Disable Secure Boot.
- Disable driver signature enforcement.
- Enable test-signing mode.
- Disable antivirus.
- Install unexplained certificates.
- Run unsigned kernel drivers.

## 9. Rollback

The installer must support:
- Driver removal.
- Application removal.
- Previous stable version recovery where possible.
- Restoration of application configuration.
- Clear installation error reporting.

## 10. Official references

- Microsoft Hardware Developer Program.
- Windows driver signing documentation.
- Windows Hardware Lab Kit documentation.
- Microsoft Partner Center documentation.

Recheck current Microsoft requirements before every public release.
