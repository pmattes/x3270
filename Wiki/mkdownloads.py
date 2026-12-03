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
import subprocess
import sys
from typing import Dict, List, Optional, Set, Tuple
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
def fetch_source_size(version: Version, repo: str) -> str:
    if repo == 'github':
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
    else:
        with subprocess.Popen(['git', 'archive', '--format=tar.gz', version.name],
                               stdout=subprocess.PIPE, cwd=repo) as proc:
            size = 0
            while True:
                chunk = proc.stdout.read(1024 * 1024)
                if not chunk:
                    break
                size += len(chunk)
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

# Return one substitution value, computing it only when requested.
def substitution_value(name: str, directory: Path,
                       releases: Dict[str, Dict[str, Release]],
                       values: Dict[str, str],
                       repo: str) -> str:
    if name in values:
        return values[name]
    product, which, field = name.split('-', 2)
    product_name = product.lower()
    if product_name not in releases:
        suffix = 'src.tgz' if product_name == 'suite3270' else 'setup.exe'
        releases[product_name] = choose_releases(
            find_releases(directory, product_name, suffix))
    release = releases[product_name][which]
    version = release.version
    if field == 'VERSION':
        value = version.name
    elif field == 'SVER':
        value = f'{version.major:02d}.{version.minor:02d}'
    elif field == 'PHASE':
        if version.phase == 'alpha':
            value = "<span style=\"background-color:yellow;\">'''alpha test'''</span>"
        elif version.phase == 'beta':
            value = "<span style=\"background-color:yellow;\">'''beta test'''</span>"
        elif which == 'PREVIOUS' and releases[product_name]['CURRENT'].version.phase == 'ga':
            value = "<span style=\"background-color:lime;\">'''previous release'''</span>"
        else:
            value = "<span style=\"background-color:lime;\">'''stable'''</span>"

    elif field == 'DATE':
        timestamp = datetime.fromtimestamp(release.primary.stat().st_mtime)
        value = f'{timestamp.day}. {timestamp.strftime("%B")} {timestamp.year}'
    else:
        release = add_files(directory, release, product_name)
        kind, attribute = field.rsplit('-', 1)
        if product_name == 'wx3270' and kind == 'SOURCE':
            value = fetch_source_size(version, repo)
        else:
            size, digest = file_info(release.files[kind])
            value = size if attribute == 'SIZE' else digest
    values[name] = value
    return value

# Generate the substituted Wiki page.
def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('--input', dest='input_file', required=True)
    parser.add_argument('--input-directory', dest='input_directory', nargs='?', default='../../../../Release')
    parser.add_argument('--output', dest='output_file', required=False)
    parser.add_argument('--repo', dest='repo', required=False, default='github')
    args = parser.parse_args()
    text = Path(args.input_file).read_text()
    substitutions: Set[str] = set(SUBST_RE.findall(text))
    unknown = substitutions - KNOWN_SUBSTITUTIONS
    if unknown:
        fail(f'unknown substitutions: {", ".join(sorted(unknown))}')
    directory = Path(args.input_directory)
    if not directory.is_dir():
        fail(f'input directory does not exist: {directory}')
    values: Dict[str, str] = {}
    releases: Dict[str, Dict[str, Release]] = {}
    result = SUBST_RE.sub(
        lambda match: substitution_value(
            match.group(1), directory, releases, values, args.repo), text)
    if args.output_file:
        Path(args.output_file).write_text(result)
    else:
        sys.stdout.write(result)

if __name__ == '__main__':
    try:
        main()
    except RuntimeError as error:
        print(f'{sys.argv[0]}: {error}', file=sys.stderr)
        sys.exit(1)
