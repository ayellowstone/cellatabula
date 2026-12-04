# Değişiklikler · Changes

Türkçe notlar önce, İngilizcesi aşağıda. Turkish first, English below.

---

## I.III (1.3.0)

### Yenilikler

**Matematik formülleri**
- Önizleme formülleri KaTeX ile diziyor: `$…$`, `$$…$$` ve ChatGPT'nin kullandığı `\(…\)`, `\[…\]` yazımları tanınır. Kesirler, integraller, matrisler, `\boxed{…}` ve ispat sonu işareti ∎ düzgün görünür.
- `$5` ya da `$5-$10` gibi para tutarları formül sayılmaz; kod içindeki `$x$` olduğu gibi kalır.
- Hatalı bir formül sayfayı bozmaz, yalnız o formül kırmızı görünür.
- Formüller HTML ve PDF dışa aktarmada da çıkar; HTML dosyası yazı tiplerini içinde taşır, internetsiz açılır.

**Biçimiyle kopyala (Ctrl+Shift+C)**
- Not ya da düzenleyicide seçili metin biçimiyle birlikte panoya konur: Word, Outlook ya da Teams'e yapıştırın.
- Başlıklar, tablolar, renkli kod, yapılacaklar (☑ / ☐), bağlantılar korunur. Formüller Word'de düzenlenebilir denklem olarak gelir.
- Koyu temada bile yapıştırılan metin beyaz sayfaya uygun açık renklerle gelir. Biçim almayan yerlere Markdown gider.

### İyileştirmeler
- Geniş ekranda ayrı satırdaki formüller metin sütunuyla hizalanır.
- Herkese açık yol haritası: [ROADMAP.md](ROADMAP.md).

---

## I.II (1.2.0)

### Yenilikler

