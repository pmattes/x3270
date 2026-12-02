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
# Generate a Wiki page from a template and release files.

import argparse
from dataclasses import dataclass
from datetime import datetime
import hashlib
from pathlib import Path
import re
import sys
from typing import Dict, List, Optional, Tuple
import urllib.request

VERSION_RE = re.compile(r'^(?P<major>\d+)\.(?P<minor>\d+)(?P<phase>alpha|beta|ga)(?P<incr>\d+)$')
SUBST_RE = re.compile(r'%([A-Z0-9-]+)%')
PHASE_RANK = {'alpha': 0, 'beta': 1, 'ga': 2}
KNOWN_SUBSTITUTIONS = {
    'SUITE3270-CURRENT-VERSION',
    'SUITE3270-CURRENT-PHASE',
    'SUITE3270-CURRENT-DATE',
    'SUITE3270-CURRENT-SVER',
    'SUITE3270-CURRENT-SOURCE-SIZE',
    'SUITE3270-CURRENT-SOURCE-SHA256',
    'SUITE3270-PREVIOUS-VERSION',
    'SUITE3270-PREVIOUS-PHASE',
    'SUITE3270-PREVIOUS-DATE',
    'SUITE3270-PREVIOUS-SVER',
    'SUITE3270-PREVIOUS-SOURCE-SIZE',
    'SUITE3270-PREVIOUS-SOURCE-SHA256',
    'WX3270-CURRENT-VERSION',
    'WX3270-CURRENT-PHASE',
    'WX3270-CURRENT-DATE',
    'WX3270-CURRENT-SOURCE-SIZE',
    'WX3270-CURRENT-SVER',
    'WX3270-CURRENT-SETUP-SIZE',
    'WX3270-CURRENT-SETUP-SHA256',
    'WX3270-CURRENT-ZIP32-SIZE',
    'WX3270-CURRENT-ZIP32-SHA256',
    'WX3270-CURRENT-ZIP64-SIZE',
    'WX3270-CURRENT-ZIP64-SHA256',
    'WX3270-PREVIOUS-VERSION',
    'WX3270-PREVIOUS-PHASE',
    'WX3270-PREVIOUS-DATE',
    'WX3270-PREVIOUS-SOURCE-SIZE',
    'WX3270-PREVIOUS-SVER',
    'WX3270-PREVIOUS-SETUP-SIZE',
    'WX3270-PREVIOUS-SETUP-SHA256',
    'WX3270-PREVIOUS-ZIP32-SIZE',
    'WX3270-PREVIOUS-ZIP32-SHA256',
    'WX3270-PREVIOUS-ZIP64-SIZE',
    'WX3270-PREVIOUS-ZIP64-SHA256',
    'WC3270-CURRENT-VERSION',
    'WC3270-CURRENT-PHASE',
    'WC3270-CURRENT-DATE',
    'WC3270-CURRENT-SVER',
    'WC3270-CURRENT-SETUP-SIZE',
    'WC3270-CURRENT-SETUP-SHA256',
    'WC3270-CURRENT-ZIP32-SIZE',
    'WC3270-CURRENT-ZIP32-SHA256',
    'WC3270-CURRENT-ZIP64-SIZE',
    'WC3270-CURRENT-ZIP64-SHA256',
    'WC3270-PREVIOUS-VERSION',
    'WC3270-PREVIOUS-PHASE',
    'WC3270-PREVIOUS-DATE',
    'WC3270-PREVIOUS-SVER',
    'WC3270-PREVIOUS-SETUP-SIZE',
    'WC3270-PREVIOUS-SETUP-SHA256',
    'WC3270-PREVIOUS-ZIP32-SIZE',
    'WC3270-PREVIOUS-ZIP32-SHA256',
    'WC3270-PREVIOUS-ZIP64-SIZE',
    'WC3270-PREVIOUS-ZIP64-SHA256',
}

# Store a parsed release version.
@dataclass(frozen=True)
class Version:
    name: str
    major: int
    minor: int
    phase: str
    incr: int
    # Return the version sort key.
    @property
    def sort_key(self) -> Tuple[int, int, int, int]:
        return (self.major, self.minor, PHASE_RANK[self.phase], self.incr)

# Store the files associated with one release version.
@dataclass(frozen=True)
class Release:
    version: Version
    primary: Path
    files: Dict[str, Path]

# Report an error and stop.
def fail(message: str) -> None:
    raise RuntimeError(message)

# Parse a release version.
def parse_version(name: str) -> Optional[Version]:
    match = VERSION_RE.fullmatch(name)
    if not match:
        return None
    values = match.groupdict()
    return Version(name, int(values['major']), int(values['minor']),
                   values['phase'], int(values['incr']))

