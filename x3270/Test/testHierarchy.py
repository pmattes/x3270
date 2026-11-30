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
# x3270 resource hierarchy tests

from subprocess import Popen
import tempfile
import unittest

from Common.Test.cti import *
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@requests_timeout
class TestX3270ResourceHierarchy(cti):

    def x3270_hierarchy(self, profile: bool, option: bool, set: bool, xrm: bool, session: bool, order: tuple[str, ...], expected: str):

        if not order:
            order = ('option', 'set', 'xrm')

        with tempfile.NamedTemporaryFile(suffix='.x3270') as session_file:
            with tempfile.NamedTemporaryFile() as profile_file:

                # Start a virtual frame buffer.
                with vfb.Xvfb(self) as v:

                    if profile:
                        profile_file.write(b'x3270.user: from-profile\n')
                        profile_file.flush()

                    # Start x3270.
                    x3270_port, ts = unused_port()
                    opts = ['x3270', '-httpd', f'127.0.0.1:{x3270_port}']
                    for o in order:
                        if o == 'option' and option:
                            opts += ['-user', 'from-option']
                        elif o == 'set' and set:
                            opts += ['-set', 'user=from-set']
                        elif o == 'xrm' and xrm:
                            opts += ['-xrm', 'x3270.user: from-xrm']
                    if session:
                        session_file.write(b'x3270.user: from-session\n')
                        session_file.flush()
                        opts.append(session_file.name)
                    env = v.Env.copy()
                    if profile:
                        env['X3270PRO'] = profile_file.name
                    # print('opts:', opts)
                    x3270 = Popen(vgwrap(opts), env=env)
                    self.children.append(x3270)
                    ts.close()
                    self.check_listen(x3270_port)

                    r = self.get(f'http://127.0.0.1:{x3270_port}/3270/rest/json/Set(user)')
                    self.assertTrue(r.ok)

                    self.get(f'http://127.0.0.1:{x3270_port}/3270/rest/json/Quit()')

                    # Wait for the process to exit.
                    self.vgwait(x3270)

            self.assertEqual(expected, r.json()['result'][0])

    def test_x3270_hierarchy(self):
        # The hierarchy is:
        #  The profile has the lowest priority.
        #  The session file has higher priority than the profile.
        #  The command-line options have higher priority than the session file, and
        #   are processed left-to-right, with the last one winning. By default, the
        #   test function adds -user first, then -set, then -xrm, so -set beats -user, and
        #   -xrm beats both. But the order can be overridden.
        failures = [
            (False, False, False, False, False, None, ''),              # Nothing specified, no default
            (True, False, False, False, False, None, 'from-profile'),   # Just profile, should use it
            (True, True, False, False, False, None, 'from-option'),     # -user should override profile
            (True, False, True, False, False, None, 'from-set'),        # -set should override profile
            (True, True, True, False, False, None, 'from-set'),         # -set should override -user and profile
            (True, False, False, True, False, None, 'from-xrm'),        # -xrm should override profile
            (True, True, False, True, False, None, 'from-xrm'),         # -xrm should override -user and profile
            (True, False, True, True, False, None, 'from-xrm'),         # -xrm should override -set and profile
            (True, True, True, True, False, None, 'from-xrm'),          # -xrm should override -set, -user and profile
            (True, False, False, False, True, None, 'from-session'),    # Session should override profile
            (True, True, False, False, True, None, 'from-option'),      # -user should override session and profile
            (True, False, True, False, True, None, 'from-set'),         # -set should override session and profile
            (True, True, True, False, True, None, 'from-set'),          # -set should override -user, session and profile
            (True, False, False, True, True, None, 'from-xrm'),         # -xrm should override session and profile
            (True, True, False, True, True, None, 'from-xrm'),          # -xrm should override -user, session and profile
            (True, True, True, True, True, None, 'from-xrm'),           # -xrm should override -set, -user, session and profile
            (True, True, True, True, False, ('xrm', 'set', 'option'), 'from-option'), # With -user last, it should win
            (True, True, True, True, False, ('xrm', 'option', 'set'), 'from-set'), # With -set last, it should win
        ]
        for profile, option, set, xrm, session, order, expected in failures:
            with self.subTest(profile=profile, option=option, set=set, xrm=xrm, session=session, order=order, expected=expected):
                self.x3270_hierarchy(profile, option, set, xrm, session, order, expected)

if __name__ == '__main__':
    unittest.main()
