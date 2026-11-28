// =====================================================================
//  JSON biçimlendirici / sıkıştırıcı ve SQL güzelleştirici.
//  Yalnızca standart C++ kullanır; satır sonu olarak "\r\n" üretir.
// =====================================================================
#pragma once
#include <string>
#include <vector>
#include <cwctype>
#include <algorithm>

// ---------------------------------------------------------------------
//  JSON
// ---------------------------------------------------------------------
struct JsonResult {
    bool ok = false;
    std::wstring text;     // biçimlenmiş metin
    int line = 0, col = 0; // hata konumu (1'den başlar)
};

class JsonFormatter {
    const std::wstring& s;
    size_t i = 0, n;
    bool pretty;
    int indent = 0, depth = 0;
    size_t errPos = std::wstring::npos;
    std::wstring out;

    wchar_t peek() const { return i < n ? s[i] : 0; }
    void ws() { while (i < n && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'\r' || s[i] == L'\n' || s[i] == 0xFEFF)) i++; }
    bool fail() { if (errPos == std::wstring::npos) errPos = i; return false; }
    void nl() { if (pretty) { out += L"\r\n"; out.append((size_t)indent * 2, L' '); } }
    bool lit(const wchar_t* w) {
        size_t k = 0;
        while (w[k]) { if (i + k >= n || s[i + k] != w[k]) return fail(); k++; }
        out += w; i += k;
        return true;
    }
    bool str() {
        if (peek() != L'"') return fail();
        size_t st = i++;
        while (i < n) {
            wchar_t c = s[i];
            if (c == L'"') { i++; out.append(s, st, i - st); return true; }
            if (c < 0x20) return fail();
            if (c == L'\\') {
                if (i + 1 >= n) { i++; return fail(); }
                wchar_t e = s[i + 1];
                if (e == L'u') {
                    for (int k = 2; k < 6; k++) if (i + k >= n || !iswxdigit(s[i + k])) { i += k; return fail(); }
                    i += 6;
                    continue;
                }
                if (!wcschr(L"\"\\/bfnrt", e)) { i++; return fail(); }
                i += 2;
                continue;
            }
            i++;
        }
        return fail();
    }
    bool num() {
        size_t st = i;
        if (peek() == L'-') i++;
        if (peek() == L'0') i++;
        else if (peek() >= L'1' && peek() <= L'9') { while (iswdigit(peek())) i++; }
        else return fail();
        if (peek() == L'.') { i++; if (!iswdigit(peek())) return fail(); while (iswdigit(peek())) i++; }
        if (peek() == L'e' || peek() == L'E') {
            i++;
            if (peek() == L'+' || peek() == L'-') i++;
            if (!iswdigit(peek())) return fail();
            while (iswdigit(peek())) i++;
        }
        out.append(s, st, i - st);
        return true;
    }
    bool value() {
        ws();
        if (++depth > 1000) return fail();
        bool ok;
        switch (peek()) {
        case L'{': ok = container(L'{', L'}', true); break;
        case L'[': ok = container(L'[', L']', false); break;
        case L'"': ok = str(); break;
        case L't': ok = lit(L"true"); break;
        case L'f': ok = lit(L"false"); break;
        case L'n': ok = lit(L"null"); break;
        default:   ok = (peek() == L'-' || iswdigit(peek())) ? num() : fail();
        }
        depth--;
        return ok;
    }
    bool container(wchar_t open, wchar_t close, bool isObj) {
        out += open; i++;
        ws();
        if (peek() == close) { i++; out += close; return true; }
        indent++;
        for (;;) {
            nl();
            ws();
            if (isObj) {
                if (!str()) return false;
                ws();
                if (peek() != L':') return fail();
                i++;
                out += pretty ? L": " : L":";
            }
            if (!value()) return false;
            ws();
            if (peek() == L',') { i++; out += L','; continue; }
            if (peek() == close) { i++; indent--; nl(); out += close; return true; }
            return fail();
        }
    }
