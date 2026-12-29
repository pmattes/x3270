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
# s3270 resource hierarchy tests

from subprocess import Popen
import tempfile
import unittest

from Common.Test.cti import *

@requests_timeout
class TestS3270ResourceHierarchy(cti):

    def s3270_hierarchy(self, option: bool, set: bool, xrm: bool, session: bool, order: tuple[str, ...], expected: str):

        if not order:
            order = ('option', 'set', 'xrm')

        with tempfile.NamedTemporaryFile(suffix='.s3270') as session_file:

            # Start s3270.
            s3270_port, ts = unused_port()
            opts = ['s3270', '-httpd', f'127.0.0.1:{s3270_port}']
            for o in order:
                if o == 'option' and option:
                    opts += ['-user', 'from-option']
                elif o == 'set' and set:
                    opts += ['-set', 'user=from-set']
                elif o == 'xrm' and xrm:
                    opts += ['-xrm', 's3270.user: from-xrm']
            sname = None
            if session:
                with tempfile.NamedTemporaryFile(suffix='.s3270', delete=False) as session_file:
                    session_file.write(b's3270.user: from-session\n')
                    session_file.flush()
                    sname = session_file.name
                opts.append(sname)
            # print('opts:', opts)
            s3270 = Popen(vgwrap(opts))
            self.children.append(s3270)
            ts.close()
            self.check_listen(s3270_port)

            r = self.get(f'http://127.0.0.1:{s3270_port}/3270/rest/json/Set(user)')
            self.assertTrue(r.ok)

            self.get(f'http://127.0.0.1:{s3270_port}/3270/rest/json/Quit()')

            # Wait for the process to exit.
            self.vgwait(s3270)

            if sname:
                os.unlink(sname)

            self.assertEqual(expected, r.json()['result'][0])

    def test_s3270_hierarchy(self):
        # The hierarchy is:
        #  The session file has the lowest priority.
        #  The command-line options have higher priority than the session file, and
        #   are processed left-to-right, with the last one winning. By default, the
        #   test function adds -user first, then -set, then -xrm, so -set beats -user, and
        #   -xrm beats both. But the order can be overridden.
        failures = [
            (False, False, False, False, None, ''),              # Nothing specified, no default
            (True, False, False, False, None, 'from-option'),     # -user should override profile
            (False, True, False, False, None, 'from-set'),        # -set should override profile
            (True, True, False, False, None, 'from-set'),         # -set should override -user and profile
            (False, False, True, False, None, 'from-xrm'),        # -xrm should override profile
            (True, False, True, False, None, 'from-xrm'),         # -xrm should override -user and profile
            (False, True, True, False, None, 'from-xrm'),         # -xrm should override -set and profile
            (True, True, True, False, None, 'from-xrm'),          # -xrm should override -set, -user and profile
            (False, False, False, True, None, 'from-session'),    # Session should override profile
            (True, False, False, True, None, 'from-option'),      # -user should override session and profile
            (False, True, False, True, None, 'from-set'),         # -set should override session and profile
            (True, True, False, True, None, 'from-set'),          # -set should override -user, session and profile
            (False, False, True, True, None, 'from-xrm'),         # -xrm should override session and profile
            (True, False, True, True, None, 'from-xrm'),          # -xrm should override -user, session and profile
            (True, True, True, True, None, 'from-xrm'),           # -xrm should override -set, -user, session and profile
            (True, True, True, False, ('xrm', 'set', 'option'), 'from-option'), # With -user last, it should win
            (True, True, True, False, ('xrm', 'option', 'set'), 'from-set'), # With -set last, it should win
        ]
        for option, set, xrm, session, order, expected in failures:
            with self.subTest(option=option, set=set, xrm=xrm, session=session, order=order, expected=expected):
                self.s3270_hierarchy(option, set, xrm, session, order, expected)

if __name__ == '__main__':
    unittest.main()

