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


# CGame queues RC_RAYTRACE before HUD models issue their own R_ClearScene.
client = Path("src/client/cl_cgame.cpp").read_text(encoding="utf-8")
clear = client.split("static void CL_DWBeginLightProbe()", 1)[1].split("static bool CL_DWHasStationaryLight", 1)[0]
draw = client.split("void CL_CGameRendering(", 1)[1].split("cgvm->DrawActiveFrame", 1)[0]
if "DW_Direct::batch().begin" in clear or draw.count("DW_Direct::batch().begin") != 1:
    raise ValueError("HUD clear must preserve queued world light ownership")

parent = subprocess.check_output(["git", "show", BASE + ":" + RAY], text=True)
candidate = Path(RAY).read_text(encoding="utf-8")
# The WARP harness also uses raw-string boundaries to extract standalone functions.
for start in ("float P02EncodeLinear(", "uint ULA03EVisibility(", "uint ULA03CNext("):
    def warp_slice(source):
        pos = source.index(start)
        return source[pos:source.index("\n)DXRHLSL", pos)]
    if warp_slice(parent) != warp_slice(candidate):
        raise ValueError("Changed WARP shader input " + start)
old = shader(parent)
new = shader(candidate)
clean, count = re.subn(r'(?ms)^ +// ULA05_BEGIN\n.*?^ +// ULA05_END\n', '', new)
if count != 5 or clean != old:
    raise ValueError("Unexpected changes to protected P04U HLSL")
for token in ("light.color=light.axisU", "events ? light.halfWidth>2048.0", "impact ? light.halfWidth>4864.0", "smoothstep(outer,inner,cosine)", "TraceVisibility(origin,L,closest-0.002)", "evidence|=ULA05Solar(origin,N)", "gLights[1121u+world+j]", "light.color*=light.axisV", "probeFire ? light.halfHeight<0.0 : light.halfHeight>0.0", "light.color=submittedRGB", "nativeRGB+=contribution",
              "73728u+80u*(dstPair/128u)", "lampRGB+=contribution", "asuint(lampRGB),lampFace", "p04Pass!=4u", "lightingAccum+=contribution;"):
    if new.count(token) != 1:
        raise ValueError(token)
print("ULA05 HLSL scope PASS, SHA256 (LF)", hashlib.sha256(new.encode()).hexdigest())
if len(sys.argv) == 2:
    Path(sys.argv[1]).write_text(new, encoding="utf-8")
