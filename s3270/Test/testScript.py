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
# s3270 script tests

from subprocess import Popen, PIPE, DEVNULL
import os
import pathlib
import sys
import tempfile
import unittest

from Common.Test.cti import *

class TestS3270Script(cti):

    # Run an action and then quit s3270.
    def run_action(self, action, env=None):
        s3270 = Popen(vgwrap(['s3270']), stdin=PIPE, stdout=PIPE, stderr=PIPE,
                env=env)
        self.children.append(s3270)
        s3270.stdin.write((action + '\nQuit()\n').encode('utf8'))
        s3270.stdin.close()
        stdout, stderr = s3270.communicate()
        self.vgwait(s3270)
        return stdout.decode('utf8'), stderr.decode('utf8')

    # Run the test in one of three modes.
    def run_script_test(self, mode):

        # Start a thread to read s3270's output.
        nc = copyserver()

        # Start s3270.
        s3270 = Popen(vgwrap(['s3270', '-xrm', 's3270.noTelnetInputMode: character',
                f'a:c:t:127.0.0.1:{nc.port}']), stdin=PIPE, stdout=DEVNULL)
        self.children.append(s3270)

        # Feed s3270 the action.
        text = f'Script(python3,s3270/Test/script/simple.py,-{mode},hello,there)\n'
        s3270.stdin.write(text.encode('utf8'))
        s3270.stdin.flush()

        # Make sure it works.
        out = nc.data()
        self.assertEqual(b'hello there', out)

        # Wait for the processes to exit.
        s3270.stdin.close()
        self.vgwait(s3270)

    # s3270 HTTP script test
    def test_s3270_script_http(self):
        self.run_script_test('http')

    # s3270 socket script test
    def test_s3270_script_socket(self):
        self.run_script_test('socket')

    # s3270 pipe script test
    @unittest.skipIf(sys.platform.startswith("win"), "No s3270 pipes in Windows")
    def test_s3270_script_pipe(self):
        self.run_script_test('pipe')

    # Verify Script() child stderr handling.
    @unittest.skipIf(sys.platform.startswith("win"), "No /dev/null in Windows")
    def test_s3270_script_stderr(self):
        stdout, stderr = self.run_action(
                'Script(python3,s3270/Test/script/script_test.py,stderr)')
        self.assertIn('data: script-stdout', stdout)
        self.assertIn('data: script-stderr', stdout)
        self.assertNotIn('script-stderr', stderr)

        stdout, stderr = self.run_action(
                'Script(-nostderr,python3,s3270/Test/script/script_test.py,stderr)')
        self.assertIn('data: script-stdout', stdout)
        self.assertNotIn('data: script-stderr', stdout)
        self.assertNotIn('script-stderr', stderr)

    # Verify Script() port substitution and protocol connectivity.
    def test_s3270_script_port_substitution(self):
        stdout, stderr = self.run_action(
                'Script(python3,s3270/Test/script/script_test.py,port,%X3270PORT%)')
        self.assertIn('data: script-port-ok', stdout)
        self.assertNotIn('Traceback', stderr)

    # Verify Prompt() finds and invokes xdg-terminal-exec correctly.
    @unittest.skipIf(sys.platform.startswith("win"),
            "Windows uses a different Prompt() console")
    def test_s3270_prompt_console(self):
        with tempfile.TemporaryDirectory() as tempdir:
            tempdir = pathlib.Path(tempdir)
            args_file = tempdir / 'args'
            terminal = tempdir / 'xdg-terminal-exec'
            terminal.write_text(
                    '#!/usr/bin/env python3\n'
                    'import os\n'
                    'with open(os.environ["S3270_TEST_ARGS"], "w") as f:\n'
                    '    f.write("\\0".join(__import__("sys").argv[1:]))\n')
            terminal.chmod(0o755)
            env = os.environ.copy()
            env['PATH'] = str(tempdir) + os.pathsep + env['PATH']
            env['S3270_TEST_ARGS'] = str(args_file)

            s3270 = Popen(vgwrap(['s3270']), stdin=PIPE, stdout=PIPE,
                    stderr=PIPE, env=env)
            self.children.append(s3270)
            s3270.stdin.write(b'Prompt(test-prompt)\n')
            s3270.stdin.flush()
            self.try_until(lambda: args_file.exists(), 2,
                    'xdg-terminal-exec was not invoked')

            args = args_file.read_text().split('\0')
            self.assertEqual(args[:2], ['--title=test-prompt>', '--'])
            self.assertEqual(args[2], '/bin/sh')
            self.assertEqual(args[3], '-c')
            self.assertRegex(args[4],
                    r"^x3270if -t [0-9]+ -I 'test-prompt' \|\| "
                    r"\(echo 'Press <Enter>'; read x\)$")

            s3270.stdin.write(b'Quit()\n')
            s3270.stdin.close()
            s3270.communicate()
            self.vgwait(s3270)

if __name__ == '__main__':
    unittest.main()
