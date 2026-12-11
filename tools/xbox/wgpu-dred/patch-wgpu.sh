#!/bin/sh
# La raison d'une perte de peripherique D3D12, sans debogueur.
#
# POURQUOI CE SCRIPT EXISTE : sur une Xbox en mode dev, wgpu-native annonce
# seulement « Parent device is lost ». Quatre suppositions successives (viewport,
# boucle de shader, taille de texture, attente bloquante) ont ete refutees par la
# mesure. D3D12 sait, lui, ce qui s'est passe : ce script patche wgpu-hal pour
# activer DRED avant la creation du device et pour imprimer
# ID3D12Device::GetDeviceRemovedReason + les breadcrumbs a la premiere soumission
# ratee.
#
# UTILISATION (dans la machine qui compile wgpu-native pour Windows) :
#   sh tools/xbox/wgpu-dred/patch-wgpu.sh /chemIn/wgpu-native-src
# puis recompiler wgpu_native.dll (la recette de compilation est dans le guide,
# section 5.97). Le journal doit montrer, des le demarrage :
#   dred: forced ON (breadcrumbs + page faults)
# et, a la perte :
#   dred: device lost at queue submit: HRESULT(...) -- DEVICE_HUNG (...)
set -e
SRC=${1:-/workspace/wgpu-native-src}
HAL=$(ls -d "$HOME"/.cargo/registry/src/*/wgpu-hal-*/ 2>/dev/null | head -1)
[ -n "$HAL" ] || { echo 'wgpu-hal introuvable dans le registre cargo' >&2; exit 1; }
DEST=$SRC/../wgpu-hal-dred
rm -rf "$DEST"
cp -r "$HAL" "$DEST"
chmod -R u+w "$DEST"
cp "$(dirname "$0")/dred.rs" "$DEST/src/dx12/dred.rs"
python3 - "$DEST" <<'PY'
import sys, pathlib
dest = pathlib.Path(sys.argv[1])
mod = dest / 'src/dx12/mod.rs'
s = mod.read_text()
s = s.replace('mod device_creation;', 'mod device_creation;\nmod dred;', 1)
old = '''            profiling::scope!("ID3D12CommandQueue::ExecuteCommandLists");
            unsafe { self.raw.ExecuteCommandLists(&temp_lists) }
        }'''
new = '''            profiling::scope!("ID3D12CommandQueue::ExecuteCommandLists");
            unsafe { self.raw.ExecuteCommandLists(&temp_lists) }
        }
        if let Some(first) = command_buffers.first() {
            dred::report_if_lost(&first.raw, "queue submit");
        }'''
if old not in s:
    raise SystemExit('ancre ExecuteCommandLists absente : version de wgpu-hal differente')
mod.write_text(s.replace(old, new, 1))
dc = dest / 'src/dx12/device_creation.rs'
t = dc.read_text()
marker = '    ) -> Result<Direct3D12::ID3D12Device, super::CreateDeviceError> {'
if marker not in t:
    raise SystemExit('ancre create_device absente')
t = t.replace(marker, marker + '\n        super::dred::enable_dred();', 1)
dc.write_text(t)
print('wgpu-hal patche :', dest)
PY
python3 - "$SRC/Cargo.toml" "$DEST" <<'PY'
import sys, pathlib
toml = pathlib.Path(sys.argv[1])
dest = sys.argv[2]
s = toml.read_text()
if '[patch.crates-io]' not in s:
    s += '\n[patch.crates-io]\nwgpu-hal = { path = "%s" }\n' % dest
    toml.write_text(s)
    print('Cargo.toml patche')
else:
    print('[patch.crates-io] deja present')
PY