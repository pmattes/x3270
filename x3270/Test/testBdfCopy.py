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
# Tests for Tools/bdfcopy.py.

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).resolve().parents[2] / 'Tools' / 'bdfcopy.py'

# Return a small BDF font with the specified glyph records.
def font(a_name, a_bitmap, b_name, b_bitmap, a_bbx='9 14 0 -3',
         b_bbx='9 14 0 -3', a_dwidth=9, b_dwidth=9):
    # Expand a one-row bitmap into a complete glyph bitmap.
    def bitmap(rows, bbx):
        rows = rows.splitlines()
        width, height, _, _ = map(int, bbx.split())
        if len(rows) == 1:
            rows.extend(['0' * (2 * ((width + 7) // 8))] * (height - 1))
        return '\n'.join(rows)

    a_bitmap = bitmap(a_bitmap, a_bbx)
    b_bitmap = bitmap(b_bitmap, b_bbx)
    return f'''STARTFONT 2.1
FONTBOUNDINGBOX 9 14 0 -3
CHARS 2
STARTCHAR {a_name}
ENCODING 65
DWIDTH {a_dwidth} 0
BBX {a_bbx}
BITMAP
{a_bitmap}
ENDCHAR
STARTCHAR {b_name}
ENCODING 66
DWIDTH {b_dwidth} 0
BBX {b_bbx}
BITMAP
{b_bitmap}
ENDCHAR
ENDFONT
'''

class TestBdfCopy(unittest.TestCase):
    # Copy complete glyph records selected by decimal and hexadecimal encoding.
    def test_bdfcopy_glyphs(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            source = directory / 'source.bdf'
            target = directory / 'target.bdf'
            source.write_text(
                font('source-A', '8000', 'source-B', '4000',
                     a_dwidth=12, b_dwidth=12))
            target.write_text(font('target-A', '0000', 'target-B', '0000'))
            subprocess.run(
                [sys.executable, TOOL, source, target, '65', '0x42'],
                check=True)
            self.assertEqual(
                font('source-A', '8000', 'source-B', '4000'),
                target.read_text())

    # Write a copied font to an output file without altering the target.
    def test_bdfcopy_output(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            source = directory / 'source.bdf'
            target = directory / 'target.bdf'
            output = directory / 'output.bdf'
            source.write_text(font('source-A', '8000', 'source-B', '4000'))
            target.write_text(font('target-A', '0000', 'target-B', '0000'))
            subprocess.run(
                [sys.executable, TOOL, '-o', output, source, target, '65'],
                check=True)
            self.assertEqual(
                font('target-A', '0000', 'target-B', '0000'),
                target.read_text())
            self.assertEqual(
                font('source-A', '8000', 'target-B', '0000'),
                output.read_text())

    # Crop the right and bottom of a glyph to fit a smaller bounding box.
    def test_bdfcopy_crops_right_and_bottom(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            source = directory / 'source.bdf'
            target = directory / 'target.bdf'
            source_bitmap = '\n'.join(
                ['FF80'] * 13 + ['0000'])
            target_bitmap = '\n'.join(['0000'] * 13)
            source.write_text(font(
                'source-A', '8000', 'source-B', source_bitmap))
            target.write_text(
                font('target-A', '0000', 'target-B', target_bitmap,
                     b_bbx='8 13 0 -3'))
            subprocess.run([sys.executable, TOOL, source, target, '66'],
                           check=True)
            self.assertEqual(
                font('target-A', '0000', 'source-B',
                     '\n'.join(['FF'] * 13), b_bbx='8 13 0 -3'),
                target.read_text())

    # Crop the left and top when explicitly requested.
    def test_bdfcopy_crops_left_and_top(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            source = directory / 'source.bdf'
            target = directory / 'target.bdf'
            source_bitmap = '\n'.join(
                ['0080'] + ['FF80'] * 13)
            target_bitmap = '\n'.join(['0000'] * 13)
            source.write_text(font(
                'source-A', '8000', 'source-B', source_bitmap))
            target.write_text(
                font('target-A', '0000', 'target-B', target_bitmap,
                     b_bbx='8 13 0 -3'))
            subprocess.run(
                [sys.executable, TOOL, '--clip', 'left,top', source, target,
                 '66'], check=True)
            self.assertEqual(
                font('target-A', '0000', 'source-B',
                     '\n'.join(['FF'] * 13), b_bbx='8 13 0 -3'),
                target.read_text())

if __name__ == '__main__':
    unittest.main()
