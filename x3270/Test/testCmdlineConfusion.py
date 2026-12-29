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
# x3270 command-line confusion tests

from subprocess import Popen, PIPE
import unittest

from Common.Test.cti import *
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@requests_timeout
class TestX3270CmdlineConfusion(cti):

    def x3270_simple_confusion(self, option: str, crashes: bool, message: str):

        # Start a virtual frame buffer.
        with vfb.Xvfb(self) as v:

            # Start x3270.
            x3270_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{x3270_port}', '-user', option, 'foo']), stderr=PIPE, env=v.Env)
            self.children.append(x3270)
            ts.close()
            if not crashes:
                self.check_listen(x3270_port)
                self.get(f'http://127.0.0.1:{x3270_port}/3270/rest/json/Quit()')

            # Wait for the process to exit.
            self.vgwait(x3270, expected_status=1 if crashes else 0)

        # Check stderr.
        err = x3270.stderr.read().decode()
        x3270.stderr.close()
        if crashes:
            self.assertIn('Error:', err)
            self.assertIn(option, err)
            self.assertIn(message, err)
        else:
            self.assertIn('Warning:', err)
            self.assertIn(option, err)
            self.assertIn(message, err)

    def test_x3270_simple_confusion(self):
        failures = [
            ('-utenv', False, 'likely misidentified'),
            ('-mono', False, 'likely misidentified'),
            ('-display', True, 'may have been misidentified')
        ]
        for option, crashes, message in failures:
            with self.subTest(option=option, crashes=crashes, message=message):
                self.x3270_simple_confusion(option, crashes, message)

    # Test to ensure that when there appear to be two free arguments at the end of the
    # command line, but last one (which we think is a port) has a ':' in it, we dump
    # a simple error message, instead of a weird thing about multiple colons in the
    # hostname.
    def test_x3270_confuse_last_two(self):
        # Start a virtual frame buffer.
        with vfb.Xvfb(self) as v:
            # Start x3270.
            x3270 = Popen(vgwrap(['x3270', 'xxx', 'abc:123']), stderr=PIPE, env=v.Env)
            self.children.append(x3270)

            # Wait for the process to exit.
            self.vgwait(x3270, expected_status=1)

        # Check stderr.
        err = x3270.stderr.read().decode()
        x3270.stderr.close()
        self.assertIn('Usage:', err)

if __name__ == '__main__':
    unittest.main()
