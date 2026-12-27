"""Compare the real embedded shader with P04U, including the Windows chunk limit."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys

BASE = "145dc686278ae14b275eb47907b7a967a4e9b3cb"
RAY = "src/opengl/gl_d3d12raylight.cpp"


def shader(src):
    chunks = re.findall(r'R"DXRHLSL\((.*?)\)DXRHLSL"', src, re.S)
    if len(chunks) != 18 or max(len(c.replace("\n", "\r\n").encode()) for c in chunks) > 8000:
        raise ValueError("Embedded shader layout or MSVC limit")
    return "".join(chunks)


old = shader(subprocess.check_output(["git", "show", BASE + ":" + RAY], text=True))
new = shader(Path(RAY).read_text(encoding="utf-8"))
clean, count = re.subn(r'(?ms)^ +// ULA05_BEGIN\n.*?^ +// ULA05_END\n', '', new)
if count != 4 or clean != old:
    raise ValueError("Unexpected changes to protected P04U HLSL")
for token in ("light.color=light.axisU", "light.color=submittedRGB", "nativeRGB+=contribution",
              "73728u+dstPair/4u", "p04Pass!=4u", "lightingAccum+=contribution;"):
    if new.count(token) != 1:
        raise ValueError(token)
print("ULA05 HLSL scope PASS, SHA256 (LF)", hashlib.sha256(new.encode()).hexdigest())
if len(sys.argv) == 2:
    Path(sys.argv[1]).write_text(new, encoding="utf-8")
