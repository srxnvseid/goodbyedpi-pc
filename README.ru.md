<img src="docs/images/logo.svg" width="96" alt="Логотип GoodbyeDPI">

# GoodbyeDPI PC

[English](README.md) | [Azərbaycanca](README.az.md) | Русский

Открывайте заблокированные сайты и приложения в Windows одной кнопкой **ВКЛ / ВЫКЛ**. Без аккаунта и VPN-сервера: всё
работает на вашем компьютере. Это версия [GoodbyeDPI Android](https://github.com/srxnvseid/goodbyedpi-android) для
компьютера, с тем же движком, режимами и настройками. Основана на [GoodbyeDPI](https://github.com/ValdikSS/GoodbyeDPI) от
ValdikSS. Бесплатно, с открытым кодом. Что изменилось: [changelog](CHANGELOG.md).

Автор: **[@srxnvseid](https://github.com/srxnvseid)** (Said Sarukhanov · [GitHub](https://github.com/srxnvseid) · [LinkedIn](https://www.linkedin.com/in/srxnvseid))

<p align="center">
<img src="docs/images/home-ru.png" width="250" alt="Главный экран: защита включена">
<img src="docs/images/settings-ru.png" width="250" alt="Настройки">
<img src="docs/images/updates-ru.png" width="250" alt="Обновления">
</p>

## Что делает программа

- Скрывает имя сайта от фильтров: делит первый пакет каждого соединения и, где нужно, добавляет ложный пакет. Деление меняется при каждом соединении.
- Находит режим, который работает в каждой сети, запоминает его и проверяет снова при смене сети.
- Шифрует DNS-запросы (Cloudflare или Google), чтобы провайдер не мог их прочитать или подменить. Если они заблокированы, использует Яндекс, Quad9 или OpenDNS.
- Отклоняет QUIC (UDP 443), чтобы браузеры и YouTube использовали обычный HTTPS, который можно разблокировать.
- Живёт рядом с часами, в маленьком окне справа внизу, и может запускаться вместе с Windows.
- Показывает новые версии и сообщения автора.

## Установка

1. Скачайте `GoodbyeDPI-PC-Setup` из [последнего выпуска](https://github.com/srxnvseid/goodbyedpi-pc/releases/latest).
2. Запустите файл. Windows один раз попросит права администратора, потому что движок — это служба Windows.
3. Прочитайте и примите условия и политику конфиденциальности, затем нажмите большую круглую кнопку.

Windows может написать «Windows protected your PC», потому что установщик пока не подписан. Сравните SHA-256 с
`SHA256SUMS.txt` в выпуске, затем выберите **More info** и **Run anyway**. Windows 10 (1809 и новее) и 11, 64 бита, Intel или AMD.

## Перед использованием

- **Антивирусы** могут предупреждать о WinDivert, сетевом драйвере программы. Это оригинальный файл, подписанный его автором.
- **Игры с защитой от читов** могут не запускаться, пока драйвер загружен. Выключайте перед ними защиту.
- **Только одна программа такого рода одновременно.** Если оригинальный GoodbyeDPI работает как служба Windows, программа объяснит конфликт и предложит остановить его. Без вопроса она этого не делает.
- **Это не VPN.** Сайты по-прежнему видят ваш адрес, а сайты, которые сами блокируют вашу страну, останутся закрыты.

## Если сайт не открывается

Выберите другой режим в **Настройки → Подключение**. Он включается сразу.

| Режим | Что делает |
|---|---|
| **Авто** (по умолчанию) | Открывает восемь известных сайтов, находит рабочий режим для этой сети и запоминает его |
| **Стандартный** | Разрезает первый пакет внутри имени сайта, делит рукопожатие на две записи, отправляет первую часть последней и добавляет ложный пакет |
| **Быстрый** | Только два деления. Ничего не ждёт, страницы открываются быстрее |
| **Альтернативный** | Стандартный без ложного пакета. Если не работают приложение Google, видео или некоторые сайты |
| **Классический** | То, что делала первая версия для Android, как `-9` в оригинальном GoodbyeDPI |
| **Свой** | Ваши значения из раздела «Дополнительно» |

Если некоторые сайты вообще не находятся, выберите другой **запасной DNS-сервер**. Если приложение медленное, используйте Авто или
Быстрый или добавьте его в **Приложения без защиты**. Если близкий к вам сайт не открывается только в режиме Стандартный или Классический, выберите Свой и TTL ложного пакета 5 или 6. Если ничего не помогает, откройте **Настройки → Дополнительно → Отчёт для
диагностики**, прочитайте его и приложите к [issue](https://github.com/srxnvseid/goodbyedpi-pc/issues). В нём нет сайтов, программ и адресов.

## Отличия от Android

- Настроек телефона (плитка быстрых настроек, постоянная VPN, батарея) здесь нет.
- Защита касается веб-трафика: порты TCP 80, 443, 8443, 2053, 2083, 2087 и 2096 и все DNS-запросы. Всё остальное и локальная сеть не затрагиваются.
- Соединения, открытые до включения защиты, остаются как есть.
- Новый режим включается сразу, без выключения защиты.

## Конфиденциальность

Программа ничего о вас не собирает. Нет аккаунта, нашего сервера и статистики.

[Политика конфиденциальности](app/goodbyedpi_pc/legal/privacy.ru.md) · [Условия использования](app/goodbyedpi_pc/legal/terms.ru.md) · [Безопасность](SECURITY.md)

<a id="credits"></a>
## Участники и благодарности

Эта программа существует благодаря людям, создавшим проекты до неё.

### 1. Корневой проект: [ValdikSS/GoodbyeDPI](https://github.com/ValdikSS/GoodbyeDPI)
Оригинальная программа для Windows и режим `-9`, который повторяет Классический. Создатель и участники: **[@ValdikSS](https://github.com/ValdikSS)**, [@EgorWeders](https://github.com/EgorWeders), [@eltociear](https://github.com/eltociear) (Ikko Eltociear Ashimine), [@KOLANICH](https://github.com/KOLANICH), [@pash7ka](https://github.com/pash7ka) (Pavel Rubin), [@divinenickname](https://github.com/divinenickname) (Alexander Ilinykh), [@AmanUllahYasir](https://github.com/AmanUllahYasir) (Aman Ullah Yasir), [@Sovenok-Hacker](https://github.com/Sovenok-Hacker) (Artem), [@glvoff](https://github.com/glvoff) (JijogBf), [@LiviaMedeiros](https://github.com/LiviaMedeiros), [@binbonn](https://github.com/binbonn) (Ozkan), [@r4sas](https://github.com/r4sas) (R4SAS), [@RknMustDie512](https://github.com/RknMustDie512), [@Viktor45](https://github.com/Viktor45), [@VladWinner](https://github.com/VladWinner) (Vlad), [@alisharifi76](https://github.com/alisharifi76), [@beatcracker](https://github.com/beatcracker), [@mdashlw](https://github.com/mdashlw), [@msekmfb](https://github.com/msekmfb), `drogga`, `mohadangKim`.

### 2. Деление и ложные пакеты без root: [hufrea/byedpi](https://github.com/hufrea/byedpi)
Идеи ложного пакета и обратного порядка. **[@hufrea](https://github.com/hufrea)**, [@dartvader316](https://github.com/dartvader316), [@magras](https://github.com/magras), [@dovecoteescapee](https://github.com/dovecoteescapee), [@Lurker00](https://github.com/Lurker00), [@lufog](https://github.com/lufog), [@cerg2010cerg2010](https://github.com/cerg2010cerg2010), [@EgorKin](https://github.com/EgorKin), [@eltociear](https://github.com/eltociear), [@vladiscripts](https://github.com/vladiscripts), [@simwin](https://github.com/simwin), [@gxosty](https://github.com/gxosty), [@trevarj](https://github.com/trevarj), [@NullVerdict](https://github.com/NullVerdict), [@a-mertdincer](https://github.com/a-mertdincer), [@daniliammo](https://github.com/daniliammo), [@Trigger239](https://github.com/Trigger239), [@alexax66](https://github.com/alexax66).

### 3. Сетевой драйвер: [basil00/WinDivert](https://github.com/basil00/WinDivert)
**[@basil00](https://github.com/basil00)** и участники. Он передаёт пакеты движку.

### 4. epoll для Windows: [piscisaureus/wepoll](https://github.com/piscisaureus/wepoll)
**[@piscisaureus](https://github.com/piscisaureus)** (Bert Belder) и участники.

### 5. Приложение для Android: [srxnvseid/goodbyedpi-android](https://github.com/srxnvseid/goodbyedpi-android)
**[@srxnvseid](https://github.com/srxnvseid)** (Said Sarukhanov). Движок, режимы и дизайн взяты оттуда.
На Android приложение опирается и на [heiher/hev-socks5-tunnel](https://github.com/heiher/hev-socks5-tunnel), который версии для ПК не нужен: **[@heiher](https://github.com/heiher)**, [@WankkoRee](https://github.com/WankkoRee), [@nange](https://github.com/nange), [@heiby](https://github.com/heiby), [@pronebird](https://github.com/pronebird), [@eGavr](https://github.com/eGavr), [@hossinasaadi](https://github.com/hossinasaadi), [@yiguodev](https://github.com/yiguodev), [@xz-dev](https://github.com/xz-dev), [@Daemooon](https://github.com/Daemooon), [@dovecoteescapee](https://github.com/dovecoteescapee), [@ihipop](https://github.com/ihipop), [@popsiclelmlm](https://github.com/popsiclelmlm), [@mmjvox](https://github.com/mmjvox), [@simplerick-simplefun](https://github.com/simplerick-simplefun), [@sskaje](https://github.com/sskaje), [@xiguagua](https://github.com/xiguagua), [@yujinpan](https://github.com/yujinpan), [@zheshinicheng](https://github.com/zheshinicheng), [@bitmold](https://github.com/bitmold), [@codewithtamim](https://github.com/codewithtamim), [@SaeedDev94](https://github.com/SaeedDev94), [@Plangto](https://github.com/Plangto), [@meenbeese](https://github.com/meenbeese), [@OfficialKatana](https://github.com/OfficialKatana), [@EbrahimTahernejad](https://github.com/EbrahimTahernejad), [@acidroper](https://github.com/acidroper), [@bazuchan](https://github.com/bazuchan), [@fwx](https://github.com/fwx).

Окно сделано на [Qt](https://www.qt.io) и [Python](https://www.python.org).

## Лицензия

[MIT](LICENSE). Чужие программы внутри: [docs/THIRD-PARTY.md](docs/THIRD-PARTY.md) и [NOTICE](NOTICE).