public:
    JsonFormatter(const std::wstring& src, bool pr) : s(src), n(src.size()), pretty(pr) {}
    JsonResult run() {
        JsonResult r;
        bool ok = value();
        if (ok) { ws(); if (i < n) ok = fail(); }
        if (ok) { r.ok = true; r.text = out; return r; }
        size_t p = std::min(errPos, n);
        r.line = 1; r.col = 1;
        for (size_t k = 0; k < p; k++) {
            if (s[k] == L'\n') { r.line++; r.col = 1; }
            else if (s[k] != L'\r') r.col++;
        }
        return r;
    }
};

static JsonResult FormatJson(const std::wstring& src, bool pretty) {
    JsonFormatter f(src, pretty);
    return f.run();
}

// ---------------------------------------------------------------------
//  SQL
// ---------------------------------------------------------------------
namespace sqlfmt {

enum TokT { WORD, QUOTED, STRING, NUM, OP, LP, RP, COMMA, SEMI, DOT, LCOMMENT, BCOMMENT };
struct Tok { TokT t; std::wstring v; std::wstring up; bool kw = false; };

static std::wstring Upper(const std::wstring& s) {
    std::wstring r = s;
    for (wchar_t& c : r) if (c < 128) c = (wchar_t)towupper(c);
    return r;
}

static const wchar_t* KEYWORDS[] = {
    L"SELECT", L"FROM", L"WHERE", L"AND", L"OR", L"NOT", L"IN", L"IS", L"NULL", L"AS", L"ON", L"JOIN",
    L"LEFT", L"RIGHT", L"INNER", L"OUTER", L"FULL", L"CROSS", L"NATURAL", L"GROUP", L"BY", L"ORDER", L"HAVING",
    L"LIMIT", L"OFFSET", L"FETCH", L"NEXT", L"ROWS", L"ROW", L"ONLY", L"FIRST", L"UNION", L"ALL", L"DISTINCT",
    L"INSERT", L"INTO", L"VALUES", L"UPDATE", L"SET", L"DELETE", L"CREATE", L"TABLE", L"ALTER", L"DROP",
    L"INDEX", L"VIEW", L"PRIMARY", L"KEY", L"FOREIGN", L"REFERENCES", L"DEFAULT", L"CONSTRAINT", L"UNIQUE",
    L"CHECK", L"CASE", L"WHEN", L"THEN", L"ELSE", L"END", L"EXISTS", L"BETWEEN", L"LIKE", L"ILIKE", L"ASC",
    L"DESC", L"WITH", L"RECURSIVE", L"TOP", L"RETURNING", L"EXCEPT", L"INTERSECT", L"OVER", L"PARTITION",
    L"WINDOW", L"QUALIFY", L"USING", L"APPLY", L"IF", L"REPLACE", L"TRUNCATE", L"ADD", L"COLUMN", L"TRUE",
    L"FALSE", L"COUNT", L"SUM", L"AVG", L"MIN", L"MAX", L"COALESCE", L"CAST", L"NULLIF", L"ROUND", L"LOWER",
    L"UPPER", L"TRIM", L"SUBSTRING", L"CONCAT", L"LENGTH", L"NOW", L"EXTRACT", L"INTERVAL", L"CONFLICT",
    L"DO", L"NOTHING", L"VARCHAR", L"CHAR", L"INT", L"INTEGER", L"BIGINT", L"SMALLINT", L"DECIMAL", L"NUMERIC",
    L"FLOAT", L"REAL", L"DOUBLE", L"BOOLEAN", L"BOOL", L"DATE", L"TIME", L"TIMESTAMP", L"TEXT", L"SERIAL",
    L"AUTO_INCREMENT", L"IDENTITY", L"NVARCHAR", L"UNSIGNED", L"BEGIN", L"COMMIT", L"ROLLBACK", L"TRANSACTION",
    L"GRANT", L"REVOKE", L"TO", L"PROCEDURE", L"FUNCTION", L"RETURNS", L"DECLARE", L"EXEC", L"EXECUTE",
    L"MERGE", L"MATCHED", L"LATERAL", L"ANY", L"SOME", L"ESCAPE", L"COLLATE", L"NULLS", L"LAST", L"ROW_NUMBER",
    L"RANK", L"DENSE_RANK", L"LAG", L"LEAD", L"STRING_AGG", L"GROUP_CONCAT", L"ARRAY_AGG",
    L"USE", L"GO", L"PRINT", L"WHILE", L"RETURN", L"THROW", L"TRY", L"CATCH", L"NOCOUNT", L"OFF", L"OUTPUT",
    L"NOLOCK", L"OBJECT_ID", L"ISNULL", L"GETDATE", L"DATEADD", L"DATEDIFF", L"CONVERT", L"IIF", L"PROC", L"TRAN", nullptr
};
static bool IsKeyword(const std::wstring& up) {
    for (int k = 0; KEYWORDS[k]; k++) if (up == KEYWORDS[k]) return true;
    return false;
}
// Fonksiyon olarak kullanılan (ardından parantez gelince boşluk konmayan) anahtar sözcükler
static bool IsFuncKeyword(const std::wstring& up) {
    static const wchar_t* f[] = { L"COUNT", L"SUM", L"AVG", L"MIN", L"MAX", L"COALESCE", L"CAST", L"NULLIF",
        L"ROUND", L"LOWER", L"UPPER", L"TRIM", L"SUBSTRING", L"CONCAT", L"LENGTH", L"NOW", L"EXTRACT",
        L"ROW_NUMBER", L"RANK", L"DENSE_RANK", L"LAG", L"LEAD", L"STRING_AGG", L"GROUP_CONCAT", L"ARRAY_AGG",
        L"VARCHAR", L"CHAR", L"DECIMAL", L"NUMERIC", L"NVARCHAR", L"FLOAT", L"REPLACE", L"LEFT", L"RIGHT",
        L"OBJECT_ID", L"ISNULL", L"GETDATE", L"DATEADD", L"DATEDIFF", L"CONVERT", L"IIF", nullptr };
    for (int k = 0; f[k]; k++) if (up == f[k]) return true;
    return false;
}

static std::vector<Tok> Lex(const std::wstring& s) {
    std::vector<Tok> v;
    size_t i = 0, n = s.size();
    // # ile başlayan adlar T-SQL geçici tablolarıdır (#A, ##Global)
    auto isWordStart = [](wchar_t c) { return iswalpha(c) || c == L'_' || c == L'#' || c >= 128; };
    auto isWordChar = [](wchar_t c) { return iswalnum(c) || c == L'_' || c == L'$' || c == L'#' || c >= 128; };
    while (i < n) {
        wchar_t c = s[i];
        if (iswspace(c)) { i++; continue; }
        Tok t;
        size_t st = i;
        if (c == L'-' && i + 1 < n && s[i + 1] == L'-') {
            while (i < n && s[i] != L'\n' && s[i] != L'\r') i++;
            t.t = LCOMMENT;
        } else if (c == L'/' && i + 1 < n && s[i + 1] == L'*') {
            size_t e = s.find(L"*/", i + 2);
            i = e == std::wstring::npos ? n : e + 2;
            t.t = BCOMMENT;
        } else if (c == L'\'') {
            i++;
            while (i < n) {
                if (s[i] == L'\\' && i + 1 < n) { i += 2; continue; }
                if (s[i] == L'\'') { if (i + 1 < n && s[i + 1] == L'\'') { i += 2; continue; } i++; break; }
                i++;
            }
            t.t = STRING;
        } else if (c == L'"' || c == L'`' || c == L'[') {
            wchar_t close = c == L'[' ? L']' : c;
            i++;
            while (i < n) {
                if (s[i] == close) { if (close != L']' && i + 1 < n && s[i + 1] == close) { i += 2; continue; } i++; break; }
                i++;
            }
            t.t = QUOTED;
        } else if (iswdigit(c) || (c == L'.' && i + 1 < n && iswdigit(s[i + 1]))) {
            while (i < n && (iswalnum(s[i]) || s[i] == L'.')) {
                if ((s[i] == L'e' || s[i] == L'E') && i + 1 < n && (s[i + 1] == L'+' || s[i + 1] == L'-')) i++;
                i++;
            }
            t.t = NUM;
        } else if (isWordStart(c) || ((c == L'@' || c == L':' || c == L'$') && i + 1 < n && (isWordChar(s[i + 1]) || s[i + 1] == L'@'))) {
            // N'..', E'..', X'..' önekli metinler
            if ((c == L'N' || c == L'n' || c == L'E' || c == L'e' || c == L'X' || c == L'x' || c == L'B' || c == L'b') &&
                i + 1 < n && s[i + 1] == L'\'') {
                i += 2;
                while (i < n) {
                    if (s[i] == L'\\' && i + 1 < n) { i += 2; continue; }
                    if (s[i] == L'\'') { if (i + 1 < n && s[i + 1] == L'\'') { i += 2; continue; } i++; break; }
                    i++;
                }
                t.t = STRING;
            } else {
                i++;
                while (i < n && (isWordChar(s[i]) || s[i] == L'@')) i++;
                t.t = WORD;
            }
        } else if (c == L'(') { i++; t.t = LP; }
        else if (c == L')') { i++; t.t = RP; }
        else if (c == L',') { i++; t.t = COMMA; }
        else if (c == L';') { i++; t.t = SEMI; }
        else if (c == L'.') { i++; t.t = DOT; }
        else {
            static const wchar_t* ops[] = { L"->>", L"<=>", L"<=", L">=", L"<>", L"!=", L"||", L"::", L":=", L"=>", L"->", nullptr };
            bool m = false;
            for (int k = 0; ops[k]; k++) {
                size_t L = wcslen(ops[k]);
                if (s.compare(i, L, ops[k]) == 0) { i += L; m = true; break; }
            }
            if (!m) i++;
            t.t = OP;
        }
        t.v = s.substr(st, i - st);
        if (t.t == WORD) { t.up = Upper(t.v); t.kw = IsKeyword(t.up); }
        v.push_back(t);
    }
    // Birleşik anahtar sözcükler
    static const wchar_t* combos[][4] = {
        { L"LEFT", L"OUTER", L"JOIN", nullptr }, { L"RIGHT", L"OUTER", L"JOIN", nullptr }, { L"FULL", L"OUTER", L"JOIN", nullptr },
        { L"GROUP", L"BY", nullptr }, { L"ORDER", L"BY", nullptr }, { L"PARTITION", L"BY", nullptr },
        { L"UNION", L"ALL", nullptr }, { L"INSERT", L"INTO", nullptr }, { L"DELETE", L"FROM", nullptr },
        { L"LEFT", L"JOIN", nullptr }, { L"RIGHT", L"JOIN", nullptr }, { L"FULL", L"JOIN", nullptr },
        { L"INNER", L"JOIN", nullptr }, { L"CROSS", L"JOIN", nullptr }, { L"NATURAL", L"JOIN", nullptr },
        { L"CROSS", L"APPLY", nullptr }, { L"OUTER", L"APPLY", nullptr }, { L"SELECT", L"DISTINCT", nullptr },
        { L"CREATE", L"TABLE", nullptr }, { L"ON", L"CONFLICT", nullptr },
    };
    std::vector<Tok> r;
    for (size_t k = 0; k < v.size(); k++) {
        bool merged = false;
        if (v[k].t == WORD) {
            for (auto& cb : combos) {
                size_t m = 0;
                while (cb[m] && k + m < v.size() && v[k + m].t == WORD && v[k + m].up == cb[m]) m++;
                if (!cb[m] && m > 1) {
                    Tok t; t.t = WORD; t.kw = true;
                    for (size_t q = 0; q < m; q++) { if (q) t.up += L' '; t.up += cb[q]; }
                    t.v = t.up;
                    r.push_back(t);
                    k += m - 1;
                    merged = true;
                    break;
                }
            }
        }
        if (!merged) r.push_back(v[k]);
    }
    return r;
}

static bool In(const std::wstring& u, std::initializer_list<const wchar_t*> l) {
    for (const wchar_t* x : l) if (u == x) return true;
    return false;
}

class Formatter {
    std::vector<Tok> tk;
    std::wstring out;
    enum PK { P_INLINE, P_SUB, P_LIST };
    struct Paren { PK kind; int savedBase; int closeIndent; };
    std::vector<Paren> parens;
    int base = 0;
    bool lineStart = true;
    std::wstring clause;          // son ana cümle (SELECT, WHERE, JOIN...)
    bool betweenPending = false;
    bool unaryNext = false;
    bool createStmt = false;
    int caseDepth = 0;       // CASE ... END içinde miyiz
    int blockDepth = 0;      // BEGIN ... END girintisi
    bool ifPending = false;  // IF koşulundan sonraki ifade bir kademe içeri girer

