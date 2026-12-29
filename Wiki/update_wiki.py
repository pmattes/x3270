# Copyright (c) 2026 Paul Mattes.
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
#     * Redistributions of source code must retain the above copyright
#       notice, this list of conditions and the following disclaimer.
#     * Redistributions in binary form must reproduce the above copyright
#       notice, this list of conditions and the following disclaimer in the
#       documentation and/or other materials provided with the distribution.
#     * Neither the name of Paul Mattes nor his contributors may be used
#       to endorse or promote products derived from this software without
#       specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY PAUL MATTES "AS IS" AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
# OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN
# NO EVENT SHALL PAUL MATTES BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
# TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
# PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
# LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
# NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
# SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

# Copy updated content to the wiki page
#  update_wiki.py [-r reason] source-file destination-page [source-file destination-page...]
#

import getpass
import mwclient
import sys

reason = 'Automated update by AutoUpdateBot'
argv = sys.argv[1:]
if argv[0] == '-r':
    reason = argv[1]
    argv = argv[2:]
if len(argv) < 2:
    print("Usage: update_wiki.py [-r reason] source-file destination-page [source-file destination-page...]", file=sys.stderr)
    sys.exit(1)
if len(argv) % 2 != 0:
    print("Error: Each source file must have a corresponding destination page.", file=sys.stderr)
    sys.exit(1)

site = mwclient.Site('x3270.miraheze.org',
                     path='/w/',
                     clients_useragent='x3270-wiki-updater/1.0 (User:pmattes@AutoUpdateBot)')
password = getpass.getpass('AutoUpdateBot password: ')
site.login('pmattes@AutoUpdateBot', password)

for i in range(0, len(argv), 2):
    source_file = argv[i]
    destination_page = argv[i + 1]
    with open(source_file, 'r') as f:
        content = f.read()
    page = site.pages[destination_page]
    page.save(content, summary=reason)