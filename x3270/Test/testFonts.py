#!/usr/bin/env python3
#
# Copyright (c) 2026 Paul Mattes.
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#     * Redistributions of source code must retain the above copyright
#       notice, this list of conditions and the following disclaimer.
#     * Redistributions in binary form must reproduce the above copyright
#       notice, this list of conditions and the following disclaimer in the
#       documentation and/or other materials provided with the distribution.
#     * Neither the names of Paul Mattes nor the names of his contributors
#       may be used to endorse or promote products derived from this software
#       without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY PAUL MATTES AND CONTRIBUTORS "AS IS" AND ANY
# EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL PAUL MATTES OR CONTRIBUTORS BE LIABLE FOR ANY
# DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
# LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
# ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
# SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# x3270 BDF font validation

from pathlib import Path
import re
import unittest


class TestX3270Fonts(unittest.TestCase):

    # Return true for a font that uses the 3270cg-1a character mapping.
    def is_3270cg_1a(self, path):
        return 'CHARSET_ENCODING "8"' not in path.read_text()

    # Parse one BDF font and validate its individual glyph records.
    def parse_font(self, path):
        lines = path.read_text().splitlines()
        declared_chars = int(next(line.split()[1] for line in lines
                                  if line.startswith('CHARS ')))
        glyphs = {}
        index = 0
        while index < len(lines):
            if not lines[index].startswith('STARTCHAR '):
                index += 1
                continue
            start = index
            while lines[index].strip() != 'ENDCHAR':
                index += 1
            glyph = lines[start:index + 1]
            encoding = int(next(line.split()[1] for line in glyph
                                if line.strip().startswith('ENCODING ')))
            width, height, _, _ = map(
                int, next(line.split()[1:] for line in glyph
                          if line.strip().startswith('BBX ')))
            bitmap_index = next(index for index, line in enumerate(glyph)
                                if line.strip() == 'BITMAP') + 1
            bitmap = glyph[bitmap_index:-1]
            self.assertEqual(height, len(bitmap), f'{path}: encoding {encoding}')
            row_width = 2 * ((width + 7) // 8)
            for row in bitmap:
                row = row.strip()
                self.assertEqual(row_width, len(row), f'{path}: encoding {encoding}')
                self.assertIsNotNone(re.fullmatch(r'[0-9A-Fa-f]+', row),
                                     f'{path}: encoding {encoding}')
            self.assertNotIn(encoding, glyphs, f'{path}: duplicate encoding {encoding}')
            glyphs[encoding] = glyph
            index += 1
        self.assertEqual(declared_chars, len(glyphs), path)
        return glyphs

    # Return the set of occupied pixels in a BDF glyph's coordinate space.
    def glyph_pixels(self, glyph):
        width, height, xoff, yoff = self.glyph_bbx(glyph)
        bitmap_index = next(index for index, line in enumerate(glyph)
                            if line.strip() == 'BITMAP') + 1
        bitmap = [line.strip() for line in glyph[bitmap_index:-1]]
        row_width = len(bitmap[0]) * 4
        return {
            (xoff + x, yoff + height - 1 - y)
            for y, row in enumerate(bitmap)
            for x in range(width)
            if (int(row, 16) >> (row_width - 1 - x)) & 1
        }

    # Return a glyph's bounding box.
    def glyph_bbx(self, glyph):
        return tuple(map(
            int, next(line.split()[1:] for line in glyph
                      if line.strip().startswith('BBX '))))

    # Every alternate font must implement the canonical 3270cg-1a encoding set.
    def test_x3270_fonts_complete(self):
        font_dir = Path(__file__).resolve().parents[1]
        reference = self.parse_font(font_dir / '3270.bdf')
        for path in sorted(font_dir.glob('*.bdf')):
            if path.name != '3270.bdf':
                self.assertEqual(set(reference), set(self.parse_font(path)), path)

    # Native APL underbar glyphs must overlay the target's base and underscore.
    def test_x3270_fonts_native_underbars(self):
        font_dir = Path(__file__).resolve().parents[1]
        base_names = {f'apl_{letter}underbar': letter
                      for letter in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'}
        for path in sorted(font_dir.glob('*.bdf')):
            if (path.name in ('3270.bdf', '3270gt8.bdf') or
                    not self.is_3270cg_1a(path)):
                continue
            glyphs = self.parse_font(path)
            named = {glyph[0].split(maxsplit=1)[1]: glyph
                     for glyph in glyphs.values()}
            for underbar, base in base_names.items():
                self.assertTrue(
                    self.glyph_pixels(named[base]) <=
                    self.glyph_pixels(named[underbar]),
                    f'{path}: {underbar}')


if __name__ == '__main__':
    unittest.main()
