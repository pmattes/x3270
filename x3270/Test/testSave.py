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
# x3270 Save action tests

from pathlib import Path
from subprocess import Popen
from urllib.parse import quote
import unittest

from Common.Test.cti import *
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@requests_timeout
class TestX3270Save(cti):

    # Test x3270 Save(), with or without a session file.
    def x3270_save(self, cmdline_session=False, new_session=False):
        with vfb.Xvfb(self) as v:
            http_port, ts = unused_port()
            if cmdline_session:
                session_file = Path(v.Home) / 'cmdline.x3270'
                session_opt = [ session_file ]
                session_file.write_text('')
                if new_session:
                    new_session_file = Path(v.Home) / 'new.x3270'
            else:
                session_file = Path(v.Home) / '.x3270pro'
                session_opt = []
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{http_port}',
                                '-utenv'] + session_opt), env=v.Env)
            self.children.append(x3270)
            self.check_listen(http_port)
            ts.close()

            # Save with no parameter.
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,200)')
            self.assertTrue(r.ok)
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save()')
            self.assertTrue(r.ok)
            self.assertIn('x3270.scale: 200%', session_file.read_text())

            # Save to an explicit file.
            explicit_file = Path(v.Home) / 'explicit.x3270'
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,150)')
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save({quote(str(explicit_file), safe="")})')
            self.assertTrue(r.ok)
            self.assertIn('x3270.scale: 150%', explicit_file.read_text())

            # Save again with no file specified, to ensure it writes to the last-specified file.
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,100)')
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save()')
            self.assertTrue(r.ok)
            self.assertIn('x3270.scale: 100%', explicit_file.read_text())

            if new_session:
                r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,150)')
                r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save({quote(str(new_session_file), safe="")})')
                self.assertTrue(r.ok)
                text = new_session_file.read_text()
                self.assertIn('x3270.scale: 150%', text)
                # Make sure the newly-created session file does not contain verbiage about profiles.
                self.assertIn('session', text)
                self.assertNotIn('NOPROFILE', text)

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit()')
            self.vgwait(x3270)

    # x3270 Save action success tests.
    def test_x3270_save_explicit(self):
        self.x3270_save(cmdline_session=True)
    def test_x3270_save_session(self):
        self.x3270_save(cmdline_session=False)
    def test_x3270_save_new_session(self):
        self.x3270_save(cmdline_session=True, new_session=True)

    # x3270 Save action default test.
    def test_x3270_save_default(self):
        with vfb.Xvfb(self) as v:
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{http_port}',
                                    '-utenv']), env=v.Env)
            self.children.append(x3270)
            self.check_listen(http_port)
            ts.close()

            default = Path(v.Home) / '.x3270pro'
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,200)')
            self.assertTrue(r.ok)
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save({quote(str(default), safe="")})')
            self.assertTrue(r.ok)
            self.assertIn('x3270.scale: 200%', default.read_text())

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,150)')
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save()')
            self.assertTrue(r.ok)
            self.assertIn('x3270.scale: 150%', default.read_text())

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit()')
            self.vgwait(x3270)

    # x3270 Save action model/oversize test.
    def test_x3270_save_model_oversize(self):
        with vfb.Xvfb(self) as v:
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{http_port}',
                                    '-utenv', '-oversize', '80x80']), env=v.Env)
            self.children.append(x3270)
            self.check_listen(http_port)
            ts.close()

            session_file = Path(v.Home) / 'foo.x3270'
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(model,2,oversize,"")')
            self.assertTrue(r.ok)
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save({quote(str(session_file), safe="")})')
            self.assertTrue(r.ok)
            text = session_file.read_text()
            self.assertIn('x3270.model: 2\n', text)
            self.assertIn('x3270.oversize: \n', text)

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit()')
            self.vgwait(x3270)

    # x3270 Save action failure tests.
    def test_x3270_save_invalid(self):
        with vfb.Xvfb(self) as v:
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{http_port}',
                                  '-utenv']), env=v.Env)
            self.children.append(x3270)
            self.check_listen(http_port)
            ts.close()

            cases = [
                ('Save(one,two)', 'too many parameters'),
            ]
            for action, description in cases:
                with self.subTest(description=description):
                    r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/{action}')
                    self.assertFalse(r.ok)

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Save({quote(v.Home, safe="")})')
            self.assertFalse(r.ok)
            self.assertIn('Save(): Cannot open', r.text)

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit()')
            self.vgwait(x3270)

if __name__ == '__main__':
    unittest.main()
