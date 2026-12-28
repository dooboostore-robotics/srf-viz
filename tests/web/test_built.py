"""artifacts/web is built with Node but kept in the repository: what is kept must be what src and assets say. Needs no Node.
test_built.py --library <folder>: the same for the panels of a library, viz/web/front/*.ts → artifacts/viz/web/<library>.js"""
import hashlib
import json
import re
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[2]
WEB = HERE / "src/web/front"
BUILT = HERE / "artifacts" / "web"
LIBRARY = Path(sys.argv.pop(2)).resolve() if sys.argv[1:2] == ["--library"] else None
if LIBRARY:
    sys.argv.pop(1)


def files(folder, leave_out=()):
    return sorted((p.relative_to(folder).as_posix(), p) for p in folder.rglob("*") if p.is_file() and p.name not in (".DS_Store", *leave_out) and "node_modules" not in p.relative_to(folder).parts)


def digest(found):
    total = hashlib.sha256()
    for name, path in found:
        total.update(name.encode() + b"\n" + path.read_bytes())
    return total.hexdigest()


class BuiltTest(unittest.TestCase):
    def test_built_from_these_sources(self):
        note = json.loads((BUILT / "build.json").read_text())
        for part in ("src", "assets"):
            self.assertEqual(note[part], digest(files(WEB / part)), f"src/web/front/{part} changed: run src/web/front/build.sh")
        self.assertEqual(note["build"], digest([(name, WEB / name) for name in ("build.mjs", "esbuild_plugin.mjs")]), "src/web/front/build.mjs or esbuild_plugin.mjs changed: run src/web/front/build.sh")
        self.assertEqual(note["built"], digest(files(BUILT, ["build.json"])), "artifacts/web was not made by src/web/front/build.sh")
        self.assertRegex(note["packages"], r"^[0-9a-f]{40}$", "built from a packages checkout with changes")

    def test_features_of_swc_we_do_not_use(self):
        self.check_features(files(WEB / "src"))

    def check_features(self, sources):
        # @state, @applySlot and {{= }} are on their way out, and templates and {{= }} run text as a program
        for name, path in sources:
            text = path.read_text(encoding="utf-8")
            self.assertIsNone(re.search(r"@(state|persistState)\b|\w*Slot\w*\(|<!--\[|\{\{=|\b[aep]::", text), name)
            for define in re.findall(r"@elementDefine\([^)]*\)", text):
                self.assertIn("window:", define, name)


class LibraryTest(unittest.TestCase):
    check_features = BuiltTest.check_features

    def sources(self):
        return [(name, path) for name, path in files(LIBRARY / "viz" / "web" / "front") if name.endswith(".ts") or name == "build.mjs"]

    def test_built_from_these_sources(self):
        first, js = (LIBRARY / "artifacts" / "viz" / "web" / (LIBRARY.name.replace("-", "_") + ".js")).read_bytes().split(b"\n", 1)
        again = f"run pnpm build in {LIBRARY.name}/viz/web/front"
        self.assertIn(f"src {digest(self.sources())} ", first.decode(), f"viz/web/front changed: {again}")
        self.assertTrue(first.decode().endswith(f"js {hashlib.sha256(js).hexdigest()}"), f"not made by build.mjs: {again}")

    def test_features_of_swc_we_do_not_use(self):
        self.check_features(self.sources())


if __name__ == "__main__":
    unittest.main(defaultTest="LibraryTest" if LIBRARY else "BuiltTest")
