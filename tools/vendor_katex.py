#!/usr/bin/env python3
"""KaTeX'i önizlemeye hazırlar.

Kullanım: python3 tools/vendor_katex.py <katex-paket>/dist

- katex.min.js olduğu gibi kopyalanır.
- katex.min.css içindeki yazı tipleri yalnız woff2 olarak data: URI'ye gömülür
  (önizleme ve dışa aktarılan HTML dosyaya erişemez).
"""
import base64, os, re, shutil, sys

dist = sys.argv[1]
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'preview')
shutil.copyfile(os.path.join(dist, 'katex.min.js'), os.path.join(out, 'katex.min.js'))
css = open(os.path.join(dist, 'katex.min.css'), encoding='utf-8').read()

def font(m):
    name = m.group(1)
    data = open(os.path.join(dist, 'fonts', name + '.woff2'), 'rb').read()
    return 'src:url(data:font/woff2;base64,' + base64.b64encode(data).decode() + ') format("woff2")'

css, n = re.subn(r'src:url\(fonts/([A-Za-z0-9_-]+)\.woff2\) format\("woff2"\)(?:,url\([^)]*\) format\("[a-z]+"\))*', font, css)
assert n > 0 and 'url(fonts/' not in css, 'yazı tipi kalıbı değişmiş'
open(os.path.join(out, 'katex.css'), 'w', encoding='utf-8').write(css)
print('fonts:', n, 'css bytes:', len(css))
