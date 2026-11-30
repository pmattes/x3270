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
# x3270 window scale tests

from pathlib import Path
from subprocess import Popen, PIPE, DEVNULL
import shutil
import unittest
from urllib.parse import quote

from Common.Test.cti import *
import x3270.Test.vfb as vfb

@unittest.skipUnless(vfb.server_test(), vfb.no_server)
@requests_timeout
class TestX3270Scale(cti):

    # Return the visible x3270 window size, or None if it is not visible yet.
    def window_size(self, env):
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

    # Start x3270, query its initialized scale and return error output.
    def x3270_scale(self, scale=None, dpi=None, wait_for_error=False):
        with vfb.Xvfb(self, need_fonts=True) as v:
            env = v.Env.copy()
            env['X3270ERRSTDERR'] = '1'
            http_port, ts = unused_port()
            args = ['x3270', '-httpd', f'127.0.0.1:{http_port}', '-utenv']
            if scale is not None:
                args += ['-set', f'scale={scale}']
            if dpi is not None:
                args += ['-set', f'dpi={dpi}']
            x3270 = Popen(vgwrap(args), stdin=DEVNULL, stdout=DEVNULL,
                          stderr=PIPE, env=env)
            self.children.append(x3270)
            ts.close()
            self.check_listen(http_port)
            if wait_for_error:
                rlist, _, _ = select.select([x3270.stderr], [], [], 5.0)
                self.assertTrue(rlist, 'x3270 did not produce stderr output')

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(WindowScale)')
            self.assertTrue(r.ok)
            result = r.json()['result'][0]

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit(-force)')
            self.vgwait(x3270)
            stderr = x3270.stderr.read().decode('utf8')
            x3270.stderr.close()
            return result, stderr

    # x3270 scale initialization tests.
    def test_x3270_scale_init(self):
        cases = [
            (None, None, 'scale 100% dpi 96 via default clamped false'),
            ('2', None, 'scale 200% dpi 192 via res:scale:multiplier clamped false'),
            ('2x', None, 'scale 200% dpi 192 via res:scale:multiplier clamped false'),
            ('24', None, 'scale 250% dpi 240 via res:scale:multiplier clamped true'),
            ('25', None, 'scale 100% dpi 96 via res:scale:percent clamped true'),
            ('200', None, 'scale 200% dpi 192 via res:scale:percent clamped false'),
            ('200%', None, 'scale 200% dpi 192 via res:scale:percent clamped false'),
            ('.5x', None, 'scale 100% dpi 96 via res:scale:multiplier clamped true'),
            ('3x', None, 'scale 250% dpi 240 via res:scale:multiplier clamped true'),
            ('75%', None, 'scale 100% dpi 96 via res:scale:percent clamped true'),
            ('300%', None, 'scale 250% dpi 240 via res:scale:percent clamped true'),
            (None, '192', 'scale 200% dpi 192 via res:dpi clamped false'),
            (None, '95', 'scale 100% dpi 96 via res:dpi clamped true'),
            (None, '241', 'scale 250% dpi 240 via res:dpi clamped true'),
            ('2x', '240', 'scale 200% dpi 192 via res:scale:multiplier clamped false'),
        ]

        for scale, dpi, expected in cases:
            with self.subTest(scale=scale, dpi=dpi):
                result, stderr = self.x3270_scale(scale=scale, dpi=dpi)
                self.assertEqual(expected, result)
                self.assertEqual('', stderr)

    # x3270 invalid scale and DPI initialization tests.
    def test_x3270_scale_init_invalid(self):
        cases = [
            ('2q', None, "Invalid scale syntax: '2q'"),
            (None, '96q', "Invalid dpi syntax: '96q'"),
        ]

        for scale, dpi, expected_error in cases:
            with self.subTest(scale=scale, dpi=dpi):
                result, stderr = self.x3270_scale(scale=scale, dpi=dpi,
                                                  wait_for_error=True)
                self.assertEqual('scale 100% dpi 96 via default clamped false', result)
                self.assertIn(expected_error, stderr)

    # x3270 Set(scale) window resizing test.
    @unittest.skipUnless(shutil.which('xdotool') != None, 'Need xdotool')
    def test_x3270_scale_set(self):
        with vfb.Xvfb(self, need_fonts=True) as v:
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{http_port}',
                                  '-utenv']), stdout=DEVNULL, env=v.Env)
            self.children.append(x3270)
            self.check_listen(http_port)
            ts.close()

            self.try_until(lambda: self.window_size(v.Env) is not None, 4,
                           'x3270 window did not appear')
            initial = self.window_size(v.Env)

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,1.2x)')
            self.assertTrue(r.ok)
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale)')
            self.assertTrue(r.ok)
            self.assertEqual('120%', r.json()['result'][0])

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,200)')
            self.assertTrue(r.ok)
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(WindowScale)')
            self.assertTrue(r.ok)
            self.assertEqual('scale 200% dpi 192 via toggle clamped false',
                             r.json()['result'][0])
            saved = Path(v.Home) / 'scale.x3270pro'
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/'
                         f'Save({quote(str(saved), safe="")})')
            self.assertTrue(r.ok)
            self.assertIn('x3270.scale: 200%', saved.read_text())
            self.try_until(lambda: self.window_size(v.Env) is not None and
                           self.window_size(v.Env)[0] > initial[0] and
                           self.window_size(v.Env)[1] > initial[1], 4,
                           'x3270 window did not get bigger')
            bigger = self.window_size(v.Env)

            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(scale,100)')
            self.assertTrue(r.ok)
            r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(WindowScale)')
            self.assertTrue(r.ok)
            self.assertEqual('scale 100% dpi 96 via toggle clamped false',
                             r.json()['result'][0])
            self.try_until(lambda: self.window_size(v.Env) is not None and
                           self.window_size(v.Env)[0] < bigger[0] and
                           self.window_size(v.Env)[1] < bigger[1], 4,
                           'x3270 window did not get smaller')

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit(-force)')
            self.vgwait(x3270)

    # x3270 Set(scale) error test.
    def test_x3270_scale_set_invalid(self):
        with vfb.Xvfb(self, need_fonts=True) as v:
            http_port, ts = unused_port()
            x3270 = Popen(vgwrap(['x3270', '-httpd', f'127.0.0.1:{http_port}',
                                  '-utenv']), stdout=DEVNULL, env=v.Env)
            self.children.append(x3270)
            self.check_listen(http_port)
            ts.close()

            cases = [
                ('200q', 'Invalid scale syntax'),
                ('99', 'Scale value out of range'),
                ('251', 'Scale value out of range'),
            ]
            for scale, expected_error in cases:
                with self.subTest(scale=scale):
                    r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/'
                                 f'Set(scale,{scale})')
                    self.assertFalse(r.ok)
                    self.assertIn(expected_error, r.text)

            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit(-force)')
            self.vgwait(x3270)

if __name__ == '__main__':
    unittest.main()
