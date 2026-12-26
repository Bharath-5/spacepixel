"""Compiles hlsl6/*.hlsl (split at '//@ name.stage model [16bit]') with dxc and embeds the DXIL as C++.
Direct3D 12 programs need no compiler DLL this way. Without dxc ('-' as its path) the table is empty and the tests are skipped."""
import concurrent.futures, os, pathlib, re, subprocess, sys
from embed_hlsl import PRELUDE

dxc, out, files = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3:]
tmp = out.parent / "dxil"; tmp.mkdir(exist_ok=True); jobs = {}
for f in files if dxc != "-" else []:
    parts = re.split(r"^//@ (\S+) (\d_\d)( 16bit)?[ ]*\n", pathlib.Path(f).read_text(), flags=re.M)
    for name, model, wide, body in zip(*(parts[k::4] for k in range(1, 5))):
        if name in jobs: sys.exit(f"duplicate shader {name}")
        jobs[name] = (model, ["-enable-16bit-types"] if wide else [], PRELUDE + parts[0] + body)
def build(name):
    model, extra, text = jobs[name]; src, obj = tmp / f"{name}.hlsl", tmp / f"{name}.dxil"; src.write_text(text)
    r = subprocess.run([dxc, "-T", f"{name.rsplit('.', 1)[1]}_{model}", *([] if name.endswith(".lib") else ["-E", "main"]), "-HV", "2021", *extra, "-Fo", str(obj), str(src)], capture_output=True, text=True)
    if r.returncode: sys.exit(f"{name}: {r.stdout}{r.stderr}")
    b = obj.read_bytes()
    if b[:4] != b"DXBC" or not any(b[4:20]): sys.exit(f"{name}: dxc did not sign the shader; it is too old, use the one of a newer Vulkan or Windows SDK")
    return name, b
with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool: done = list(pool.map(build, jobs))
with open(out, "w") as o:
    o.write('#include <cstdint>\n#include <map>\n#include <string>\n#include <string_view>\n#include <vector>\nnamespace d12 {\n')
    o.write('const std::map<std::string, std::vector<uint8_t>, std::less<>>& dxil() { static const std::map<std::string, std::vector<uint8_t>, std::less<>> m{\n')
    for n, b in done: o.write(f'{{"{n}", {{{",".join(map(str, b))}}}}},\n')
    o.write('}; return m; }\n}\n')
