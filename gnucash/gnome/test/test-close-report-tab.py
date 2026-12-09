"""Run the report-tab regression in the application with an isolated book and profile."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")
        or os.environ.get("GDK_BACKEND") == "broadway"):
    sys.exit(77)

with tempfile.TemporaryDirectory() as directory:
    profile = Path(directory)
    config = profile / "config" / "gnucash"
    config.mkdir(parents=True)
    shutil.copyfile(Path(__file__).with_suffix(".scm"), config / "config-user.scm")
    book = profile / "test.gnucash"
    shutil.copyfile(sys.argv[2], book)
    env = dict(os.environ, XDG_CONFIG_HOME=str(profile / "config"),
               XDG_CACHE_HOME=str(profile / "cache"), XDG_DATA_HOME=str(profile / "data"),
               XDG_STATE_HOME=str(profile / "state"), GSETTINGS_BACKEND="memory",
               GNC_DATA_HOME=str(profile / "data" / "gnucash"), GNC_CONFIG_HOME=str(config))
    run = subprocess.run([sys.argv[1], str(book)], env=env, stdout=subprocess.PIPE,
                         text=True, timeout=60, check=True)
    if "Closed queued and rendering report tabs" not in run.stdout:
        sys.exit("The application exited before verifying report-tab closing.")
