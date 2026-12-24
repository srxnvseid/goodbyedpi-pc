<img src="docs/images/logo.svg" width="96" alt="GoodbyeDPI logo">

# GoodbyeDPI PC

English | [Azərbaycanca](README.az.md) | [Русский](README.ru.md)

Open blocked sites and apps on Windows with one **ON / OFF** button. No account and no VPN server: everything runs on
your computer. It is the desktop version of [GoodbyeDPI Android](https://github.com/srxnvseid/goodbyedpi-android), with the
same engine, modes and settings, and is based on [GoodbyeDPI](https://github.com/ValdikSS/GoodbyeDPI) by ValdikSS.
Free and open source. See what changed in the [changelog](CHANGELOG.md).

By **[@srxnvseid](https://github.com/srxnvseid)** (Said Sarukhanov · [GitHub](https://github.com/srxnvseid) · [LinkedIn](https://www.linkedin.com/in/srxnvseid))

<p align="center">
<img src="docs/images/home-en.png" width="250" alt="Home: protection is on">
<img src="docs/images/settings-en.png" width="250" alt="Settings">
<img src="docs/images/updates-en.png" width="250" alt="Updates">
</p>

## What it does

- Hides the site name from filters by splitting the first packet of each connection, with a decoy packet where it is needed. The pattern changes on every connection.
- Finds the mode that works on each network, remembers it, and checks again when the network changes.
- Encrypts DNS lookups (Cloudflare or Google), so the provider cannot read or fake them. If those are blocked, it uses Yandex, Quad9 or OpenDNS on ports that networks rarely intercept, with backup servers.
- Refuses QUIC (UDP port 443), so browsers and YouTube use normal HTTPS, which can be unblocked.
- Sits next to the clock, in a small window at the bottom right, and can start with Windows.
- Shows new versions and messages from the developer.

## Install

1. Download `GoodbyeDPI-PC-Setup` from the [latest release](https://github.com/srxnvseid/goodbyedpi-pc/releases/latest).
2. Run it. Windows asks for an administrator once, because the engine is a Windows service.
3. Read and accept the terms and the privacy policy, then click the large round button.

Windows may say "Windows protected your PC", because the installer is not signed yet. Compare its SHA-256 with
`SHA256SUMS.txt` in the release, then choose **More info** and **Run anyway**. Windows 10 (1809 or newer) and 11, 64-bit Intel or AMD.

## Before you use it

- **Antivirus programs** may warn about WinDivert, the network driver the app uses. The file is the original one, signed by its maker.
- **Games with anti-cheat** may refuse to start while the driver is loaded. Turn protection off before you play them.
- **Only one program of this kind at a time.** If the original GoodbyeDPI runs as a Windows service, the app explains the conflict and offers to stop it. It never does so without asking.
- **It is not a VPN.** Sites still see your real address, and sites that block your country themselves stay closed.

## If a site does not open

Try another mode in **Settings → Connection**. It is used at once.

| Mode | What it does |
|---|---|
| **Auto** (default) | Opens eight well-known sites, finds the mode below that works on this network, and remembers it |
| **Standard** | Cuts the first packet inside the site name, splits the handshake into two records, sends the first part out of order, and adds a decoy packet |
| **Fast** | The two splits only. Nothing waits, so pages start sooner |
| **Alternative** | Standard without the decoy. For when the Google app, video or some sites still fail |
| **Classic** | What the first Android version did, the same as `-9` of the original GoodbyeDPI |
| **Custom** | Your own values, under Advanced |

If some sites cannot be found at all, choose another **backup DNS server**. If an app is slow, use Auto or Fast, or add it to
**Apps without protection**. If a site near you fails only in Standard or Classic, choose Custom and a fake packet TTL of 5 or 6. If nothing helps, open **Settings → Advanced → Diagnostic report**, read it, and add it to an
[issue](https://github.com/srxnvseid/goodbyedpi-pc/issues). It lists no sites, apps or addresses.

## Differences from Android

- Settings that belong to a phone (Quick Settings tile, Always-on VPN, battery) do not exist here.
- Protection covers web traffic: TCP ports 80, 443, 8443, 2053, 2083, 2087 and 2096, and all DNS lookups. Everything else, and your local network, is left alone.
- Connections that were open before you turned protection on stay as they are.
- A new mode is used at once, without turning protection off and on.

## Privacy

The app collects nothing about you. There is no account, no server of ours and no statistics.

[Privacy policy](app/goodbyedpi_pc/legal/privacy.en.md) · [Terms of use](app/goodbyedpi_pc/legal/terms.en.md) · [Security](SECURITY.md)

## Build from source

See [docs/BUILD.md](docs/BUILD.md).

<a id="credits"></a>
## Contributors and credits

This app exists because of the people who built the projects before it.

### 1. The root project: [ValdikSS/GoodbyeDPI](https://github.com/ValdikSS/GoodbyeDPI)
The original Windows program, and the `-9` preset that Classic follows. Created by **[@ValdikSS](https://github.com/ValdikSS)**, [@EgorWeders](https://github.com/EgorWeders), [@eltociear](https://github.com/eltociear) (Ikko Eltociear Ashimine), [@KOLANICH](https://github.com/KOLANICH), [@pash7ka](https://github.com/pash7ka) (Pavel Rubin), [@divinenickname](https://github.com/divinenickname) (Alexander Ilinykh), [@AmanUllahYasir](https://github.com/AmanUllahYasir) (Aman Ullah Yasir), [@Sovenok-Hacker](https://github.com/Sovenok-Hacker) (Artem), [@glvoff](https://github.com/glvoff) (JijogBf), [@LiviaMedeiros](https://github.com/LiviaMedeiros), [@binbonn](https://github.com/binbonn) (Ozkan), [@r4sas](https://github.com/r4sas) (R4SAS), [@RknMustDie512](https://github.com/RknMustDie512), [@Viktor45](https://github.com/Viktor45), [@VladWinner](https://github.com/VladWinner) (Vlad), [@alisharifi76](https://github.com/alisharifi76), [@beatcracker](https://github.com/beatcracker), [@mdashlw](https://github.com/mdashlw), [@msekmfb](https://github.com/msekmfb), `drogga`, `mohadangKim`.

### 2. Splitting and decoys without root: [hufrea/byedpi](https://github.com/hufrea/byedpi)
The ideas behind the decoy packet and the reversed order. **[@hufrea](https://github.com/hufrea)**, [@dartvader316](https://github.com/dartvader316), [@magras](https://github.com/magras), [@dovecoteescapee](https://github.com/dovecoteescapee), [@Lurker00](https://github.com/Lurker00), [@lufog](https://github.com/lufog), [@cerg2010cerg2010](https://github.com/cerg2010cerg2010), [@EgorKin](https://github.com/EgorKin), [@eltociear](https://github.com/eltociear), [@vladiscripts](https://github.com/vladiscripts), [@simwin](https://github.com/simwin), [@gxosty](https://github.com/gxosty), [@trevarj](https://github.com/trevarj), [@NullVerdict](https://github.com/NullVerdict), [@a-mertdincer](https://github.com/a-mertdincer), [@daniliammo](https://github.com/daniliammo), [@Trigger239](https://github.com/Trigger239), [@alexax66](https://github.com/alexax66).

### 3. The network driver: [basil00/WinDivert](https://github.com/basil00/WinDivert)
**[@basil00](https://github.com/basil00)** and contributors. It hands the packets to the engine.

### 4. epoll for Windows: [piscisaureus/wepoll](https://github.com/piscisaureus/wepoll)
**[@piscisaureus](https://github.com/piscisaureus)** (Bert Belder) and contributors.

### 5. The Android app: [srxnvseid/goodbyedpi-android](https://github.com/srxnvseid/goodbyedpi-android)
**[@srxnvseid](https://github.com/srxnvseid)** (Said Sarukhanov). The engine, the modes and the design of this app come from there.
On Android it also stands on [heiher/hev-socks5-tunnel](https://github.com/heiher/hev-socks5-tunnel), which the PC version does not need: **[@heiher](https://github.com/heiher)**, [@WankkoRee](https://github.com/WankkoRee), [@nange](https://github.com/nange), [@heiby](https://github.com/heiby), [@pronebird](https://github.com/pronebird), [@eGavr](https://github.com/eGavr), [@hossinasaadi](https://github.com/hossinasaadi), [@yiguodev](https://github.com/yiguodev), [@xz-dev](https://github.com/xz-dev), [@Daemooon](https://github.com/Daemooon), [@dovecoteescapee](https://github.com/dovecoteescapee), [@ihipop](https://github.com/ihipop), [@popsiclelmlm](https://github.com/popsiclelmlm), [@mmjvox](https://github.com/mmjvox), [@simplerick-simplefun](https://github.com/simplerick-simplefun), [@sskaje](https://github.com/sskaje), [@xiguagua](https://github.com/xiguagua), [@yujinpan](https://github.com/yujinpan), [@zheshinicheng](https://github.com/zheshinicheng), [@bitmold](https://github.com/bitmold), [@codewithtamim](https://github.com/codewithtamim), [@SaeedDev94](https://github.com/SaeedDev94), [@Plangto](https://github.com/Plangto), [@meenbeese](https://github.com/meenbeese), [@OfficialKatana](https://github.com/OfficialKatana), [@EbrahimTahernejad](https://github.com/EbrahimTahernejad), [@acidroper](https://github.com/acidroper), [@bazuchan](https://github.com/bazuchan), [@fwx](https://github.com/fwx).

The window is made with [Qt](https://www.qt.io) and [Python](https://www.python.org).

## License

[MIT](LICENSE). Other people's software in the app: [docs/THIRD-PARTY.md](docs/THIRD-PARTY.md) and [NOTICE](NOTICE).
