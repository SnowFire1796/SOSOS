import pathlib
import subprocess
import tempfile
import unittest


class AccountProvisionerTests(unittest.TestCase):
    def test_initial_provisioning_never_overwrites_existing_database(self):
        binary = pathlib.Path("build/account-provisioner").resolve()
        self.assertTrue(binary.is_file())
        with tempfile.TemporaryDirectory() as directory:
            database = pathlib.Path(directory) / "ACCOUNTS.DB"
            original = b"existing-account-database"
            database.write_bytes(original)

            result = subprocess.run(
                [str(binary), "alice", "admin", str(database)],
                capture_output=True,
                text=True,
                timeout=5,
                check=False,
            )

            self.assertEqual(result.returncode, 6, result.stderr)
            self.assertIn("refusing to overwrite", result.stderr.lower())
            self.assertEqual(database.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
