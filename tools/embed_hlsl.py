"""Embeds HLSL sources (split at '//@ name.stage') as C++. d3dcompiler_47.dll, a part of Windows, compiles them at run time."""
import pathlib, re, sys

PRELUDE = """cbuffer PC : register(b0) { float T, X, Y; uint A; float4 V, P; uint4 U; };
uint pat(uint i, uint k) { uint x = i & 63, y = i >> 6; return 0xff000000u | ((x * 4 + k) & 255) | ((y * 4) & 255) << 8 | (((x ^ y) * 4 + k) & 255) << 16; }
uint pack(float4 c) { uint4 v = (uint4)(saturate(c) * 255 + .5); return v.x | v.y << 8 | v.z << 16 | v.w << 24; }
"""
# Feature level 9 has no integer operations, so its shaders ("//@ old_name.stage") see only the floats.
PRELUDE9 = "cbuffer PC : register(b0) { float T, X, Y, unused; float4 V, P; };\n"
def main():
    out, files, text = pathlib.Path(sys.argv[1]), sys.argv[2:], {}
    for f in files:
        parts = re.split(r"^//@ (\S+)[^\n]*\n", pathlib.Path(f).read_text(), flags=re.M)
        for name, body in zip(parts[1::2], parts[2::2]):
            if name in text: sys.exit(f"duplicate shader {name}")
            if name.rsplit(".", 1)[-1] not in ("vs", "ps", "cs", "gs", "hs", "ds"): sys.exit(f"{name}: unknown stage")
            text[name] = (PRELUDE9 if name.startswith("old_") else PRELUDE) + body
    with open(out, "w") as o:
        o.write('#include <map>\n#include <stdexcept>\n#include <string>\n#include <string_view>\nnamespace dx {\n')
        o.write('const std::string& hlsl(std::string_view n) { static const std::map<std::string, std::string, std::less<>> m{\n')
        for n, b in text.items(): o.write(f'{{"{n}", R"HLSL({b})HLSL"}},\n')
        o.write('}; auto i = m.find(n); if (i == m.end()) throw std::logic_error("no shader " + std::string(n)); return i->second; }\n}\n')
if __name__ == "__main__": main()
