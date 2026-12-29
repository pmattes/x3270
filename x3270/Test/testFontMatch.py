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
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
# TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
# PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
# LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
# NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
# SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# x3270 font size matching tests

import shutil
from subprocess import Popen, DEVNULL, PIPE
import unittest

from Common.Test.cti import *
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@unittest.skipUnless(shutil.which('xdotool') != None, 'Need xdotool')
@requests_timeout
class TestX3270FontMatch(cti):

    # Return the visible x3270 window size, or None if it is not visible yet.
    def window_size(self, env: dict[str, str]) -> tuple[int, int] | None:
        xdotool = Popen(['xdotool', 'search', '--onlyvisible', '--class', 'x3270'],
                        stdout=PIPE, stderr=DEVNULL, env=env)
        windows = xdotool.communicate()[0].decode('utf8').strip().split()
        xdotool.wait(2)
        if not windows:
            return None

        xdotool = Popen(['xdotool', 'getwindowgeometry', '--shell', windows[0]],
                        stdout=PIPE, stderr=DEVNULL, env=env)
        geometry = xdotool.communicate()[0].decode('utf8').splitlines()
        xdotool.wait(2)
        dimensions = dict(line.split('=', 1) for line in geometry
                          if '=' in line)
        return int(dimensions['WIDTH']), int(dimensions['HEIGHT'])

    # x3270 DBCS font padding and code page resize test.
    def x3270_font_match(self, sbcs_font: str, dbcs_font: str, change: str) -> None:
        with vfb.Xvfb(self, need_fonts=True) as v:
            x3270_port, ts = unused_port()
            x3270 = Popen(vgwrap([
                'x3270', '-codepage', '930', '-efont',
                f'!{sbcs_font}+!{dbcs_font}', '-httpd',
                f'127.0.0.1:{x3270_port}', '-utenv']),
                stdin=DEVNULL, stdout=DEVNULL, env=v.Env)
            self.children.append(x3270)
            self.check_listen(x3270_port)
            ts.close()

            r = self.get(
                f'http://127.0.0.1:{x3270_port}/3270/rest/json/Query(Font)')
            self.assertTrue(r.ok)
            result = r.json()['result']
            self.assertRegex(result[0], r'(?i)^sbcs font ' + sbcs_font + '$')
            self.assertRegex(result[2], r'(?i)^dbcs font ' + dbcs_font + '$')

            self.try_until(lambda: self.window_size(v.Env) is not None, 4,
                            'x3270 window did not appear')
            initial = self.window_size(v.Env)

            r = self.get(
                f'http://127.0.0.1:{x3270_port}/3270/rest/json/'
                'Set(codepage,cp037)')
            self.assertTrue(r.ok, r.text)
            dimension = 1 if change == 'shorter' else 0
            self.try_until(lambda: self.window_size(v.Env) is not None and
                            self.window_size(v.Env)[dimension] < initial[dimension], 4,
                            f'x3270 window did not get {change}')

            self.get(
                f'http://127.0.0.1:{x3270_port}/3270/rest/json/Quit(-force)')
            self.vgwait(x3270)

    # x3270 DBCS font height-padding and code page resize test.
    def test_x3270_font_match_height(self) -> None:
        self.x3270_font_match('-misc-fixed-medium-r-normal--13-120-75-75-c-70-iso8859-1',
                              '-misc-fixed-medium-r-normal--20-200-75-75-c-100-iso8859-1',
                              'shorter')

    # x3270 DBCS font width-padding and code page resize test.
    def test_x3270_font_match_width(self) -> None:
        self.x3270_font_match('-misc-fixed-medium-r-normal--8-80-75-75-c-50-iso8859-1',
                              '-misc-fixed-bold-r-normal--24-170-100-100-c-120-koi8-r',
                              'narrower')

if __name__ == '__main__':
    unittest.main()
