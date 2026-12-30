# SPDX-License-Identifier: MIT
"""Disposable test folders that inherit the test runner's Windows permissions."""
import os
from pathlib import Path
import shutil
import tempfile
import uuid


class TemporaryDirectory:
    # Some restricted Windows accounts cannot re-open a 0700 directory.
    # Inherit the ACL of the test workspace. Only synthetic inputs go here.
    def __init__(self, prefix="ps2-test-", dir=None, ignore_cleanup_errors=False):
        root = Path(dir or os.environ.get("PS2L_TEST_TMP") or tempfile.gettempdir()).resolve()
        self.path = root / (prefix + uuid.uuid4().hex)
        self.path.mkdir()
        self.name = str(self.path)
        self.ignore_errors = ignore_cleanup_errors

    def cleanup(self):
        if self.path.exists():
            shutil.rmtree(self.path, ignore_errors=self.ignore_errors)

    def __enter__(self):
        return self.name

    def __exit__(self, *_):
        self.cleanup()
