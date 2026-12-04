# Cella Tabula

*cella: tapınağın korunan iç odası · tabula: yazı tableti*

**Web sitesi:** [cellatabula.moonbrassgames.com](https://cellatabula.moonbrassgames.com)

[English](README.md) · **Türkçe**

![Cella Tabula web sitesi](docs/site-onizleme.jpg)

Saf Win32 API ile yazılmış, tek dosyalık (`CellaTabula.exe`) kişisel not uygulaması.
Kurulum gerektirmez; Windows 10 ve 11'de çalışır.

## Özellikler

- **Şifre koruması:** Tüm notlar tek bir dosyada **AES-256-GCM** ile şifrelenir.
  Anahtar, şifrenizden PBKDF2-SHA256 (400.000 tur) ile türetilir. Şifre hiçbir yerde saklanmaz.
- **Kurtarma anahtarı:** Şifre belirlerken size bir kez `ABCD-EFGH-...` biçiminde bir anahtar gösterilir.
  Şifrenizi unutursanız giriş ekranında **Şifremi unuttum** düğmesine basıp bu anahtarı girin
  ve yeni şifre belirleyin. Notlarınız silinmez. Yeni anahtarı **Ayarlar → Kurtarma anahtarı oluştur**
  menüsünden alabilirsiniz (eskisi geçersiz olur).
- **Şifresiz kullanım:** İlk kurulumda ya da **Ayarlar → Şifresiz kullan** ile şifre sorulmadan açılır.
  Notlar yine şifreli saklanır ama anahtar Windows hesabınıza bağlanır (DPAPI). Bu bilgisayarda
  sizin oturumunuzu açan herkes notları görebilir. Windows yeniden kurulursa kurtarma anahtarı gerekir.
- **Sıfırdan başlama:** Giriş ekranında **Şifremi unuttum** düğmesinden defteri sıfırlayabilirsiniz.
  Eski dosyalar silinmez, veri klasöründeki `Arsiv` klasörüne tarihli olarak taşınır.
  Not dosyası silinmiş ama yedeği duruyorsa program açılışta yedekten devam etmeyi önerir.
- **Hatırlatma:** Her nota tarih ve saat koyabilirsiniz. Vakti gelince tepsi bildirimi ve
  açılır pencere çıkar. Açılır pencerede notu açabilir ya da 10 dakika erteleyebilirsiniz.
- **İçe ve dışa aktarma:** `.md`, `.txt`, `.sql` ve `.json` dosyaları **İçe aktar** (Ctrl+O), sürükle-bırak ya da Windows'un "Birlikte aç" menüsüyle alınır ve önizlemede gösterilir. SQL ve JSON dosyaları nota kod bloğu olarak eklenir.
  İçe aktarma, dosyanın içeriğini yeni bir nota kopyalar. Asıl dosya hiçbir zaman düzenlenmez, taşınmaz ya da silinmez. Notu silmek de dosyaya dokunmaz.
  **Notu dışa aktar** (Ctrl+E) notu `.md`, `.txt`, `.sql` ya da `.json` olarak kaydeder. `.sql` ve `.json` seçilirse yalnızca nottaki kod bloklarının içeriği yazılır.
  **Notu HTML olarak dışa aktar** (Dosya menüsü, Ctrl+Shift+E) önizlemedeki görünümle (seçili tema, kod renkleri, tablolar, yapılacaklar) tek başına açılan bir sayfa kaydedilir; betik ve kenar notları eklenmez. Web'deki görseller bir kez indirilip sayfaya gömülür (her biri en fazla 20 MB); gömülemeyenler bağlantı olarak kalır. HTML dışa aktarma WebView2 önizlemesi gerektirir.
  **Notu PDF olarak dışa aktar** (Dosya menüsü, Ctrl+Shift+D) notu önizlemenin motoruyla A4 PDF'e basar (Edge'de %66 ölçek, arka plan grafikleri açık, üst/alt bilgi kapalı yazdırmakla aynı): beyaz zeminde açık tema, seçilebilir metin, tıklanabilir bağlantılar; kenar notları eklenmez. WebView2 önizlemesi gerektirir.
