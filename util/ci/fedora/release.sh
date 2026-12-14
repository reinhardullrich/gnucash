#!/bin/bash
# Run inside the disposable Fedora container on the GitHub-hosted ARM runner.
set -euo pipefail
[[ $(uname -m) == aarch64 ]]
grep -qx 'VERSION_ID=44' /etc/os-release
[[ $1 =~ ^5\.17-fork\.[1-9][0-9]*$ && $2 =~ ^[0-9a-f]{40}$ ]]
revision=${2:0:10}
number=${1##*.}
spec=/src/util/ci/fedora/gnucash.spec
macros=(--define "fork_release $number" --define "revision $revision")
file="gnucash-5.17-$number.fc44.fork.$number.$revision.aarch64.rpm"

if [[ $EUID == 0 ]]; then
    dnf -y install rpm-build redhat-rpm-config git-core util-linux tar gzip \
        diffutils findutils file which make patch libxslt glibc-langpack-en \
        glibc-langpack-fr tzdata dejavu-sans-fonts
    rpmspec "${macros[@]}" -q --buildrequires "$spec" > /tmp/build-deps
    mapfile -t packages < /tmp/build-deps
    dnf -y install "${packages[@]}"
    install -d -o nobody -m 700 /build
    builder=(runuser -u nobody -- env HOME=/build bash "$0" "$1" "$2")
    "${builder[@]}" build
    dnf -y install "/build/RPMS/aarch64/$file"
    "${builder[@]}" test
    install -m 644 "/build/RPMS/aarch64/$file" /out/
    cd /out
    sha256sum "$file" > "$file.sha256"
    sha256sum --check "$file.sha256"
    exit 0
fi

cd "$HOME"
export LC_ALL=en_US.UTF-8 TZ=Asia/Nicosia GSETTINGS_BACKEND=memory
export GUILE_AUTO_COMPILE=0 PYTHONDONTWRITEBYTECODE=1
export XDG_RUNTIME_DIR="$HOME/run" GDK_BACKEND=broadway BROADWAY_DISPLAY=:63
install -d -m 700 "$XDG_RUNTIME_DIR"
broadwayd --address 127.0.0.1 :63 &
display=$!
trap 'kill "$display" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$display"

if [[ $3 == build ]]; then
    # CMake generates po/POTFILES.in in the source directory.
    cp -R /src source
    test "$(git -C source rev-parse HEAD)" = "$2"
    cmake -S source -B metadata -G Ninja -DWITH_PYTHON=ON
    cmake --build metadata -j3 --target gnc-vcs-info ChangeLog \
        gnucash/gnome/gnucash.appdata.xml.in po/gnucash.pot
    mkdir SOURCES
    archive="$HOME/SOURCES/gnucash-5.17.tar"
    git -C source archive --prefix=gnucash-5.17/ -o "$archive" HEAD
    tar rf "$archive" --transform='s|^|gnucash-5.17/|' -C metadata \
        ChangeLog gnucash/gnome/gnucash.appdata.xml.in \
        libgnucash/core-utils/gnc-vcs-info.h po/gnucash.pot
    rpmbuild -bb --noclean "${macros[@]}" --define "_topdir $HOME" \
        --define "_smp_build_ncpus 3" --define "_buildhost github-actions" "$spec"
    rpmkeys -K "RPMS/aarch64/$file"
elif [[ $3 == test ]]; then
    test "$(rpm -q gnucash).rpm" = "$file"
    gnucash --version
    gnucash-cli --version
    # Run the suite with the RPM's runtime dependencies, schemas and
    # Python modules installed, then exercise the installed binaries.
    if ! ctest --test-dir "$(cat test-build-dir)" -j2 --timeout 200 --no-tests=error \
               --output-on-failure --output-junit "$HOME/results.xml"; then
        tail -n 40 /tmp/gnucash.trace* 2>/dev/null || true
        exit 1
    fi
    python3 - <<'PY'
import xml.etree.ElementTree as ET
tests = ET.parse('results.xml').findall('.//testcase')
if len(tests) < 144 or any(t.find('skipped') is not None for t in tests):
    raise SystemExit('Expected all 144 or more tests to run without skips')
PY
    python3 /src/bindings/python/tests/test_sqlite_save_retry.py -v
    python3 /src/bindings/python/tests/test_price_and_wrapping.py -v
    fixture=/src/doc/examples/reg_doc_example.gnucash
    tests=/src/gnucash/gnome/test
    python3 "$tests/test-python-startup.py" /usr/bin/gnucash "$fixture"
    python3 "$tests/test-close-tab.py" /usr/bin/gnucash "$fixture" \
        "$tests/test-close-report-tab.scm" "Closed queued and rendering report tabs"
fi
