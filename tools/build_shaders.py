"""Split shader bundles ("//@ name.stage" sections), compile with glslc, embed as SPIR-V.
Every shader gets the shared push-constant block; #extension lines are hoisted above it."""
import subprocess, sys, pathlib, struct
from concurrent.futures import ThreadPoolExecutor
glslc, spirv_as, spirv_val, gen, files = *sys.argv[1:4], pathlib.Path(sys.argv[4]), sys.argv[5:]
PRE = """layout(push_constant,std430) uniform PC{float t,x,y,z; uint a,b,c,d; vec4 v; uvec2 p0,p1,p2,p3;} pc;
uint pack(vec4 c){return packUnorm4x8(c);}
uint pat(uint i){uint x=i&63u,y=i>>6,k=uint(pc.t*60);return 0xff000000u|((x*4+k)&255u)|(((y*4)&255u)<<8)|((((x^y)*4+k)&255u)<<16);}
"""
tmp = gen / 'glsl'; tmp.mkdir(exist_ok=True)
shaders = {}
for f in files:
    name = None
    for line in pathlib.Path(f).read_text().splitlines():
        if line.startswith('//@'):
            name = line[3:].strip()
            if name in shaders: sys.exit(f'duplicate shader {name}')
            shaders[name] = []
        elif name: shaders[name].append(line)
def build(item):
    name, lines = item
    ext = [l for l in lines if l.startswith(('#extension','#pragma'))]
    body = [l for l in lines if not l.startswith(('#extension','#pragma'))]
    src, out = tmp / name, tmp / (name + '.spv')
    asm = name.endswith('.spvasm')                    # hand-written SPIR-V, for features GLSL cannot express
    text = '\n'.join(lines) + '\n' if asm else '\n'.join(['#version 460'] + ext + ([] if '#define NO_PRELUDE' in body else [PRE]) + body) + '\n'
    if not (out.exists() and src.exists() and src.read_text() == text):
        src.write_text(text); out.unlink(missing_ok=True)
        cmd = [spirv_as, '--target-env', 'vulkan1.3', str(src), '-o', str(out)] if asm else [glslc, '--target-env=vulkan1.3', '-O0', str(src), '-o', str(out)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if asm and not r.returncode: r = subprocess.run([spirv_val, '--target-env', 'vulkan1.3', str(out)], capture_output=True, text=True)
        if r.returncode: out.unlink(missing_ok=True)
        if r.returncode: return name, None, r.stderr
    return name, out.read_bytes(), ''
with ThreadPoolExecutor(4) as p: res = list(p.map(build, shaders.items()))
bad = [r[2] for r in res if r[1] is None]
if bad: sys.exit('\n'.join(bad))
with open(gen / 'shaders_gen.cpp', 'w') as o:
    o.write('#include <map>\n#include <string>\n#include <vector>\n#include <cstdint>\n#include <stdexcept>\n')
    for i, (n, b, _) in enumerate(res): o.write('static const uint32_t s%d[]={%s};\n' % (i, ','.join(map(str, struct.unpack('<%dI' % (len(b)//4), b)))))
    o.write('struct S{const char* n; const uint32_t* p; size_t c;};\nstatic const S all[]={\n')
    for i, (n, b, _) in enumerate(res): o.write('{"%s",s%d,%d},\n' % (n, i, len(b)//4))
    o.write('};\nconst std::vector<uint32_t>& spv(const std::string& n){\n static const auto m=[]{std::map<std::string,std::vector<uint32_t>> r; for(auto& s:all) r[s.n].assign(s.p,s.p+s.c); return r;}();\n auto i=m.find(n); if(i==m.end()) throw std::runtime_error("no shader "+n); return i->second;}\n')