- **SQL, SSMS renkleriyle:** Anahtar sözcükler mavi, fonksiyonlar pembe, metinler kırmızı, yorumlar yeşil, `AND`/`JOIN`/`NULL` gri. `TOP`, `GETDATE` gibi T-SQL sözcükleri de dahil.
- **Not türü:** **Yeni not** (Ctrl+N) türünü sorar: Markdown (varsayılan), düz metin, HTML, SQL ya da JSON. Düz metin yazıldığı gibi gösterilir, HTML (temizlenerek) sayfa olarak gösterilir, SQL ve JSON renkli kod olarak **Biçimlendir** düğmesiyle görünür ve `.sql` / `.json` olarak dışa aktarılır. Tür **Düzen > Not türü** menüsünden her zaman değiştirilebilir; durum çubuğunda görünür. İçe aktarılan `.txt` dosyaları düz metin notu olur.
- **JSON ve SQL biçimlendirme:** **JSON biçimlendir** (Ctrl+Shift+J) ve **SQL biçimlendir** (Ctrl+Shift+Q) seçime, nottaki ```json / ```sql bloklarına ya da tüm nota uygulanır. Hatalı JSON'da satır ve sütun gösterilir. Önizlemedeki kod bloklarında da **Biçimlendir** düğmesi vardır.
- **Markdown:**
  - Notu `.md`, `.txt`, `.sql` ya da `.json` (Ctrl+E) ya da HTML (Ctrl+Shift+E) ve PDF (Ctrl+Shift+D) olarak dışa aktarma ya da tüm notları bir klasöre aktarma
  - Biçimli önizleme (Ctrl+P / F5). Windows'taki Edge WebView2 motoruyla çizilir:
    başlıklar, tablolar, renklendirilmiş kod blokları ("Kopyala" düğmesiyle), alıntılar, bağlantılar.
    Matematik formülleri (`$…$`, `$$…$$`, `\(…\)`, `\[…\]`) KaTeX ile dizilir; `$5` gibi para tutarları formül sayılmaz.
    Yapılacak kutucuklarına (`- [ ]`) önizlemede tıklayınca not da güncellenir.
    WebView2 bulunamazsa daha sade, yerleşik bir önizleme kullanılır.
  - Akıllı yapıştırma (Ctrl+V): Web sayfasından, Word'den ya da Claude sohbetinden kopyalanan
    biçimli metin otomatik olarak Markdown'a çevrilir. Satır sonları düzeltilir.
    Biçimsiz yapıştırmak için Ctrl+Shift+V.
  - Biçimiyle kopyalama (Düzen menüsü, Ctrl+Shift+C): not ya da düzenleyicide seçili metin, biçimiyle birlikte panoya konur ve Word, Outlook ya da Teams'e yapıştırılabilir. Başlıklar, tablolar, renkli kod, yapılacaklar, bağlantılar ve formüller (MathML olarak) korunur. Yalnız düz metin alan uygulamalara Markdown gider.
  - `.md`, `.txt`, `.sql`, `.json` dosyalarını "Birlikte aç" menüsüne ekleme (Ayarlar menüsü)
  - Dosya başındaki YAML bölümündeki `title:` ve `due:` alanları okunur.
    Hatırlatması olan not dışa aktarılırken bu alanlar dosyaya yazılır:
    ```
    ---
    title: "Faturayı öde"
    due: 2026-11-25 09:00
    ---
    ```
- **Marginalia:** Word'deki yorumlar gibi sağda kenar notları. Metinde bir yeri seçin (ya da imleci bir satıra koyun) ve Ctrl+Shift+M'ye basın; önizlemede seçimin yanında beliren "Kenar notu ekle" düğmesini de kullanabilirsiniz.
  Her kartta işaret edilen metin, notunuz ve tarih vardır; Düzenle, Çözüldü ve Sil düğmeleriyle yönetilir. Önizlemede kartlar vurgulanan metnin hizasında durur; düzenleme ekranında karta tıklayınca o yer seçilir.
  Not düzenlense de işaret kaybolmaz: kenar notu metni ve çevresini hatırlar, metin silinirse "İşaret ettiği yer bulunamadı" bölümüne düşer. F7 paneli açar ya da gizler. Kenar notları notla birlikte şifreli saklanır.
