# SPDX-License-Identifier: GPL-2.0-only
from configparser import ConfigParser
from pathlib import Path
import ast
import hashlib
import unittest

I = Path(__file__).resolve().parents[1] / "installer"
B = I / "runtime/board"
SETUP = (I / "setup").read_text()


def load(path):
    parser = ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read_string(path.read_text())
    return parser


class RuntimeDefaults(unittest.TestCase):
    def test_firefox(self):
        favorites = load(B / "firefox.gschema.override")
        for session in ("org.gnome.shell", "org.gnome.shell:ubuntu"):
            apps = ast.literal_eval(favorites[session]["favorite-apps"])
            self.assertEqual([i for i in apps if "firefox" in i], ["klvv-firefox.desktop"])
            self.assertTrue((I / "runtime/browser" / apps[0]).is_file())
        self.assertLess(SETUP.index('if [[ ! -d gpu ]]'), SETUP.index("cat board/firefox.gschema.override"))
        self.assertIn("glib-compile-schemas", SETUP)

    def test_wowtype(self):
        config = load(I / "config")
        self.assertIn("Control+space", config["Hotkey/TriggerKeys"].values())
        behavior = config["Behavior"]
        self.assertTrue(behavior.getboolean("ActiveByDefault"))
        self.assertEqual(behavior["ShareInputState"], "All")
        self.assertFalse(behavior.getboolean("AllowInputMethodForPassword"))
        self.assertFalse(behavior.getboolean("ShowPreeditForPassword"))
        self.assertEqual(load(I / "profile")["Groups/0"]["DefaultIM"], "wowtype")

    def test_idle_and_lock(self):
        limits = load(I / "desktop/80-l420-sleep.conf")["Sleep"]
        for mode in ("Suspend", "Hibernation", "HybridSleep", "SuspendThenHibernate"):
            self.assertFalse(limits.getboolean("Allow"+mode))
        dec = load(I / "desktop/l420.gschema.override")
        self.assertEqual(dec["org.gnome.desktop.session"]["idle-delay"], "uint32 300")
        self.assertTrue(dec["org.gnome.desktop.screensaver"].getboolean("lock-enabled"))
        for power in ("ac", "battery"):
            self.assertEqual(dec["org.gnome.settings-daemon.plugins.power"]["sleep-inactive-"+power+"-type"], "'nothing'")

    def test_detach_order_and_integrity(self):
        radio = I / "runtime/radio"
        drop = load(B / "80-l420-wifi-stop.conf")
        self.assertIn("wpa_supplicant.service", drop["Unit"]["After"])
        script = drop["Service"]["ExecStopPost"].split()[-1]
        self.assertEqual(script, "/usr/lib/l420/wifi-quiesce")
        self.assertIn("board/wifi-quiesce "+script, SETUP)
        check = (B / "wifi-quiesce").read_text()
        digest = hashlib.sha256((radio / "radio-stop").read_bytes()).hexdigest()
        self.assertIn(digest+"  radio-stop", check)
        self.assertNotIn("/run/l420-help", check)
        self.assertLess(check.index("flock "), check.index("bash radio-stop"))
        self.assertNotIn("rmmod -f", (radio / "radio-stop").read_text())

    def test_audio_start_limit_preserved(self):
        service = (I / "runtime/sound/l420-sound21.service").read_text()
        self.assertIn("StartLimitBurst=2", service)
        self.assertIn("StartLimitIntervalSec=300", service)
        self.assertIn("l420-sound21.path.d/80-l420-pulse-path.conf", SETUP)
        self.assertEqual(load(B / "80-l420-pulse-path.conf").sections(), ["Path"])
