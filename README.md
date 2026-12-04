# Cella Tabula

*cella: the guarded inner chamber of a temple · tabula: a writing tablet*

**Website:** [cellatabula.moonbrassgames.com](https://cellatabula.moonbrassgames.com)

**English** · [Türkçe](README.tr.md)

A personal notebook for Windows in a single file (`CellaTabula.exe`), written in plain Win32 C++.
No installation, no account, no cloud. Notes are encrypted on your own computer.

![Cella Tabula website](docs/site-preview.jpg)

## Features

- **Encryption:** All notes live in one file encrypted with **AES-256-GCM**.
  The key is derived from your password with PBKDF2-SHA256 (400,000 iterations). The password is never stored.
- **Recovery key:** When you set a password you are shown a key like `ABCD-EFGH-...` once.
  If you forget your password, press **I forgot my password** on the login screen, enter the key and set a new password. Your notes stay intact.
  You can create a new key from **Settings → Create recovery key** (the old one stops working).
- **Use without a password:** Choose it at first start or from **Settings → Use without password**.
  Notes are still encrypted, but the key is tied to your Windows account (DPAPI).
  Anyone who signs in to your Windows account can read them. After a Windows reinstall you need the recovery key.
- **Start over:** From **I forgot my password** you can reset the notebook.
  Old files are not deleted; they are moved to a dated folder under `Arsiv` in the data folder.
- **Reminders:** Give any note a date and time. When it is due you get a tray notification and a dialog where you can open the note or snooze it for 10 minutes.
- **Import and export:** bring `.md`, `.txt`, `.sql` and `.json` files in with **Import file** (Ctrl+O), by drag and drop, or from Windows "Open with".
  Importing copies the file's content into a new note. The original file is never edited, moved or deleted, and deleting the note does not touch it.
  **Export note** (Ctrl+E) saves a note as `.md`, `.txt`, `.sql` or `.json`. For `.sql` and `.json`, only the code inside the note's code blocks is written.
  **Export note as HTML** (File menu, Ctrl+Shift+E) saves a standalone page that looks like the preview (current theme, code colors, tables, checklists), with no scripts and no marginalia. Web images are downloaded once and embedded in the page (up to 20 MB each); images that can't be embedded stay as links. HTML export needs the WebView2 preview.
  **Export note as PDF** (File menu, Ctrl+Shift+D) prints the note to an A4 PDF with the preview's engine, like Edge's Print to PDF at 66% scale with background graphics and no headers: always the light theme on white, selectable text, clickable links, no marginalia. Needs the WebView2 preview.
  Imported files are shown in preview. SQL and JSON files are added as code blocks.
- **Note types:** **New note** (Ctrl+N) asks for the type: Markdown (default), plain text, HTML, SQL or JSON. Plain text is shown exactly as typed, HTML is rendered (sanitised), SQL and JSON are shown as highlighted code with a Format button and export as `.sql` / `.json`. Change it any time under **Edit > Note type**; the status bar shows the current type. Imported `.txt` files become plain-text notes.
- **Markdown preview** (Ctrl+P / F5), rendered with Edge WebView2: headings, tables, highlighted code blocks with a Copy button, quotes, links, and math (`$…$`, `$$…$$`, `\(…\)`, `\[…\]`) typeset with KaTeX. Prices such as `$5` are not treated as math.
  Clicking a to-do checkbox (`- [ ]`) in the preview updates the note. Without WebView2 a simpler built-in preview is used.
- **SQL in SSMS colours:** keywords blue, functions magenta, strings red, comments green, `AND`/`JOIN`/`NULL` grey, including T-SQL extras such as `TOP` and `GETDATE`.
- **JSON and SQL formatting:** **Format JSON** (Ctrl+Shift+J) and **Format SQL** (Ctrl+Shift+Q) work on the selection, on the note's ```json / ```sql blocks, or on the whole note.
  Invalid JSON reports its line and column. Code blocks in the preview also have a **Format** button.
- **Smart paste** (Ctrl+V): formatted text copied from ChatGPT, Gemini, Claude, a web page or Word becomes Markdown, keeping headings, lists, tables, code blocks with their language and `$…$` formulas.
  Ctrl+Shift+V pastes plain text.
- **Copy with formatting** (Edit menu, Ctrl+Shift+C) puts the note, or the text selected in the editor, on the clipboard with its formatting, ready to paste into Word, Outlook or Teams: headings, tables, highlighted code, checklists, links and formulas (as MathML). Apps that take only plain text get the Markdown.
- YAML front matter `title:` and `due:` is read on import and written on export.
- **Marginalia:** margin notes on the right, like comments in Word. Select a passage (or put the cursor on a line) and press Ctrl+Shift+M, or use the small "Add margin note" button that appears next to a selection in preview.
  Each card shows the quoted passage, your note and its date, with Edit, Resolve and Delete. In preview, cards sit next to the highlighted text; clicking a card in edit mode selects the passage.
  Anchors survive editing: a note remembers the passage and its surroundings, and lands under "The marked passage was not found" if the text is gone. F7 shows or hides the panel. Margin notes are stored encrypted with the note.
- **Themes:** System, Light, Sepia and Dark (**View → Theme**). The window, menu bar, title bar, note list, editor, preview, Marginalia and SQL colours all follow one palette.
- **Wide screens:** text stays at a readable width while code blocks and tables use the whole window. Drag the gap next to the note list to resize it.
- **Find** (Ctrl+F) inside a note with Find next / previous (F3 / Shift+F3) and **Find all**, which lists every matching line in the note or in all notes; double-click a result to jump to it. **Search notes** (Ctrl+Shift+F) filters the note list. Also **autosave** with a backup of the previous version, **tray mode** with auto-lock after 15 minutes, and **start with Windows**.

## Languages

Türkçe, English, Deutsch, Italiano, Français, Español and Português.
The app starts in your Windows language and can be switched from the **Dil / Language** menu. Translations are in `lang.inc`.

## Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+N | New note |
| Ctrl+S | Save |
| Ctrl+O | Import file (.md .txt .sql .json) |
| Ctrl+E | Export note (.md .txt .sql .json) |
| Ctrl+Shift+E | Export note as HTML |
| Ctrl+Shift+D | Export note as PDF |
| Ctrl+P or F5 | Preview / edit |
| Ctrl+V | Paste (converts formatted text to Markdown) |
| Ctrl+Shift+V | Paste as plain text |
| Ctrl+Shift+C | Copy with formatting (Word, Outlook, Teams) |
| Ctrl+Shift+J / Ctrl+Shift+Q | Format JSON / SQL |
| Ctrl+Shift+M | Add margin note |
| F7 | Show / hide Marginalia |
| Ctrl+B / Ctrl+I | Bold / italic |
| Ctrl+F | Find (Find next, Find previous, Find all) |
| F3 / Shift+F3 | Find next / previous |
| Ctrl+Shift+F | Search notes (filter the list) |
| Ctrl+L | Lock |
| Ctrl+Q | Exit |

## Where is my data?

`%APPDATA%\KisiselNotDefteri\notlar.dat` (backup: `notlar.bak`). The folder keeps the project's original name so existing notebooks keep working.

For portable use, put an empty file named `portable` next to the exe. Data is then written to a `Veri` folder next to the exe.

> Notebooks saved by this version (with Marginalia) cannot be opened by older versions of the app.
> If you lose both your password and your recovery key, your notes cannot be opened.
> While unlocked, notes are kept in memory so reminders can fire. The file on disk is always encrypted.

## Building

**MinGW-w64 (Linux or MSYS2):**

```bash
make
```

**Visual Studio:** run `build.bat` from an "x64 Native Tools Command Prompt".

## Security and privacy

- The program never goes online and needs no account or key. The code contains no embedded secrets, API keys or personal data.
- **Encryption:** AES-256-GCM. A random data key encrypts the notes. That key is wrapped with a key derived from the password (PBKDF2-SHA256, 400,000 iterations) and, if present, separately with the recovery key. The file header is authenticated, so damage or tampering is detected.
- **Without a password:** the data key is protected with Windows DPAPI and bound to the user's Windows account.
- **Preview:** Markdown output is sanitised with DOMPurify and the page runs under a strict Content-Security-Policy. Navigation and new windows are blocked. Only `http`, `https` and `mailto` links open, in the default browser.
- **Known behaviour:** the preview loads remote images linked in a note, so the image's server can see your IP address.
- **DLL safety:** `WebView2Loader.dll` is embedded in the exe and verified before loading. A DLL placed next to the exe is never used. System DLLs are loaded by full path.
- **Export:** "Export all notes to a folder" writes unencrypted `.md` files, with a warning first.

If you find a security issue, please report it through GitHub's **Security → Report a vulnerability** instead of a public issue.

## Releases

Versions are shown in Roman numerals in the app and on the website (1.1 is **I.I**, 2.0.3 is **II.N.III**, using N for zero). Git tags and file versions stay numeric, for example `v1.2.0`. What changed in each version is in [CHANGELOG.md](CHANGELOG.md), and what's coming next is in [ROADMAP.md](ROADMAP.md).


Built executables are not committed. Build with `make` and attach the exe to a GitHub **Release**. Unsigned executables may trigger a Windows SmartScreen warning.

## License

Copyright (C) 2026 MoonBrass Games

Cella Tabula is free software, licensed under the **GNU General Public License v3.0** (see [`LICENSE`](LICENSE)).
You may use, study, change and share it, including commercially. If you distribute it or a modified version, you must
release the complete source code under the same license and keep the copyright notice.
It may not be turned into a closed-source product.

If you want to use the code in a product under terms other than the GPL, contact MoonBrass Games for a commercial license.

**Name and logo:** the name "Cella Tabula", the MoonBrass name and the MoonBrass logo are not covered by the GPL.
Modified versions must use a different name and logo.

## Third-party components

Embedded in the exe for the preview: [marked](https://github.com/markedjs/marked) (MIT),
[DOMPurify](https://github.com/cure53/DOMPurify) (Apache-2.0 / MPL-2.0),
[highlight.js](https://highlightjs.org) (BSD-3), [KaTeX](https://katex.org) (MIT, with its fonts) and Microsoft's signed `WebView2Loader.dll`
(redistributable under the Microsoft WebView2 SDK license; source: NuGet package `Microsoft.Web.WebView2`).
License texts are in the `preview` folder.
