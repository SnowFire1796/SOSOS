import importlib.util
import pathlib
import struct
import unittest
SPEC=importlib.util.spec_from_file_location("mkfat32",pathlib.Path(__file__).parents[1]/"tools"/"mkfat32.py")
MODULE=importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
class Fat32ImageTests(unittest.TestCase):
 def test_builds_fat32_root_file_and_both_fats(self):
  image=MODULE.build_image({"INIT.SOS":b"native-init"})
  self.assertEqual(len(image),MODULE.TOTAL_SECTORS*MODULE.SECTOR)
  self.assertEqual(image[510:512],b"\x55\xAA")
  total=struct.unpack_from("<I",image,32)[0]
  fat_size=struct.unpack_from("<I",image,36)[0]
  first_data=MODULE.RESERVED+MODULE.FATS*fat_size
  self.assertEqual(total,MODULE.TOTAL_SECTORS)
  root=image[first_data*MODULE.SECTOR:(first_data+1)*MODULE.SECTOR]
  self.assertEqual(root[:11],b"INIT    SOS")
  cluster=struct.unpack_from("<H",root,26)[0]
  self.assertEqual(cluster,3)
  self.assertEqual(struct.unpack_from("<I",root,28)[0],11)
  fat0=MODULE.RESERVED*MODULE.SECTOR
  fat1=(MODULE.RESERVED+fat_size)*MODULE.SECTOR
  self.assertEqual(struct.unpack_from("<I",image,fat0+cluster*4)[0],MODULE.EOC)
  self.assertEqual(struct.unpack_from("<I",image,fat1+cluster*4)[0],MODULE.EOC)
  data_lba=first_data+cluster-2
  self.assertEqual(image[data_lba*MODULE.SECTOR:data_lba*MODULE.SECTOR+11],b"native-init")
 def test_rejects_non_83_names(self):
  with self.assertRaises(ValueError): MODULE.build_image({"too-long-name.sos":b"x"})
 def test_rejects_case_folded_duplicate_names(self):
  with self.assertRaises(ValueError): MODULE.build_image({"INIT.SOS":b"a","init.sos":b"b"})
 def test_rejects_non_ascii_names(self):
  with self.assertRaises(ValueError): MODULE.build_image({"ß.SOS":b"x"})
 def test_rejects_unbounded_image_geometry(self):
  with self.assertRaises(ValueError): MODULE.build_image({},MODULE.TOTAL_SECTORS+1)
if __name__=="__main__": unittest.main()
