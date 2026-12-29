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
# s3270 trace tests

import os
from subprocess import Popen, PIPE, DEVNULL
import sys
import tempfile
from typing import Optional
import unittest

from Common.Test.cti import *
import Common.Test.pipeq as pipeq

@requests_timeout
class TestS3270Trace(cti):

    # s3270 trace header test
    def test_s3270_trace_header(self):

        # Start s3270.
        http_port, ts = unused_port()
        s3270 = Popen(vgwrap(['s3270', '-httpd', f'127.0.0.1:{http_port}'], ignore_traceall=True), stdin=DEVNULL, stdout=DEVNULL)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        # Turn tracing back on, to a specific file.
        (handle, name) = tempfile.mkstemp()
        os.close(handle)
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,{name})')

        # Stop s3270.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')

        # Check the tracefile. There's quite a lot we could check here, but the minimum to start with is
        # that it contains a Query()-based header that includes information that wasn't in the hard-coded
        # header.
        with open(name, 'r') as file:
            lines = file.readlines()
        os.unlink(name)
        self.assertIn(' ReplyMode: field\n', lines)

        # Wait for the processes to exit.
        self.vgwait(s3270)

    def s3270_trace_file_size(self, value: Optional[str] = None) -> str:
        """Return the configured trace file size reported by Query()."""
        http_port, ts = unused_port()
        args = ['s3270', '-httpd', f'127.0.0.1:{http_port}']
        if value is not None:
            args += ['-set', f'traceFileSize={value}']
        s3270 = Popen(vgwrap(args, ignore_traceall=True), stdin=DEVNULL, stdout=DEVNULL)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        result = self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceFileSize)'
        ).json()['result'][0]
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')
        self.vgwait(s3270)
        return result

    # s3270 trace file size resource test
    def test_s3270_trace_file_size(self):

        # Unset and unlimited values do not impose a limit.
        self.assertEqual('', self.s3270_trace_file_size())
        self.assertEqual('', self.s3270_trace_file_size('0'))
        self.assertEqual('', self.s3270_trace_file_size('none'))

        # Values below the silent minimum are clamped to 64 KiB.
        self.assertEqual('65536', self.s3270_trace_file_size('1'))
        self.assertEqual('65536', self.s3270_trace_file_size('1K'))
        self.assertEqual('65536', self.s3270_trace_file_size('64K'))
        self.assertEqual('66560', self.s3270_trace_file_size('65K'))

        # Larger suffixes are accepted and reported in bytes.
        self.assertEqual('1048576', self.s3270_trace_file_size('1M'))
        self.assertEqual('1073741824', self.s3270_trace_file_size('1G'))

        # Malformed values are limited to the minimum.
        self.assertEqual('65536', self.s3270_trace_file_size('bogus'))
        self.assertEqual('65536', self.s3270_trace_file_size('123w'))
        self.assertEqual('65536', self.s3270_trace_file_size('123Gw'))

    # s3270 trace file rollover test
    def test_s3270_trace_file_rollover(self):

        # Start s3270 with a small trace file limit.
        trace_dir = tempfile.mkdtemp()
        trace_file = os.path.join(trace_dir, 'trace.txt')
        http_port, ts = unused_port()
        args = [
            's3270', '-httpd', f'127.0.0.1:{http_port}',
            '-set', 'traceFileSize=64K',
            '-set', f'traceDir={trace_dir}',
        ]
        s3270 = Popen(vgwrap(args, ignore_traceall=True), stdin=DEVNULL, stdout=DEVNULL)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        # The previous file has a platform-specific name.
        if sys.platform.startswith('win'):
            previous_file = os.path.join(trace_dir, 'trace-.txt')
        else:
            previous_file = trace_file + '-'

        # Generate transactions until the first rollover occurs.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,{trace_file})')
        for _ in range(100):
            self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(Version)')
            if os.path.exists(previous_file):
                break
        self.assertTrue(os.path.exists(previous_file))
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')

        # Stop s3270 and verify both sides of the rollover.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')
        self.vgwait(s3270)
        self.assertTrue(os.path.exists(trace_file))
        self.assertGreaterEqual(os.path.getsize(previous_file), 65536)
        self.assertGreater(os.path.getsize(trace_file), 0)
        with open(previous_file, 'r') as file:
            self.assertIn('Trace rolled over', file.read())
        with open(trace_file, 'r') as file:
            self.assertIn('Trace rolled over', file.read())
        os.unlink(previous_file)
        os.unlink(trace_file)
        os.rmdir(trace_dir)

    # s3270 standard output trace test
    def test_s3270_trace_stdout(self):

        # Start s3270 with standard output captured.
        http_port, ts = unused_port()
        s3270 = Popen(vgwrap(['s3270', '-httpd', f'127.0.0.1:{http_port}'], ignore_traceall=True),
                      stdin=DEVNULL, stdout=PIPE)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)
        pq = pipeq.pipeq(self, s3270.stdout);

        # Turn tracing on to standard output.
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,stdout)')
        self.assertEqual(["Tracing is enabled to stdout."], r.json()['result'])
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace()')
        self.assertEqual(["Tracing is enabled to stdout."], r.json()['result'])

        # Generate a trace and stop tracing.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(Version)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')

        # Stop s3270 and check the trace output.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')
        self.vgwait(s3270)
        result = []
        while True:
            line = pq.get(block=False)
            if line == None:
                break
            result.append(line.decode())
        output = '\n'.join(result)
        pq.close()
        s3270.stdout.close()
        self.assertIn('Trace started', output)
        self.assertIn('Version:', output)
        self.assertIn('Trace stopped', output)

    # s3270 temporary trace mask action test
    def test_s3270_trace_temporary_mask(self):

        # Start s3270 with a temporary trace directory.
        trace_dir = tempfile.mkdtemp()
        http_port, ts = unused_port()
        args = ['s3270', '-httpd', f'127.0.0.1:{http_port}', '-set', f'traceDir={trace_dir}']
        s3270 = Popen(vgwrap(args, ignore_traceall=True), stdin=DEVNULL, stdout=DEVNULL)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        # Reject malformed temporary mask syntax and invalid masks.
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask)')
        self.assertEqual(r.status_code, 400)
        self.assertTrue(any(['Usage' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,infra,unexpected)')
        self.assertEqual(r.status_code, 400)
        self.assertTrue(any(['Usage' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask,invalid)')
        self.assertEqual(r.status_code, 400)
        self.assertTrue(any(["Invalid trace category 'invalid'" in x for x in r.json()['result']]))

        # Set the temporary mask and generate an HTTP trace.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask,httpd)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(Version)')
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)')
        self.assertIn('httpd (temporary)', r.json()['result'])
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')

        trace_files = os.listdir(trace_dir)
        self.assertEqual(len(trace_files), 1)
        with open(os.path.join(trace_dir, trace_files[0]), 'r') as file:
            lines = file.readlines()
        self.assertIn("Trace started with mask 'httpd'", lines[0])
        trace_lines = [line for line in lines[1:] if line.strip() and 'Trace stopped' not in line]
        self.assertGreater(len(trace_lines), 0)
        self.assertTrue(all(' httpd ' in line for line in trace_lines))

        # Both ways of turning tracing off must clear the temporary mask.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask,infra)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on)')
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)')
        self.assertNotIn('(temporary)', r.json()['result'])
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask,infra)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(tracing,false)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on)')
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)')
        self.assertNotIn('(temporary)', r.json()['result'])

        # Verify that you can't specify a file when tracing is already on.
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,trace.log)')
        self.assertTrue(any(['Cannot specify filename' in x for x in r.json()['result']]))

        # More syntax validation.
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')
        self.assertTrue(any(['Tracing is disabled.' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(blah)')
        self.assertTrue(any(['Usage' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,foo,-mask)')
        self.assertTrue(any(['Usage' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,foo,-mask,sched:data,blah)')
        self.assertTrue(any(['Usage' in x for x in r.json()['result']]))

        # Verify the empty command.
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace()')
        self.assertTrue(any(['Tracing is disabled.' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on)')
        self.assertTrue(any(['Trace file is ' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace()')
        self.assertTrue(any(['Trace file is ' in x for x in r.json()['result']]))
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask,sched)')
        self.assertTrue(any(['Cannot specify mask ' in x for x in r.json()['result']]))

        # Stop s3270 and clean up the trace files.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')
        self.vgwait(s3270)
        for trace_file in os.listdir(trace_dir):
            os.unlink(os.path.join(trace_dir, trace_file))
        os.rmdir(trace_dir)

    # s3270 trace mask default test
    def test_s3270_trace_mask_defaults(self):

        # Start s3270 without trace mask environment variables.
        env = os.environ.copy()
        env.pop('X3270TRACEMASK', None)
        env.pop('X3270TRACEDETAIL', None)
        http_port, ts = unused_port()
        s3270 = Popen(vgwrap(['s3270', '-httpd', f'127.0.0.1:{http_port}'], ignore_traceall=True),
                      stdin=DEVNULL, stdout=DEVNULL, env=env)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        # The resource values are empty, while the effective masks are all and none.
        self.assertEqual([""], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask)').json()['result'])
        self.assertEqual([""], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceDetail)').json()['result'])
        self.assertEqual(["all"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)').json()['result'])
        self.assertEqual(["none"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceDetail)').json()['result'])

        # Stop s3270.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')
        self.vgwait(s3270)

    # s3270 trace mask hierarchy test
    def test_s3270_trace_mask_hierarchy(self):

        # Start s3270 with environment and command-line trace masks.
        trace_dir = tempfile.mkdtemp()
        env = os.environ.copy()
        env['X3270TRACEMASK'] = 'infra:data:bogus:infra'
        env['X3270TRACEDETAIL'] = 'telnet:bogus'
        http_port, ts = unused_port()
        args = [
            's3270', '-httpd', f'127.0.0.1:{http_port}',
            '-set', 'traceMask=httpd:infra:bogus',
            '-set', 'traceDetail=socket:telnet:bogus',
            '-set', f'traceDir={trace_dir}',
        ]
        s3270 = Popen(vgwrap(args, ignore_traceall=True), stdin=DEVNULL, stdout=DEVNULL, env=env)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        # Environment and command-line masks are OR'd and canonically represented.
        self.assertEqual(["httpd:infra"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask)').json()['result'])
        self.assertEqual(["socket:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceDetail)').json()['result'])
        self.assertEqual(["data:httpd:infra:socket:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)').json()['result'])
        self.assertEqual(["socket:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceDetail)').json()['result'])

        # Set() canonicalizes valid masks and rejects invalid categories.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask,telnet:data:telnet)')
        self.assertEqual(["data:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask)').json()['result'])
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceDetail,ui:ft:ui)')
        self.assertEqual(["ft:ui"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceDetail)').json()['result'])
        r = self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask,invalid)')
        self.assertEqual(400, r.status_code)
        self.assertTrue(any(["Invalid trace category 'invalid'" in x for x in r.json()['result']]))
        self.assertEqual(["data:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask)').json()['result'])

        # A temporary mask overrides Set() values, including subsequent changes.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on,-mask,httpd)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceMask,infra)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Set(traceDetail,socket)')
        self.assertEqual(["httpd (temporary)"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)').json()['result'])
        self.assertEqual(["none"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceDetail)').json()['result'])

        # Turning tracing off clears the temporary mask and restores Set() values.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(off)')
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Trace(on)')
        self.assertEqual(["data:infra:socket:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceMask)').json()['result'])
        self.assertEqual(["socket:telnet"], self.get(
            f'http://127.0.0.1:{http_port}/3270/rest/json/Query(TraceDetail)').json()['result'])

        # Stop s3270 and clean up the trace files.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')
        self.vgwait(s3270)
        for trace_file in os.listdir(trace_dir):
            os.unlink(os.path.join(trace_dir, trace_file))
        os.rmdir(trace_dir)

    # s3270 trace detail test
    def s3270_detail_trace(self, env=False, spec='sched', success=True):

        # Start s3270.
        handle, tracefile = tempfile.mkstemp()
        os.close(handle)

        http_port, ts = unused_port()
        args = ['s3270', '-httpd', f'127.0.0.1:{http_port}']
        environ = os.environ.copy()
        environ['X3270TOLR'] = tracefile
        if env:
            environ['X3270TRACEDETAIL'] = spec
        else:
            args += ['-set', f'traceDetail={spec}']
        s3270 = Popen(vgwrap(args, ignore_traceall=True), stdin=DEVNULL, stdout=DEVNULL, env=environ)
        self.children.append(s3270)
        ts.close()
        self.check_listen(http_port)

        # Stop s3270.
        self.get(f'http://127.0.0.1:{http_port}/3270/rest/json/Quit())')

        # Check the tracefile.
        with open(tracefile, 'r') as file:
            lines = file.readlines()
        os.unlink(tracefile)
        addInput = [line for line in lines if 'AddInput' in line]
        if success:
            self.assertGreater(len(addInput), 0)
        else:
            self.assertEqual(len(addInput), 0)

        # Wait for the processes to exit.
        self.vgwait(s3270)

    def test_s3270_detail_trace_env(self):
        self.s3270_detail_trace(env=True)
        self.s3270_detail_trace(env=True, spec='sched')
        self.s3270_detail_trace(env=True, spec='all')
        self.s3270_detail_trace(env=True, spec='a:sched:b')
        self.s3270_detail_trace(env=True, spec='foo', success=False)
    def test_s3270_detail_trace_resource(self):
        self.s3270_detail_trace(env=False)
        self.s3270_detail_trace(env=False, spec='sched')
        self.s3270_detail_trace(env=False, spec='all')
        self.s3270_detail_trace(env=False, spec='a:sched:b')
        self.s3270_detail_trace(env=False, spec='foo', success=False)

if __name__ == '__main__':
    unittest.main()
