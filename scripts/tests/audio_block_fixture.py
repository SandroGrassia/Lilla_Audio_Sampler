"""Use the firmware's audio block size when compiling host audio fixtures."""
from configparser import ConfigParser
from pathlib import Path
import re

config = ConfigParser()
config.read(Path(__file__).resolve().parents[2] / "platformio.ini", encoding="utf-8")
flags = config["env:teensy41"]["build_flags"]
size, = re.findall(r"(?m)^\s*-D\s*AUDIO_BLOCK_SAMPLES=(\d+)\s*$", flags)
AUDIO_BLOCK_FLAG = f"-DAUDIO_BLOCK_SAMPLES={size}"
