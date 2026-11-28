"""tools/translations.py içindeki tablodan lang.inc dosyasını üretir.

Kullanım: python3 tools/gen_lang.py
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from translations import T

def lit(s):
    out = []
    for c in s:
        if c == '\\': out.append('\\\\')
        elif c == '"': out.append('\\"')
        elif c == '\n': out.append('\\n')
        elif c == '\t': out.append('\\t')
        elif c == '\r': out.append('\\r')
        else: out.append(c)
    return 'L"' + ''.join(out) + '"'

lines = ['// Çeviri tablosu: Türkçe (kaynak), English, Deutsch, Italiano, Français, Español, Português']
for k in sorted(T):
    v = T[k]
    assert len(v) == 6, k
    cells = [lit(k)] + [lit(x) for x in v]
    lines.append('{ { ' + ',\n    '.join(cells) + ' } },')
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
with open(os.path.join(root, 'lang.inc'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('\n'.join(lines) + '\n')
