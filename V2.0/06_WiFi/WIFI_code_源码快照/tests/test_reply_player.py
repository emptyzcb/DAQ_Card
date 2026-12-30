"""Run the local reply cache and playback regression with the SDK AES implementation."""
from pathlib import Path
import subprocess
import sys

subprocess.run([sys.executable, str(Path(__file__).with_name('run_capture.py')), '--reply-only'], check=True)
