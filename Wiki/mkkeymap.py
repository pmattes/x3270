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
import json
from pathlib import Path
import re
import sys

ENTRY_RE = re.compile(r'\s*(:?[^:]+)\s*?:\s*(.*)')
ACTIONS_RE = re.compile(r'([A-Za-z][A-Za-z0-9-_]*)\(([^()]*)\)')
specific = { 'SelectDown', 'SelectUp', 'Cut', 'SelectAll' }
column1 = { 'x3270': 'Event', 'wc3270': 'Key', 'c3270': 'Keys',}

# Extract the text selected by (or not selected by) an #ifdef _WIN32
def do_win32_ifdef(text: list[str], condition: bool) -> list[str]:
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

# Parse the actions for a keymap entry.
def parse_actions(actions: str, lno: int) -> list[tuple[str, str]]:
    res = ACTIONS_RE.findall(actions)
    if not res:
        raise RuntimeError(f'Invalid action format: \'{actions}\' at line {lno}')
    return res

# Generate one keymap for x3270-based emulators.
def generate_one_xc_keymap(text: list[str], section: str, emulator: str) -> str:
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
        map.append((event, parse_actions(actions, lno)))
        if not more:
            break
    if len(map) == 0:
        return None
    rx = f'{{| class="wikitable"\n|-\n! {column1[emulator]} !! Actions'
    for entry in map:
        actions = []
        for action, args in entry[1]:
            action_str = f'{action}()_action ({emulator})' if action in specific else f'{action}()_action'
            actions.append(f'[[{action_str}|{action}]]({args})')
        rx += f'\n|-\n| {entry[0]} || {" ".join(actions)}'
    rx += '\n|}'
    return rx

# Sort a wx3270 keymap entry by key name.
def sort_wx3270_keymap(key: str) -> str:
    # Scan codes come first, sorted by their numeric value.
    if key.startswith('Scan '):
        return f'{int(key[5:]):08d}'
    # Data keys, which are one character long, come next.
    if len(key) == 1:
        return f'1{key}'
    # Function keys, which start with 'F' followed by a number, come next.
    if key.startswith('F') and key[1:].isdigit():
        return f'2{int(key[1:]):08d}'
    # Other keys come last, sorted lexicographically.
    return key

# Parse a wx3270 keymap.
def parse_wx3270_keymap(input_file: Path) -> list[tuple[str, list[str], list[str], bool, str]]:
    config = json.loads(input_file.read_text(encoding='utf-8-sig'))
    keymap = config['KeyboardMap']
    # Each element of res is a tuple of (key/scancode, modifiers, exact, modes, actions)
    res = []
    for key, value in keymap.items():
        k, mods = key.split(maxsplit=1)
        if k.startswith('Scan'):
            k = 'Scan ' + str(int(k[4:], base=16))
        if re.match(r'D[0-9]+', k):
            k = k[1:]
        m = [x.strip() for x in mods.split(',')]
        modifiers = []
        modes = []
        for mod in m:
            match mod:
                case 'Mode3270':
                    modes.append('3270')
                case 'ModeNvt':
                    modes.append('NVT')
                case 'Apl':
                    modes.append('APL')
                case 'None':
                    pass
                case _:
                    modifiers.append(mod)
        actions = value['Actions']
        if actions == '!':
            actions = 'ignore()'
        exact = value.get('Exact', False)
        res.append((k, modifiers, exact, modes, actions))
    res.sort(key=lambda x: (sort_wx3270_keymap(x[0]), x[1]))
    return res

# Generate one wx3270 keymap Wiki page section.
def generate_one_wx3270_keymap(entries: list[tuple[str, list[str], list[str], bool, str]]) -> str:
    ret = '''{| class="wikitable"
|-
! Modifiers !! Key or Scan code !! Exact Match !! Actions'''
    lno = 0
    for entry in entries:
        lno += 1
        k, modifiers, exact, _, actions = entry
        alist = parse_actions(actions, lno)
        ax = []
        for action, args in alist:
            action_str = f'{action}()_action (wx3270)' if action in specific else f'{action}()_action'
            ax.append(f'[[{action_str}|{action}]]({args})')
        actions = ' '.join(ax)
        ret += f'\n|-\n| {"+".join(modifiers)} || {k} || {exact} || {actions}'

    ret += '\n|}'
    return ret

# Generate a wx3270 keymap Wiki page.
def generate_wx3270_keymap(input_file: Path) -> str:
    keymap_entries = parse_wx3270_keymap(input_file)
    base = [entry for entry in keymap_entries if not entry[3]]
    m3270 = [entry for entry in keymap_entries if '3270' in entry[3]]
    nvt = [entry for entry in keymap_entries if 'NVT' in entry[3]]
    apl = [entry for entry in keymap_entries if 'APL' in entry[3]]
    ret = '{{DISPLAYTITLE:wx3270/Default keymap}}[[Category:Keymaps]]'

    if base:
        ret += '\n== Base keymap ==\n'
        ret += generate_one_wx3270_keymap(base)
    if m3270:
        ret += '\n== Additional 3270-mode mappings ==\n'
        ret += generate_one_wx3270_keymap(m3270)
    if nvt:
        ret += '\n== Additional NVT-mode mappings ==\n'
        ret += generate_one_wx3270_keymap(nvt)
    if apl:
        ret += '\n== Additional APL-mode mappings ==\n'
        ret += 'APL mappings use Scan Codes (physical key positions) rather than key labels. Scan codes are here: [https://learn.microsoft.com/en-us/windows/win32/inputdev/images/keyboard-key-locations.png locations]\n'
        ret += generate_one_wx3270_keymap(apl)

    return ret

# Generate a keymap Wiki page for one of x3270-based emulators.
def generate_xc_keymap(input_file: Path, emulator: str) -> str:
    text = Path(input_file).read_text().splitlines()
    if emulator == 'wc3270':
        text = do_win32_ifdef(text, True)
    elif emulator == 'c3270':
        text = do_win32_ifdef(text, False)
    
    # Generate the keymaps successfully before we touch the output file.
    base = generate_one_xc_keymap(text, f'x3270.keymap.base', emulator)
    m3270 = generate_one_xc_keymap(text, f'x3270.keymap.base.3270', emulator)
    nvt = generate_one_xc_keymap(text, f'x3270.keymap.base.nvt', emulator)

    # Dump the output.
    ret = '{{DISPLAYTITLE:' + emulator + '/Default keymap}}[[Category:Keymaps]]\n'
    ret += '== Base keymap ==\n'
    ret += base + '\n'
    if m3270:
        ret += '== Additional 3270-mode mappings ==\n'
        ret += m3270 + '\n'
    if nvt:
        ret += '== Additional NVT-mode mappings ==\n'
        ret += nvt + '\n'

    return ret

# Generate a default keymap Wiki page.
def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--input', dest='input_file', type=Path, required=True)
    parser.add_argument('--emulator', dest='emulator', required=True)
    parser.add_argument('--output', dest='output_file', type=Path, required=False)
    args = parser.parse_args()

    if args.emulator == 'wx3270':
        output = generate_wx3270_keymap(args.input_file)
    else:
        output = generate_xc_keymap(args.input_file, args.emulator)
    if args.output_file:
        sys.stdout = open(args.output_file, 'w')
    print(output)

if __name__ == '__main__':
    try:
        main()
    except RuntimeError as error:
        print(f'{sys.argv[0]}: {error}', file=sys.stderr)
        sys.exit(1)