    // Yeni bir ifadeye başlarken IF gövdesi girintisini uygula
    void beginStmt() {
        if (ifPending && parens.empty()) { base = blockDepth + 1; ifPending = false; }
    }

    void trimEnd() { while (!out.empty() && out.back() == L' ') out.pop_back(); }
    void newline(int lvl) {
        trimEnd();
        if (!out.empty() && out.back() != L'\n') out += L"\r\n";
        out.append((size_t)std::max(0, lvl) * 4, L' ');
        lineStart = true;
    }
    void emit(const std::wstring& s, bool space) {
        if (!lineStart && space) out += L' ';
        out += s;
        lineStart = false;
    }
    bool queryLevel() const { return parens.empty() || parens.back().kind != P_INLINE; }
    int contentIndent() const { return base + 1 + (clause == L"JOIN" ? 1 : 0); }

    bool spaceBefore(const Tok* prev, const Tok& cur) const {
        if (!prev) return false;
        if (unaryNext) return false;
        if (prev->t == LP || prev->t == DOT) return false;
        if (cur.t == RP || cur.t == COMMA || cur.t == SEMI || cur.t == DOT) return false;
        if (cur.t == OP && cur.v == L"::") return false;
        if (prev->t == OP && prev->v == L"::") return false;
        if (cur.t == LP) {
            if (prev->t == WORD && !prev->kw && parens.empty() && (clause == L"INSERT INTO" || createStmt)) return true;
            if (prev->t == WORD && (!prev->kw || IsFuncKeyword(prev->up))) return false;
            if (prev->t == QUOTED) return false;
        }
        return true;
    }
public:
    explicit Formatter(const std::wstring& src) : tk(Lex(src)) {}

