# Configure files.
DISTCLEAN_CONFIGURE = autom4te.cache config.log config.cache config.status configure~

# Common distclean files.
DISTCLEAN_COMMON = Makefile.obj $(DISTCLEAN_CONFIGURE) Test/__pycache__

# distclean files for Windows.
DISTCLEAN_WINDOWS = $(DISTCLEAN_COMMON)

# Typical distclean files.
DISTCLEAN_FILES = Makefile conf.h $(DISTCLEAN_COMMON)

# Distclean test files.
DISTCLEAN_TFILES = Makefile.test Makefile.test.obj
