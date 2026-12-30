"""Exercise the C3 recorder using the SDK's native AES and a RAM-backed NOR partition."""
from pathlib import Path
import os
import sys
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ["IDF_PATH"]) / "components/mbedtls/mbedtls"
includes = ["-I"+str(root/"tests/host"), "-I"+str(sdk/"include"),
            "-I"+str(sdk/"library"), "-I"+str(root/"main"),
            '-DMBEDTLS_CONFIG_FILE="test_mbedtls.h"']
with tempfile.TemporaryDirectory() as work:
    objects = []
    for name in ("aes", "platform_util", "platform"):
        obj = str(Path(work)/(name+".o"))
        subprocess.run(["gcc",*includes,"-c",str(sdk/"library"/(name+".c")),"-o",obj],check=True)
        objects.append(obj)
    binary = str(Path(work)/"local_reply.exe")
    subprocess.run(["g++","-O2","-std=c++17",*includes,str(root/"main/reply_player.cc"),
                    str(root/"main/scratch_cipher.cc"),str(root/"tests/test_local_reply.cc"),
                    *objects,"-o",binary],check=True)
    subprocess.run([binary],check=True)
    if "--reply-only" in sys.argv:
        sys.exit(0)

    binary = str(Path(work)/"capture.exe")
    subprocess.run(["g++","-std=c++17",*includes,str(root/"main/voice_clip.cc"),str(root/"main/scratch_cipher.cc"),
                    str(root/"tests/test_capture.cc"),*objects,"-o",binary],check=True)
    subprocess.run([binary],check=True)

    for name in ("test_mic_pcm","test_voice_audio","test_voice_input","test_voice_stream"):
        binary = str(Path(work)/(name+".exe"))
        subprocess.run(["g++","-std=c++17","-finput-charset=UTF-8","-fexec-charset=UTF-8",
                        "-I"+str(root/"main"),str(root/"tests"/(name+".cpp")),"-o",binary],check=True)
        subprocess.run([binary],check=True)
