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
# OR OTHERWISE ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
# ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# x3270 TLS tests

import shutil
from subprocess import Popen, PIPE, DEVNULL
import sys
import unittest

from Common.Test.cti import *
import Common.Test.setupCert as setupCert
import Common.Test.tls_server as tls_server
import x3270.Test.vfb as vfb

@unittest.skipUnless(sys.platform == 'linux', 'Linux-only test')
@unittest.skipUnless(setupCert.present(), setupCert.warning)
@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@unittest.skipUnless(shutil.which('xdotool') != None, 'Need xdotool')
@requests_timeout
class TestX3270Tls(cti):

    def find_password_window(self, env: dict[str, str]) -> str:
        '''Find the TLS password dialog'''
        xdotool = Popen(['xdotool', 'search', '--onlyvisible', '--name', 'x3270 Password'],
                        stdout=PIPE, stderr=DEVNULL, env=env)
        out = xdotool.communicate()[0].decode('utf8').strip().split()
        xdotool.wait(2)
        return out[0] if out else ''

    def test_x3270_tls_client_certificate_password(self):
        # Start a virtual frame buffer.
        with vfb.Xvfb(self) as v:
            server_port, server_ts = unused_port()
            with tls_server.tls_server(
                    'Common/Test/tls/TEST.crt',
                    'Common/Test/tls/TEST.key',
                    self, 'x3270/Test/tls.trc', server_port,
                    ca_file='Common/Test/tls/myCA.pem',
                    require_client_cert=True) as server:
                server_ts.close()

                # Start x3270 with a password-protected client certificate.
                http_port, http_ts = unused_port()
                x3270 = Popen(vgwrap([
                    'x3270', '-httpd', f'127.0.0.1:{http_port}', '-utenv',
                    '-title', 'Under Test',
                    '-cafile', 'Common/Test/tls/myCA.pem',
                    '-certfile', 'Common/Test/tls-client/client.crt',
                    '-keyfile', 'Common/Test/tls-client/client.key',
                    f'l:a:c:127.0.0.1:{server_port}=TEST'
                ]), env=v.Env)
                self.children.append(x3270)
                self.check_listen(http_port)
                self.assertIsNone(x3270.poll(), 'x3270 exited during startup')
                http_ts.close()

                # Find the TLS password dialog.
                # It pops up when the TCP connection is established,
                # but before TLS negotiation starts, so there is no race with
                # the server wrap call.
                self.try_until(
                    lambda: self.find_password_window(v.Env) != '',
                    4, 'TLS password dialog did not appear')
                password_window = self.find_password_window(v.Env)
                self.assertNotEqual('', password_window, 'TLS password window did not appear')

                # Enter the test key password and accept the dialog.
                xdotool = Popen(['xdotool', 'windowfocus', '--sync', password_window,
                    'key', '--window', password_window] + list('clientpass') + ['Return'], env=v.Env)
                self.assertEqual(0, xdotool.wait(2))
                self.try_until(
                    lambda: self.find_password_window(v.Env) == '',
                    2, 'TLS password dialog did not close')

                server.wrap()

                # Send NVT data and verify that x3270 received it over TLS.
                server.send_lines(1)
                r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Ascii1(1,1,1,3)')
                self.assertTrue(r.ok)
                self.assertEqual(['abc'], r.json()['result'])
                self.assertIsNotNone(server.conn.getpeercert())

                self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit()')
                self.vgwait(x3270)

if __name__ == '__main__':
    unittest.main()
