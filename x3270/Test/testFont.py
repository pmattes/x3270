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
# x3270 Query(Font) tests

import re
import select
import shutil
from subprocess import Popen, PIPE, DEVNULL, run
import unittest

from Common.Test.cti import *
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@requests_timeout
class TestX3270Font(cti):

    # Find a non-x3270 enumerated font family for partial-selector testing.
    def partial_font_selector(self):
        if shutil.which('xlsfonts') is None:
            self.skipTest('xlsfonts needed for partial font test')

        with vfb.Xvfb(self, need_fonts=True) as v:
            fonts = run(['xlsfonts', '-display', v.Display], capture_output=True,
                        text=True, check=False, env=v.Env).stdout.splitlines()

        families = {}
        for font in fonts:
            fields = font.split('-')
            if (len(fields) != 15 or
                    fields[2].lower().startswith('3270') or
                    fields[3].lower() != 'medium' or
                    fields[4].lower() != 'r' or
                    fields[5].lower() != 'normal' or
                    fields[11].lower() not in ['m', 'c'] or
                    fields[13].lower() not in ['iso10646', 'iso8859']):
                continue
            try:
                size = int(fields[7])
            except ValueError:
                continue
            key = tuple(fields[1:6])
            families.setdefault(key, []).append((size, fields[13]))

        for fields, entries in families.items():
            sizes = [size for size, charset in entries
                     if charset.lower() == 'iso10646']
            has_iso8859 = any(charset.lower() == 'iso8859'
                              for _, charset in entries)
            base = max((size for size in sizes if size <= 14), default=0)
            scaled = max((size for size in sizes if size <= 28), default=0)
            if has_iso8859 and base and scaled > base:
                return f'{fields[0]}-{fields[1]}'
        self.skipTest('No suitable non-x3270 font family')

    # Start x3270 with arguments and query its font information.
    def x3270_font(self, args):
        with vfb.Xvfb(self, need_fonts=True) as v:
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd',
                          f'127.0.0.1:{http_port}', '-utenv'] + args),
                          stdin=DEVNULL, stdout=DEVNULL, env=v.Env)
            self.children.append(x3270)
            ts.close()
            self.check_listen(http_port)

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(Font)')
            self.assertTrue(r.ok)
            result = r.json()['result']

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit(-force)')
            self.vgwait(x3270)
            return result

    # Start x3270 with an invalid font and return its error output.
    def x3270_font_error(self, args):
        with vfb.Xvfb(self, need_fonts=True) as v:
            env = v.Env.copy()
            env['X3270ERRSTDERR'] = '1'
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd',
                          f'127.0.0.1:{http_port}', '-utenv'] + args),
                          stdin=DEVNULL, stdout=DEVNULL, stderr=PIPE, env=env)
            self.children.append(x3270)
            ts.close()
            self.check_listen(http_port)
            rlist, _, _ = select.select([x3270.stderr], [], [], 5.0)
            self.assertTrue(rlist, 'x3270 did not produce stderr output')

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit(-force)')
            self.vgwait(x3270)
            stderr = x3270.stderr.read().decode('utf8')
            x3270.stderr.close()
            return stderr

    # Assert a font metadata line with nonzero dimensions.
    def assert_font_type(self, line, prefix, font_type, encoding):
        self.assertRegex(line, re.compile(
                         rf'^{prefix} type {font_type} encoding '
                         rf'{re.escape(encoding)} width [1-9][0-9]* '
                         r'height [1-9][0-9]*$', re.IGNORECASE))

    # Return the SBCS font height from Query(Font) output.
    def font_height(self, result):
        match = re.match(r'^sbcs type .* width [1-9][0-9]* height ([1-9][0-9]*)$',
                         result[1], re.IGNORECASE)
        self.assertIsNotNone(match)
        return int(match.group(1))

    # x3270 Query(Font) test.
    def test_x3270_query_font(self):
        cases = [
            ([], '3270', '3270cg', '3270cg-1a', None),
            (['-codepage', 'simplified-chinese'], '3270', '3270cg',
             '3270cg-1a', 'gb2312.1980-0'),
            (['-efont', 'fixed'], r'.+ISO8859-1', 'standard-X11',
             'ISO8859-1', None),
        ]

        for args, sbcs_font, sbcs_type, sbcs_encoding, dbcs_encoding in cases:
            with self.subTest(args=args):
                result = self.x3270_font(args)
                self.assertRegex(result[0], re.compile(
                                 rf'^sbcs font {sbcs_font}$', re.IGNORECASE))
                self.assert_font_type(result[1], 'sbcs', sbcs_type, sbcs_encoding)
                if dbcs_encoding is None:
                    self.assertEqual(2, len(result))
                else:
                    self.assertEqual(4, len(result))
                    self.assertRegex(result[2], r'^dbcs font .+$')
                    self.assert_font_type(result[3], 'dbcs', 'standard-X11',
                                          dbcs_encoding)

    # x3270 partial font selector scaling test.
    def test_x3270_partial_font_scale(self):
        selector = self.partial_font_selector()
        base = self.x3270_font(['-efont', selector])
        scaled = self.x3270_font(['-efont', selector, '-set', 'scale=200'])

        self.assertRegex(base[0], r'^sbcs font -')
        self.assertRegex(scaled[0], r'^sbcs font -')
        self.assert_font_type(base[1], 'sbcs', 'standard-X11', 'iso10646-1')
        self.assert_font_type(scaled[1], 'sbcs', 'standard-X11', 'iso10646-1')
        self.assertGreater(self.font_height(scaled), self.font_height(base))

    # x3270 partial font selector failure test.
    def test_x3270_partial_font_not_found(self):
        stderr = self.x3270_font_error(['-efont', 'x3270-no-such-font'])
        self.assertIn('Font x3270-no-such-font:\n'
                      'no matching font or font family found', stderr)

if __name__ == '__main__':
    unittest.main()
