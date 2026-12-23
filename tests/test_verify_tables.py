"""The evidence CSV loader must not silently discard columns."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify import load_csv


class EvidenceTableTests(unittest.TestCase):
    def test_duplicate_column_names_are_not_overwritten(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.csv"
            path.write_text("tick,tick,speed\n1,2,3\n")
            with self.assertRaisesRegex(ValueError, "duplicate.*column"):
                load_csv(path)

    def test_unterminated_quote_is_not_an_evidence_value(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.csv"
            path.write_text('tick,speed\n1,"3\n')
            with self.assertRaisesRegex(ValueError, "malformed table"):
                load_csv(path)

    def test_empty_column_name_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.csv"
            path.write_text('tick,,speed\n1,2,3\n')
            with self.assertRaisesRegex(ValueError, "empty column"):
                load_csv(path)

    def test_unique_columns_are_preserved(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.csv"
            path.write_text("tick,speed\n1,3\n")
            self.assertEqual(load_csv(path), [{"tick": "1", "speed": "3"}])


if __name__ == "__main__":
    unittest.main()
