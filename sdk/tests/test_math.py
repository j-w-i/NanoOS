"""Host test of the SDK libm (src/nano_math.inc) against the system libm."""
from pathlib import Path
import subprocess, tempfile
here = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as t:
    exe = Path(t) / 'test_math'
    subprocess.run(['cc', '-O2', '-Wall', '-Wno-unused-function', '-fno-builtin', str(here / 'test_math.c'), '-lm', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
