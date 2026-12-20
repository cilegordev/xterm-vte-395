#!/usr/bin/env python3
"""Project rule: comments and documentation contain no semicolon.

C sources are checked comment by comment, so that statements and string
literals are left alone. Text, build, script, man page and spec files are
checked as a whole. License texts, upstream documents and desktop entries
are exempt because their content is fixed by other rules.
"""
import pathlib
import sys

SEMI = chr(59)
root = pathlib.Path(sys.argv[1])

C_FILES = ["src/main.c", "src/config.c", "src/config.h", "src/resize.c"]
STRICT = [
    "README.md", "README.id.md", "CHANGELOG.md", "meson.build",
    "meson_options.txt", ".gitignore", "data/xterm.conf",
    "data/xterm.appdata.xml", "data/ui/window.ui",
    "data/ui/search-popover.ui", "data/ui/xterm.gresource.xml",
    "packaging/xterm-vte.spec", "scripts/uxterm", "scripts/koi8rxterm",
    "tests/cli-test.sh", "tests/check-comments.py",
    "man/xterm.1", "man/resize.1", "man/uxterm.1", "man/koi8rxterm.1",
]


def c_comments(text):
    """Yield (line, comment text) for every comment of a C file."""
    i, n, line = 0, len(text), 1
    while i < n:
        two = text[i:i + 2]
        ch = text[i]
        if two == "/*":
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
            yield line, text[i:end]
            line += text.count("\n", i, end)
            i = end
        elif two == "//":
            end = text.find("\n", i)
            end = n if end < 0 else end
            yield line, text[i:end]
            i = end
        elif ch in "\"'":
            j = i + 1
            while j < n and text[j] != ch:
                j += 2 if text[j] == "\\" else 1
            line += text.count("\n", i, j)
            i = j + 1
        else:
            if ch == "\n":
                line += 1
            i += 1


bad = 0
for name in C_FILES:
    text = (root / name).read_text(encoding="utf-8")
    for line, comment in c_comments(text):
        if SEMI in comment:
            print(f"{name}:{line}: semicolon in comment")
            bad += 1

for name in STRICT:
    path = root / name
    if not path.exists():
        print(f"{name}: missing")
        bad += 1
        continue
    for number, content in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if SEMI in content:
            print(f"{name}:{number}: semicolon")
            bad += 1

sys.exit(1 if bad else 0)
