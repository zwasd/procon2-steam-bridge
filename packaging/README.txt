ProCon2 Steam Bridge

A Windows 11 tray tool that connects a Nintendo Switch 2 Pro Controller over
Bluetooth and shows it to Steam as a wired one.

Not affiliated with Nintendo or Valve. This is an early version.


You also need usbip-win2
------------------------

It is a separate driver, and it is not included. It has known problems:

- It can crash Windows. Save your work first.
- PCs that start Windows from a USB disk may no longer start.
- Any program on the PC can use it to add USB devices.

If you accept that:

1. Create a restore point.
2. Download USBip-0.9.8.1-x64.exe from
   https://github.com/vadimgrn/usbip-win2/releases/tag/v.0.9.8.1
3. Install it, and restart Windows.

Leave Secure Boot and Memory Integrity on. Neither program needs them off.


Start
-----

1. Start ProCon2SteamBridge.exe, or use the Start menu if you installed it.
   A panel opens next to the clock.
2. Hold the controller's sync button until the lights sweep.
3. Click your controller in the panel. It then appears in Steam.

If the panel is closed, click the icon next to the clock. It may be behind the
small arrow. Right-click the icon to quit.


Remove
------

Installed: use Windows Settings, Apps, Installed apps. It asks whether to
delete your saved controllers too.

From the zip file: turn off Start with Windows in the panel's Settings, quit the
program and delete its folder. Your saved controllers are in
%LOCALAPPDATA%\ProCon2SteamBridge, which you can delete as well.

usbip-win2 has its own entry under Installed apps. Restart Windows afterwards.


Licences: LICENSE.txt and THIRD_PARTY_NOTICES.txt
