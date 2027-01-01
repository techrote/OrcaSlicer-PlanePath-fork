"""Source custody checks without requiring a compiled OrcaSlicer."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

# unittest discover -s scripts/tests -t scripts imports with scripts on sys.path.
from profile_validator_artifact import BINARY, RECEIPT, stamp, verify

SOURCE = "1" * 40


class SourceValidatorReceiptTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.binary = self.root / BINARY
        self.binary.write_bytes(b"sample validator bytes")
        self.receipt = self.root / RECEIPT

    def test_exact_roundtrip(self):
        self.assertEqual(stamp(self.root, SOURCE), verify(self.root, SOURCE))

    def test_wrong_source(self):
        stamp(self.root, SOURCE)
        with self.assertRaisesRegex(ValueError, "source commit does not match"):
            verify(self.root, "2" * 40)

    def test_mutated_bytes_same_length(self):
        stamp(self.root, SOURCE)
        self.binary.write_bytes(b"Sample validator bytes")
        with self.assertRaisesRegex(ValueError, "bytes do not match"):
            verify(self.root, SOURCE)

    def test_truncated_binary(self):
        stamp(self.root, SOURCE)
        self.binary.write_bytes(b"truncated")
        with self.assertRaisesRegex(ValueError, "bytes do not match"):
            verify(self.root, SOURCE)

    def test_wrong_binary_identity(self):
        data = stamp(self.root, SOURCE)
        data["binary"] = "../other-file"
        self.receipt.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, "binary identity"):
            verify(self.root, SOURCE)

    def test_extra_fields_not_ignored(self):
        data = stamp(self.root, SOURCE)
        data["untracked"] = True
        self.receipt.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, "invalid receipt fields"):
            verify(self.root, SOURCE)

    def test_missing_receipt_or_binary(self):
        with self.assertRaisesRegex(ValueError, "missing"):
            verify(self.root, SOURCE)
        stamp(self.root, SOURCE)
        self.binary.unlink()
        with self.assertRaisesRegex(ValueError, "missing"):
            verify(self.root, SOURCE)

    def test_empty_binary_refused(self):
        self.binary.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "empty"):
            stamp(self.root, SOURCE)

    def test_reject_abbreviated_commit(self):
        with self.assertRaisesRegex(ValueError, "40-hex"):
            stamp(self.root, "1234")

    def test_cli_fails_closed(self):
        script = Path(__file__).resolve().parents[1] / "profile_validator_artifact.py"
        result = subprocess.run([sys.executable, str(script), "verify", str(self.root), SOURCE], capture_output=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"receipt failed", result.stderr)


if __name__ == "__main__":
    unittest.main()
