# SPDX-License-Identifier: GPL-3.0-or-later
"""Which instruction set the player's build compiles the game for (tools/player/compiler.py)."""
import os
from pathlib import Path
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "player"))
import compiler  # noqa: E402

AVX2, SSE41 = 40, 37


def pc(*features):
    return lambda feature: feature in features


class ChooseIsa(unittest.TestCase):
    def test_the_best_variant_this_pc_can_run(self):
        self.assertEqual(compiler.choose_isa("auto", pc(AVX2, SSE41)), ("avx2", 2, ["-mavx2"]))
        self.assertEqual(compiler.choose_isa("auto", pc(SSE41)), ("sse41", 1, ["-msse4.1"]))
        self.assertEqual(compiler.choose_isa("auto", pc()), ("sse2", 0, []))
        self.assertEqual(compiler.choose_isa("", pc(AVX2, SSE41))[0], "avx2")

    def test_a_named_variant(self):
        self.assertEqual(compiler.choose_isa("sse2", pc(AVX2, SSE41)), ("sse2", 0, []))
        self.assertEqual(compiler.choose_isa(" SSE41 ", pc(AVX2, SSE41))[1], 1)
        self.assertEqual(compiler.choose_isa("avx2", pc(AVX2, SSE41))[1], 2)

    def test_a_variant_this_pc_cannot_run_is_refused(self):
        with self.assertRaises(RuntimeError):
            compiler.choose_isa("avx2", pc(SSE41))
        with self.assertRaises(RuntimeError):
            compiler.choose_isa("sse41", pc())

    def test_an_unknown_name_is_refused(self):
        with self.assertRaises(RuntimeError):
            compiler.choose_isa("avx512", pc(AVX2, SSE41))

    def test_the_environment_names_the_variant(self):
        with mock.patch.dict(os.environ, {"PS2G_BUILD_ISA": "sse2"}):
            self.assertEqual(compiler.choose_isa(has=pc(AVX2, SSE41))[0], "sse2")
        with mock.patch.dict(os.environ, {}, clear=False):
            os.environ.pop("PS2G_BUILD_ISA", None)
            self.assertEqual(compiler.choose_isa(has=pc(AVX2, SSE41))[0], "avx2")

    def test_the_numbers_are_the_boundary_s(self):
        # engine/gamedll/ps2g_abi.h: 0 SSE2, 1 SSE4.1, 2 AVX2; the loader refuses anything else.
        text = (Path(__file__).resolve().parents[2] / "engine/gamedll/ps2g_abi.h").read_text(encoding="utf-8")
        self.assertIn("0 SSE2, 1 SSE4.1, 2 AVX2", text)
        self.assertEqual({name: number for name, number, _, _ in compiler.VARIANTS}, {"sse2": 0, "sse41": 1, "avx2": 2})

    def test_the_variant_does_not_reach_the_build_id(self):
        # Players with different processors must get the same id: the id is made before the variant is chosen.
        source = (Path(__file__).resolve().parents[2] / "tools/player/build_game.py").read_text(encoding="utf-8")
        identity = source[source.index("def identity(self):"):source.index("def finish_step")]
        self.assertNotIn("isa", identity.lower())
        self.assertNotIn("compiler.py", identity)


if __name__ == "__main__":
    unittest.main()
