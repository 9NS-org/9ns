import os
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import patch


class Routing(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        ns = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'packaging/linux/9ns-dns'))
        self.apply = ns['apply_override']
        self.stop = ns['restore']
        self.active = root / 'resolv.conf'
        self.saved = root / '9ns/resolv.original'
        self.saved.parent.mkdir(mode=0o700)
        self.owned = self.saved.parent / 'dns-override.conf'
        self.apply.__globals__.update(RESOLV=self.active, OWNED=self.owned, SAVED=self.saved)
        self.original = b'search office.test\nnameserver 192.0.2.53\n'
        self.active.write_bytes(self.original)

    def test_regular(self):
        inode = self.active.stat().st_ino
        self.apply()
        self.apply()
        self.assertIn('nameserver 127.0.0.1\n', self.active.read_text())
        self.assertNotIn('192.0.2.53', self.active.read_text())
        self.stop()
        self.stop()
        self.assertEqual(self.active.read_bytes(), self.original)
        self.assertEqual(self.active.stat().st_ino, inode)
        self.assertFalse(self.saved.exists() or self.owned.exists())

    @unittest.skipUnless(os.name == 'posix', 'POSIX permission bits')
    def test_mode_bits(self):
        self.apply()
        self.assertEqual(self.active.stat().st_mode & 0o777, 0o644)
        self.stop()

    def test_relative_link(self):
        target = self.active.with_name('manager.conf')
        self.active.rename(target)
        self.active.symlink_to(target.name)
        self.apply()
        self.assertIn('nameserver 127.0.0.1', self.active.read_text())
        self.assertEqual(target.read_bytes(), self.original)
        self.stop()
        self.assertEqual(os.readlink(self.active), target.name)

    def test_foreign_change(self):
        self.apply()
        self.active.unlink()
        self.active.write_text('external\n')
        with self.assertRaises(RuntimeError):
            self.stop()
        self.assertEqual(self.active.read_text(), 'external\n')
        self.assertEqual(self.saved.read_bytes(), self.original)

    def test_failed_switch(self):
        with patch('os.replace', side_effect=OSError('busy')):
            with self.assertRaises(OSError):
                self.apply()
        self.assertEqual(self.active.read_bytes(), self.original)
        self.assertFalse(self.saved.exists() or self.owned.exists())

    def test_profile_gate(self):
        ns = self.apply.__globals__
        self.assertIn('CONFIG', ns)
        ns['CONFIG'] = self.saved.parent / 'config.json'
        ns['NSS'] = self.saved.parent / 'nsswitch.conf'
        ns['NSS'].write_text('hosts: files dns\n')
        ns['CONFIG'].write_text('{"system_dns":false}')
        ns['start']()
        self.assertEqual(self.active.read_bytes(), self.original)
        ns['CONFIG'].write_text('{"system_dns":true,"listen_port":1053}')
        with self.assertRaises(RuntimeError):
            ns['start']()
        ns['CONFIG'].write_text('{"system_dns":true,"listen_port":53}')
        ns['NSS'].write_text('hosts: files resolve [!UNAVAIL=return] dns\n')
        with self.assertRaises(RuntimeError):
            ns['start']()
        self.assertEqual(self.active.read_bytes(), self.original)
        ns['NSS'].write_text('hosts: files dns\n')
        ns['start']()
        self.assertIn('nameserver 127.0.0.1', self.active.read_text())
        self.stop()

    def test_modified_override(self):
        self.apply()
        self.active.write_text('admin edit\n')
        with self.assertRaises(RuntimeError):
            self.stop()
        self.assertEqual(self.active.read_text(), 'admin edit\n')
        self.assertEqual(self.saved.read_bytes(), self.original)


if __name__ == '__main__':
    unittest.main()
