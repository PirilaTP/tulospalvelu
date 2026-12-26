"""Source file encoding check and one-time conversion to UTF-8 with BOM.

Usage (from the repository root):
  python -I doc/arkkitehtuuri/tyokalut/merkistot.py tarkista [<repo_root>]
  python -I doc/arkkitehtuuri/tyokalut/merkistot.py escapet  [<repo_root>] [--kirjoita]
  python -I doc/arkkitehtuuri/tyokalut/merkistot.py muunna   [<repo_root>] [--kirjoita]

tarkista  CI gate. Every C/C++ source file under TPsource/V52 must be UTF-8
          with a BOM and pass the rules in check_bytes(). Exit code 1 on any
          violation. Never modifies a file.
escapet   Step 1 of the conversion of a legacy (cp1252) file: bytes 0x80-0x9F
          in narrow literals, and bytes undefined in cp1252 in wide literals,
          are replaced by escape sequences. The file stays cp1252 and compiles
          to the same object code.
muunna    Step 2: re-encodes the file as UTF-8 with a BOM. Line endings and
          line count are not changed.

escapet and muunna only report what they would do unless --kirjoita is given.

  python -I merkistot.py yhdista <base> <ours> <theirs> <path>

yhdista   git merge driver for merging across the conversion. It converts all
          three versions of a file first and then runs the normal three-way
          merge, so only real conflicts remain. Setup for a branch made before
          the conversion: doc/arkkitehtuuri/merkistot.md.

Why a BOM: both MSVC and classic bcc32 read a source file without a BOM as the
ANSI code page of the build machine and a file with a BOM as UTF-8
(doc/arkkitehtuuri/kaantajaerot.md section 5). See doc/arkkitehtuuri/merkistot.md.
"""
import os
import re
import subprocess
import sys

BOM = b'\xef\xbb\xbf'
SRC_DIR = 'TPsource/V52'
SRC_EXT = ('.c', '.cpp', '.h', '.hpp')
# Third-party files kept byte-identical to their upstream release.
EXCLUDED = ('TPsource/V52/Tests/doctest.h',)
# Headers that stay cp1252 for now: they declare published VCL fields whose
# names contain a-umlaut and o-umlaut (two TLabel fields). The form loader
# binds these by name, so they may be converted only after it has been checked
# that classic bcc32 produces the same identifier from a file with a BOM.
LEGACY_CP1252 = ('TPsource/V52/ViestiWin/TulostusUnit2.h',
                 'TPsource/V52/cbHk/TulostusUnit2.h',
                 'TPsource/V52/cbTp/UnitRadat.h')

# Bytes that have no character in cp1252.
CP1252_UNDEFINED = frozenset(b'\x81\x8d\x8f\x90\x9d')
# DOS (cp437/cp850) letters found in comments written before the Windows era.
# In cp1252 these bytes are punctuation or undefined, so in a comment the DOS
# reading is the intended one.
OEM_LETTERS = {0x81: 'ü', 0x82: 'é', 0x84: 'ä', 0x86: 'å', 0x8E: 'Ä',
               0x8F: 'Å', 0x90: 'É', 0x94: 'ö', 0x99: 'Ö', 0x9A: 'Ü'}
# UTF-8 text that was decoded as cp1252 and saved again as UTF-8 ("Ã¤").
MOJIBAKE = re.compile('[ÃÂ][\u0080-¿¤¶„–¥…]')

CODE, COMMENT, NARROW, WIDE = 'code', 'comment', 'narrow', 'wide'


