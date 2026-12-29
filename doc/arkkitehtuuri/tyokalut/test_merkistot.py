"""Unit tests for merkistot.py.

Run from the repository root:
  python -I -m unittest discover -s doc/arkkitehtuuri/tyokalut -p "test_merkistot.py"
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import merkistot as m

BOM = m.BOM


def msgs(b):
    return [msg for _, msg in m.check_bytes(b)]


class Classify(unittest.TestCase):
    def kinds(self, text, needle):
        i = text.index(needle)
        return m.classify(text)[i]

    def test_classes(self):
        t = 'int a; // c1\n/* c2\n c3 */ char *s = "n1"; wchar_t *w = L"w1"; char c = \'x\';\n'
        self.assertEqual(self.kinds(t, 'a;'), m.CODE)
        self.assertEqual(self.kinds(t, 'c1'), m.COMMENT)
        self.assertEqual(self.kinds(t, 'c3'), m.COMMENT)
        self.assertEqual(self.kinds(t, 'n1'), m.NARROW)
        self.assertEqual(self.kinds(t, 'w1'), m.WIDE)
        self.assertEqual(self.kinds(t, 'x'), m.NARROW)

    def test_quote_inside_comment_and_escape(self):
        t = '// don\'t\nchar *s = "a\\"b"; int z;'
        self.assertEqual(self.kinds(t, 'don'), m.COMMENT)
        self.assertEqual(self.kinds(t, 'b"'), m.NARROW)
        self.assertEqual(self.kinds(t, 'z;'), m.CODE)

    def test_identifier_ending_in_L_is_not_wide(self):
        self.assertEqual(self.kinds('f(XL"n1")', 'n1'), m.NARROW)


class Check(unittest.TestCase):
    def test_accepts_bom_utf8(self):
        src = 'wchar_t *w = L"\u00e4\u00f6"; char *s = "\u00e5"; // \u2192 any comment\n'
        self.assertEqual(m.check_bytes(BOM + src.encode('utf-8')), [])

    def test_ascii_without_bom(self):
        self.assertIn('no BOM', msgs(b'int a;\n')[0])

    def test_utf8_without_bom(self):
        self.assertIn('UTF-8 without BOM', msgs('// \u00e4\n'.encode('utf-8'))[0])

    def test_legacy_code_page(self):
        self.assertIn('not UTF-8', msgs('// \u00e4\n'.encode('cp1252'))[0])

    def test_legacy_exception_must_stay_cp1252(self):
        src = 'TLabel *L\u00e4ht\u00f6;\n'
        self.assertEqual(m.check_legacy_bytes(src.encode('cp1252')), [])
        self.assertEqual(m.check_legacy_bytes(b'int a;\n'), [])
        self.assertIn('saved as UTF-8', m.check_legacy_bytes(src.encode('utf-8'))[0][1])
        self.assertIn('BOM', m.check_legacy_bytes(BOM + src.encode('utf-8'))[0][1])

    def test_bom_but_invalid_utf8_reports_line(self):
        self.assertEqual(m.check_bytes(BOM + b'int a;\n// \xe4\n')[0][0], 2)

    def test_replacement_character(self):
        self.assertIn('U+FFFD', msgs(BOM + 'L"T\ufffdYSI"\n'.encode('utf-8'))[0])

    def test_double_encoded(self):
        bad = '// \u00e4'.encode('utf-8').decode('cp1252').encode('utf-8')
        self.assertTrue(any('double-encoded' in x for x in msgs(BOM + bad)))

    def test_narrow_literal_outside_cp1252(self):
        self.assertIn('not in cp1252', msgs(BOM + 'char *s = "\u0161\u010d";\n'.encode('utf-8'))[0])
        # the same character is fine in a wide literal
        self.assertEqual(m.check_bytes(BOM + 'wchar_t *s = L"\u010d";\n'.encode('utf-8')), [])

    def test_c1_control(self):
        self.assertIn('C1 control', msgs(BOM + 'L"\u008f"\n'.encode('utf-8'))[0])

    def test_second_bom(self):
        self.assertIn('BOM inside', msgs(BOM + BOM + b'int a;\n')[0])


class Convert(unittest.TestCase):
    def both(self, b):
        b, _ = m.escape_bytes(b)
        new, _, problems = m.convert_bytes(b)
        self.assertEqual(problems, [])
        return new

    def test_cp1252_text(self):
        src = 'wchar_t *w = L"L\u00e4hde"; // m\u00e4\u00e4r\u00e4\r\n'
        new = self.both(src.encode('cp1252'))
        self.assertEqual(new, BOM + src.encode('utf-8'))
        self.assertEqual(m.check_bytes(new), [])

    def test_dos_bytes(self):
        src = b"/* lis\x84ys */ char c = '\x8f'; char *s = \"m\x84\x84r\x84\"; wchar_t w = L'\x8f';\n"
        new = self.both(src).decode('utf-8-sig')
        self.assertEqual(new, "/* lis\u00e4ys */ char c = '\\x8F'; char *s = \"m\\x84\\x84r\\x84\";"
                              " wchar_t w = L'\\x8F';\n")

    def test_hex_escape_does_not_swallow_next_digit(self):
        new, _ = m.escape_bytes(b'char *s = "\x84a\xe4";\n')
        self.assertEqual(new, b'char *s = "\\204a\xe4";\n')

    def test_wide_literal_keeps_cp1252_meaning(self):
        # 0x86 is a dagger in cp1252 and that is what the compilers see today
        new = self.both(b'wchar_t *w = L"M\x86l\xe4";\n').decode('utf-8-sig')
        self.assertEqual(new, 'wchar_t *w = L"M\u2020l\u00e4";\n')

    def test_mixed_file_keeps_utf8_lines(self):
        src = '// \u00e4 utf8 \u2192\n'.encode('utf-8') + "wchar_t c = L'\u00c9';\n".encode('cp1252')
        new = self.both(src).decode('utf-8-sig')
        self.assertEqual(new, "// \u00e4 utf8 \u2192\nwchar_t c = L'\u00c9';\n")

    def test_utf8_and_ascii_only_get_a_bom(self):
        for src in (b'int a;\r\nint b;\n', '// \u00e4\n'.encode('utf-8')):
            self.assertEqual(self.both(src), BOM + src)

    def test_idempotent_and_line_endings_kept(self):
        src = 'a\r\n// \u00e4\nb'.encode('cp1252')
        new = self.both(src)
        self.assertEqual(self.both(new), new)
        self.assertEqual(new.count(b'\r\n'), 1)
        self.assertEqual(new.count(b'\n'), 2)


class MergeDriver(unittest.TestCase):
    def test_branch_edit_next_to_reencoded_line_merges_cleanly(self):
        import tempfile
        base = '// m\u00e4\u00e4r\u00e4\r\nint a = 1;\r\n\r\n// v\u00e4li\r\n\r\nint b = 2;\r\n'.encode('cp1252')
        ours = base.replace(b'a = 1', b'a = 10')          # branch: still cp1252
        theirs = m.convert_bytes(base)[0].replace(b'b = 2', b'b = 20')   # main: converted
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, data in (('base', base), ('ours', ours), ('theirs', theirs)):
                paths.append(os.path.join(d, name))
                with open(paths[-1], 'wb') as fh:
                    fh.write(data)
            rc = m.cmd_yhdista(paths[0], paths[1], paths[2], 'TPsource/V52/Hk/X.cpp')
            with open(paths[1], 'rb') as fh:
                merged = fh.read()
        self.assertEqual(rc, 0)
        self.assertEqual(merged, BOM + '// m\u00e4\u00e4r\u00e4\r\nint a = 10;\r\n\r\n// v\u00e4li\r\n\r\nint b = 20;\r\n'.encode('utf-8'))

    def test_only_sources_are_converted(self):
        self.assertTrue(m.is_source('TPsource/V52/Hk/HkAjat.cpp'))
        self.assertFalse(m.is_source('TPsource/V52/cbHk/WinHk.dfm'))
        self.assertFalse(m.is_source('TPsource/V52/Tests/doctest.h'))
        self.assertFalse(m.is_source('TPsource/V52/cbTp/UnitRadat.h'))
        self.assertFalse(m.is_source('doc/x.cpp'))


if __name__ == '__main__':
    unittest.main()