    std::wstring run() {
        const Tok* prev = nullptr;
        for (size_t k = 0; k < tk.size(); k++) {
            Tok& t = tk[k];
            const Tok* next = k + 1 < tk.size() ? &tk[k + 1] : nullptr;
            std::wstring text = (t.t == WORD && t.kw) ? t.up : t.v;
            bool sp = spaceBefore(prev, t);
            unaryNext = false;

            if (t.t == LCOMMENT) {
                emit(text, true);
                newline(clause.empty() ? base : contentIndent());
                prev = nullptr;
                continue;
            }
            if (t.t == WORD && t.kw && t.up == L"CASE") caseDepth++;
            if (t.t == WORD && t.kw && parens.empty()) {
                const std::wstring& u = t.up;
                // T-SQL ifade başlangıçları
                if (u == L"END" && caseDepth > 0) { caseDepth--; emit(text, sp); prev = &t; continue; }
                if (u == L"IF" || u == L"WHILE" || (u == L"ELSE" && caseDepth == 0)) {
                    base = blockDepth; newline(base); emit(text, false);
                    clause = u; ifPending = true; prev = &t; continue;
                }
                if (u == L"BEGIN" && caseDepth == 0) {
                    base = blockDepth; ifPending = false; newline(base); emit(text, false);
                    blockDepth++; base = blockDepth; clause.clear(); prev = &t; continue;
                }
                if (u == L"END" && caseDepth == 0) {
                    if (blockDepth > 0) blockDepth--;
                    base = blockDepth; newline(base); emit(text, false); clause.clear(); prev = &t; continue;
                }
                if (u == L"GO") {
                    base = blockDepth = 0; ifPending = false; newline(0); emit(text, false);
                    trimEnd(); out += L"\r\n\r\n"; lineStart = true; clause.clear(); prev = nullptr; continue;
                }
                if (In(u, { L"USE", L"DECLARE", L"EXEC", L"EXECUTE", L"PRINT", L"RETURN", L"THROW" }) ||
                    (u == L"SET" && clause != L"UPDATE" && clause != L"ON CONFLICT")) {
                    beginStmt(); newline(base); emit(text, false); clause = L"STMT"; prev = &t; continue;
                }
                if (u == L"WITH" && next && next->t == LP) { emit(text, sp); prev = &t; continue; }   // tablo ipucu: WITH (NOLOCK)
                if (u == L"INTO" && (clause == L"SELECT" || clause == L"SELECT DISTINCT")) {
                    newline(base); emit(text, false); clause = L"INTO"; prev = &t; continue;
                }
                if (In(u, { L"SELECT", L"SELECT DISTINCT", L"INSERT INTO", L"UPDATE", L"DELETE FROM", L"WITH", L"CREATE TABLE",
                            L"CREATE", L"ALTER", L"DROP", L"TRUNCATE", L"MERGE" }) && clause != L"ON CONFLICT")
                    beginStmt();
            }
            if (t.t == WORD && t.kw && queryLevel()) {
                const std::wstring& u = t.up;
                if (In(u, { L"SELECT", L"SELECT DISTINCT", L"FROM", L"WHERE", L"GROUP BY", L"ORDER BY", L"HAVING",
                            L"SET", L"VALUES", L"RETURNING", L"WINDOW", L"QUALIFY" })) {
                    if (u == L"SET" && clause == L"ON CONFLICT") { emit(text, sp); prev = &t; continue; }
                    newline(base);
                    emit(text, false);
                    clause = u;
                    newline(base + 1);
                    prev = nullptr;
                    continue;
                }
                if (In(u, { L"UNION", L"UNION ALL", L"EXCEPT", L"INTERSECT" })) {
                    newline(base); emit(text, false); clause.clear(); newline(base); prev = nullptr; continue;
                }
                if (In(u, { L"LIMIT", L"OFFSET", L"FETCH", L"INSERT INTO", L"UPDATE", L"DELETE FROM", L"WITH",
                            L"CREATE TABLE", L"CREATE", L"ALTER", L"DROP", L"TRUNCATE", L"ON CONFLICT" })) {
                    if (u == L"UPDATE" && clause == L"ON CONFLICT") { emit(text, sp); prev = &t; continue; }
                    newline(base); emit(text, false);
                    clause = u;
                    if (u == L"CREATE TABLE" || u == L"CREATE") createStmt = true;
                    prev = &t;
                    continue;
                }
                if (u.find(L"JOIN") != std::wstring::npos || u == L"CROSS APPLY" || u == L"OUTER APPLY") {
                    newline(base + 1); emit(text, false); clause = L"JOIN"; prev = &t; continue;
                }
                if (u == L"BETWEEN") { betweenPending = true; emit(text, sp); prev = &t; continue; }
                if (u == L"AND" || u == L"OR") {
                    if (u == L"AND" && betweenPending) { betweenPending = false; emit(text, sp); prev = &t; continue; }
                    if (In(clause, { L"WHERE", L"HAVING", L"JOIN", L"QUALIFY" })) {
                        newline(contentIndent()); emit(text, false); prev = &t; continue;
                    }
                }
            }
            switch (t.t) {
            case LP: {
                Paren p{ P_INLINE, base, base };
                bool sub = next && next->t == WORD && (next->up == L"SELECT" || next->up == L"SELECT DISTINCT" || next->up == L"WITH");
                bool list = !sub && createStmt && parens.empty();
                emit(L"(", sp);
                if (sub) {
                    p.kind = P_SUB;
                    bool cte = clause == L"WITH";
                    p.closeIndent = cte ? base : base + 1;
                    parens.push_back(p);
                    base = cte ? base + 1 : base + 2;
                    clause.clear();
                }
                else if (list) { p.kind = P_LIST; parens.push_back(p); newline(base + 1); }
                else parens.push_back(p);
                prev = &t;
                continue;
            }
            case RP: {
                if (!parens.empty()) {
                    Paren p = parens.back();
                    parens.pop_back();
                    if (p.kind == P_SUB) { base = p.savedBase; newline(p.closeIndent); emit(L")", false); clause = p.closeIndent == base ? L"WITH" : L"SUB"; prev = &t; continue; }
                    if (p.kind == P_LIST) { newline(base); emit(L")", false); prev = &t; continue; }
                }
                emit(L")", false);
                prev = &t;
                continue;
            }
            case COMMA:
                emit(L",", false);
                if (!parens.empty() && parens.back().kind == P_LIST) newline(base + 1);
                else if (queryLevel() && In(clause, { L"SELECT", L"SELECT DISTINCT", L"FROM", L"GROUP BY", L"ORDER BY",
                                                     L"SET", L"VALUES", L"RETURNING" }))
                    newline(base + 1);
                prev = &t;
                continue;
            case SEMI:
                emit(L";", false);
                base = blockDepth; parens.clear(); clause.clear(); createStmt = false; betweenPending = false; ifPending = false; caseDepth = 0;
                trimEnd();
                out += blockDepth > 0 ? L"\r\n" : L"\r\n\r\n";   // blok içinde boş satır bırakma
                lineStart = true;
                prev = nullptr;
                continue;
            case OP:
                if ((t.v == L"-" || t.v == L"+") &&
                    (!prev || prev->t == OP || prev->t == LP || prev->t == COMMA || (prev->t == WORD && prev->kw && !IsFuncKeyword(prev->up))))
                    { emit(text, sp); unaryNext = true; prev = &t; continue; }
                emit(text, sp);
                prev = &t;
                continue;
            default:
                emit(text, sp);
                prev = &t;
                continue;
            }
        }
        trimEnd();
        while (out.size() >= 2 && out.compare(out.size() - 2, 2, L"\r\n") == 0) out.erase(out.size() - 2);
        size_t a = 0;
        while (a < out.size() && (out[a] == L'\r' || out[a] == L'\n')) a++;
        return out.substr(a);
    }
};

} // namespace sqlfmt

