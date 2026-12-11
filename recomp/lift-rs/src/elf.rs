// elf.rs -- the ELF reader of tools/inventory.py, ported field for field.
//
// Nothing here is an improvement on the Python: the offsets, the clamping of a
// read at end of file, and the negative-index behaviour of the text reader are
// all reproduced, because a single word read differently changes a jump table,
// which changes a function, which changes the output.

pub struct Phdr {
    pub p_type: u32,
    pub flags: u32,
    pub offset: u64,
    pub vaddr: u64,
    pub paddr: u64,
    pub filesz: u64,
    pub memsz: u64,
}

pub struct Shdr {
    pub sh_name: u32,
    pub sh_type: u32,
    pub flags: u64,
    pub addr: u64,
    pub offset: u64,
    pub size: u64,
}

fn be16(d: &[u8], o: usize) -> u16 {
    u16::from_be_bytes([d[o], d[o + 1]])
}
fn be32(d: &[u8], o: usize) -> u32 {
    u32::from_be_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]])
}
fn be64(d: &[u8], o: usize) -> u64 {
    let mut b = [0u8; 8];
    b.copy_from_slice(&d[o..o + 8]);
    u64::from_be_bytes(b)
}

pub struct Elf {
    pub d: Vec<u8>,
    pub entry: u64,
    pub e_type: u16,
    pub phdrs: Vec<Phdr>,
    pub shdrs: Vec<Shdr>,
}

impl Elf {
    pub fn open(path: &str) -> Result<Elf, String> {
        let d = std::fs::read(path).map_err(|e| format!("{}: {}", path, e))?;
        if d.len() < 0x40 || &d[0..4] != b"\x7fELF" {
            return Err(format!("{}: not an ELF", path));
        }
        let entry = be64(&d, 0x18);
        let phoff = be64(&d, 0x20);
        let shoff = be64(&d, 0x28);
        let e_type = be16(&d, 0x10);
        let phes = be16(&d, 0x36) as usize;
        let phn = be16(&d, 0x38) as usize;
        let shes = be16(&d, 0x3a) as usize;
        let shn = be16(&d, 0x3c) as usize;
        let mut phdrs = Vec::with_capacity(phn);
        for i in 0..phn {
            let o = phoff as usize + i * phes;
            phdrs.push(Phdr {
                p_type: be32(&d, o),
                flags: be32(&d, o + 4),
                offset: be64(&d, o + 8),
                vaddr: be64(&d, o + 0x10),
                paddr: be64(&d, o + 0x18),
                filesz: be64(&d, o + 0x20),
                memsz: be64(&d, o + 0x28),
            });
        }
        let mut shdrs = Vec::new();
        if shoff != 0 {
            for i in 0..shn {
                let o = shoff as usize + i * shes;
                shdrs.push(Shdr {
                    sh_name: be32(&d, o),
                    sh_type: be32(&d, o + 4),
                    flags: be64(&d, o + 8),
                    addr: be64(&d, o + 0x10),
                    offset: be64(&d, o + 0x18),
                    size: be64(&d, o + 0x20),
                });
            }
        }
        Ok(Elf { d, entry, e_type, phdrs, shdrs })
    }

    /// inventory.Elf.off: the first PT_LOAD whose FILE size covers the address.
    pub fn off(&self, addr: u64) -> Option<usize> {
        for p in &self.phdrs {
            if p.p_type == 1 && p.vaddr <= addr && addr < p.vaddr + p.filesz {
                return Some((p.offset + addr - p.vaddr) as usize);
            }
        }
        None
    }

    /// inventory.Elf.read: a Python slice, so it clamps at end of file.
    pub fn read(&self, addr: u64, n: usize) -> Option<&[u8]> {
        let o = self.off(addr)?;
        let end = (o + n).min(self.d.len());
        Some(&self.d[o..end])
    }

    pub fn u32(&self, addr: u64) -> u32 {
        match self.read(addr, 4) {
            Some(b) if b.len() >= 4 => be32(b, 0),
            other => panic!(
                "inventory.Elf.u32: 0x{:x} is not in a segment ({:?} bytes)",
                addr,
                other.map(|b| b.len())
            ),
        }
    }

    /// inventory.Elf.cstr: latin-1 decode, so every byte maps to one char.
    pub fn cstr(&self, addr: u64) -> String {
        let o = self.off(addr).unwrap_or(self.d.len());
        let mut end = self.d.len();
        for i in o..self.d.len() {
            if self.d[i] == 0 {
                end = i;
                break;
            }
        }
        self.d[o..end.max(o)].iter().map(|b| *b as char).collect()
    }

    pub fn phdr(&self, ptype: u32) -> Option<&Phdr> {
        self.phdrs.iter().find(|p| p.p_type == ptype)
    }
}

