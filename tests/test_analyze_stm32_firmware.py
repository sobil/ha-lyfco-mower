"""Tests for the read-only STM32 firmware analyzer."""

import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest


path = Path(__file__).resolve().parents[1] / "tools" / "analyze_stm32_firmware.py"
spec = importlib.util.spec_from_file_location("analyze_stm32_firmware", path)
analyzer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analyzer)


class STM32FirmwareAnalyzerTests(unittest.TestCase):
    def test_finds_thumb_vector_table(self):
        data = bytearray(0x100)
        struct.pack_into("<I", data, 0, 0x20000F60)
        struct.pack_into("<I", data, 4, 0x08006144 | 1)
        struct.pack_into("<I", data, 8, 0x0800614D)

        candidates = analyzer.find_vector_table(bytes(data))
        ranked = analyzer.rank_vector_candidates(bytes(data), candidates)

        self.assertTrue(ranked)
        self.assertEqual(ranked[0]["offset"], 0)
        self.assertEqual(ranked[0]["sp"], 0x20000F60)
        self.assertEqual(ranked[0]["reset"], 0x08006144)
        self.assertTrue(ranked[0]["thumb"])

    def test_split_is_read_only_and_preserves_image(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "source.bin"
            output = Path(directory) / "image.bin"
            source.write_bytes(b"prefix" + b"\x70\x47" * 4)

            result = analyzer.split_image(source, 6, output)

            self.assertEqual(output.read_bytes(), b"\x70\x47" * 4)
            self.assertEqual(result["size"], 8)


if __name__ == "__main__":
    unittest.main()
