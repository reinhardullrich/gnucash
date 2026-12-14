Github Actions Continuous Integration Testing Workflows.

### Fedora 44 ARM64 release

On the fork, select **Actions → Fedora 44 ARM64 release → Run workflow** on
`main`. Enter a new tag such as `5.17-fork.3`. The workflow also runs when
you push a matching tag on a commit from main. Each release number must
increase for DNF to offer the upgrade.

GitHub builds the RPM in a Fedora 44 container and runs the full suite.
It installs the package there and tests the GUI and Python bindings on
disposable books. Only after these checks pass does a separate job publish
the unsigned RPM and its SHA-256 checksum. Download both files from the
release and follow its instructions with GnuCash closed.

ci-tests.yml runs Ubuntu 18.04 and Ubuntu 20.04 using Github-provided virtual environments. The virtual environments are about twice as fast as Docker ones and getting Docker to run Ubuntu images was problematic. Note that updating Ubuntu 18.04 updates ICU4C from v60 to v65 and that causes conflicts with Boost, so don't.

ci-docker.yml runs tests in a Docker container running Arch Linux.

mac-tests.yml runs tests on macOS using a Github-provided virtual machine. Note that this test relies on a prebuilt tarball containing all of the dependencies. Instructions for building that tarball along with some support scripts may be found in utils/ci/macos-ci-deps.
