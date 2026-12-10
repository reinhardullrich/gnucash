"""Exercise config-user.py with a disposable GUI book and configuration."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")
        or os.environ.get("GDK_BACKEND") == "broadway"):
    sys.exit(77)

# An independent observer also checks startup when the Python file is absent
# or raises an exception. Wait for the window and the requested book.
observer = """
(use-modules (system foreign))
(define (native name result args)
  (pointer->procedure result (dynamic-func name (dynamic-link)) args))
(define session (native "gnc_get_current_session" '* '()))
(define url (native "qof_session_get_url" '* (list '*)))
(define window (native "gnc_ui_get_main_window" '* (list '*)))
(define shutdown (native "gnc_shutdown" void (list int)))
(define (check data)
  (let ((path (url (session))))
    (if (or (null-pointer? path) (null-pointer? (window %null-pointer))
            (not (string-suffix? "/startup-test.gnucash" (pointer->string path))))
        1
        (begin (display "Opened startup test book\n") (force-output) (shutdown 0) 0))))
(define callback (procedure->pointer int check (list '*)))
((native "g_timeout_add" unsigned-int (list unsigned-int '* '*)) 500 callback %null-pointer)
"""

toolbar_script = """
from pathlib import Path
import gi
gi.require_version('Gtk', '3.0')
from gi.repository import GLib, Gtk

def widgets(widget):
    yield widget
    if isinstance(widget, Gtk.Container):
        for child in widget.get_children():
            yield from widgets(child)

toolbar = next(item for window in Gtk.Window.list_toplevels()
               for item in widgets(window) if isinstance(item, Gtk.Toolbar))
button = Gtk.ToolButton(label='Test Update Prices')
events = Path(__file__).with_name('events')
def record(event):
    with events.open('a') as output:
        print(event, file=output)
button.connect('clicked', lambda *_: record('clicked'))
toolbar.insert(button, -1)
button.show()
record('registered')
GLib.idle_add(button.emit, 'clicked')
"""

executable, fixture = sys.argv[1:]
for case, script in (("toolbar", toolbar_script), ("missing", None),
                     ("error", "if __name__ == '__main__':\n    raise SystemExit('startup failure probe')")):
    with tempfile.TemporaryDirectory() as directory:
        profile = Path(directory)
        env = dict(os.environ, XDG_CONFIG_HOME=str(profile / "config"),
                   XDG_DATA_HOME=str(profile / "data"), XDG_CACHE_HOME=str(profile / "cache"),
                   XDG_STATE_HOME=str(profile / "state"), GSETTINGS_BACKEND="memory",
                   GNC_DATA_HOME=str(profile / "data" / "gnucash"))
        env.pop("GNC_CONFIG_HOME", None)
        config = profile / "config" / "gnucash"
        if case == "toolbar":
            config = profile / "custom config"
            env["GNC_CONFIG_HOME"] = str(config)
        config.mkdir(parents=True)
        (config / "config-user.scm").write_text(observer)
        if script is not None:
            (config / "config-user.py").write_text(script)
        book = profile / "startup-test.gnucash"
        shutil.copyfile(fixture, book)
        trace = profile / "trace"
        run = subprocess.run([executable, "--logto", str(trace), str(book)], cwd=profile,
                             env=env, capture_output=True, text=True, timeout=60)
        log = trace.read_text()
        if run.returncode or "Opened startup test book" not in run.stdout:
            sys.exit(f"{case}: book failed to open\n{run.stderr}\n{log}")
        if case == "toolbar":
            events = config / "events"
            if not events.exists() or events.read_text().splitlines() != ["registered", "clicked"]:
                sys.exit(f"Toolbar registration or click failed\n{run.stderr}\n{log}")
        if case == "error":
            if "config-user.py: SystemExit: startup failure probe" not in log:
                sys.exit(f"Missing startup diagnostic\n{log}")
        elif "Error running " in log or "Cannot access " + str(config / "config-user.py") in log:
            sys.exit(f"Unexpected startup diagnostic\n{log}")
