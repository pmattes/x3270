#!/usr/bin/env python3
#
# Copyright (c) 2021-2026 Paul Mattes.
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
# x3270 ConfigureNotify tests

import os
from subprocess import Popen, run, check_output
from time import sleep
import unittest

from Common.Test.cti import *
from Common.Test.playback import playback
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@unittest.skipUnless(vfb.wm_test(), vfb.no_wm)
@unittest.skipIf(os.system('import -h 2>/dev/null') != 256, 'ImageMagick needed for tests')
@requests_timeout
class TestX3270ConfigureNotify(cti):

    # x3270 smoke test
    def x3270_ConfigureNotify(self, command: str):

        # Start a virtual frame buffer.
        with vfb.Xvfb(self, need_fonts=True, need_wm=True) as v:

            # Set the X3270CNMSEC environment variable to extend the time a ConfigureNotify is pending.
            # Screen-size changes are blocked between the first ConfigureNotify and the one that has the expected
            # dimensions, and X3270CNMSEC also forces the delay even when one matches.
            env = v.Env.copy()
            env['X3270CNMSEC'] = '750'

            # Start x3270.
            x3270_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{x3270_port}', '-utenv']), env=env)
            self.children.append(x3270)
            self.check_listen(x3270_port)
            ts.close()

            # Wait until the window manager has registered the x3270 window.
            self.try_until((lambda: 'x3270' in check_output(['xlsclients'], text=True, env=v.Env)), 2, 'Cannot see x3270 in xlsclients')

            # Resize the x3270 window, triggering a ConfigureNotify event.
            rv = run('wmctrl -r "x3270-4" -e 0,-1,-1,800,800', shell=True, env=v.Env)
            self.assertEqual(rv.returncode, 0)

            # Run the Set() action until it fails, and again until it succeeds.
            # Note that this depends on Set() not optimizing away repeated identical commands.
            self.try_until(lambda: not self.get(f'http://127.0.0.1:{x3270_port}/3270/rest/json/Set({command})').ok, 2, 'x3270 failed to reject Set()')
            self.try_until(lambda: self.get(f'http://127.0.0.1:{x3270_port}/3270/rest/json/Set({command})').ok, 2, 'x3270 failed to accept Set() after rejection')

            # Wait for the process to exit.
            self.get(f'http://127.0.0.1:{x3270_port}/3270/rest/json/Quit()')
            self.vgwait(x3270)

    def test_x3270_ConfigureNotify(self):
        test_cases = [ 'model,3', 'scale,125%', 'oversize,80x80' ]
        for command in test_cases:
            with self.subTest(command=command):
                self.x3270_ConfigureNotify(command)

if __name__ == '__main__':
    unittest.main()