# Format a file size like ReleaseTools/sha.py.
def scale(size: int) -> str:
    suffixes = 'KMGTPEZYRQ'
    g3 = f'{float(size):.3g}'
    if 'e' not in g3:
        return str(size)
    mantissa, exponent = g3.split('e+')
    mantissa = float(mantissa)
    exponent = int(exponent)
    while exponent > 0 and exponent % 3 != 0:
        mantissa *= 10.0
        exponent -= 1
    if exponent // 3 >= len(suffixes):
        return 'Huge'
    x = f'{mantissa:.2g}'
    if 'e' in x:
        x = f'{mantissa:.3g}'
    return x + ' ' + suffixes[exponent // 3 - 1] + 'B'

# Return the SHA256 hash of a file.
def file_hash(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()

# Return the formatted size and SHA256 hash of a file.
def file_info(path: Path) -> Tuple[str, str]:
    return scale(path.stat().st_size), file_hash(path)

# Fetch the wx3270 GitHub source archive and return its formatted size.
def fetch_source_size(version: Version) -> str:
    url = f'https://github.com/pmattes/Wx3270-New/archive/{version.name}.tar.gz'
    request = urllib.request.Request(url, method='GET')
    try:
        with urllib.request.urlopen(request) as response:
            size = 0
            while True:
                chunk = response.read(1024 * 1024)
                if not chunk:
                    break
                size += len(chunk)
    except OSError as error:
        fail(f'cannot fetch {url}: {error}')
    return scale(size)

# Find candidate releases for one product.
def find_releases(directory: Path, product: str,
                  primary_suffix: str) -> Dict[str, Release]:
    pattern = re.compile(rf'^{re.escape(product)}-(.+)-{re.escape(primary_suffix)}$')
    releases: Dict[str, Release] = {}
    for path in directory.iterdir():
        match = pattern.fullmatch(path.name)
        if not match:
            continue
        version = parse_version(match.group(1))
        if version is not None:
            releases[version.name] = Release(version, path, {})
    if not releases:
        fail(f'no {product} releases found in {directory}')
    return releases

# Choose the current and previous releases.
def choose_releases(releases: Dict[str, Release]) -> Dict[str, Release]:
    current = max(releases.values(), key=lambda release: release.version.sort_key)
    previous_candidates = [
        release for release in releases.values()
        if release.version.major == current.version.major
        and release.version.minor == current.version.minor - 1
    ]
    if not previous_candidates:
        previous_candidates = [
            release for release in releases.values()
            if release.version.major == current.version.major - 1
        ]
    if not previous_candidates:
        fail(f'no previous release for {current.version.name}')
    previous = max(previous_candidates, key=lambda release: release.version.sort_key)
    return {'CURRENT': current, 'PREVIOUS': previous}

# Find the ancillary files for a release.
def add_files(directory: Path, release: Release, product: str) -> Release:
    version = release.version.name
    if product == 'suite3270':
        return Release(release.version, release.primary, {'SOURCE': release.primary})
    suffixes: Dict[str, List[str]] = {
        'SETUP': [f'{product}-{version}-setup.exe'],
        'ZIP32': [f'{product}-{version}-noinstall-32.zip',
                  f'{product}-{version}-noinstall32.zip'],
        'ZIP64': [f'{product}-{version}-noinstall-64.zip',
                  f'{product}-{version}-noinstall64.zip'],
    }
    files: Dict[str, Path] = {'SOURCE': release.primary}
    for kind, names in suffixes.items():
        matches = [directory / name for name in names if (directory / name).is_file()]
        if not matches:
            fail(f'no {kind.lower()} file for {product}-{version}')
        files[kind] = matches[0]
    return Release(release.version, release.primary, files)

# Build substitutions for one product.
def release_values(product: str, releases: Dict[str, Release]) -> Dict[str, str]:
    values: Dict[str, str] = {}
    for which, release in releases.items():
        version = release.version
        prefix = f'{product.upper()}-{which}-'
        values[prefix + 'VERSION'] = version.name
        values[prefix + 'SVER'] = f'{version.major:02d}.{version.minor:02d}'
        if version.phase == 'alpha':
            phase = "<span style=\"background-color:yellow;\">'''alpha test'''</span>"
        elif version.phase == 'beta':
            phase = "<span style=\"background-color:yellow;\">'''beta test'''</span>"
        elif which == 'PREVIOUS' and releases['CURRENT'].version.phase == 'ga':
            phase = "<span style=\"background-color:lime;\">'''previous release'''</span>"
        else:
            phase = "<span style=\"background-color:lime;\">'''stable'''</span>"
        values[prefix + 'PHASE'] = phase
        timestamp = datetime.fromtimestamp(release.primary.stat().st_mtime)
        values[prefix + 'DATE'] = f'{timestamp.day}. {timestamp.strftime("%B")} {timestamp.year}'
        for kind, path in release.files.items():
            size, digest = file_info(path)
            values[prefix + f'{kind}-SIZE'] = size
            values[prefix + f'{kind}-SHA256'] = digest
        if product == 'wx3270':
            values[prefix + 'SOURCE-SIZE'] = fetch_source_size(version)
            values.pop(prefix + 'SOURCE-SHA256', None)
    return values

# Generate the substituted Wiki page.
def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('input_file')
    parser.add_argument('input_directory', nargs='?', default='../../../../Release')
    args = parser.parse_args()
    text = Path(args.input_file).read_text()
    substitutions = set(SUBST_RE.findall(text))
    unknown = substitutions - KNOWN_SUBSTITUTIONS
    if unknown:
        fail(f'unknown substitutions: {", ".join(sorted(unknown))}')
    directory = Path(args.input_directory)
    if not directory.is_dir():
        fail(f'input directory does not exist: {directory}')
    suite = choose_releases(find_releases(directory, 'suite3270', 'src.tgz'))
    wc = choose_releases(find_releases(directory, 'wc3270', 'setup.exe'))
    wx = choose_releases(find_releases(directory, 'wx3270', 'setup.exe'))
    values: Dict[str, str] = {}
    values.update(release_values('suite3270', {
        key: add_files(directory, value, 'suite3270') for key, value in suite.items()
    }))
    values.update(release_values('wc3270', {
        key: add_files(directory, value, 'wc3270') for key, value in wc.items()
    }))
    values.update(release_values('wx3270', {
        key: add_files(directory, value, 'wx3270') for key, value in wx.items()
    }))
    missing = substitutions - values.keys()
    if missing:
        fail(f'unsupported substitutions: {", ".join(sorted(missing))}')
    print(SUBST_RE.sub(lambda match: values[match.group(1)], text), end='')

if __name__ == '__main__':
    try:
        main()
    except RuntimeError as error:
        print(f'{sys.argv[0]}: {error}', file=sys.stderr)
        sys.exit(1)
