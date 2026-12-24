# Məxfilik siyasəti

Versiya 2 · 25 dekabr 2026

**Qısaca:** GoodbyeDPI PC haqqınızda heç nə toplamır. Hesab, bizə məxsus server, statistika və reklam yoxdur. Trafikiniz bu kompüterdən birbaşa açdığınız sayta gedir.

## 1. Kim cavabdehdir

GoodbyeDPI PC proqramını Said Sarukhanov (GitHub-da srxnvseid) hazırlayıb. Müəllif sizin haqqınızda heç bir məlumat almır və görə bilmir.

## 2. Proqram trafikinizlə nə edir

Qoruma açıq olanda proqramın mühərrik adlanan hissəsi əlaqənin ilk mesajının göndərilmə qaydasını dəyişir ki, filtr saytın adını oxuya bilməsin. Bu, yalnız bu kompüterdə baş verir. Mühərrik şifrəli trafiki açmır, saxlamır və surətini heç yerə göndərmir. Qoruma bağlı olanda mühərrik işləmir.

## 3. Proqram kimə qoşulur

- **Şifrəli DNS (əvvəlcədən açıqdır):** saytların ünvanı Cloudflare və ya Google-dan soruşulur. Axtardığınız saytların adını və IP ünvanınızı provayderin yerinə onlar görür. Bunu Ayarlarda söndürə bilərsiniz.
- **Ehtiyat DNS:** bu ikisi bloklanıbsa və ya şifrəli DNS söndürülübsə, sorğular şifrəsiz olaraq seçdiyiniz serverə gedir (Yandex, Quad9 və ya OpenDNS). O cavab verməsə, Cloudflare, Google və ya şəbəkənizin öz serverinə gedir.
- **Yoxlama saytları:** işləyən rejimi tapmaq üçün proqram bir neçə məşhur saytın ilk səhifəsini açır: YouTube, Discord, Instagram, X, Facebook, TikTok, Google, Wikipedia və Cloudflare. Onlar IP ünvanınızdan hesabsız və kukisiz bir giriş görür.
- **GitHub:** proqram yeni versiyaları və müəllifin mesajlarını soruşur, yeni versiyanı əvvəlcədən yükləyir. Quraşdırmaq üçün sizin razılığınız lazımdır. GitHub IP ünvanınızı və proqramın versiyasını görür. Hamısını Ayarlarda söndürə bilərsiniz.

Onların hər birinin öz məxfilik siyasəti var. Bu sorğulara sizin və ya açdığınız saytların haqqında heç nə əlavə olunmur.

## 4. Bu kompüterdə nə qalır

Windows istifadəçi qovluğunuzdakı GoodbyeDPI-PC qovluğunda (AppData, Local):

- ayarlarınız, o cümlədən qorumasız saxladığınız proqramların adları
- hansı şəbəkədə hansı rejimin işlədiyi (ən çoxu 50 şəbəkə). Şəbəkə adı ilə yox, router və DNS ünvanlarından düzəldilən qısa kodla saxlanır
- hansı versiyaları və mesajları artıq gördüyünüz
- proqram pəncərəsinin xətaları yazılan kiçik fayl

Açdığınız saytlar heç vaxt yazılmır. Proqramı siləndə bu qovluq qalır. Onu istədiyiniz vaxt silə bilərsiniz.

## 5. Diaqnostika hesabatı

Yalnız siz açanda hazırlanır və heç yerə göndərilmir. Orada Windows versiyası, rejim, yoxlama nəticələri və xətalar var; saytlar, proqramlar və ünvanlar yoxdur. Əvvəlcə oxuyursunuz, sonra paylaşıb-paylaşmamağa özünüz qərar verirsiniz.

## 6. Hüquqlarınız

Bütün məlumat sizin kompüterinizdədir, ona görə heç kimdən soruşmadan baxa və silə bilərsiniz. Müəllifdə sizin haqqınızda verə və ya silə biləcəyi heç nə yoxdur.

## 7. Dəyişikliklər

Yeni versiya əlavə nəsə saxlasa və ya göndərsə, bu siyasət də dəyişir və proqram onu sizə yenidən göstərir. Köhnə versiyalar layihənin GitHub tarixçəsində qalır.

Suallar üçün: github.com/srxnvseid/goodbyedpi-pc səhifəsində issue açın. Ora şəxsi məlumat yazmayın.
