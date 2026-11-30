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
# x3270a tests

import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

class TestX3270a(unittest.TestCase):

    # Run x3270a with a test replacement for x3270.
    def run_x3270a(self, dpi=None, arguments=None):
        with tempfile.TemporaryDirectory() as tempdir:
            directory = Path(tempdir)
            script = directory / 'x3270a'
            x3270a = shutil.which('x3270a')
            if x3270a is None:
                self.fail('x3270a is not in PATH')
            shutil.copy(x3270a, script)
            x3270 = directory / 'x3270'
            x3270.write_text(
                f'#!{sys.executable}\n'
                'import sys\n'
                'print("\\n".join(sys.argv[1:]))\n')
            x3270.chmod(x3270.stat().st_mode | stat.S_IXUSR)

            env = os.environ.copy()
            env['PATH'] = str(directory)
            if dpi is not None:
                env['DPI'] = str(dpi)
            else:
                env.pop('DPI', None)

            result = subprocess.run(
                [sys.executable, script, *(arguments or [])],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                env=env, check=False)
            return result

    # Return the arguments passed to the replacement x3270.
    def x3270_arguments(self, result):
        return result.stdout.splitlines()

    # Verify the obsolete debug option is ignored.
    def test_x3270a_debug(self):
        result = self.run_x3270a(arguments=['-d', '-model', '4'])

        self.assertEqual(result.returncode, 0)
        self.assertEqual(self.x3270_arguments(result), ['-model', '4'])

    # Verify $DPI becomes an x3270 DPI option.
    def test_x3270a_dpi(self):
        result = self.run_x3270a(dpi=144, arguments=['-model', '4'])

        self.assertEqual(result.returncode, 0)
        self.assertEqual(
            self.x3270_arguments(result),
            ['-set', 'dpi=144', '-model', '4'])

if __name__ == '__main__':
    unittest.main()
