# SPDX-License-Identifier: GPL-2.0-only
import re
from pathlib import Path
import subprocess
import unittest

I=Path(__file__).resolve().parents[1]/'installer'
R=I/'runtime'


class DailyBoot(unittest.TestCase):
    def test_ac_and_critical_battery(self):
        for rel in ('ether/start','radio/stay','radio/desk/radio-init','gpu/load'):
            text=(R/rel).read_text()
            guard,=[s for s in text.splitlines() if s.startswith('[[ "$ac" = 1 ||')]
            for ac,cap,expected in [('1','2',True),('0','39',True),('0','30',True),('0','29',True),('0','6',True),
                                    ('0','5',False),('0','0',False),('0','-1',False),('0','101',False),
                                    ('0','empty',False),('0','100',True),('2','60',False)]:
                with self.subTest(script=rel,ac=ac,pct=cap):
                    self.assertEqual(subprocess.run(['bash','-c',guard],env={'ac':ac,'cap':cap}).returncode==0,expected)
            self.assertIn('kl_ufs_stage/parameters/faults',text)
        self.assertIn('v < 65000',(R/'gpu/load').read_text())

    def test_firmware_before_nic_publish(self):
        text=(R/'ether/start').read_text()
        self.assertLess(text.index('bash prepare-fw'),text.index('publish=1'))
        prepare=(R/'ether/prepare-fw').read_text()
        self.assertIn('rtl8168h-2.fw',prepare)
        self.assertIn('firmware/updates/$k/rtl_nic',prepare)
        self.assertIn('linux-firmware-realtek.md5sums',prepare)
        self.assertNotIn('rmmod',prepare)

    def test_lid_revert_and_scope(self):
        setup=(I/'setup').read_text()
        self.assertIn('cmp lid/original.ko /usr/lib/modules/',setup)
        service=(R/'lid/l420-lid26.service').read_text()
        for token in ('lab.stage22=1','!lab.vm=1','!l420.basic=1','!/etc/l420-disable-lid'):
            self.assertIn(token,service)
        self.assertIn('trap restore EXIT',(R/'lid/start').read_text())
        prebuilt = {line.split()[1] for line in (I/'prebuilt.lock').read_text().splitlines()}
        self.assertTrue({'kl26_lid.ko', 'l420_bl.ko'} <= prebuilt)
        self.assertIn('take(mod("l420_bl"), rt/"lid/original.ko")', (I/'pack-runtime').read_text())
        self.assertLess(setup.index('enable lid/l420-lid26.service'), setup.index('if [[ ! -d gpu ]]'))

    def test_media(self):
        self.assertRegex((I/'media.lock').read_text(),r' mpv_.+_arm64.deb')
        self.assertIn('vo=wlshm,x11',(I/'desktop/mpv.conf').read_text())
        prefs=(I/'desktop/mimeapps.list').read_text()
        for kind,app in [('application/pdf','org.gnome.Papers'),('image/jpeg','org.gnome.Loupe'),('video/mp4','mpv'),('audio/mpeg','mpv')]:
            self.assertIn(f'{kind}={app}.desktop;',prefs)
        self.assertNotIn('x-scheme-handler',prefs)