/// inventory.prx_param. Only the parts the lift reads are kept: the TOC, the
/// library stub/entry tables, and the module name.
pub struct Prx {
    pub toc: Option<u32>,
    pub module: String,
    pub attr: u32,
    pub libent: (u32, u32),
    pub libstub: (u32, u32),
}

pub fn prx_param(elf: &Elf) -> Option<Prx> {
    let p = elf.phdr(0x60000002);
    if p.is_none() && elf.e_type == 0xFFA4 {
        let base = elf.phdrs[0].paddr as usize;
        let b = &elf.d[base..(base + 0x34).min(elf.d.len())];
        let attr = be16(b, 0) as u32;
        let toc = be32(b, 32);
        let libent_start = be32(b, 36);
        let libent_end = be32(b, 40);
        let libstub_start = be32(b, 44);
        let libstub_end = be32(b, 48);
        let mut name_end = 32;
        for i in 4..32 {
            if b[i] == 0 {
                name_end = i;
                break;
            }
        }
        return Some(Prx {
            toc: Some(toc),
            module: b[4..name_end].iter().map(|c| *c as char).collect(),
            attr,
            libent: (libent_start, libent_end),
            libstub: (libstub_start, libstub_end),
        });
    }
    let p = p?;
    let b = elf.read(p.paddr, 32)?;
    let libent_start = be32(b, 0x10);
    let libent_end = be32(b, 0x14);
    let libstub_start = be32(b, 0x18);
    let libstub_end = be32(b, 0x1c);
    Some(Prx { toc: None, module: String::new(), attr: 0, libent: (libent_start, libent_end), libstub: (libstub_start, libstub_end) })
}

pub struct ImportFn {
    pub nid: String,
    pub name: Option<String>,
    pub stub_target: u32,
}

/// One relocation of a variable import, `ppu_patch_refs` semantics
/// (refs/rpcs3/Emu/Cell/PPUModule.cpp:607-664): at guest address `addr` the
/// loader writes `&variable + addend`, as 32 bits (`ty == 1`) or as one 16-bit
/// half (`ty == 4 | 6 | 57`).
pub struct ImportRef {
    pub ty: u32,
    pub addr: u32,
    pub addend: u32,
}

/// A data import: `vstubs[i]` is not an address, it is the head of a
/// ref list terminated by `ty == 0`. The value is read by the guest as an
/// ordinary global, so there is no stub to call and no lazy resolution.
pub struct ImportVar {
    pub nid: String,
    pub name: Option<String>,
    pub refs: Vec<ImportRef>,
}

pub struct ImportMod {
    pub module: String,
    pub functions: Vec<ImportFn>,
    pub variables: Vec<ImportVar>,
}

/// inventory.imports.
pub fn imports(elf: &Elf, prx: &Prx, nids: &NidDb) -> Vec<ImportMod> {
    let mut out = Vec::new();
    let (mut addr, end) = prx.libstub;
    while addr < end {
        let b = match elf.read(addr as u64, 0x2c) {
            Some(b) if b.len() >= 0x24 => b,
            _ => break,
        };
        let size = b[0] as u32;
        let num_func = be16(b, 6) as usize;
        let num_var = be16(b, 8) as usize;
        let _num_tls = be16(b, 10);
        let name_p = be32(b, 0x10) as u64;
        let nid_p = be32(b, 0x14) as u64;
        let stub_p = be32(b, 0x18) as u64;
        let vnid_p = be32(b, 0x1c) as u64;
        // The field lift-rs used to leave unread: one pointer per variable, each
        // to a ref list terminated by type == 0. A null table with num_var > 0 is
        // named rather than silently dropped (a wrong import is worse than none).
        let vstubs = be32(b, 0x20) as u64;
        let name = elf.cstr(name_p);
        let table = nids.get(&name);
        let mut funcs = Vec::with_capacity(num_func);
        for i in 0..num_func {
            let n = elf.u32(nid_p + (i as u64) * 4);
            let key = format!("{:08X}", n);
            let fname = table.and_then(|t| t.get(&key).cloned());
            funcs.push(ImportFn { nid: key, name: fname, stub_target: elf.u32(stub_p + (i as u64) * 4) });
        }
        let mut vars = Vec::new();
        if num_var > 0 {
            if vstubs == 0 || vnid_p == 0 {
                eprintln!(
                    "import {}: {} variable(s) declared but vstubs={:#x} vnids={:#x} -- not emitted",
                    name, num_var, vstubs, vnid_p
                );
            } else {
                for i in 0..num_var.min(64) {
                    let n = elf.u32(vnid_p + (i as u64) * 4);
                    let key = format!("{:08X}", n);
                    let vname = table.and_then(|t| t.get(&key).cloned());
                    let vref = elf.u32(vstubs + (i as u64) * 4) as u64;
                    let mut refs = Vec::new();
                    // Bounded at 64 entries and stopped by a short read: a
                    // truncated list must not panic (elf.u32 does, past a segment).
                    for k in 0..64u64 {
                        match elf.read(vref + k * 12, 12) {
                            Some(r) if r.len() >= 12 => {
                                let ty = be32(r, 0);
                                if ty == 0 {
                                    break;
                                }
                                refs.push(ImportRef { ty, addr: be32(r, 4), addend: be32(r, 8) });
                            }
                            _ => {
                                eprintln!("import {}: variable {} ref list at {:#x} truncated", name, key, vref);
                                break;
                            }
                        }
                    }
                    if refs.is_empty() { eprintln!("import {}: variable {} has no ref", name, key); }
                    vars.push(ImportVar { nid: key, name: vname, refs });
                }
                if num_var > 64 {
                    eprintln!("import {}: {} variables, only the first 64 emitted", name, num_var);
                }
            }
        }
        if size == 0 {
            break;
        }
        out.push(ImportMod { module: name, functions: funcs, variables: vars });
        addr += size;
    }
    out
}

