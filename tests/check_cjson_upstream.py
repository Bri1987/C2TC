#!/usr/bin/env python3
"""Compatibility entry point; the official driver lives in tests/cjson/."""
from pathlib import Path
import runpy

if __name__ == '__main__':
    runpy.run_path(str(Path(__file__).with_name('cjson') / 'run_official.py'),
                   run_name='__main__')
