#!/bin/sh
# Regenere les mots SPIR-V du banc : vertex lit @location(0/3/8) et
# bindings uniforms 0/1 (visibilite VERTEX au layout du backend) ; fragment
# ecrit @location(0), bindings 2/3 (visibilite FRAGMENT) et texture2D +
# sampler separes aux bindings 32/96, comme la sortie du decompilateur RSX.
set -e
D=$(mktemp -d)
cat > "$D/test.vert" <<'VEOF'
#version 450
layout(location = 0) in vec4 v0;
layout(location = 3) in vec4 v3;
layout(location = 8) in vec4 v8;
layout(location = 0) out vec4 o0;
layout(location = 1) out vec4 o1;
layout(location = 2) out vec4 o2;
layout(binding = 0) uniform U0 { vec4 a; } u0;
layout(binding = 1) uniform U1 { vec4 a; } u1;
void main() { gl_Position = v0 + u0.a * 0.0; o0 = v3; o1 = v8; o2 = vec4(1.0) + u1.a * 0.0; }
VEOF
cat > "$D/test.frag" <<'FEOF'
#version 450
layout(location = 0) in vec4 o0;
layout(location = 1) in vec4 o1;
layout(location = 2) in vec4 o2;
layout(location = 0) out vec4 outColor;
layout(binding = 2) uniform U2 { vec4 a; } u2;
layout(binding = 3) uniform U3 { vec4 a; } u3;
layout(binding = 32) uniform texture2D tt0;
layout(binding = 96) uniform sampler ts0;
void main() { outColor = texture(sampler2D(tt0, ts0), vec2(0.5)) + o0 * 0.0 + u2.a * 0.0; }
FEOF
glslangValidator -V --target-env vulkan1.0 "$D/test.vert" -o "$D/test_vs.spv"
glslangValidator -V --target-env vulkan1.0 "$D/test.frag" -o "$D/test_fs.spv"
python3 - "$D" <<'PYEOF'
import struct, sys
d = sys.argv[1]
def words(p):
    b = open(p, 'rb').read()
    return list(struct.unpack('<%dI' % (len(b)//4), b))
def emit(name, w):
    out = ["static const uint32_t %s[] = {" % name]
    for i in range(0, len(w), 6):
        out.append("    " + ", ".join("0x%08xu" % x for x in w[i:i+6]) + ",")
    out.append("};")
    return "\n".join(out)
print(emit("kVsSpv", words(d + "/test_vs.spv")))
print(emit("kFsSpv", words(d + "/test_fs.spv")))
PYEOF
rm -rf "$D"
