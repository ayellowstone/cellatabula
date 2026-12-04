# Yol haritası · Roadmap

Türkçe önce, İngilizcesi aşağıda. Turkish first, English below.

**Amaç:** Yapay zekâ çağının Markdown defteri. ChatGPT, Claude ya da Gemini'den ne kopyalarsan düzgün görünsün; notların bilgisayarında, şifreli kalsın.

Her ay bir sürüm çıkacak. Tamamlanan maddeler işaretlenecek ve ayrıntıları [CHANGELOG.md](CHANGELOG.md) dosyasına yazılacak.

| Ay | Sürüm | Hedef | Durum |
|---|---|---|---|
| 4 Aralık 2026 | I.II (1.2) | Not türleri, Bul, PDF ve HTML dışa aktarma | ✅ Çıktı |
| 4 Aralık 2026 | I.III (1.3) | Yapay zekâ çıktısını tam okumak | ✅ Çıktı |
| Ocak 2027 | I.IV (1.4) | Diyagramlar ve toplu içe aktarma | ⏳ |
| Şubat 2027 | I.V (1.5) | Ajan dosyaları için çalışma alanı | ⏳ |
| Mart 2027 | I.VI (1.6) | Yapay zekâ sohbetlerini saklamak | ⏳ |
| Nisan 2027 | I.VII (1.7) | Güven ve erişim | ⏳ |
| Mayıs 2027 | II.N (2.0) | Herkes için kararlı sürüm | ⏳ |

### I.III — Aralık 2026
- [x] Matematik formülleri: `$…$`, `$$…$$`, `\(…\)` ve `\[…\]` (KaTeX)
- [x] **Zengin metin olarak kopyala:** not biçimiyle Word, Outlook ve Teams'e yapıştırılır

### I.IV — Ocak 2027
- [ ] Mermaid diyagramları (akış ve sıra şemaları)
- [ ] Bir klasördeki tüm `.md` dosyalarını içe aktarma
- [ ] Sürükle-bırak ile içe aktarma

### I.V — Şubat 2027
- [ ] Bir proje klasörünü açıp `CLAUDE.md`, `AGENTS.md`, `SKILL.md` ve `README.md` dosyalarını listeleme
- [ ] Bu dosyaları önizlemeyle düzenleme; diske yalnız kullanıcı isteyince kaydetme
- [ ] YAML ön bilgisini (front-matter) tablo olarak gösterme

### I.VI — Mart 2027
- [ ] ChatGPT ve Claude sohbet dışa aktarımlarını içe alma (her sohbet bir not)
- [ ] Yapıştırılan kaynak ve dipnot işaretlerini temizleme
- [ ] Etiketler ve tüm notlarda gelişmiş arama

### I.VII — Nisan 2027
- [ ] GitHub Actions ile otomatik derleme ve sağlama toplamları
- [ ] `SECURITY.md`, `CONTRIBUTING.md`, issue şablonları
- [ ] winget / Scoop paketi
- [ ] Erişilebilirlik: klavye ve ekran okuyucu

### II.N — Mayıs 2027
- [ ] Kullanıcı bildirimlerine göre hata düzeltme
- [ ] Belgelerin ve sitenin yenilenmesi, 7 dilde eksiksiz çeviri
- [ ] 2.0 sürümü ve herkese açık değerlendirme

---

## English

**Goal:** the Markdown notebook for the AI era. Whatever you copy from ChatGPT, Claude or Gemini should look right, and your notes should stay on your computer, encrypted.

One release a month. Finished items are ticked here and described in [CHANGELOG.md](CHANGELOG.md).

| Month | Version | Goal | Status |
|---|---|---|---|
| 4 Dec 2026 | I.II (1.2) | Note types, Find, PDF and HTML export | ✅ Shipped |
| 4 Dec 2026 | I.III (1.3) | Read AI output exactly as intended | ✅ Shipped |
| Jan 2027 | I.IV (1.4) | Diagrams and bulk import | ⏳ |
| Feb 2027 | I.V (1.5) | A workspace for agent files | ⏳ |
| Mar 2027 | I.VI (1.6) | Keep your AI chats | ⏳ |
| Apr 2027 | I.VII (1.7) | Trust and reach | ⏳ |
| May 2027 | II.N (2.0) | Stable for everyone | ⏳ |

### I.III — December 2026
- [x] Math: `$…$`, `$$…$$`, `\(…\)` and `\[…\]` (KaTeX)
- [x] **Copy as rich text:** paste a formatted note into Word, Outlook and Teams

### I.IV — January 2027
- [ ] Mermaid diagrams (flowcharts and sequence diagrams)
- [ ] Import every `.md` file in a folder
- [ ] Drag-and-drop import

### I.V — February 2027
- [ ] Open a project folder and list its `CLAUDE.md`, `AGENTS.md`, `SKILL.md` and `README.md`
- [ ] Edit them with live preview; save to disk only when the user asks
- [ ] Show YAML front-matter as a table

### I.VI — March 2027
- [ ] Import ChatGPT and Claude chat exports (one note per conversation)
- [ ] Clean up pasted citation and footnote markers
- [ ] Tags and better search across all notes

### I.VII — April 2027
- [ ] Automated builds and checksums with GitHub Actions
- [ ] `SECURITY.md`, `CONTRIBUTING.md`, issue templates
- [ ] winget / Scoop package
- [ ] Accessibility: keyboard and screen readers

### II.N — May 2027
- [ ] Bug fixes driven by user reports
- [ ] Refreshed docs and website, complete translations in all 7 languages
- [ ] Version 2.0 and a public retrospective
