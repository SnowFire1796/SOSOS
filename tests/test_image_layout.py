import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]

class ImageLayoutTests(unittest.TestCase):
    def test_image_builder_pads_stage2_and_sector_aligns(self):
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d)
            (p/'s1').write_bytes(b'X'*510+b'\x55\xaa')
            (p/'s2').write_bytes(b'Y'*777)
            (p/'kernel').write_bytes(b'Z'*1300)
            subprocess.run(['python3', str(ROOT/'tools/mkimage.py'), str(p/'s1'), str(p/'s2'), str(p/'kernel'), str(p/'out.img')], check=True, capture_output=True)
            image=(p/'out.img').read_bytes()
            self.assertEqual(image[:512], (p/'s1').read_bytes())
            self.assertEqual(image[512:512+777], b'Y'*777)
            self.assertEqual(image[512+777:33*512], b'\0'*(33*512-512-777))
            self.assertEqual(image[33*512:33*512+1300], b'Z'*1300)
            self.assertEqual(len(image)%512, 0)
    def test_image_builder_rejects_bad_signature(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)
            (p/'s1').write_bytes(b'X'*512); (p/'s2').write_bytes(b'Y'); (p/'kernel').write_bytes(b'Z')
            r=subprocess.run(['python3',str(ROOT/'tools/mkimage.py'),str(p/'s1'),str(p/'s2'),str(p/'kernel'),str(p/'out')],capture_output=True,text=True)
            self.assertNotEqual(r.returncode,0)

if __name__ == '__main__': unittest.main()
