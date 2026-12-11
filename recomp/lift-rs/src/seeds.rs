// seeds.rs -- tools/static_seeds.py, plus the seed/landmark readers codegen.py
// does on its own (parse_seed, resolve_seeds, load_static_seeds,
// load_landmarks, load_seeds).

use std::collections::BTreeSet;
use std::path::Path;

use crate::elf::{prx_param, Elf};

// PowerPC64 relocation types a module uses to point at its own code.
const ABSOLUTE_RELOCS: [u32; 6] = [1, 4, 5, 6, 38, 57];
const RELATIVE_RELOCS: [u32; 3] = [10, 11, 44];

const PT_LOAD: u32 = 1;
const PT_PRX_RELOC: u32 = 0x7000_00A4;

struct Ph {
    p_type: u32,
    flags: u32,
    off: u64,
    vaddr: u64,
    filesz: u64,
    memsz: u64,
}

fn read_elf(path: &str) -> Result<(Vec<u8>, Vec<Ph>), String> {
    let d = std::fs::read(path).map_err(|e| format!("{}: {}", path, e))?;
    if d.len() < 0x40 || &d[0..4] != b"\x7fELF" {
        return Err(format!("{}: not an ELF", path));
    }
    let phoff = be64(&d, 0x20) as usize;
    let phes = be16(&d, 0x36) as usize;
    let phn = be16(&d, 0x38) as usize;
    let mut phdrs = Vec::with_capacity(phn);
    for i in 0..phn {
        let o = phoff + i * phes;
        if o + 56 > d.len() {
            return Err(format!("{}: truncated program header table", path));
        }
        phdrs.push(Ph {
            p_type: be32(&d, o),
            flags: be32(&d, o + 4),
            off: be64(&d, o + 8),
            vaddr: be64(&d, o + 0x10),
            filesz: be64(&d, o + 0x20),
            memsz: be64(&d, o + 0x28),
        });
    }
    Ok((d, phdrs))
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

/// code_range(): the executable PT_LOADs, whole.
fn code_range(phdrs: &[Ph]) -> Option<(u32, u32)> {
    let mut lo: Option<u64> = None;
    let mut hi: Option<u64> = None;
    for p in phdrs {
        if p.p_type != PT_LOAD || p.flags & 1 == 0 || p.memsz == 0 {
            continue;
        }
        lo = Some(match lo {
            None => p.vaddr,
            Some(v) => v.min(p.vaddr),
        });
        hi = Some(match hi {
            None => p.vaddr + p.memsz,
            Some(v) => v.max(p.vaddr + p.memsz),
        });
    }
    Some((lo? as u32, hi? as u32))
}

/// image_toc(): the header's own TOC, or the OPD's most common one.
fn image_toc(d: &[u8], path: &str) -> Option<u32> {
    let elf = Elf::open(path).ok()?;
    let _ = d;
    if let Some(prx) = prx_param(&elf) {
        if let Some(t) = prx.toc {
            return Some(t);
        }
    }
    let o = crate::elf::opd(&elf)?;
    image_toc_order(&o.tocs)
}

/// The OPD's TOC is the most common one; among equally common values Python's
/// max() takes the first it saw, which is the first appearance in the table.
fn image_toc_order(tocs: &[(u32, usize)]) -> Option<u32> {
    let mut top: Vec<(u32, usize)> = tocs.to_vec();
    top.sort_by(|a, b| b.1.cmp(&a.1));
    top.truncate(8);
    let mut best: Option<(u32, usize)> = None;
    for (t, c) in top {
        match best {
            Some((_, bc)) if c <= bc => {}
            _ => best = Some((t, c)),
        }
    }
    Some(best?.0)
}

/// reloc_seeds(): relocation addends that land in the code segment.
fn reloc_seeds(d: &[u8], phdrs: &[Ph], lo: u32, hi: u32) -> BTreeSet<u32> {
    let mut out = BTreeSet::new();
    let loads: Vec<u64> = phdrs
        .iter()
        .filter(|p| p.p_type == PT_LOAD && p.flags & 1 == 0 && p.memsz != 0)
        .map(|p| p.vaddr)
        .collect();
    for p in phdrs {
        if p.p_type != PT_PRX_RELOC {
            continue;
        }
        let start = p.off as usize;
        let end = (p.off + p.filesz) as usize;
        if end > d.len() {
            continue;
        }
        let rel = &d[start..end];
        let mut i = 0usize;
        while i + 24 <= rel.len() {
            // struct.unpack(">QHBBIQ"): offset, info, index_value, index_addr,
            // then the FOUR byte r_type at 12 and the addend at 16. Reading
            // r_type from byte 11 (index_addr) drops every relocation whose
            // index_addr is not itself a type number -- measured on libfs: 467
            // seeds instead of 482.
            let index_value = rel[i + 10];
            let rtype = be32(rel, i + 12);
            let addend = be64(rel, i + 16);
            let relative = RELATIVE_RELOCS.contains(&rtype);
            if !relative && ABSOLUTE_RELOCS.contains(&rtype) {
                let seg_base: u64 = if index_value == 0xFF {
                    0
                } else if (index_value as usize) < loads.len() {
                    loads[index_value as usize]
                } else {
                    0
                };
                let target = ((seg_base.wrapping_add(addend & 0xFFFF_FFFF)) & 0xFFFF_FFFF) as u32;
                for cand in [target as i64, target as i64 - 0x10000] {
                    if cand >= lo as i64 && cand < hi as i64 && cand % 4 == 0 {
                        out.insert(cand as u32);
                    }
                }
            }
            i += 24;
        }
    }
    out
}

/// descriptor_seeds(): {code, toc} pairs in a data segment.
fn descriptor_seeds(d: &[u8], phdrs: &[Ph], lo: u32, hi: u32, toc: Option<u32>) -> BTreeSet<u32> {
    let mut out = BTreeSet::new();
    let toc = match toc {
        Some(t) => t,
        None => return out,
    };
    for p in phdrs {
        if p.p_type != PT_LOAD || p.flags & 1 != 0 || p.filesz == 0 {
            continue;
        }
        let start = p.off as usize;
        let end = (p.off + p.filesz) as usize;
        if end > d.len() {
            continue;
        }
        let blob = &d[start..end];
        let mut k = 0usize;
        while k + 8 <= blob.len() {
            let code = be32(blob, k);
            let t = be32(blob, k + 4);
            if t == toc && code >= lo && code < hi && code % 4 == 0 {
                out.insert(code);
            }
            k += 4;
        }
    }
    out
}

/// code_tables(): runs of three or more code addresses in a data segment.
fn code_tables(d: &[u8], phdrs: &[Ph], lo: u32, hi: u32) -> BTreeSet<u32> {
    let mut out = BTreeSet::new();
    for p in phdrs {
        if p.p_type != PT_LOAD || p.flags & 1 != 0 || p.filesz == 0 {
            continue;
        }
        let start = p.off as usize;
        let end = (p.off + p.filesz) as usize;
        if end > d.len() {
            continue;
        }
        let blob = &d[start..end];
        let mut run: Vec<u32> = Vec::new();
        let mut k = 0usize;
        while k + 4 <= blob.len() {
            let code = be32(blob, k);
            if code >= lo && code < hi && code % 4 == 0 {
                run.push(code);
                k += 4;
                continue;
            }
            if run.len() >= 3 {
                out.extend(run.iter().copied());
            }
            run.clear();
            k += 4;
        }
        if run.len() >= 3 {
            out.extend(run.iter().copied());
        }
    }
    out
}

/// code_address_seeds(): lis/addi pairs in the code that build a code address.
fn code_address_seeds(d: &[u8], phdrs: &[Ph], lo: u32, hi: u32) -> BTreeSet<u32> {
    let mut out = BTreeSet::new();
    for p in phdrs {
        if p.p_type != PT_LOAD || p.flags & 1 == 0 || p.filesz == 0 {
            continue;
        }
        let start = p.off as usize;
        let end = (p.off + p.filesz) as usize;
        if end > d.len() {
            continue;
        }
        let blob = &d[start..end];
        if blob.len() < 16 {
            continue;
        }
        let n = blob.len() - 15;
        let mut k = 0usize;
        while k < n {
            let w0 = be32(blob, k);
            if (w0 >> 26) != 15 {
                k += 4;
                continue;
            }
            let rt0 = (w0 >> 21) & 31;
            if rt0 == 0 {
                k += 4;
                continue;
            }
            let hi_val = w0 & 0xFFFF;
            for step in [4usize, 8] {
                let k2 = k + step;
                if k2 + 4 > blob.len() {
                    break;
                }
                let w1 = be32(blob, k2);
                let op1 = w1 >> 26;
                if op1 != 14 && op1 != 24 {
                    continue;
                }
                let rt1 = (w1 >> 21) & 31;
                let ra1 = (w1 >> 16) & 31;
                if rt1 != rt0 || ra1 != rt0 {
                    continue;
                }
                let imm = w1 & 0xFFFF;
                if op1 == 14 && imm & 0x8000 != 0 {
                    continue;
                }
                let addr = (hi_val << 16) | imm;
                if addr >= lo && addr < hi && addr % 4 == 0 {
                    out.insert(addr);
                }
            }
            k += 4;
        }
    }
    out
}

/// tools/static_seeds.py's command line.
pub fn static_seeds_main(args: &[String]) -> Result<(), String> {
    let mut elf_path = String::new();
    let mut out_path = String::new();
    let mut json = false;
    let mut name = String::new();
    let mut tables = false;
    let mut code_addresses = false;
    let mut i = 0;
    while i < args.len() {
        let a = &args[i];
        match a.as_str() {
            "--elf" => {
                i += 1;
                elf_path = args.get(i).ok_or("--elf needs a value")?.clone();
            }
            "--out" => {
                i += 1;
                out_path = args.get(i).ok_or("--out needs a value")?.clone();
            }
            "--name" => {
                i += 1;
                name = args.get(i).ok_or("--name needs a value")?.clone();
            }
            "--json" => json = true,
            "--tables" => tables = true,
            "--code-addresses" => code_addresses = true,
            other => return Err(format!("unrecognized argument: {}", other)),
        }
        i += 1;
    }
    if elf_path.is_empty() {
        return Err("the following arguments are required: --elf".to_string());
    }
    let (d, phdrs) = read_elf(&elf_path)?;
    let (lo, hi) = code_range(&phdrs).ok_or_else(|| format!("{}: no executable segment", elf_path))?;
    let toc = image_toc(&d, &elf_path);
    let rel = reloc_seeds(&d, &phdrs, lo, hi);
    let desc = descriptor_seeds(&d, &phdrs, lo, hi, toc);
    let tabs: BTreeSet<u32> = if tables { code_tables(&d, &phdrs, lo, hi) } else { BTreeSet::new() };
    let code_addrs: BTreeSet<u32> = if code_addresses {
        code_address_seeds(&d, &phdrs, lo, hi)
    } else {
        BTreeSet::new()
    };
    let mut allseeds: BTreeSet<u32> = BTreeSet::new();
    allseeds.extend(rel.iter().copied());
    allseeds.extend(desc.iter().copied());
    allseeds.extend(code_addrs.iter().copied());
    allseeds.extend(tabs.iter().copied());
    let name = if name.is_empty() {
        Path::new(&elf_path)
            .file_name()
            .map(|s| s.to_string_lossy().to_string())
            .unwrap_or_default()
    } else {
        name
    };
    if json {
        println!(
            "{{\"image\": \"{}\", \"text_lo\": {}, \"text_hi\": {}, \"toc\": {}, \"relocation_seeds\": {}, \"descriptor_seeds\": {}, \"code_address_seeds\": {}, \"total\": {}}}",
            name,
            lo,
            hi,
            match toc {
                Some(t) => t.to_string(),
                None => "null".to_string(),
            },
            rel.len(),
            desc.len(),
            code_addrs.len(),
            allseeds.len()
        );
    } else {
        println!(
            "{:<24} code 0x{:08x}-0x{:08x}  reloc {:5}  descriptors {:5}  code-addr {:5}  total {:5}",
            name,
            lo,
            hi,
            rel.len(),
            desc.len(),
            code_addrs.len(),
            allseeds.len()
        );
    }
    if !out_path.is_empty() {
        let mut s = String::with_capacity(allseeds.len() * 32);
        for a in &allseeds {
            s.push_str(&format!("0x{:08x} {}\n", a, name));
        }
        std::fs::write(&out_path, s).map_err(|e| format!("{}: {}", out_path, e))?;
    }
    Ok(())
}

/// parse_seed(): an absolute address, or an (image, offset) pair.
pub fn parse_seed(token: &str) -> Option<(Option<String>, i64)> {
    let token = token.trim();
    if token.is_empty() || token.starts_with('#') {
        return None;
    }
    if let Some(pos) = token.find('+') {
        let name = token[..pos].trim().to_string();
        let off = &token[pos + 1..];
        return crate::analysis::parse_int_opt(off).map(|v| (Some(name), v));
    }
    crate::analysis::parse_int_opt_hex(token).map(|v| (None, v))
}

/// resolve_seeds(): one image's seeds, both forms, resolved against its base.
pub fn resolve_seeds(path: &str, image_name: &str, text_lo: u32) -> Vec<(u32, Option<String>)> {
    let mut out = Vec::new();
    if path.is_empty() || !Path::new(path).is_file() {
        return out;
    }
    let text = match std::fs::read_to_string(path) {
        Ok(t) => t,
        Err(_) => return out,
    };
    for line in text.lines() {
        let line = line.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let tok = line.split_whitespace().next().unwrap_or("");
        if let Some((name, value)) = parse_seed(tok) {
            match name {
                None => out.push((value as u32, None)),
                Some(n) if n == image_name => {
                    out.push((((text_lo as i64 + value) & 0xFFFF_FFFF) as u32, Some(tok.to_string())))
                }
                _ => {}
            }
        }
    }
    out
}

/// load_static_seeds(): the seeds static_seeds.py wrote for this image.
pub fn load_static_seeds(out_dir: &str, image_name: &str, text_lo: u32, text_hi: u32) -> Vec<u32> {
    let path = format!(
        "{}/gen/seeds/{}.txt",
        crate::fsutil::dirname(&crate::fsutil::abspath(out_dir)),
        image_name
    );
    let mut out = Vec::new();
    for (a, named) in resolve_seeds(&path, image_name, text_lo) {
        if !(a >= text_lo && a < text_hi) {
            if let Some(n) = named {
                println!(
                    "{:<16} seed {} resolves to 0x{:08x}, outside this image code -- dropped",
                    image_name, n, a
                );
            }
            continue;
        }
        out.push(a);
    }
    out
}

/// load_landmarks(): (image, offset) pairs whose purpose is to be read.
pub fn load_landmarks(path: &str) -> Vec<(String, i64, String)> {
    let mut out = Vec::new();
    if path.is_empty() || !Path::new(path).is_file() {
        return out;
    }
    let text = match std::fs::read_to_string(path) {
        Ok(t) => t,
        Err(_) => return out,
    };
    for raw in text.lines() {
        let line = raw.split('#').next().unwrap_or("").trim();
        if line.is_empty() {
            continue;
        }
        let parts: Vec<&str> = line.split_whitespace().collect();
        let parsed = match parse_seed(parts[0]) {
            Some(p) => p,
            None => {
                println!("landmark: cannot parse seed {:?} -- skipped", parts[0]);
                continue;
            }
        };
        let (name, off) = parsed;
        let name = match name {
            Some(n) => n,
            None => {
                println!(
                    "landmark: {:?} is absolute; a landmark must be (<image>+<offset>) or it goes stale on the next relayout -- skipped",
                    parts[0]
                );
                continue;
            }
        };
        let label = if parts.len() > 1 { parts[1].to_string() } else { String::new() };
        out.push((name, off, label));
    }
    out
}

/// load_seeds(): "0xAAAAAAAA name" per line, written by a discovery run.
pub fn load_seeds(path: &str) -> Vec<u32> {
    let mut out = Vec::new();
    if path.is_empty() || !Path::new(path).is_file() {
        return out;
    }
    let text = match std::fs::read_to_string(path) {
        Ok(t) => t,
        Err(_) => return out,
    };
    for line in text.lines() {
        let line = line.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let tok = line.split_whitespace().next().unwrap_or("");
        if let Some(v) = crate::analysis::parse_int_opt_hex(tok) {
            out.push(v as u32);
        }
    }
    out
}
