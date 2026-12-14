# Adapted from Fedora's gnucash-5.17-1.fc44 package for the fork.
%global _lto_cflags %nil
%global debug_package %nil

Name: gnucash
Summary: Finance management application
Version: 5.17
Release: %{fork_release}%{?dist}.fork.%{fork_release}.%{revision}
License: GPL-2.0-or-later
URL: https://github.com/reinhardullrich/gnucash
Source: gnucash-%{version}.tar
ExclusiveArch: aarch64

BuildRequires: gcc gcc-c++ cmake ninja-build gettext swig
BuildRequires: perl-generators perl-podlators libxml2 libxslt-devel zlib-devel
BuildRequires: gtk3-devel glib2-devel libofx-devel aqbanking-devel gwenhywfar-gui-gtk3-devel
BuildRequires: guile30-devel desktop-file-utils libappstream-glib libsecret-devel
BuildRequires: libdbi-devel libdbi-dbd-mysql libdbi-dbd-pgsql libdbi-dbd-sqlite
BuildRequires: boost-devel gtest-devel gmock-devel webkit2gtk4.1-devel
BuildRequires: python3-devel python3-setuptools python3-gobject
Requires: gnucash-docs >= %{version}
Requires: dconf gnome-icon-theme
Requires: perl(Finance::Quote) perl(JSON::Parse) perl(Getopt::Std)
Recommends: libdbi-dbd-sqlite
Suggests: libdbi-dbd-mysql libdbi-dbd-pgsql

%description
GnuCash is a personal finance manager with double-entry bookkeeping,
investment tracking and small business accounting.

%prep
%autosetup
# Only the private library directory belongs in the runtime search path.
sed -i 's|\${CMAKE_INSTALL_FULL_LIBDIR}:\${CMAKE_INSTALL_FULL_LIBDIR}/gnucash|\${CMAKE_INSTALL_FULL_LIBDIR}/gnucash|' CMakeLists.txt
sed -i 's/-Wno-implicit //g' bindings/python/CMakeLists.txt

%build
%global optflags %{optflags} -Wno-parentheses -Wno-error
%cmake -DWITH_PYTHON=ON -DCOMPILE_GSCHEMAS=OFF
%cmake_build
%cmake_build --target testbuild

%install
%cmake_install
%find_lang %{name}
mv %{buildroot}%{_libdir}/lib* %{buildroot}%{_libdir}/gnucash/
rm -rf %{buildroot}%{_infodir} %{buildroot}%{_includedir} \
       %{buildroot}%{_datadir}/aclocal %{buildroot}%{_libdir}/gnucash/lib*.a \
       %{buildroot}%{_bindir}/gnc-test-env %{buildroot}%{_bindir}/gnc-fq-update \
       %{buildroot}%{_datadir}/guile/site/3.0/gnucash/tests
find %{buildroot}%{_libdir} -name '*.la' -delete

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/gnucash.desktop
appstream-util validate-relax --nonet %{buildroot}%{_datadir}/metainfo/gnucash.appdata.xml
glib-compile-schemas --strict %{_vpath_builddir}/share/glib-2.0/schemas
ctest --test-dir %{_vpath_builddir} -j2 --timeout 200 --no-tests=error \
      --output-on-failure --output-junit "$HOME/results.xml"
python3 - <<'PY'
import os
import xml.etree.ElementTree as ET
tests = ET.parse(os.path.expanduser('~/results.xml')).findall('.//testcase')
if len(tests) < 144 or any(t.find('skipped') is not None for t in tests):
    raise SystemExit('Expected all 144 or more tests to run without skips')
PY

%files -f %{name}.lang
%docdir %{_datadir}/doc/gnucash
%doc %{_datadir}/doc/gnucash/*
%license LICENSE
%dir %{_sysconfdir}/gnucash
%config(noreplace) %{_sysconfdir}/gnucash/*
%{_bindir}/*
%{_libdir}/gnucash/
%{_libdir}/guile/3.0/site-ccache/gnucash/
%{python3_sitearch}/gnucash/
%{_datadir}/glib-2.0/schemas/org.gnucash.GnuCash.*.xml
%{_datadir}/gnucash
%{_datadir}/guile/site/3.0/gnucash
%{_datadir}/metainfo/*
%{_datadir}/applications/*
%{_datadir}/icons/hicolor/*/apps/*
%{_mandir}/man*/*
