# Copyrights
 Whenever a file with a copyright message at the top is modified, apply the following rules:
 - Update the line listing 'Paul Mattes' to use the current year.
 - Do not update any copyright line that does not include 'Paul Mattes'.
 - If that line has multiple date ranges, such as "Copyright 2000-2010, 2013-2014 ...", change the format to a single range,
   starting with the earliest year listed and ending with the current year.
 - If there is a comma immediately after the year or a range of years, remove it.
 - When creating a new file with a copyright notice, do not compress it. If there is a place to put a copyright notice, it should
   be the whole thing, including all of the disclaimers.
# Running ./configure and building
 Before committing a change to compiled code, Tools/config-both and Tools/make-both should be run to ensure that both Linux and
 Windows builds still work. This is not needed for changes that only affect unit tests or test fixtures (changes that are all under
 a Test/ directory).
# Code formatting and standards
 - Note that there is a lot of legacy code that does not yet meet these standards.
 - The C code was originally written with a strict 80-column line size. The limit is now 132 columns. Python test
   files can have lines as wide as 150 columns.
 - Use of C99 features is strongly encouraged, especially inline declarations. Please place variable declarations at their first
   use rather than at the top of a function.
 - No double-spacing anywhere.
 - C source files have 4-column indentation, in the Vim style (tabs every 8 columns).
 - All new C functions need to have Doxygen-style comment headers.
   - Doxygen headers should use [in], [out], [in,out] notation for parameters. For @param, there should be a tab between the
     parameter name and its description, not just a space.
   - Doxygen headers should have a period at the end of the @brief line, but not at the end of @param or @return/@returns lines.
   - Doxygen headers should use 'true' and 'false' to represent C stdbool true and false, 'True' and 'False' to represent X11
     Boolean values, and 'TRUE' and 'FALSE' to represent Win32 API boolean values.
 - All new Python functions need to have a comment header, which can be a single line. For functions that are not unit tests
   (whose names do not start with 'test_' to be discovered by unittest), this is the usual triple-quoted style under the 'def'
   line. For unittest test function, the comment must be single line using '#' immediately above the 'def' line -- descriptive
   function names are used to describe the tests, rather than triple-quoted comments.
 - All new Python functions should use typed parameter definitions and return values.
# Unit testing
 - Added or changed code should have as close to 100% unit test code coverage as possible. This is enforced informally at the
   moment, by periodically running gcov on the suite of unit tests. Gcov does not need to be run with every commit.
 - Most unit tests are in Python in the Test/ directory under each component. The naming convention is that the class should be
   Test<component><functionality>, e.g., TestS3270Nvt, and each test should be named `test_<component>_<feature>`, e.g.,
   `test_s3270_nvt_clear`.
 - Most unit tests have an implicit dependency on the built executables being in $PATH. This is automated by running Python-based
   unit tests via 'make pytests PYTESTS=<name-of-test>', e.g., 'make pytests PYTESTS=x3270.Test' to run all of the x3270 tests, or
   'make pytests PYTESTS=x3270.Test.testSmoke' to run the x3270 smoke tests.
 - Do not put blind sleep calls in unit tests, that is, never assume that you have 'waited long enough' in the sleep for something
   to have happened without explicitly verifying it. It is fine to do a spin wait with `self.try_until`, with a time limit. You can
   also add functionality to the emulator to make such checks easier to do, but that is a last resort, and is usually gated by a
   unit test environment variable (-utenv).
# Makefiles
 - All build products need to go under obj/. No transients can be put in with the source code. The way this is typically done is by
   having a source subdirectory Makefile that sets up the correct subdirectory under obj/, sets up the search paths, and then runs
   Makefile.obj from the right obj/ subdirectory.
 - For C code, automatic dependency generation is used (.d files). So every .c file needs to be compiled into a .o (and .d) file.
   That means that the final link step for an executable cannot include .c files -- only .o files.
 - Everything (products, tests) needs to be buildable from the top-level Makefile. No one-off recipes like 'make -C
   some-deep-subdirectory' as the only way to do something are allowed.
 - Release-related operations are generally performed from Makefile.aux.
