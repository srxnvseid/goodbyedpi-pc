<img src="docs/images/logo.svg" width="96" alt="GoodbyeDPI loqosu">

# GoodbyeDPI PC

[English](README.md) | Azərbaycanca | [Русский](README.ru.md)

Bloklanmış saytları və proqramları Windows-da bir **AÇ / BAĞLA** düyməsi ilə açın. Hesab və VPN serveri yoxdur: hər şey öz
kompüterinizdə işləyir. Bu, [GoodbyeDPI Android](https://github.com/srxnvseid/goodbyedpi-android) tətbiqinin kompüter
versiyasıdır: mühərrik, rejimlər və ayarlar eynidir. ValdikSS-in [GoodbyeDPI](https://github.com/ValdikSS/GoodbyeDPI)
layihəsinə əsaslanır. Pulsuz və açıq mənbəlidir. Dəyişikliklər: [changelog](CHANGELOG.md).

Müəllif: **[@srxnvseid](https://github.com/srxnvseid)** (Said Sarukhanov · [GitHub](https://github.com/srxnvseid) · [LinkedIn](https://www.linkedin.com/in/srxnvseid))

<p align="center">
<img src="docs/images/home-az.png" width="250" alt="Əsas ekran: qoruma açıqdır">
<img src="docs/images/settings-az.png" width="250" alt="Ayarlar">
<img src="docs/images/updates-az.png" width="250" alt="Yeniləmələr">
</p>

## Nə edir

- Hər əlaqənin ilk paketini bölərək saytın adını filtrlərdən gizlədir, lazım olanda yalançı paket əlavə edir. Bölünmə hər əlaqədə dəyişir.
- Hər şəbəkədə işləyən rejimi tapır, yadda saxlayır və şəbəkə dəyişəndə yenidən yoxlayır.
- DNS sorğularını şifrələyir (Cloudflare və ya Google), provayder onları oxuya və ya dəyişdirə bilmir. Onlar bloklanıbsa, Yandex, Quad9 və ya OpenDNS istifadə olunur.
- QUIC-dən (UDP 443) imtina edir ki, brauzerlər və YouTube adi HTTPS işlətsin; onu blokdan çıxarmaq mümkündür.
- Saatın yanında, ekranın sağ altında kiçik pəncərədə işləyir və Windows ilə birlikdə başlaya bilər.
- Yeni versiyaları və müəllifin mesajlarını göstərir.

## Quraşdırma

1. [Son versiyadan](https://github.com/srxnvseid/goodbyedpi-pc/releases/latest) `GoodbyeDPI-PC-Setup` faylını yükləyin.
2. Faylı açın. Mühərrik Windows xidməti olduğu üçün Windows bir dəfə administrator icazəsi istəyir.
3. Şərtləri və məxfilik siyasətini oxuyub qəbul edin, sonra böyük dairəvi düyməni klikləyin.

Quraşdırıcı hələ imzalanmadığı üçün Windows "Windows protected your PC" yaza bilər. SHA-256 kodunu buraxılışdakı
`SHA256SUMS.txt` ilə tutuşdurun, sonra **More info** və **Run anyway** seçin. Windows 10 (1809 və yeni) və 11, 64 bit Intel və ya AMD.

## İstifadədən əvvəl

- **Antiviruslar** proqramın işlətdiyi WinDivert şəbəkə sürücüsü haqqında xəbərdarlıq edə bilər. Fayl orijinaldır, onu hazırlayan imzalayıb.
- **Hiyləyə qarşı qoruması olan oyunlar** sürücü yüklü olanda açılmaya bilər. Onlardan əvvəl qorumanı bağlayın.
- **Eyni vaxtda bu növ yalnız bir proqram.** Orijinal GoodbyeDPI Windows xidməti kimi işləyirsə, proqram bunu izah edir və dayandırmağı təklif edir. Soruşmadan heç vaxt dayandırmır.
- **VPN deyil.** Saytlar həqiqi ünvanınızı yenə görür, ölkənizi özü bloklayan saytlar isə bağlı qalır.

## Sayt açılmırsa

**Ayarlar → Qoşulma** bölməsində başqa rejim seçin. O, dərhal işə düşür.

| Rejim | Nə edir |
|---|---|
| **Avto** (əvvəlcədən seçilib) | Səkkiz məşhur saytı açır, bu şəbəkədə işləyən rejimi tapır və yadda saxlayır |
| **Standart** | İlk paketi sayt adının ortasından kəsir, şifrəli salamlaşmanı iki yerə bölür, birinci hissəni sonra göndərir və yalançı paket əlavə edir |
| **Sürətli** | Yalnız iki bölmə. Gözləmə yoxdur, səhifələr tez açılır |
| **Alternativ** | Yalançı paketsiz Standart. Google tətbiqi, video və ya bəzi saytlar açılmayanda |
| **Klassik** | İlk Android versiyasının etdiyi, orijinal GoodbyeDPI-ın `-9` rejimi ilə eyni |
| **Fərdi** | Əlavə ayarlardakı öz dəyərləriniz |

Bəzi saytlar ümumiyyətlə tapılmırsa, başqa **ehtiyat DNS serveri** seçin. Proqram yavaşdırsa, Avto və ya Sürətli rejimi seçin,
yaxud onu **Qorumasız tətbiqlər** siyahısına əlavə edin. Yaxınlıqdakı sayt yalnız Standart və ya Klassik rejimdə açılmırsa, Fərdi rejimi seçib saxta paketin TTL dəyərini 5 və ya 6 edin. Heç nə kömək etmirsə, **Ayarlar → Əlavə ayarlar → Diaqnostika hesabatı**
açın, oxuyun və [issue](https://github.com/srxnvseid/goodbyedpi-pc/issues) yazıb əlavə edin. Orada saytlar, proqramlar və ünvanlar yoxdur.

## Android-dən fərqləri

- Telefona aid ayarlar (sürətli ayarlar düyməsi, həmişə açıq VPN, batareya) burada yoxdur.
- Qoruma veb trafikini əhatə edir: TCP 80, 443, 8443, 2053, 2083, 2087, 2096 portları və bütün DNS sorğuları. Qalanlarına və yerli şəbəkəyə toxunulmur.
- Qorumadan əvvəl açılmış əlaqələr olduğu kimi qalır.
- Yeni rejim qorumanı bağlayıb açmadan dərhal işə düşür.

## Məxfilik

Proqram haqqınızda heç nə toplamır. Hesab, bizə məxsus server və statistika yoxdur.

[Məxfilik siyasəti](app/goodbyedpi_pc/legal/privacy.az.md) · [İstifadə şərtləri](app/goodbyedpi_pc/legal/terms.az.md) · [Təhlükəsizlik](SECURITY.md)

<a id="credits"></a>
## İştirakçılar və təşəkkürlər

Bu proqram ondan əvvəlki layihələri quran insanların sayəsində mövcuddur.

### 1. Kök layihə: [ValdikSS/GoodbyeDPI](https://github.com/ValdikSS/GoodbyeDPI)
Orijinal Windows proqramı və Klassik rejimin təkrarladığı `-9` seçimi. Yaradıcısı və iştirakçıları: **[@ValdikSS](https://github.com/ValdikSS)**, [@EgorWeders](https://github.com/EgorWeders), [@eltociear](https://github.com/eltociear) (Ikko Eltociear Ashimine), [@KOLANICH](https://github.com/KOLANICH), [@pash7ka](https://github.com/pash7ka) (Pavel Rubin), [@divinenickname](https://github.com/divinenickname) (Alexander Ilinykh), [@AmanUllahYasir](https://github.com/AmanUllahYasir) (Aman Ullah Yasir), [@Sovenok-Hacker](https://github.com/Sovenok-Hacker) (Artem), [@glvoff](https://github.com/glvoff) (JijogBf), [@LiviaMedeiros](https://github.com/LiviaMedeiros), [@binbonn](https://github.com/binbonn) (Ozkan), [@r4sas](https://github.com/r4sas) (R4SAS), [@RknMustDie512](https://github.com/RknMustDie512), [@Viktor45](https://github.com/Viktor45), [@VladWinner](https://github.com/VladWinner) (Vlad), [@alisharifi76](https://github.com/alisharifi76), [@beatcracker](https://github.com/beatcracker), [@mdashlw](https://github.com/mdashlw), [@msekmfb](https://github.com/msekmfb), `drogga`, `mohadangKim`.

### 2. Root-suz bölmə və yalançı paket: [hufrea/byedpi](https://github.com/hufrea/byedpi)
Yalançı paketin və tərs ardıcıllığın ideyaları. **[@hufrea](https://github.com/hufrea)**, [@dartvader316](https://github.com/dartvader316), [@magras](https://github.com/magras), [@dovecoteescapee](https://github.com/dovecoteescapee), [@Lurker00](https://github.com/Lurker00), [@lufog](https://github.com/lufog), [@cerg2010cerg2010](https://github.com/cerg2010cerg2010), [@EgorKin](https://github.com/EgorKin), [@eltociear](https://github.com/eltociear), [@vladiscripts](https://github.com/vladiscripts), [@simwin](https://github.com/simwin), [@gxosty](https://github.com/gxosty), [@trevarj](https://github.com/trevarj), [@NullVerdict](https://github.com/NullVerdict), [@a-mertdincer](https://github.com/a-mertdincer), [@daniliammo](https://github.com/daniliammo), [@Trigger239](https://github.com/Trigger239), [@alexax66](https://github.com/alexax66).

### 3. Şəbəkə sürücüsü: [basil00/WinDivert](https://github.com/basil00/WinDivert)
**[@basil00](https://github.com/basil00)** və iştirakçılar. Paketləri mühərrikə o ötürür.

### 4. Windows üçün epoll: [piscisaureus/wepoll](https://github.com/piscisaureus/wepoll)
**[@piscisaureus](https://github.com/piscisaureus)** (Bert Belder) və iştirakçılar.

### 5. Android tətbiqi: [srxnvseid/goodbyedpi-android](https://github.com/srxnvseid/goodbyedpi-android)
**[@srxnvseid](https://github.com/srxnvseid)** (Said Sarukhanov). Bu proqramın mühərriki, rejimləri və dizaynı oradandır.
Android versiyası həmçinin PC-yə lazım olmayan [heiher/hev-socks5-tunnel](https://github.com/heiher/hev-socks5-tunnel) üzərində qurulub: **[@heiher](https://github.com/heiher)**, [@WankkoRee](https://github.com/WankkoRee), [@nange](https://github.com/nange), [@heiby](https://github.com/heiby), [@pronebird](https://github.com/pronebird), [@eGavr](https://github.com/eGavr), [@hossinasaadi](https://github.com/hossinasaadi), [@yiguodev](https://github.com/yiguodev), [@xz-dev](https://github.com/xz-dev), [@Daemooon](https://github.com/Daemooon), [@dovecoteescapee](https://github.com/dovecoteescapee), [@ihipop](https://github.com/ihipop), [@popsiclelmlm](https://github.com/popsiclelmlm), [@mmjvox](https://github.com/mmjvox), [@simplerick-simplefun](https://github.com/simplerick-simplefun), [@sskaje](https://github.com/sskaje), [@xiguagua](https://github.com/xiguagua), [@yujinpan](https://github.com/yujinpan), [@zheshinicheng](https://github.com/zheshinicheng), [@bitmold](https://github.com/bitmold), [@codewithtamim](https://github.com/codewithtamim), [@SaeedDev94](https://github.com/SaeedDev94), [@Plangto](https://github.com/Plangto), [@meenbeese](https://github.com/meenbeese), [@OfficialKatana](https://github.com/OfficialKatana), [@EbrahimTahernejad](https://github.com/EbrahimTahernejad), [@acidroper](https://github.com/acidroper), [@bazuchan](https://github.com/bazuchan), [@fwx](https://github.com/fwx).

Pəncərə [Qt](https://www.qt.io) və [Python](https://www.python.org) ilə hazırlanıb.

## Lisenziya

[MIT](LICENSE). Proqramdakı başqa işlər: [docs/THIRD-PARTY.md](docs/THIRD-PARTY.md) və [NOTICE](NOTICE).
