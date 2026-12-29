AC_PREREQ([2.69])
AC_INIT([theorur], [0.7.0], [https://github.com/rafael2k/theorur/issues])
AC_CONFIG_SRCDIR([theorur.c])
AC_CONFIG_AUX_DIR([build-aux])
AM_INIT_AUTOMAKE([foreign subdir-objects -Wall])
AC_PROG_CC
PKG_CHECK_MODULES([CORE], [gio-2.0 >= 2.74 gstreamer-1.0 >= 1.18 vorbisenc vorbis shout >= 2.4.5])
AC_ARG_ENABLE([gui], [AS_HELP_STRING([--disable-gui], [build only theorur-cli without GTK])],
              [], [enable_gui=yes])
AS_IF([test "x$enable_gui" = xyes], [PKG_CHECK_MODULES([GTK], [gtk4 >= 4.10])])
AM_CONDITIONAL([BUILD_GUI], [test "x$enable_gui" = xyes])
PKG_CHECK_MODULES([ALSA], [alsa],
  [AC_DEFINE([HAVE_ALSA], [1], [Include virtual ALSA capture devices])],
  [AC_MSG_NOTICE([Using GStreamer only for ALSA device discovery])])
AC_ARG_ENABLE([vvc], [AS_HELP_STRING([--enable-vvc], [require VVenC video encoding (default: auto)])],
              [], [enable_vvc=auto])
AS_IF([test "x$enable_vvc" != xno], [
  PKG_CHECK_MODULES([VVC], [libvvenc >= 1.14 gstreamer-video-1.0 >= 1.26],
    [AC_DEFINE([HAVE_VVENC], [1], [Include VVenC video encoding])],
    [AS_IF([test "x$enable_vvc" = xyes], [AC_MSG_ERROR([$VVC_PKG_ERRORS])],
           [AC_MSG_NOTICE([Building without optional VVC support])])])
])
AC_CHECK_HEADERS([sys/soundcard.h])
AC_SEARCH_LIBS([bindtextdomain], [intl], [], [AC_MSG_ERROR([gettext is required])])
AC_PATH_PROG([MSGFMT], [msgfmt])
AS_IF([test -z "$MSGFMT"], [AC_MSG_ERROR([install gettext for msgfmt])])
AC_CONFIG_FILES([Makefile])
AC_OUTPUT
