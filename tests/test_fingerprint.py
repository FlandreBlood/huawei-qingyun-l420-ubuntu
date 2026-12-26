# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the shipped bridge callbacks with no system bus or hardware."""
import runpy
import sys
import unittest
from pathlib import Path
from unittest.mock import MagicMock, patch

SCRIPT = Path(__file__).resolve().parents[1]/'installer/runtime/fp/l420-fprint.py'


def snapshot(result, stamp, active=0):
    return (0, 1, 1, active, result, 0, 0, 0, stamp, 0, stamp, 0)


class Verify(unittest.TestCase):
    def setUp(self):
        dbus = MagicMock()
        class DBusError(RuntimeError):
            def __init__(self, *args, **kwargs):
                super().__init__(*args)
        dbus.DBusException = DBusError
        class Object:
            def __init__(self, *args):
                pass
        dbus.service.Object = Object
        dbus.service.method.side_effect = lambda *a, **k: lambda f: f
        dbus.service.signal.side_effect = lambda *a, **k: lambda f: f
        gi = MagicMock()
        with patch.dict(sys.modules, {
            'dbus': dbus, 'dbus.service': dbus.service,
            'dbus.mainloop': dbus.mainloop, 'dbus.mainloop.glib': dbus.mainloop.glib,
            'gi': gi, 'gi.repository': gi.repository,
        }):
            module = runpy.run_path(str(SCRIPT))
        self.sensor = module['sensor']
        self.sensor.VerifyStatus = MagicMock()
        self.sensor.owner = 'lockscreen'
        self.driver = MagicMock()
        self.clock = gi.repository.GLib
        self.clock.timeout_add.return_value = 59
        self.sensor.begin.__globals__['backend'] = lambda: self.driver
        self.driver.UpdateStatus.return_value = snapshot(800, 1)
        self.sensor.VerifyStart('any', sender='lockscreen')

    def answer(self, rc, code, stamp, message='', active=0, notice=None):
        self.driver.UpdateStatus.return_value = snapshot(code, stamp, active)
        self.driver.GetNotifyMesg.return_value = (message, stamp if notice is None else notice, 0)
        self.driver.Verify.call_args.kwargs['reply_handler'](rc)

    def retry(self):
        self.clock.timeout_add.call_args.args[1]()

    def test_short_then_success(self):
        self.answer(-2, 399, 2, 'The finger pressing time is too short')
        self.sensor.VerifyStatus.assert_called_once_with('verify-too-fast', False)
        self.retry()
        self.answer(0, 300, 3)
        self.sensor.VerifyStatus.assert_called_with('verify-match', True)

    def test_reject_stale_success(self):
        self.answer(0, 300, 1)
        self.sensor.VerifyStatus.assert_called_once_with('verify-unknown-error', True)

    def test_reject_old_notification(self):
        self.answer(-2, 399, 2, 'Please press your finger again', notice=1)
        self.sensor.VerifyStatus.assert_called_once_with('verify-unknown-error', True)

    def test_no_match_remains_terminal(self):
        self.answer(-2, 100, 2, 'Fingerprint identify failed')
        self.sensor.VerifyStatus.assert_called_once_with('verify-no-match', True)
        self.clock.timeout_add.assert_not_called()

    def test_no_capture_retry_on_cancel_or_timeout(self):
        for result in (302, 303):
            with self.subTest(result=result):
                if self.sensor.token is None:
                    self.sensor.VerifyStart('any', sender='lockscreen')
                self.answer(-2, result, result, 'Please press your finger again')
                self.sensor.VerifyStatus.assert_called_with('verify-unknown-error', True)
                self.clock.timeout_add.assert_not_called()

    def test_backend_busy_is_not_a_match(self):
        self.answer(0, 300, 2, active=301)
        self.sensor.VerifyStatus.assert_called_once_with('verify-unknown-error', True)

    def test_new_attempt_rejects_previous_reply(self):
        callback = self.driver.Verify.call_args.kwargs['reply_handler']
        self.answer(-2, 100, 2, 'Please press your finger again')
        self.retry()
        self.driver.UpdateStatus.return_value = snapshot(300, 3)
        callback(0)
        self.sensor.VerifyStatus.assert_called_once_with('verify-remove-and-retry', False)
        self.answer(-1, 301, 4)
        self.sensor.VerifyStatus.assert_called_with('verify-no-match', True)

    def test_cancel_and_late_callback(self):
        self.sensor.VerifyStop(sender='lockscreen')
        self.answer(0, 300, 3)
        self.sensor.VerifyStatus.assert_not_called()
        self.driver.StopOps.assert_called_once()

    def test_lost_owner_during_delay(self):
        self.answer(-2, 399, 2, 'Please press your finger again')
        self.sensor.lost('lockscreen', 'lockscreen', '')
        self.retry()
        self.clock.source_remove.assert_called_once_with(59)
        self.driver.Verify.assert_called_once()
        self.driver.StopOps.assert_not_called()

    def test_max_two_additional_captures(self):
        for stamp in (2, 3, 4):
            self.answer(-2, 399, stamp, 'The fingerprint image is too bad, Please press your finger again')
            if stamp < 4:
                self.retry()
        self.assertEqual(self.clock.timeout_add.call_count, 2)
        self.sensor.VerifyStatus.assert_called_with('verify-unknown-error', True)

    def test_deadline(self):
        self.sensor.deadline = 0
        self.answer(-2, 399, 2, 'Please press your finger again')
        self.clock.timeout_add.assert_not_called()

    def test_foreign_sender(self):
        with self.assertRaises(RuntimeError):
            self.sensor.Release(sender='other')
        self.assertEqual(self.sensor.owner, 'lockscreen')

    def test_transport_error(self):
        self.driver.Verify.call_args.kwargs['error_handler'](RuntimeError())
        self.sensor.VerifyStatus.assert_called_once_with('verify-unknown-error', True)
        self.driver.StopOps.assert_called_once()
