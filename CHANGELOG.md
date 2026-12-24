# Changelog

Installers are under [Releases](https://github.com/srxnvseid/goodbyedpi-pc/releases).

## 0.1.3 (2026-12-25)

- New versions download in the background, and the app says **Ready to install**. Settings → Updates → **Download updates automatically** turns it off. A failed download is tried again later
- A finished download is used again if you put off the installation
- A message says when the app was updated
- **Report a problem** and **Share the app** on the home screen
- Encrypted DNS tries a second connection before plain DNS is used. Some blocked sites could get a wrong address when many lookups came at once
- This update sets everyone's mode to **Auto**, once. You can choose another one again in Settings
- The privacy policy now says that new versions download by themselves, so the app asks you to accept it again

## 0.1.2 (2026-12-25)

- Updates download many times faster on networks where GitHub is slow: the file comes in 8 parts at once. A dropped part goes on where it stopped

## 0.1.1 (2026-12-25)

- The installer puts an icon on the desktop. Untick it during the installation if you do not want one
- Opening the app again while it runs brings its window to the front. It could open behind other windows

## 0.1.0 (2026-12-25)

First version. Matches GoodbyeDPI Android 0.6.1.

- The Android app's engine, on Windows: the same modes, Auto by default, a mode remembered for each network
- Encrypted DNS, with plain DNS as backup
- A small window at the bottom right, an icon next to the clock, and a start with Windows
- Programs that connect without protection
- Updates with a checksum check, going back to an earlier version, and messages from the developer
- Notices the original GoodbyeDPI service and asks before stopping it
- Azerbaijani, English and Russian, with terms of use and a privacy policy