- **Temalar:** Sistem, Açık, Sepya ve Koyu (**Görünüm → Tema**). Pencere, menü ve başlık çubuğu, not listesi, düzenleyici, önizleme, Marginalia ve SQL renkleri tek bir paletten gelir.
- **Geniş ekran:** Düz metin okunur genişlikte kalır, kod blokları ve tablolar pencereyi doldurur. Not listesinin yanındaki boşluğu sürükleyerek listeyi genişletebilirsiniz.
- **Bul** (Ctrl+F): notun içinde sonrakini / öncekini bul (F3 / Shift+F3) ve **Tümünü bul**; eşleşen tüm satırları bu notta ya da tüm notlarda listeler, sonuca çift tıklayınca oraya gider.
- **Notlarda ara** (Ctrl+Shift+F): başlık ve içerikte anlık arama, not listesini süzer
- **Otomatik kayıt:** Yazmayı bıraktıktan 1,5 saniye sonra şifreli olarak kaydedilir.
  Her kayıtta bir önceki sürüm `notlar.bak` olarak saklanır.
- **Tepside çalışma:** Pencereyi kapatınca uygulama tepsiye iner ve kilitlenir.
  Hatırlatmalar çalışmaya devam eder. 15 dakika işlem yapılmazsa da otomatik kilitlenir.
- **Windows açılışında başlatma** (Ayarlar menüsü). Açılışta şifre sorulur, sonra uygulama tepsiye iner.

## Dil

Arayüz Türkçe, İngilizce, Almanca, İtalyanca, Fransızca, İspanyolca ve Portekizce kullanılabilir.
İlk açılışta Windows'un diline göre seçilir. **Dil / Language** menüsünden istediğiniz an değiştirebilirsiniz.
Çeviriler `lang.inc` dosyasındadır.

## Kısayollar

