#!/usr/bin/env python3
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Turn a manual the packaging wrote as plain text (Manual-EN.txt,
Manuale-IT.txt) into an AmigaGuide database beside it.

The text keeps its shape: a title underlined with '=', sections
underlined with '-', and inside a section short headings followed by
'- ' items. Each section becomes a node linked from the contents on the
first page; a section with headings gets a node per heading too. The
bytes go through as they are (Latin-1, or the character set named last); '@' and '\\'
are escaped, the only two characters AmigaGuide reads in plain text.

usage: txt2guide.py <manual.txt> <manual.guide> [contents-label [charset]]
"""
import re
import sys


def escape(line):
    return line.replace('\\', '\\\\').replace('@', '\\@')


def node_name(title, used):
    base = re.sub(r'[^A-Za-z0-9]+', '_', title).strip('_').upper() or 'NODE'
    name = base
    n = 2
    while name in used:
        name = '%s_%d' % (base, n)
        n += 1
    used.add(name)
    return name


def link(label, node):
    label = label.replace('"', "'")
    return '@{" %s " link %s}' % (escape(label), node)


def is_heading(lines, i):
    """A short line, alone, with '- ' items under it."""
    line = lines[i]
    if not line or line[0] in ' -' or len(line) > 40 or line.endswith('.'):
        return False
    if i + 1 >= len(lines) or not lines[i + 1].startswith('- '):
        return False
    return True


def split(text):
    lines = text.split('\n')
    title = lines[0]
    body = lines[1:]
    if body and set(body[0]) == {'='}:
        body = body[1:]
    intro = []
    sections = []
    i = 0
    while i < len(body):
        if (i + 1 < len(body) and body[i] and body[i + 1] and
                set(body[i + 1]) == {'-'} and
                len(body[i + 1]) == len(body[i])):
            sections.append([body[i], []])
            i += 2
            continue
        (sections[-1][1] if sections else intro).append(body[i])
        i += 1
    return title, intro, sections


def trim(lines):
    while lines and lines[0] == '':
        lines = lines[1:]
    while lines and lines[-1] == '':
        lines = lines[:-1]
    return lines


def main():
    if len(sys.argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    charset = sys.argv[4] if len(sys.argv) > 4 else 'latin-1'
    with open(sys.argv[1], 'rb') as f:
        text = f.read().decode(charset).replace('\r\n', '\n')
    contents = sys.argv[3] if len(sys.argv) > 3 else 'Contents'
    title, intro, sections = split(text)
    found = re.search(r'Versione?: *([0-9][0-9.]*)', text)  # EN or IT manual
    version = found.group(1) if found else '1.0'
    used = {'MAIN'}
    out = ['@database "%s"' % sys.argv[2].split('/')[-1],
           '@$VER: %s %s' % (sys.argv[2].split('/')[-1], version),
           '',
           '@node MAIN "%s"' % escape(title).replace('"', "'"),
           '@{b}%s@{ub}' % escape(title), '']
    out += [escape(l) for l in trim(intro)]
    out += ['', '@{b}%s@{ub}' % escape(contents), '']
    names = [node_name(s[0], used) for s in sections]
    for (head, _), name in zip(sections, names):
        out.append('  ' + link(head, name))
    out += ['@endnode', '']
    for idx, ((head, lines), name) in enumerate(zip(sections, names)):
        lines = trim(lines)
        parts = []  # (heading, lines) inside the section
        lead = []
        i = 0
        while i < len(lines):
            if is_heading(lines, i):
                parts.append([lines[i], []])
            elif parts:
                parts[-1][1].append(lines[i])
            else:
                lead.append(lines[i])
            i += 1
        prev = names[idx - 1] if idx > 0 else 'MAIN'
        nxt = names[idx + 1] if idx + 1 < len(names) else 'MAIN'
        out.append('@node %s "%s"' % (name, escape(head).replace('"', "'")))
        out.append('@prev %s' % prev)
        out.append('@next %s' % nxt)
        out += ['@{b}%s@{ub}' % escape(head), '']
        out += [escape(l) for l in trim(lead)]
        sub = []
        if len(parts) > 1:
            if trim(lead):
                out.append('')
            for p in parts:
                sname = node_name(name + '_' + p[0], used)
                sub.append((p, sname))
                out.append('  ' + link(p[0], sname))
        elif parts:
            out += ['', '@{b}%s@{ub}' % escape(parts[0][0])]
            out += [escape(l) for l in trim(parts[0][1])]
        out += ['', link(contents, 'MAIN'), '@endnode', '']
        for k, (p, sname) in enumerate(sub):
            out.append('@node %s "%s"' % (
                sname, escape(head + ': ' + p[0]).replace('"', "'")))
            out.append('@toc %s' % name)
            out.append('@prev %s' % (sub[k - 1][1] if k > 0 else name))
            out.append('@next %s' % (sub[k + 1][1] if k + 1 < len(sub)
                                     else nxt))
            out += ['@{b}%s@{ub}' % escape(p[0]), '']
            out += [escape(l) for l in trim(p[1])]
            out += ['', link(head, name) + '  ' + link(contents, 'MAIN'),
                    '@endnode', '']
    with open(sys.argv[2], 'wb') as f:
        f.write('\n'.join(out).encode(charset))
    return 0


if __name__ == '__main__':
    sys.exit(main())
