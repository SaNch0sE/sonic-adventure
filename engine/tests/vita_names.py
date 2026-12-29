"""Check the Vita symbol file without needing a disc or the Vita SDK."""
import io
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import vita  # noqa: E402


class VitaNamesTest(unittest.TestCase):
    def test_windows_stdout_keeps_names_exact(self):
        raw = io.BytesIO()
        # Simulate Windows redirection even when the test runs on Linux.
        out = io.TextIOWrapper(raw, encoding='utf-8', newline='\r\n')
        rows = ['T 100 20 main', 'D 200 40 _nj_light_control_']
        with patch.object(vita, 'names', return_value=rows), \
                patch.object(sys, 'argv', ['vita.py', 'names', 'sa1.elf']), \
                patch.object(sys, 'stdout', out):
            vita.main()
            out.flush()
        self.assertEqual(raw.getvalue(), b'T 100 20 main\nD 200 40 _nj_light_control_\n')


if __name__ == '__main__':
    unittest.main()
