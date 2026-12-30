"""Compare the real embedded shader with P04U, including the Windows chunk limit."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys

BASE = "145dc686278ae14b275eb47907b7a967a4e9b3cb"
RAY = "src/opengl/gl_d3d12raylight.cpp"


def shader(src, expected):
    chunks = re.findall(r'R"DXRHLSL\((.*?)\)DXRHLSL"', src, re.S)
    if len(chunks) != expected or max(len(c.replace("\n", "\r\n").encode()) for c in chunks) > 8000:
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
old = shader(parent, 18)
new = shader(candidate, 22)
clean, count = re.subn(r'(?ms)^ +// ULA05_BEGIN\n.*?^ +// ULA05_END\n', '', new)
clean, hard_count = re.subn(r'(?ms)^ +// ULA06_BEGIN\n.*?^ +// ULA06_END\n', '', clean)
# Only widen scalar visibility in the legacy term. Before the directional
# split all channels agree, so scalar consumers continue to read x.
expected=old
for a,b in (("float cavityFactor,float visibility,float legacyWeight)", "float cavityFactor,float3 visibility,float legacyWeight)"),
            ("float mapVisibility = 1.0 -","float3 mapVisibility = 1.0 -"),
            ("? mapVisibility : pointFillVisibility;", "? mapVisibility.x : pointFillVisibility;"),
            ("mapLightEnergy+ambientEnergy,mapVisibility);","mapLightEnergy+ambientEnergy,mapVisibility.x);")):
    if expected.count(a)!=1:
        raise ValueError(a)
    expected=expected.replace(a,b)
if hard_count != 16 or count != 5 or clean != expected:
    raise ValueError("Unexpected changes to protected P04U HLSL")
for token in ("if(p04Pass>=6u)auditPair=true;", "dstRGB=121344u+48u*(dstPair/128u)", "bool hard=p04Pass!=6u && (p04Pass<12u || p04Pass>=14u) && !isolate &&","dstRGB=148992u+32u*(dstPair/128u)", "shadow=ULA06Runtime(pixel,positionSample,N,light.position,geoFlag,hardFace,runtimeBits)",
              "RAY_FLAG_FORCE_OPAQUE|RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH,ULA06Mask(p04Pass)", "if(!hard)\n    // ULA06_END\n                    mapShadowLoss",
              "if(p04Pass==3u)lampFace|=runtimeBits<<27", "if(InstanceIndex()!=(payload.hit&0x3ffffffu))IgnoreHit();", "TraceRay(gSceneBVH,RAY_FLAG_FORCE_NON_OPAQUE,127u,0,1,0,ray,h)", "uint dst=119808u+24u*lane", "Light t=gLights[3105u+lane]", "((InstanceIndex()+1u)<<6)|(InstanceID()&63u)",
              "if((gIndependentAlbedoPad.y&0x400000u)!=0)seed=1;", "if(payload.hit==0x40000000u)", "payload.hit=2u|((InstanceID()&63u)<<3)",
              "TraceRay(gSceneBVH,RAY_FLAG_FORCE_OPAQUE,0x7fu,0,1,0,ray,h)",
              "uint r=ULA06Hit(a+dir*(stop+.001),-dir,stop)", "evidence=ULA06Hard(worldPos,N,hPos)",
              "(gIndependentAlbedoPad.y&0x20400000u)==0x20400000u", "light.color=light.axisU", "events ? light.halfWidth>2048.0", "impact ? light.halfWidth>4864.0", "smoothstep(outer,inner,cosine)", "TraceVisibility(origin,L,closest-0.002)", "evidence|=ULA05Solar(origin,N)", "gLights[1121u+world+j]", "light.color*=light.axisV", "probeFire ? light.halfHeight<0.0 : light.halfHeight>0.0", "light.color=submittedRGB", "nativeRGB+=contribution",
              "73728u+80u*(dstPair/128u)", "lampRGB+=contribution", "asuint(lampRGB),lampFace", "p04Pass!=4u", "lightingAccum+=contribution;"):
    if new.count(token) != 1:
        raise ValueError(token)
# The shader checks three bits even on the compact, non-audit path.
upload = candidate.split("static bool DW_UploadCurrentLights(bool allowDirect)",1)[1].split("static bool glRaytracingLightingUploadLights",1)[0]
compact = upload.split("if(!due && !eligible && !(pad[1]&0x02010000u))",1)[0]
if not compact.index("direct.bind(")<compact.index("l.normal.x=DW_Direct::fixtureReach")<compact.index("grid.set("):
    raise ValueError("Fixture routing must precede cluster bounds")
for token in ("if(p04Pass>=9u && p04Pass!=14u)", "if(arc && p04Pass==15u)continue;",
              "(arc && p04Pass==14u)", "light.twoSided==0x40000000u",
              "return min(.82,.78*loss/max(.16,top.x+top.y+top.z+top.w));",
              "dstRGB=167424u+32u*(dstPair/128u)", "if(linked && p04Pass!=13u)", "if(p04Pass!=6u && (p04Pass<12u || p04Pass>=14u) && (gIndependentAlbedoPad.y&0x02000000u)", "if(p04Pass!=6u && (p04Pass<12u || p04Pass>=14u) && (hdrPixel || !fixedFog || modelProxy)", "atten=ULA06Falloff("):
    if new.count(token)!=1:
        raise ValueError(token)
if compact==upload or "batch.solarReady(worldSnapshot.count)" not in compact:
    raise ValueError("Sun must survive non-audit uploads")
if ("pad[1]=DW_Direct::runtimeFlags(pad[1],runtime,lighting.worldReady);" not in compact
        or "(gIndependentAlbedoPad.y&0x30100000u)==0x30100000u" not in new
        or "if(!glRaytracingLightingUploadConstants())" not in candidate):
    raise ValueError("Lost compact hard-shadow constants or upload guard")
# Clean WolfSP has no P01 telemetry or diagnostic CFG. Keep the same
# lighting sources and ownership but never schedule probes on this path.
loader = Path("src/client/dw_ula02.inl").read_text().split("static void load(",1)[1]
if not (loader.index("active.indexLamps();") < loader.index("active.indexFire();")
        < loader.index("active.indexDirected();") < loader.index("if(!diag)return;")):
    raise ValueError("Clean loader missed a light index")
if ("const bool directProfile=DW_ALDR::watch && profile.cluster==1 && profile.hdr;" not in draw
        or 'Cvar_Get("dw_ula05",production?"4":"0",0)' not in draw or 'Cvar_Get("dw_ula06b",production?"1":"0",0)' not in draw
        or 'QD3D12_P01Enabled' in upload.split("const bool allowImpacts=",1)[1].split(";",1)[0]
        or 'const bool auditEnabled=spatial==1 && QD3D12_P01Enabled()' not in upload):
    raise ValueError("Production lighting must be independent of diagnostic output")
# Both passes must use the submitted color. The shadowless pass owns
# separate storage and must never resolve to the displayed output.
for marker in ("if(nativePoint && p04Pass!=4u && p04Pass<6u)", "if(p04Pass==4u || p04Pass>=6u)",
               "p04Result.Store4(dstRGB+32u,ULA06Reach(worldPos,ticket))"):
    if new.count(marker) != 1:
        raise ValueError(marker)
# Preserve the old response on rollback, and charge direct diffuse only once.
for term in ("if(nativePoint && replaceDiffuse)directDiffuse+=contribution;",
             "specularAccum+=surfaceCode*directDiffuse*", "mapVisibility=1.0-share;",
             "if(ULA06Sky(origin,stop,true)!=1u)return false;",
             "if(TraceShadowHit(origin,L,stop,false,1u))return false;",
             "return TraceShadowHit(origin,L,stop,false,142u&ULA06Mask(p04Pass))!=0u;"):
    if new.count(term)!=1:
        raise ValueError(term)
if not new.index("lightingAccum += ambientFill * mapVisibility") < new.index("mapVisibility=1.0-share;") < new.index("float3 radiance=P02CalibratedRadiance("):
    raise ValueError("Solar modulation must leave camera fill unchanged")
shim = Path("src/opengl/gl_d3d12shim.cpp").read_text(encoding="utf-8")
stage = shim.split("static bool ULA06Stage(",1)[1].split("void QD3D12_EndFrame()",1)[0]
if "QD3D12_FenceStatus(" not in stage or any(k in stage for k in ("WaitFor", "Flush", "RequestFinalCapture", "ReadFramebufferRegion")):
    raise ValueError("Blocking automatic capture")
if "DARKWOLF_ULA06_AUTO" not in Path("scripts/run-ula05.ps1").read_text(encoding="utf-8"):
    raise ValueError("Missing automatic launcher opt-in")
print("ULA05 HLSL scope PASS, SHA256 (LF)", hashlib.sha256(new.encode()).hexdigest())
if len(sys.argv) == 2:
    Path(sys.argv[1]).write_text(new, encoding="utf-8")
