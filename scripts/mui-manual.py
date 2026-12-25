#!/usr/bin/env python3
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Make the manuals of the MUI client from docs/mui: as text, as AmigaGuide
and as a page for a browser, with the pictures beside them.

A line "[picture name.png: words]" ("[figura ...]" in the Italian one)
stands for a picture of docs/mui/pictures/<language>, or of the pictures
that all share in docs/mui/pictures. The text names its file, the guide has
a link that shows it, the page has it in its place. A picture that is not
there, and one that no manual shows, stop it. The English and the Italian
text are plain ASCII, the others UTF-8; the guide and the text come out in
the character set of the language's system.

usage: mui-manual.py <drawer>
"""
import html
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import txt2guide  # noqa: E402

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
DOCS = os.path.join(HERE, 'docs', 'mui')
PICTURE = re.compile(r'^\[(picture|figura) ([a-z0-9-]+\.png): (.+)\]$')
MANUALS = (('Manual-EN', 'en', 'Contents', 'Picture'),
           ('Manuale-IT', 'it', 'Indice', 'Figura'),
           ('Manual-DA', 'da', 'Indhold', 'Billede'),
           ('Manual-DE', 'de', 'Inhalt', 'Bild'),
           ('Manual-ES', 'es', 'Contenido', 'Imagen'),
           ('Manual-FI', 'fi', 'Sisällys', 'Kuva'),
           ('Manual-FR', 'fr', 'Sommaire', 'Image'),
           ('Manual-NL', 'nl', 'Inhoud', 'Afbeelding'),
           ('Manual-NO', 'no', 'Innhold', 'Bilde'),
           ('Manual-PL', 'pl', 'Spis treści', 'Ilustracja'),
           ('Manual-PT', 'pt', 'Conteúdo', 'Imagem'),
           ('Manual-SV', 'sv', 'Innehåll', 'Bild'))
CLOSED = {'perche', 'finche', 'poiche', 'ne', 'affinche', 'anziche'}
STYLE = """
body { font-family: sans-serif; line-height: 1.5; max-width: 860px;
  margin: 0 auto; padding: 24px; color: #1c2733; background: #ffffff; }
h1, h2, h3 { line-height: 1.25; }
h2 { margin-top: 2.2em; border-bottom: 2px solid #3f96d0; }
h3 { margin-bottom: 0.3em; color: #2a6f9f; }
a { color: #2a7fb8; }
img { max-width: 100%; border: 1px solid #c8d3dc; }
p.words { margin-top: 0.2em; color: #5a6a78; font-size: 90%; }
pre { background: #eef3f7; padding: 10px; overflow: auto; }
td { padding: 2px 18px 2px 0; vertical-align: top; }
td.key { white-space: nowrap; font-weight: bold; }
"""


def accents(text):
    """The Italian text is plain ASCII: e' becomes the letter."""
    def one(m):
        word, letter = m.group(1), m.group(2)
        if (word + letter).lower() == 'po':
            return m.group(0)
        low = 'aeiou'.index(letter.lower())
        new = 'àèìòù'[low]
        if (word + letter).lower() in CLOSED:
            new = 'é'
        if letter.isupper():
            new = new.upper()
        return word + new
    return re.sub(r"(?<![A-Za-z])([A-Za-z]*)([aeiouAEIOU])'(?![A-Za-z'])",
                  one, text)


def inline(text):
    text = html.escape(text, quote=False)
    return re.sub(r'(https://[^\s<]*[^\s<.,)])', r'<a href="\1">\1</a>', text)


def flow(lines, fix, where):
    """Paragraphs, items, keys, examples and pictures, as HTML."""
    out = []
    i = 0
    while i < len(lines):
        line = lines[i]
        found = PICTURE.match(line)
        if not line:
            i += 1
        elif found:
            words = inline(fix(found.group(3)))
            out.append('<p><img src="%s" alt="%s"></p>\n'
                       '<p class="words">%s</p>'
                       % (where[found.group(2)], words.replace('"', '&quot;'),
                          words))
            i += 1
        elif line.startswith('    '):
            code = []
            while i < len(lines) and (not lines[i] or
                                      lines[i].startswith('    ')):
                code.append(lines[i][4:])
                i += 1
            out.append('<pre>%s</pre>' % inline('\n'.join(code).rstrip()))
        elif line.startswith('- '):
            items = []
            while i < len(lines) and re.match(r'(- |  \S)', lines[i]):
                if lines[i].startswith('- '):
                    items.append(lines[i][2:])
                else:
                    items[-1] += ' ' + lines[i][2:]
                i += 1
            keys = [re.match(r'(\S+)\s{2,}(\S.*)$', t) for t in items]
            if len(items) > 1 and sum(k is not None for k in keys) > 3:
                pairs = [(k.group(1), k.group(2)) if k
                         else tuple(t.split(' ', 1))
                         for k, t in zip(keys, items)]
                out.append('<table>')
                out += ['<tr><td class="key">%s</td><td>%s</td></tr>'
                        % (inline(fix(a)), inline(fix(b))) for a, b in pairs]
                out.append('</table>')
            else:
                out.append('<ul>')
                out += ['<li>%s</li>' % inline(fix(t)) for t in items]
                out.append('</ul>')
        else:
            words = []
            while (i < len(lines) and lines[i] and lines[i][0] not in '-[' and
                   not lines[i].startswith('    ')):
                words.append(lines[i].strip())
                i += 1
            out.append('<p>%s</p>' % inline(fix(' '.join(words))))
    return out


def page(text, lang, contents, where):
    fix = accents if lang == 'it' else (lambda t: t)
    title, intro, sections = txt2guide.split(text)
    out = ['<!DOCTYPE html>', '<html lang="%s">' % lang, '<head>',
           '<meta charset="utf-8">',
           '<title>%s</title>' % inline(title),
           '<style>%s</style>' % STYLE, '</head>', '<body>',
           '<h1>%s</h1>' % inline(title)]
    out += flow(txt2guide.trim(intro), fix, where)
    out += ['<h2>%s</h2>' % contents, '<ul>']
    out += ['<li><a href="#s%d">%s</a></li>' % (n, inline(fix(s[0])))
            for n, s in enumerate(sections)]
    out.append('</ul>')
    for n, (head, lines) in enumerate(sections):
        out.append('<h2 id="s%d">%s</h2>' % (n, inline(fix(head))))
        run = []
        for i, line in enumerate(lines):
            if txt2guide.is_heading(lines, i):
                out += flow(run, fix, where)
                run = []
                out.append('<h3>%s</h3>' % inline(fix(line)))
            else:
                run.append(line)
        out += flow(run, fix, where)
    out += ['</body>', '</html>', '']
    return '\n'.join(out)


def pngs(drawer):
    if not os.path.isdir(drawer):
        return set()
    return {n for n in os.listdir(drawer) if n.endswith('.png')}


def main():
    if len(sys.argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    drawer = sys.argv[1]
    pictures = os.path.join(DOCS, 'pictures')
    shared = pngs(pictures)
    used = set()
    version = '1.0'
    os.makedirs(os.path.join(drawer, 'Pictures'), exist_ok=True)
    for name, lang, contents, label in MANUALS:
        charset = 'iso8859-2' if lang == 'pl' else 'latin-1'
        with open(os.path.join(DOCS, name + '.txt'), 'rb') as f:
            text = f.read().decode('ascii' if lang in ('en', 'it')
                                   else 'utf-8')
        if lang == 'en':
            version = re.search(r'Version: [a-z ]*([0-9.]+)', text).group(1)
        lines = text.split('\n')
        shown = {m.group(2) for m in map(PICTURE.match, lines) if m}
        own = pngs(os.path.join(pictures, lang))
        if own - shown or shown - own - shared:
            sys.stderr.write('%s: pictures that do not agree: %s\n'
                             % (name, sorted((own - shown) |
                                             (shown - own - shared))))
            return 1
        used |= shown - own
        where = {n: 'Pictures/%s%s' % (lang + '/' if n in own else '', n)
                 for n in shown}
        plain = [PICTURE.sub(lambda m: '[%s: %s]' % (where[m.group(2)],
                                                     m.group(3)), t)
                 for t in lines]
        base = os.path.join(drawer, name)
        with open(base + '.txt', 'wb') as f:
            f.write('\n'.join(plain).encode(charset))
        sys.argv = ['txt2guide', base + '.txt', base + '.guide', contents,
                    charset]
        if txt2guide.main() != 0:
            return 1
        with open(base + '.guide', encoding=charset) as f:
            guide = f.read()
        guide = re.sub(r'^(@\$VER: \S+) .*$', r'\1 ' + version, guide,
                       count=1, flags=re.M)
        guide = re.sub(r'^\[(Pictures/[a-z0-9/-]+)\.png: (.+)\]$',
                       lambda m: '@{" %s: %s " link "%s.png/Main"}'
                       % (label, m.group(2), m.group(1)), guide, flags=re.M)
        with open(base + '.guide', 'w', encoding=charset) as f:
            f.write(guide)
        with open(base + '.html', 'w', encoding='utf-8') as f:
            f.write(page(text, lang, contents, where))
        if own:
            os.makedirs(os.path.join(drawer, 'Pictures', lang), exist_ok=True)
        for n in sorted(own):
            shutil.copyfile(os.path.join(pictures, lang, n),
                            os.path.join(drawer, 'Pictures', lang, n))
    if used != shared:
        sys.stderr.write('shared pictures no manual shows: %s\n'
                         % sorted(shared - used))
        return 1
    for name in sorted(shared):
        shutil.copyfile(os.path.join(pictures, name),
                        os.path.join(drawer, 'Pictures', name))
    return 0


if __name__ == '__main__':
    sys.exit(main())