**Not türleri**
- **Yeni not** (Ctrl+N) artık türünü soruyor: **Markdown** (varsayılan, Enter ile seçilir), **Düz metin**, **HTML**, **SQL** ya da **JSON**.
- **Düz metin** yazıldığı gibi görünür; `#`, `*`, girintili satırlar ya da `---` başlığa veya listeye dönüşmez.
- **HTML** notu sayfa olarak gösterilir (güvenlik için temizlenerek).
- **SQL** ve **JSON** notları renkli kod olarak, **Kopyala** ve **Biçimlendir** düğmeleriyle görünür; dışa aktarırken `.sql` / `.json` önerilir.
- Tür, **Düzen › Not türü** menüsünden istendiği zaman değiştirilebilir; metin olduğu gibi kalır. Açık notun türü durum çubuğunda yazar.
- İçe aktarılan `.txt` dosyaları düz metin notu olur. Akıllı yapıştırma (web/Word metnini Markdown'a çevirme) yalnız Markdown notlarında çalışır.

**Bul (Ctrl+F)**
- Notun içinde arama penceresi: **Sonrakini bul** (F3), **Öncekini bul** (Shift+F3), büyük/küçük harf duyarlılığı.
- **Tümünü bul**: eşleşen her satırı bu notta ya da tüm notlarda listeler; sonuca çift tıklayınca (ya da Enter) o yere gider.
- Not listesini süzen arama **Ctrl+Shift+F** oldu.

**PDF olarak dışa aktar (Ctrl+Shift+D)**
- Not tek adımda PDF olur: A4, %66 ölçek, beyaz sayfada açık tema, seçilebilir metin, tıklanabilir bağlantılar.
- Tablo satırları ve kod blokları sayfa ortasında bölünmez, uzun kod satırları kaydırılır, tablo başlığı yeni sayfada tekrar eder. Kenar notları ve düğmeler PDF'e girmez.

**HTML olarak dışa aktar (Ctrl+Shift+E)**
- Önizlemedeki görünümle (tema, kod renkleri, tablolar, yapılacaklar) tek başına açılan bir sayfa kaydeder; betik ve kenar notu içermez.
- Web'deki görseller indirilip sayfaya gömülür (görsel başına en fazla 20 MB); gömülemeyenler bağlantı olarak kalır.

**İçe aktar ve dışa aktar**
- "Dosya aç" artık **İçe aktar** (Ctrl+O). Dosyalar her zaman nota kopyalanır, diskteki dosya hiçbir zaman değiştirilmez.
- **Notu dışa aktar** (Ctrl+E) `.md`, `.txt`, `.sql` ya da `.json` olarak kaydeder; `.sql` ve `.json`'da yalnız kod yazılır.

### İyileştirmeler
- Dosya menüsü sadeleşti: İçe aktar, Dışa aktar, HTML, PDF ve Tüm notları dışa aktar bir arada.
- Yeni not türü menüsü uygulamanın renkleriyle çizilir ve **Yeni Not** düğmesinin üstünde açılır.
- 7 dilin tümü (TR, EN, DE, IT, FR, ES, PT) yeni metinlerle güncellendi.

### Uyumluluk
- Veri dosyası, bir not Markdown dışında bir türe geçirilene kadar aynı biçimde kalır. Tür kullanıldıktan sonra I.I (1.1) sürümü o dosyayı açamaz; bu yüzden geri dönmeyin.
- HTML ve PDF dışa aktarma için Microsoft Edge WebView2 gerekir (Windows 10/11'de hazır gelir).

---

## I.III (1.3.0) — English

### New

**Math**
- The preview typesets formulas with KaTeX: `$…$`, `$$…$$` and ChatGPT's `\(…\)` and `\[…\]`. Fractions, integrals, matrices, `\boxed{…}` and the end-of-proof ∎ all look right.
- Prices such as `$5` or `$5-$10` are not treated as math, and `$x$` inside code stays as it is.
- A broken formula doesn't break the page; only that formula turns red.
- Formulas also appear in HTML and PDF export. The HTML file carries its fonts and opens offline.

**Copy with formatting (Ctrl+Shift+C)**
- Puts the note, or the text selected in the editor, on the clipboard with its formatting, ready for Word, Outlook or Teams.
- Headings, tables, highlighted code, checklists (☑ / ☐) and links are kept. Formulas arrive in Word as editable equations.
- Even in the dark theme, pasted text uses light colours that suit a white page. Apps that take only plain text get the Markdown.

### Improvements
- On wide screens, display formulas line up with the text column.
- A public roadmap: [ROADMAP.md](ROADMAP.md).

---

## I.II (1.2.0) — English

### New

**Note types**
- **New note** (Ctrl+N) now asks for the type: **Markdown** (default, press Enter), **Plain text**, **HTML**, **SQL** or **JSON**.
- **Plain text** is shown exactly as typed; `#`, `*`, indented lines or `---` no longer turn into headings or lists.
- **HTML** notes are rendered as a page (sanitised for safety).
- **SQL** and **JSON** notes appear as highlighted code with **Copy** and **Format** buttons, and export suggests `.sql` / `.json`.
- Change the type any time under **Edit › Note type**; the text is kept as is. The status bar shows the current note's type.
- Imported `.txt` files become plain-text notes. Smart paste (turning web/Word content into Markdown) only applies to Markdown notes.

**Find (Ctrl+F)**
- A Find window for the current note: **Find next** (F3), **Find previous** (Shift+F3), match case.
- **Find all** lists every matching line in this note or in all notes; double-click a result (or press Enter) to jump there.
- Filtering the note list moved to **Ctrl+Shift+F**.

**Export as PDF (Ctrl+Shift+D)**
- One step to a PDF: A4, 66% scale, light theme on a white page, selectable text, clickable links.
- Table rows and code blocks are not split across pages, long code lines wrap, and table headers repeat on the next page. Marginalia and buttons are left out.

**Export as HTML (Ctrl+Shift+E)**
- Saves a standalone page that looks like the preview (theme, code colours, tables, checklists), with no scripts and no marginalia.
- Web images are downloaded and embedded (up to 20 MB each); images that can't be embedded stay as links.

**Import and export**
- "Open file" is now **Import** (Ctrl+O). Files are always copied into a note; the file on disk is never changed.
- **Export note** (Ctrl+E) saves as `.md`, `.txt`, `.sql` or `.json`; `.sql` and `.json` contain only the code.

### Improvements
- A tidier File menu: Import, Export, HTML, PDF and Export all notes together.
- The new-note type menu uses the app's colours and opens above the **New note** button.
- All 7 languages (TR, EN, DE, IT, FR, ES, PT) updated with the new texts.

### Compatibility
- The data file keeps its format until a note uses a type other than Markdown. After that, version I.I (1.1) can't open it, so don't downgrade.
- HTML and PDF export need Microsoft Edge WebView2 (built into Windows 10/11).