def classify(text):
    """Return one class per character: CODE, COMMENT, NARROW or WIDE.

    A small C++03 lexer: // and /* */ comments, string literals and character
    constants with backslash escapes, and the L prefix. Works the same on text
    decoded as latin-1 (one character per byte) and on real text.
    """
    out = [CODE] * len(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = i
            while j < n and text[j] != '\n':
                j += 1
            for k in range(i, j):
                out[k] = COMMENT
            i = j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                out[k] = COMMENT
            i = j
        elif c in '"\'':
            wide = i > 0 and text[i - 1] == 'L' and not (
                i > 1 and (text[i - 2].isalnum() or text[i - 2] == '_'))
            kind = WIDE if wide else NARROW
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            for k in range(i, j):
                out[k] = kind
            i = j
        else:
            i += 1
    return out


def source_files(root):
    """Tracked C/C++ source files, repository-relative with forward slashes."""
    try:
        res = subprocess.run(['git', '-C', root, 'ls-files', '-z', '--', SRC_DIR],
                             capture_output=True, check=True)
        names = [x.decode('utf-8') for x in res.stdout.split(b'\0') if x]
    except (OSError, subprocess.CalledProcessError):
        names = []
        for d, _, fn in os.walk(os.path.join(root, SRC_DIR)):
            for f in fn:
                names.append(os.path.relpath(os.path.join(d, f), root).replace('\\', '/'))
    return sorted(x for x in names if x.lower().endswith(SRC_EXT)
                  and x not in EXCLUDED and x not in LEGACY_CP1252)


def is_utf8(b):
    try:
        b.decode('utf-8')
        return True
    except UnicodeDecodeError:
        return False


# ---------- tarkista ----------

def check_bytes(b):
    """Return a list of (line, message) violations for one file's bytes."""
    if not b.startswith(BOM):
        if all(c < 0x80 for c in b):
            return [(1, 'no BOM (the file is ASCII; add the UTF-8 BOM EF BB BF)')]
        if is_utf8(b):
            return [(1, 'UTF-8 without BOM: both compilers read it as cp1252')]
        return [(1, 'not UTF-8 (legacy code page?); the file must be UTF-8 with BOM')]
    try:
        text = b[3:].decode('utf-8')
    except UnicodeDecodeError as e:
        line = b.count(b'\n', 0, e.start) + 1
        return [(line, 'BOM present but the content is not valid UTF-8')]
    errs = []
    cls = classify(text)
    line = 1
    seen = set()

    def err(msg):
        if (line, msg) not in seen:
            seen.add((line, msg))
            errs.append((line, msg))

    for i, ch in enumerate(text):
        if ch == '\n':
            line += 1
            continue
        o = ord(ch)
        if o < 0x80:
            continue
        if o == 0xFFFD:
            err('U+FFFD replacement character: text was destroyed by a wrong conversion')
        elif o == 0xFEFF:
            err('BOM inside the file')
        elif o < 0xA0:
            err('C1 control character U+%04X: write it as an escape sequence' % o)
        elif cls[i] == NARROW:
            try:
                ch.encode('cp1252')
            except UnicodeEncodeError:
                err('character %r in a narrow literal is not in cp1252; '
                    'the compilers would replace it' % ch)
    for ln, l in enumerate(text.split('\n'), 1):
        if MOJIBAKE.search(l):
            errs.append((ln, 'double-encoded UTF-8 ("%s")' % MOJIBAKE.search(l).group(0)))
    return sorted(errs)


def check_legacy_bytes(b):
    """Violations for a file that must stay cp1252 (LEGACY_CP1252). Re-saving
    one as UTF-8 would change the identifier the form loader binds by name."""
    if b.startswith(BOM):
        return [(1, 'this file must stay cp1252, but it has a UTF-8 BOM')]
    if any(c >= 0x80 for c in b) and is_utf8(b):
        return [(1, 'this file must stay cp1252, but it was saved as UTF-8')]
    return []


def cmd_tarkista(root):
    files = source_files(root)
    bad = 0
    for f in LEGACY_CP1252:
        path = os.path.join(root, f)
        if not os.path.exists(path):
            continue
        with open(path, 'rb') as fh:
            errs = check_legacy_bytes(fh.read())
        for line, msg in errs:
            print('%s:%d: %s' % (f, line, msg))
        bad += bool(errs)
    for f in files:
        with open(os.path.join(root, f), 'rb') as fh:
            errs = check_bytes(fh.read())
        for line, msg in errs:
            print('%s:%d: %s' % (f, line, msg))
        bad += bool(errs)
    if bad:
        print('\n%d of %d source files break the encoding rule (UTF-8 with BOM; '
              'the legacy exceptions cp1252).' % (bad, len(files) + len(LEGACY_CP1252)))
        print('See doc/arkkitehtuuri/merkistot.md.')
        return 1
    print('%d source files: all UTF-8 with BOM (%d legacy exceptions, %d third-party).'
          % (len(files), len(LEGACY_CP1252), len(EXCLUDED)))
    return 0


# ---------- escapet / muunna ----------

def legacy_lines(b):
    """Split bytes into (line_bytes_with_eol, is_legacy) where is_legacy means
    the line is not valid UTF-8 and is therefore read as cp1252."""
    res = []
    for l in re.findall(rb'[^\n]*\n|[^\n]+$', b):
        res.append((l, not is_utf8(l)))
    return res


def escape_bytes(b):
    """Step 1. Returns (new_bytes, [(line, description)])."""
    if b.startswith(BOM) or is_utf8(b):
        return b, []
    cls = classify(b.decode('latin-1'))
    out, log, pos, line = bytearray(), [], 0, 0
    for l, legacy in legacy_lines(b):
        line += 1
        if not legacy:
            out += l
            pos += len(l)
            continue
        for k, c in enumerate(l):
            kind = cls[pos + k]
            if 0x80 <= c <= 0x9F and (
                    kind == NARROW or (kind == WIDE and c in CP1252_UNDEFINED)):
                nxt = l[k + 1:k + 2]
                if nxt and chr(nxt[0]) in '0123456789abcdefABCDEF':
                    esc = b'\\%03o' % c    # a hex escape would swallow the next digit
                else:
                    esc = b'\\x%02X' % c
                out += esc
                log.append((line, '%s literal: byte %02X -> %s'
                            % (kind, c, esc.decode('ascii'))))
            else:
                out.append(c)
        pos += len(l)
    return bytes(out), log


def convert_bytes(b):
    """Step 2. Returns (new_bytes, [(line, description)], [(line, problem)])."""
    if b.startswith(BOM):
        return b, [], []
    if is_utf8(b):
        return BOM + b, [], []
    cls = classify(b.decode('latin-1'))
    out, log, problems, pos, line = bytearray(BOM), [], [], 0, 0
    for l, legacy in legacy_lines(b):
        line += 1
        if not legacy:
            if any(c >= 0x80 for c in l):
                log.append((line, 'line is already UTF-8, kept as is'))
            out += l
            pos += len(l)
            continue
        for k, c in enumerate(l):
            kind = cls[pos + k]
            if c < 0x80:
                out.append(c)
            elif c >= 0xA0:
                out += bytes([c]).decode('cp1252').encode('utf-8')
                if kind == CODE:
                    note = (line, 'note: non-ASCII text outside comments and literals')
                    if note not in log:
                        log.append(note)
            elif kind == COMMENT and c in OEM_LETTERS:
                out += OEM_LETTERS[c].encode('utf-8')
                log.append((line, 'comment: DOS byte %02X -> %s' % (c, OEM_LETTERS[c])))
            elif c in CP1252_UNDEFINED or kind in (NARROW, CODE):
                problems.append((line, 'byte %02X in %s: run "escapet" first or fix by hand'
                                 % (c, kind)))
                out.append(0x3F)
            else:
                ch = bytes([c]).decode('cp1252')
                out += ch.encode('utf-8')
                log.append((line, '%s: cp1252 byte %02X -> %s' % (kind, c, ch)))
        pos += len(l)
    return bytes(out), log, problems


def cmd_rewrite(root, step, write):
    changed = failed = 0
    for f in source_files(root):
        p = os.path.join(root, f)
        with open(p, 'rb') as fh:
            b = fh.read()
        if step == 'escapet':
            new, log = escape_bytes(b)
            problems = []
        else:
            new, log, problems = convert_bytes(b)
        for line, msg in problems:
            print('%s:%d: ERROR %s' % (f, line, msg))
        for line, msg in log:
            print('%s:%d: %s' % (f, line, msg))
        if problems:
            failed += 1
            continue
        if new != b:
            changed += 1
            if write:
                with open(p, 'wb') as fh:
                    fh.write(new)
    print('%s: %d files %s, %d with errors'
          % (step, changed, 'rewritten' if write else 'would change', failed))
    return 1 if failed else 0


def is_source(path):
    path = path.replace('\\', '/')
    return (path.startswith(SRC_DIR + '/') and path.lower().endswith(SRC_EXT)
            and path not in EXCLUDED and path not in LEGACY_CP1252)


def cmd_yhdista(base, ours, theirs, path):
    """git merge driver: %O %A %B %P. The result is left in <ours>."""
    if is_source(path):
        for p in (base, ours, theirs):
            with open(p, 'rb') as fh:
                b = fh.read()
            new, _, problems = convert_bytes(escape_bytes(b)[0])
            if not problems and new != b:
                with open(p, 'wb') as fh:
                    fh.write(new)
    res = subprocess.run(['git', 'merge-file', '-L', 'ours', '-L', 'base', '-L', 'theirs',
                          ours, base, theirs])
    return res.returncode


def main(argv):
    args = [a for a in argv[1:] if not a.startswith('--')]
    if len(args) == 5 and args[0] == 'yhdista':
        return cmd_yhdista(*args[1:])
    if not args or args[0] not in ('tarkista', 'escapet', 'muunna'):
        print(__doc__)
        return 2
    root = os.path.abspath(args[1] if len(args) > 1 else '.')
    if args[0] == 'tarkista':
        return cmd_tarkista(root)
    return cmd_rewrite(root, args[0], '--kirjoita' in argv)


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8', errors='backslashreplace')
    sys.exit(main(sys.argv))
