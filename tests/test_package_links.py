"""Check exported Markdown links against the package and repository-only assets."""

import json
from pathlib import Path
import re
import unittest
from urllib.parse import unquote, urlsplit


class PackageLinksTest(unittest.TestCase):
    def test_relative_links(self):
        root = Path(__file__).resolve().parents[1]
        patterns = json.loads((root / "library.json").read_text())["export"]["include"]
        files = {p for pattern in patterns for p in root.glob(pattern) if p.is_file()}
        # A directory is present in the package if it contains an exported file.
        exported = files | {parent for p in files for parent in p.parents if root in parent.parents}
        readmes = {root / "README.md", root / "README_ja.md"}
        self.assertTrue(readmes <= files)
        hardware = root / "hardware"
        for doc in sorted(files):
            if doc.suffix != ".md":
                continue
            # The top-level READMEs also link to repository-only hardware and media.
            repository_files = {
                root / "docs/hero.jpg",
                hardware / "yadokari-bot.3mf",
                hardware / doc.name,
                hardware / "carry" / doc.name,
            }
            for target in re.findall(r"\]\(([^\s)]+)", doc.read_text(encoding="utf-8")):
                url = urlsplit(target)
                if url.scheme or url.netloc or not url.path:
                    continue
                with self.subTest(document=doc.relative_to(root), link=target):
                    path = (doc.parent / unquote(url.path)).resolve()
                    if doc in readmes and path == hardware / "stl":
                        self.assertTrue(
                            any(p.is_file() for p in path.glob("*.stl")),
                            f"No STL files in repository directory: {path}",
                        )
                    elif doc in readmes and (path in repository_files or hardware / "renders" in path.parents):
                        self.assertTrue(path.is_file(), f"Missing repository file: {path}")
                    else:
                        self.assertTrue(path in exported, f"Missing from PlatformIO export: {path}")


if __name__ == "__main__":
    unittest.main()