pub struct ExportEnt {
    pub nid: String,
    pub name: Option<String>,
    pub addr: u32,
    /// 0 = function, 1 = variable, 2 = TLS. The export table states the split
    /// itself: the first `num_func` entries are OPD descriptors, the next
    /// `num_var` are addresses of data, the rest are TLS. A variable's `addr`
    /// IS the address of the object; reading it as an OPD would take the
    /// object's first word as a code pointer.
    pub kind: u8,
}

pub struct ExportMod {
    pub module: String,
    pub attr: u32,
    pub entries: Vec<ExportEnt>,
}

/// inventory.exports.
pub fn exports(elf: &Elf, prx: &Prx, nids: &NidDb) -> Vec<ExportMod> {
    let mut out = Vec::new();
    let (mut addr, end) = prx.libent;
    while addr < end {
        let b = match elf.read(addr as u64, 0x1c) {
            Some(b) if b.len() >= 0x1c => b,
            _ => break,
        };
        let size = b[0] as u32;
        let attr = be16(b, 4) as u32;
        let num_func = be16(b, 6) as usize;
        let num_var = be16(b, 8) as usize;
        let num_tls = be16(b, 10) as usize;
        let name_p = be32(b, 0x10) as u64;
        let nid_p = be32(b, 0x14) as u64;
        let addr_p = be32(b, 0x18) as u64;
        let name = if name_p != 0 { elf.cstr(name_p) } else { String::new() };
        let table = nids.get(&name);
        let mut ents = Vec::new();
        for i in 0..(num_func + num_var + num_tls) {
            let n = elf.u32(nid_p + (i as u64) * 4);
            let key = format!("{:08X}", n);
            let kind = if i < num_func {
                0
            } else if i < num_func + num_var {
                1
            } else {
                2
            };
            ents.push(ExportEnt {
                name: table.and_then(|t| t.get(&key).cloned()),
                nid: key,
                addr: elf.u32(addr_p + (i as u64) * 4),
                kind,
            });
        }
        if size == 0 {
            break;
        }
        out.push(ExportMod { module: name, attr, entries: ents });
        addr += size;
    }
    out
}

pub struct Opd {
    pub addr: u64,
    pub count: usize,
    pub tocs: Vec<(u32, usize)>,
    pub entries: Vec<(u32, u32)>,
}

/// inventory.opd: the section that holds the process entry is the OPD table.
pub fn opd(elf: &Elf) -> Option<Opd> {
    for sh in &elf.shdrs {
        if sh.addr <= elf.entry && elf.entry < sh.addr + sh.size && sh.size % 8 == 0 && sh.size > 0 {
            let b = elf.read(sh.addr, sh.size as usize)?;
            let count = sh.size as usize / 8;
            let mut entries = Vec::with_capacity(count);
            let mut tocs: Vec<(u32, usize)> = Vec::new();
            for i in 0..count {
                let code = be32(b, i * 8);
                let toc = be32(b, i * 8 + 4);
                entries.push((code, toc));
                match tocs.iter_mut().find(|(t, _)| *t == toc) {
                    Some(e) => e.1 += 1,
                    None => tocs.push((toc, 1)),
                }
            }
            return Some(Opd { addr: sh.addr, count, tocs, entries });
        }
    }
    None
}

/// The NID database: module name -> { "00112233" -> symbol }.
pub struct NidDb(pub std::collections::HashMap<String, std::collections::HashMap<String, String>>);

impl NidDb {
    pub fn get(&self, module: &str) -> Option<&std::collections::HashMap<String, String>> {
        self.0.get(module)
    }
}
