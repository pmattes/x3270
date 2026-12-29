#!/usr/bin/env python3
# Run windows tests.

import os
import os.path
from subprocess import run
import sys
import glob

# Check the platform.
if not sys.platform.startswith('win'):
    if sys.platform == 'cygwin':
        print('On Cygwin, this needs to run using a native Windows copy of Python.', file=sys.stderr)
    else:
        print('Only works on native Windows, Cygwin and MSYS2.', file=sys.stderr)
    exit(1)

# Parse command-line options.
verbose = False
verbose_flag = ''
build = True
dirs = ['lib', 's3270', 'b3270', 'c3270', 'wc3270', 'pr3287']
args = sys.argv[1:]
single = None
while len(args) > 0 and args[0][0] == '-':
    if args[0] == '-v':
        verbose = True
        verbose_flag = '-v'
    elif args[0] == '-nobuild':
        build = False
    elif args[0] == '-single':
        single = args[1]
        args = args[1:]
    else:
        print(f"Unknown option '{args[0]}'")
        exit(1)
    args = args[1:]
if single:
    dirs = []
elif len(args) > 0:
    dirs = args

# Run Makefile/gcc-based tests.
def run_gcc_tests():
    # Build the code.
    if build and run(['make']).returncode != 0:
        exit(1)

    # Set the path.
    obj = None
    for dir in ['obj\\x86_64-w64-mingw32', 'obj\\i686-w64-mingw32', 'obj\\x86_64-pc-msys', 'obj\\i686-pc-msys']:
        if os.path.exists(dir):
            obj = dir
    if obj == None:
        print("Missing object directory.", file=sys.stderr)
        exit(1)
    os.environ['PATH'] = ';'.join([os.getcwd() + '\\' + obj + '\\' + dir for dir in dirs] + [os.environ['PATH']])

    if 'PYTESTS' in os.environ:
        cmd = sys.executable + ' -m unittest ' + verbose_flag + ' ' + os.environ['PYTESTS']
    else:
        # Run the library tests.
        if 'lib' in dirs:
            dirs.remove('lib')
            if run(['make', '-f', 'Makefile.windows', 'lib-test']).returncode != 0:
                exit(1)

        cmd = sys.executable + ' -m unittest ' + verbose_flag + ' ' + ' '.join([' '.join(glob.glob(dir + '\\Test\\test*.py')) for dir in dirs])

    # Run the tests.
    if run(cmd, shell=True).returncode != 0:
        exit(1)

# Run Visual Studio tests.
def run_vs_tests():

    # Build the code.
    os.chdir('VisualStudio')
    if build and run(['msbuild', '/p:Configuration=Debug', '/p:Platform=x64']).returncode != 0:
        exit(1)
    os.chdir('..')

    # Run the library tests.
    if 'lib' in dirs:
        dirs.remove('lib')
        for test in ['base64', 'bind_opts', 'json', 'utf8']:
            if verbose:
                print(test + '_test')
            if run([f'VisualStudio\\x64\\Debug\\{test}_test.exe']).returncode != 0:
                exit(1)

    # Run the emulator tests.
    os.environ['PATH'] = 'VisualStudio\\x64\\Debug;' + os.environ['PATH']
    if single:
        cmd = 'python3 -m unittest ' + verbose_flag + ' ' + single
    else:
        cmd = 'python3 -m unittest ' + verbose_flag + ' ' + ' '.join([' '.join(glob.glob(dir + '\\Test\\test*.py')) for dir in dirs])
    if run(cmd, shell=True).returncode != 0:
        exit(1)

# Guess whether we are supposed to build/run with VS or gcc.
if 'DevEnvDir' in os.environ:
    run_vs_tests()
else:
    run_gcc_tests()