static std::wstring FormatSql(const std::wstring& src) {
    sqlfmt::Formatter f(src);
    return f.run();
}

// ---------------------------------------------------------------------
//  Markdown içindeki çitli kod bloklarını bulma
// ---------------------------------------------------------------------
struct FenceBlock { std::wstring lang; size_t start, end; };   // [start, end): içerik

static bool LangIsJson(const std::wstring& l) { return l == L"json" || l == L"jsonc" || l == L"json5" || l == L"geojson"; }
static bool LangIsSql(const std::wstring& l) {
    return l == L"sql" || l == L"mysql" || l == L"pgsql" || l == L"postgresql" || l == L"postgres" || l == L"tsql" ||
           l == L"plsql" || l == L"sqlite" || l == L"mssql" || l == L"mariadb";
}

static std::vector<FenceBlock> FindFences(const std::wstring& s) {
    std::vector<FenceBlock> r;
    size_t p = 0;
    bool in = false;
    wchar_t fch = 0; size_t flen = 0;
    FenceBlock cur{ L"", 0, 0 };
    while (p <= s.size()) {
        size_t e = s.find(L'\n', p);
        size_t lineEnd = e == std::wstring::npos ? s.size() : e;
        size_t le = lineEnd;
        if (le > p && s[le - 1] == L'\r') le--;
        size_t q = p, sp = 0;
        while (q < le && s[q] == L' ' && sp < 4) { q++; sp++; }
        size_t run = 0;
        wchar_t ch = q < le ? s[q] : 0;
        if (sp < 4 && (ch == L'`' || ch == L'~')) while (q + run < le && s[q + run] == ch) run++;
        if (!in) {
            if (run >= 3) {
                in = true; fch = ch; flen = run;
                std::wstring info = s.substr(q + run, le - q - run);
                size_t a = 0;
                while (a < info.size() && iswspace(info[a])) a++;
                size_t b = a;
                while (b < info.size() && !iswspace(info[b]) && info[b] != L'{') b++;
                cur.lang = info.substr(a, b - a);
                for (wchar_t& c : cur.lang) c = (wchar_t)towlower(c);
                cur.start = e == std::wstring::npos ? s.size() : e + 1;
            }
        } else if (run >= flen && ch == fch) {
            bool onlyFence = true;
            for (size_t k = q + run; k < le; k++) if (!iswspace(s[k])) { onlyFence = false; break; }
            if (onlyFence) {
                in = false;
                size_t end = p;
                if (end > cur.start && s[end - 1] == L'\n') end--;
                if (end > cur.start && s[end - 1] == L'\r') end--;
                cur.end = std::max(cur.start, end);
                r.push_back(cur);
            }
        }
        if (e == std::wstring::npos) break;
        p = e + 1;
    }
    return r;
}
