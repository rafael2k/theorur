AM_CPPFLAGS = $(CORE_CFLAGS) $(ALSA_CFLAGS) -DLOCALEDIR='"$(localedir)"'
AM_CFLAGS = -Wall -Wextra
core_sources = config_files.c config_files.h pipeline.c pipeline.h devices.c devices.h icecast.c icecast.h

bin_PROGRAMS = theorur
theorur_SOURCES = theorur.c interface.c interface.h $(core_sources)
theorur_CPPFLAGS = $(AM_CPPFLAGS) $(GTK_CFLAGS)
theorur_LDADD = $(GTK_LIBS) $(CORE_LIBS) $(ALSA_LIBS)

check_PROGRAMS = test-theorur
test_theorur_SOURCES = tests.c $(core_sources)
test_theorur_LDADD = $(CORE_LIBS) $(ALSA_LIBS)
TESTS = $(check_PROGRAMS)
AM_TESTS_ENVIRONMENT = export G_TEST_SRCDIR='$(abs_srcdir)';

dist_man_MANS = man/theorur.1
desktopdir = $(datadir)/applications
dist_desktop_DATA = theorur.desktop
nobase_dist_doc_DATA = README.md LICENSE trial-config.cfg documentation/CHANGES \
    documentation/README.en documentation/README.pt_BR documentation/output.png
ptbrdir = $(localedir)/pt_BR/LC_MESSAGES
nodist_ptbr_DATA = theorur.mo
CLEANFILES = theorur.mo
EXTRA_DIST = po/pt_BR.po po/POTFILES documentation/LICENSE documentation/slack-desc

theorur.mo: $(srcdir)/po/pt_BR.po
	$(AM_V_GEN)$(MSGFMT) --check -o $@ $<

.PHONY: make_pkg install_pkg upgrade_pkg
make_pkg: all
	$(MKDIR_P) slack/install
	$(MAKE) install DESTDIR="$(abs_builddir)/slack"
	$(INSTALL_DATA) $(srcdir)/documentation/slack-desc slack/install/
	cd slack && makepkg -c y -l n ../theorur-$(VERSION)-`uname -m`-1rd.tgz
install_pkg: make_pkg
	/sbin/installpkg theorur-$(VERSION)-`uname -m`-1rd.tgz
upgrade_pkg: make_pkg
	/sbin/upgradepkg theorur-$(VERSION)-`uname -m`-1rd.tgz