| Kısayol | İşlem |
|---|---|
| Ctrl+N | Yeni not |
| Ctrl+S | Kaydet |
| Ctrl+O | İçe aktar (.md .txt .sql .json) |
| Ctrl+E | Notu dışa aktar (.md .txt .sql .json) |
| Ctrl+Shift+E | Notu HTML olarak dışa aktar |
| Ctrl+Shift+D | Notu PDF olarak dışa aktar |
| Ctrl+P veya F5 | Önizleme / düzenleme |
| Ctrl+V | Yapıştır (biçimli metni Markdown'a çevirir) |
| Ctrl+Shift+V | Düz metin olarak yapıştır |
| Ctrl+Shift+C | Biçimiyle kopyala (Word, Outlook, Teams) |
| Ctrl+Shift+J / Ctrl+Shift+Q | JSON / SQL biçimlendir |
| Ctrl+Shift+M | Kenar notu ekle |
| F7 | Marginalia panelini aç / gizle |
| Ctrl+B / Ctrl+I | Seçili metni kalın / italik yap |
| Ctrl+F | Bul (sonraki, önceki, tümünü bul) |
| F3 / Shift+F3 | Sonrakini / öncekini bul |
| Ctrl+Shift+F | Notlarda ara (listeyi süz) |
| Ctrl+L | Kilitle |
| Ctrl+Q | Çıkış |

## Veriler nerede?

`%APPDATA%\KisiselNotDefteri\notlar.dat` (yedek: `notlar.bak`)

Taşınabilir kullanım için exe'nin yanına `portable` adlı boş bir dosya koyun.
Veriler o zaman exe'nin yanındaki `Veri` klasörüne yazılır.

> Bu sürümle (Marginalia ile) kaydedilen defterler uygulamanın eski sürümleriyle açılamaz.
> Hem şifrenizi hem kurtarma anahtarınızı kaybederseniz notlarınız açılamaz.
> Hatırlatmaların çalışabilmesi için kilit açıkken notlar bellekte tutulur. Diskteki dosya her zaman şifrelidir.

## Derleme

**MinGW-w64 (Linux veya MSYS2):**

```bash
make
```

**Visual Studio:** "x64 Native Tools Command Prompt" içinde `build.bat` çalıştırın.

## Güvenlik ve gizlilik

- Program internete bağlanmaz, hesap ya da anahtar gerektirmez. Kodda gömülü bir sır, API anahtarı ya da kişisel bilgi yoktur.
- Notlar yalnızca kullanıcının bilgisayarında, `%APPDATA%\KisiselNotDefteri` klasöründe şifreli durur. Depoya hiçbir kullanıcı verisi girmez (`.gitignore`).
- **Şifreleme:** AES-256-GCM. Rastgele bir veri anahtarı notları şifreler. Bu anahtar şifreden PBKDF2-SHA256 (400.000 tur) ile türetilen anahtarla, varsa kurtarma anahtarıyla da ayrıca sarılır. Dosya başlığı GCM ile doğrulanır, bozulma ya da oynama fark edilir.
- **Şifresiz kullanım:** Veri anahtarı Windows DPAPI ile kullanıcının Windows hesabına bağlanır.
- **Önizleme:** Markdown çıktısı DOMPurify ile temizlenir. Sayfada sıkı bir Content-Security-Policy vardır, dış betik çalıştırılamaz. Sayfa içinde gezinme ve yeni pencere açma engellidir. Bağlantılar yalnızca `http`, `https` ve `mailto` ise varsayılan tarayıcıda açılır.
- **Bilinen davranış:** Önizleme, notta bağlantısı verilen uzak görselleri yükler. Bu, görselin sunucusunun IP adresinizi görebileceği anlamına gelir.
- **DLL güvenliği:** `WebView2Loader.dll` exe'nin içine gömülüdür ve yüklenmeden önce içeriği doğrulanır. Exe'nin yanına bırakılan bir DLL kullanılmaz. Sistem DLL'leri tam yoluyla yüklenir.
- **Dışa aktarma:** "Tüm notları klasöre dışa aktar" şifresiz `.md` dosyaları üretir. Program bunu yapmadan önce uyarır.

Bir güvenlik açığı bulursanız lütfen herkese açık bir issue yerine GitHub'ın "Report a vulnerability" (Security) sekmesinden bildirin.

## Dağıtım

Sürümler uygulamada ve sitede Roma rakamıyla gösterilir (1.1 sürümü **I.I**, 2.0.3 sürümü **II.N.III**; sıfır için N kullanılır). Git etiketleri ve dosya sürümü sayı olarak kalır, örneğin `v1.2.0`. Her sürümde nelerin değiştiği [CHANGELOG.md](CHANGELOG.md), sırada ne olduğu [ROADMAP.md](ROADMAP.md) dosyasında.


Derlenmiş exe depoya konmaz. `make` ile derleyip GitHub **Releases** sayfasına ek olarak yükleyin. İmzasız exe'lerde Windows SmartScreen uyarısı görülebilir.

## Lisans

Telif hakkı (C) 2026 MoonBrass Games

Cella Tabula, **GNU Genel Kamu Lisansı v3.0** (GPL-3.0) ile dağıtılan özgür bir yazılımdır (bkz. [`LICENSE`](LICENSE)).
Kullanabilir, inceleyebilir, değiştirebilir ve paylaşabilirsiniz; ticari kullanım da serbesttir. Programı ya da değiştirilmiş
bir sürümünü dağıtan herkes, kaynak kodun tamamını aynı lisansla açmak ve telif bildirimini korumak zorundadır.
Kapalı kaynaklı bir ürüne dönüştürülemez.

Kodu GPL dışındaki koşullarla bir üründe kullanmak isterseniz, ticari lisans için MoonBrass Games ile iletişime geçin.

**İsim ve logo:** "Cella Tabula" adı, MoonBrass adı ve MoonBrass logosu GPL kapsamında değildir.
Değiştirilmiş sürümler başka bir ad ve logo kullanmalıdır.

## Üçüncü taraf bileşenler

Önizleme için exe'nin içine gömülüdür: [marked](https://github.com/markedjs/marked) (MIT),
[DOMPurify](https://github.com/cure53/DOMPurify) (Apache-2.0 / MPL-2.0),
[highlight.js](https://highlightjs.org) (BSD-3), [KaTeX](https://katex.org) (MIT, yazı tipleriyle) ve Microsoft'un imzalı `WebView2Loader.dll` dosyası
(Microsoft WebView2 SDK lisansı kapsamında yeniden dağıtılabilir; kaynak: NuGet `Microsoft.Web.WebView2` paketi).
Lisans metinleri `preview` klasöründedir.
