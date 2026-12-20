#!/usr/bin/env python3
"""Compatibility wrapper - the implementation lives in tools/check_docs_structure.py."""
import os
import runpy
import sys

if __name__ == "__main__":
    target = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                          "tools", "check_docs_structure.py")
    sys.argv[0] = target
    runpy.run_path(target, run_name="__main__")
