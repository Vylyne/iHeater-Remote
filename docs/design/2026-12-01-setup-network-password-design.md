# Setup-network password (short design)

Status: draft, 2026-12-01.

## Intent

The setup network ("iHeater Remote XXXX") is open today. Anyone in range can
join it and reach the Setup page while it is up. The OLED QR code now scans
well on the bench (2026-12-01), so a Remote with a screen can carry a WPA2
password without making setup harder: the phone scans the code and joins.

## Behaviour

- Which password the setup network uses, in order:
  1. A build-time `IHEATER_AP_PASSWORD` of 8 or more characters, as today.
  2. Otherwise, if the OLED was found at boot, the device's generated
     password.
  3. Otherwise none: the network stays open, as today. Without a screen
     there is no way to read a password.
- The generated password is 12 characters from an alphabet without
  look-alikes (no 0/O, 1/l/I). It is made once, the first time the setup
  network opens with a screen, and saved in NVS (`iheater-remote`,
  key `ap-pass`), so a phone that joined before rejoins by itself.
- The 10 s BOOT hold, which already clears the login, also deletes the saved
  password. A new one is made the next time the setup network opens (after
  a restart if it is open at that moment).
- The OLED setup screen shows the password as text under the network name,
  beside the QR code, for devices that can't scan. The text-only fallback
  (QR failed) already shows it.
- `/api/auth/me` `apOpen` reports the network as it is actually running.
- The password is never logged and never returned by the web API or the
  status JSON.

## Approaches

- **Same per device, BOOT reset renews (chosen by the owner).** Phones
  rejoin by themselves; a leaked password is renewed by the BOOT hold.
- New password at every boot: rescanning every time, saved phone entries
  break. Not chosen.
- Same forever: no way to renew it short of erasing flash. Not chosen.

## Builder's calls

- The pure parts go in `lib/remote-policy/` with native tests: mapping
  random bytes to the password, and choosing which password applies
  (build-time, generated, open).
- The random bytes come from `esp_random()` after `WiFi.mode(WIFI_AP)`, so
  the radio is on and the source is truly random.
- The QR payload with a 12-character password and the longest SSID is 49
  bytes, inside the 53-byte limit.
