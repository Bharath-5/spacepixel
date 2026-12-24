"""Embeds OpenCL C sources (split at '//@ name') and SPIR-V assembly (*.spvasm) as C++. The driver compiles the C at run time."""
import pathlib, re, struct, subprocess, sys, tempfile

PRELUDE = """uint pat(uint i, uint k) { uint x = i & 63, y = i >> 6; return 0xff000000u | ((x * 4 + k) & 255) | ((y * 4) & 255) << 8 | (((x ^ y) * 4 + k) & 255) << 16; }
uint pack(float4 c) { uint4 v = convert_uint4_sat_rte(c * 255.0f); return v.x | v.y << 8 | v.z << 16 | v.w << 24; }
"""
spirv_as, spirv_val, out, files = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3]), [pathlib.Path(f) for f in sys.argv[4:]]
text, binary = {}, {}
for f in files:
    if f.suffix == ".spvasm":
        with tempfile.TemporaryDirectory() as d:
            spv = pathlib.Path(d) / "k.spv"
            subprocess.run([spirv_as, "--target-env", "spv1.0", "--preserve-numeric-ids", str(f), "-o", str(spv)], check=True)
            subprocess.run([spirv_val, "--target-env", "opencl2.1", str(spv)], check=True)
            b = spv.read_bytes(); binary[f.stem] = struct.unpack(f"<{len(b) // 4}I", b)
        continue
    parts = re.split(r"^//@ (\S+)[^\n]*\n", f.read_text(), flags=re.M)
    for name, body in zip(parts[1::2], parts[2::2]):
        if name in text: sys.exit(f"duplicate kernel {name}")
        text[name] = body if "NO_PRELUDE" in body else PRELUDE + body
with open(out, "w") as o:
    o.write('#include <cstdint>\n#include <map>\n#include <stdexcept>\n#include <string>\n#include <string_view>\n#include <vector>\nnamespace ocl {\n')
    o.write('const std::string& kernelSource(std::string_view n) { static const std::map<std::string, std::string, std::less<>> m{\n')
    for n, b in text.items(): o.write(f'{{"{n}", R"CLC({b})CLC"}},\n')
    o.write('}; auto i = m.find(n); if (i == m.end()) throw std::logic_error("no kernel " + std::string(n)); return i->second; }\n')
    o.write('const std::vector<uint32_t>& kernelSpirv(std::string_view n) { static const std::map<std::string, std::vector<uint32_t>, std::less<>> m{\n')
    for n, w in binary.items(): o.write(f'{{"{n}", {{{",".join(map(str, w))}}}}},\n')
    o.write('}; auto i = m.find(n); if (i == m.end()) throw std::logic_error("no SPIR-V " + std::string(n)); return i->second; }\n}\n')
