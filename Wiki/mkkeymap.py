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
# THIS SOFTWARE IS PROVIDED BY PAUL MATTES "AS IS" AND ANY EXPRESS OR IMPLIED
# WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
# MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
# EVENT SHALL PAUL MATTES BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
# PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
# OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
# WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
# OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
# ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# Generate a Wiki page for the x3270 default keymap.

import argparse
from pathlib import Path
import re
import sys
from typing import List

ENTRY_RE = re.compile(r'\s*(:?[^:]+)\s*?:\s*(.*)')
ACTIONS_RE = re.compile(r'([A-Za-z][A-Za-z0-9-_]*)\(([^()]*)\)')
specific = { 'SelectDown', 'SelectUp', 'Cut' }

# Extract the text selected by (or not selected by) an #ifdef _WIN32
def do_win32_ifdef(text: List[str], condition: bool) -> List[str]:
    ret = []
    skip = False
    for line in text:
        if line.startswith('#ifdef _WIN32'):
            skip = not condition
            continue
        if line.startswith('#else'):
            skip = not skip
            continue
        if line.startswith('#endif'):
            skip = False
            continue
        if not skip:
            ret.append(line)
    return ret

def parse_actions(actions: str, lno: int) -> list[tuple[str, str]]:
    res = ACTIONS_RE.findall(actions)
    if not res:
        raise RuntimeError(f'Invalid action format: \'{actions}\' at line {lno}')
    return res

# Generate one keymap
def generate_keymap(text: List[str], section: str, emulator: str) -> str:
    at_map = False
    map = []
    lno = 0
    for line in text:
        lno += 1
        if not at_map:
            if line.startswith(section + ':'):
                at_map = True
            continue
        more = line.endswith('\\')
        if line.endswith('\\n\\'):
            line = line[:-3]
        res = ENTRY_RE.match(line)
        if not res:
            raise RuntimeError(f'Invalid keymap entry format: \'{line}\' at line {lno}')
        event, actions = res.groups()
        map.append((event + ':', parse_actions(actions, lno)))
        if not more:
            break
    if len(map) == 0:
        return None
    widest = max(len(entry[0]) for entry in map)
    ret = []
    for entry in map:
        actions = []
        for action, args in entry[1]:
            action_str = f'{action}()_action ({emulator})' if action in specific else f'{action}()_action'
            actions.append(f'[[{action_str}|{action}]]({args})')
        ret.append(f' {entry[0]:{widest + 1}}{" ".join(actions)}')
    return '\n'.join(ret)

# Generate a default keymap Wiki page.
def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--input', dest='input_file', type=Path, required=True)
    parser.add_argument('--emulator', dest='emulator', required=True)
    parser.add_argument('--output', dest='output_file', type=Path, required=False)
    args = parser.parse_args()

    text = Path(args.input_file).read_text().splitlines()
    if args.emulator == 'wc3270':
        text = do_win32_ifdef(text, True)
    elif args.emulator == 'c3270':
        text = do_win32_ifdef(text, False)

    # Generate the keymaps successfully before we touch the output file.
    base = generate_keymap(text, f'x3270.keymap.base', args.emulator)
    m3270 = generate_keymap(text, f'x3270.keymap.base.3270', args.emulator)
    nvt = generate_keymap(text, f'x3270.keymap.base.nvt', args.emulator)

    # Dump the output.
    if args.output_file:
        sys.stdout = open(args.output_file, 'w')
    print('[[Category:Keymaps]]')
    print('== Base keymap ==')
    print(base)
    if m3270:
        print('== Additional 3270-mode mappings ==')
        print(m3270)
    if nvt:
        print('== Additional NVT-mode mappings ==')
        print(nvt)

if __name__ == '__main__':
    try:
        main()
    except RuntimeError as error:
        print(f'{sys.argv[0]}: {error}', file=sys.stderr)
        sys.exit(1)
