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
# Copy BDF glyph records between fonts.

import argparse
from pathlib import Path

class BdfError(Exception):
    """A malformed BDF font or an incompatible glyph."""

# Return the glyph records indexed by decimal ENCODING.
def glyphs(lines, path):
    result = {}
    index = 0
    while index < len(lines):
        if not lines[index].startswith('STARTCHAR '):
            index += 1
            continue
        start = index
        name = lines[index][len('STARTCHAR '):].strip()
        index += 1
        encoding = bbx = None
        while index < len(lines) and lines[index].strip() != 'ENDCHAR':
            field = lines[index].split()
            if field[:1] == ['ENCODING'] and len(field) == 2:
                encoding = int(field[1], 10)
            elif field[:1] == ['BBX'] and len(field) == 5:
                bbx = tuple(map(int, field[1:]))
            index += 1
        if index == len(lines):
            raise BdfError(f'{path}: {name}: missing ENDCHAR')
        if encoding is None or bbx is None:
            raise BdfError(f'{path}: {name}: incomplete glyph')
        if encoding in result:
            raise BdfError(f'{path}: duplicate encoding {encoding}')
        result[encoding] = (bbx, start, index + 1)
        index += 1
    return result

# Return the source BITMAP cropped or padded to fit target_bbx.
def fit_bitmap(source, source_bbx, target_bbx, clip_edges):
    source_width, source_height, _, _ = source_bbx
    target_width, target_height, _, _ = target_bbx
    try:
        bitmap = source[source.index('BITMAP\n') + 1:-1]
    except ValueError:
        raise BdfError('source glyph: missing BITMAP') from None
    if len(bitmap) != source_height:
        raise BdfError(
            f'source glyph: BITMAP has {len(bitmap)} rows, expected '
            f'{source_height}')
    source_rows = []
    for row in bitmap:
        try:
            value = int(row.strip(), 16)
        except ValueError:
            raise BdfError(f'source glyph: invalid bitmap row {row!r}') from None
        bits = len(row.strip()) * 4
        if bits < source_width:
            raise BdfError(f'source glyph: bitmap row {row!r} is too short')
        source_rows.append((value, bits))

    left = 'left' in clip_edges
    top = 'top' in clip_edges
    source_x = max(source_width - target_width, 0) if left else 0
    source_y = max(source_height - target_height, 0) if top else 0
    target_x = max(target_width - source_width, 0) if left else 0
    target_y = max(target_height - source_height, 0) if top else 0
    row_width = (target_width + 7) // 8
    result = []
    for y in range(target_height):
        value = 0
        source_row = y - target_y + source_y
        if 0 <= source_row < source_height:
            source_value, source_bits = source_rows[source_row]
            for x in range(target_width):
                source_column = x - target_x + source_x
                if 0 <= source_column < source_width:
                    bit = source_bits - source_column - 1
                    if source_value & (1 << bit):
                        value |= 1 << (row_width * 8 - x - 1)
        result.append(f'{value:0{row_width * 2}X}\n')
    return result

# Return a source record with target metrics and bounding box retained.
def record_with_target_metrics(source, target, source_bbx, target_bbx, clip_edges):
    target_metrics = {
        line.split()[0]: line
        for line in target
        if line.split() and line.split()[0] in ('SWIDTH', 'DWIDTH')
    }
    result = []
    index = 0
    while index < len(source):
        field = source[index].split()
        if field[:1] == ['BBX']:
            result.append(
                f'BBX {target_bbx[0]} {target_bbx[1]} {target_bbx[2]} '
                f'{target_bbx[3]}\n')
        elif field[:1] == ['BITMAP']:
            result.append(source[index])
            result.extend(fit_bitmap(
                source[index:], source_bbx, target_bbx, clip_edges))
            while source[index].strip() != 'ENDCHAR':
                index += 1
            result.append(source[index])
        else:
            result.append(target_metrics.get(field[0], source[index]) if field
                          else source[index])
        index += 1
    return result

# Copy selected records and return the changed target text.
def copy_glyphs(source_path, target_path, encodings, clip_edges=('right', 'bottom')):
    source_lines = source_path.read_text().splitlines(keepends=True)
    target_lines = target_path.read_text().splitlines(keepends=True)
    source_glyphs = glyphs(source_lines, source_path)
    target_glyphs = glyphs(target_lines, target_path)
    replacements = []
    for encoding in encodings:
        try:
            source_bbx, source_start, source_end = source_glyphs[encoding]
        except KeyError:
            raise BdfError(
                f'{source_path}: encoding {encoding} not found') from None
        try:
            target_bbx, target_start, target_end = target_glyphs[encoding]
        except KeyError:
            raise BdfError(
                f'{target_path}: encoding {encoding} not found') from None
        replacements.append((
            target_start, target_end, record_with_target_metrics(
                source_lines[source_start:source_end],
                target_lines[target_start:target_end], source_bbx, target_bbx,
                clip_edges)))
    for start, end, record in reversed(replacements):
        target_lines[start:end] = record
    return ''.join(target_lines)

# Parse a decimal or 0x-prefixed hexadecimal encoding.
def parse_encoding(value):
    return int(value, 0)

# Parse the two edges used when the bounding boxes differ.
def parse_clip_edges(value):
    edges = tuple(value.split(','))
    valid = {'left', 'right', 'top', 'bottom'}
    if len(edges) != 2 or set(edges) - valid or (
            not ({'left', 'right'} & set(edges)) or
            not ({'top', 'bottom'} & set(edges))):
        raise argparse.ArgumentTypeError(
            'must specify one horizontal and one vertical edge, e.g. right,bottom')
    return edges

# Parse arguments and copy BDF glyph records.
def main():
    parser = argparse.ArgumentParser(
        description='Copy glyph records from one BDF font to another.')
    parser.add_argument(
        '-o', '--output', type=Path,
        help='write the result here instead of replacing TARGET')
    parser.add_argument(
        '--clip', type=parse_clip_edges, default=('right', 'bottom'),
        metavar='EDGE,EDGE',
        help='edges to crop or pad at when BBX sizes differ (default: right,bottom)')
    parser.add_argument('source', type=Path, metavar='SOURCE')
    parser.add_argument('target', type=Path, metavar='TARGET')
    parser.add_argument(
        'encoding', nargs='+', type=parse_encoding, metavar='ENCODING',
        help='decimal or 0x-prefixed hexadecimal ENCODING value to copy')
    args = parser.parse_args()
    try:
        copied = copy_glyphs(args.source, args.target, args.encoding, args.clip)
    except (BdfError, OSError, UnicodeError, ValueError) as error:
        parser.error(str(error))
    (args.output or args.target).write_text(copied)

if __name__ == '__main__':
    main()
