"""Translate the shared Metal kernels into OpenCL C 1.2 at build time."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1] / "native_cli"
source = (root / "ff_shader.metal").read_text(encoding="utf-8")
source = source.replace("#include <metal_stdlib>\nusing namespace metal;", """
#define device __global
#define thread __private
#define abs fabs
""")
source = re.sub(r"struct (\w+) \{", r"typedef struct \1 {", source)
source = re.sub(r"typedef struct (\w+) \{(.*?)\n\};", r"typedef struct \1 {\2\n} \1;", source, flags=re.S)
source = re.sub(r"\b(float[234]|uchar[34]|uint[234])\(", r"(\1)(", source)
source = re.sub(r"\b(int|uint|uchar|float)\(", r"(\1)(", source)
source = re.sub(r"\[\[buffer\(\d+\)\]\]", "", source)
source = source.replace("uint2 gid [[thread_position_in_grid]]\n) {",
                        "uint2 unused\n) {\n    uint2 gid = (uint2)(get_global_id(0), get_global_id(1));")
source = source.replace(",\n    uint2 unused", "")
source = re.sub(r"constant (FF\w+)& u", r"__constant \1* uniforms", source)
source = re.sub(r"kernel void (\w+)\(\n    __constant (\w+)\* uniforms(.*?)\) \{",
                r"kernel void \1(\n    __constant \2* uniforms\3) {\n    \2 u = *uniforms;", source, flags=re.S)
source = re.sub(r"device const (\w+)& (\w+) =", r"const \1 \2 =", source)
source = source.replace("device const FFTreeNodeGPU& node", "FFTreeNodeGPU node")
source = source.replace("thread MatProp& mp", "thread MatProp* mp")
source = re.sub(r"(void eval_\w+_relief\(.*?\n\})", lambda m: m[0].replace("mp.", "mp->"), source, flags=re.S)
source = re.sub(r"(eval_\w+_relief\([^;\n]*), mp\);", r"\1, &mp);", source)
source = re.sub(r"(vstack\[.*?\] = )\{", r"\1(SDVal){", source)
pos = source.index("static float eval_sdf_local")
source = source[:pos] + source[pos:].replace("= (SDVal){", "= (SDValLocal){")
source = source.replace("(uchar3)(", "convert_uchar3(")
source = source.replace("(float3)(base_u.xyz)", "convert_float3(base_u.xyz)")
(root / "ff_shader.cl").write_text(source, encoding="utf-8")
