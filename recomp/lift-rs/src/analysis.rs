// analysis.rs -- recomp/ppu/analysis.py, ported statement for statement.
//
// The rule of this file is that a difference from the Python is a bug. Every
// place where the Python relies on behaviour that is easy to lose in a port is
// marked: Python's negative indexing in Image.word, its arbitrary-precision
// shifts, and the set-ordering that does NOT reach the output.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::sync::OnceLock;

use crate::elf::{self, Elf, NidDb};
use crate::isa::mnemonic;
use crate::par::par_map;

pub fn sext(v: i64, bits: u32) -> i64 {
    if v & (1i64 << (bits - 1)) != 0 {
        v - (1i64 << bits)
    } else {
        v
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Rule {
    Tables,
    Rldic,
    TableDispatch,
    Manual,
    Bgtlr,
}

const ALL_RULES: &[Rule] = &[Rule::Tables, Rule::Rldic, Rule::TableDispatch, Rule::Manual, Rule::Bgtlr];
const NO_RULES: &[Rule] = &[];
const MC_RULES: &[Rule] = &[Rule::Tables, Rule::Bgtlr, Rule::Rldic];

#[derive(Clone)]
pub struct Profile {
    pub name: &'static str,
    pub rules: &'static [Rule],
}

impl Profile {
    pub fn has(&self, r: Rule) -> bool {
        self.rules.contains(&r)
    }
}

pub const PROFILE_ALL: Profile = Profile { name: "all", rules: ALL_RULES };
pub const PROFILE_NONE: Profile = Profile { name: "none", rules: NO_RULES };

/// The environment knobs codegen.py honours, read once.
pub struct Cfg {
    pub static_seeds: bool,
    pub no_auto_tables: bool,
    pub table_rules: Option<String>,
    pub threads: usize,
}

impl Cfg {
    pub fn from_env(threads: usize) -> Cfg {
        Cfg {
            static_seeds: std::env::var("PS3BASE_STATIC_SEEDS").map(|v| v != "0").unwrap_or(true),
            no_auto_tables: std::env::var("PS3BASE_NO_AUTO_TABLES").is_ok(),
            table_rules: std::env::var("PS3BASE_TABLE_RULES").ok().filter(|s| !s.is_empty()),
            threads,
        }
    }
}

// An env-selected rule set is a bisecting aid; it is turned into a leaked
// static the first time it is asked for, because everything else about a
// profile is static.
static ENV_PROFILE_CELL: OnceLock<Option<&'static [Rule]>> = OnceLock::new();

fn env_profile(rules: &str) -> Profile {
    let cell = ENV_PROFILE_CELL.get_or_init(|| {
        let list: Vec<Rule> = rules
            .split(',')
            .filter(|r| !r.is_empty())
            .filter_map(|r| match r {
                "tables" => Some(Rule::Tables),
                "rldic" => Some(Rule::Rldic),
                "table_dispatch" => Some(Rule::TableDispatch),
                "manual" => Some(Rule::Manual),
                "bgtlr" => Some(Rule::Bgtlr),
                _ => None,
            })
            .collect();
        Some(Box::leak(list.into_boxed_slice()))
    });
    match *cell {
        Some(r) => Profile { name: "env", rules: r },
        None => PROFILE_NONE,
    }
}

/// analysis.profile_for: the title's rule set, with its environment overrides.
pub fn profile_for(name: &str, cfg: &Cfg) -> Profile {
    if let Some(o) = &cfg.table_rules {
        if o == "all" {
            return PROFILE_ALL;
        }
        if o == "none" {
            return PROFILE_NONE;
        }
        return env_profile(o);
    }
    if name == "rdr" {
        return PROFILE_ALL;
    }
    if name == "mc" || name == "minecraft" {
        return Profile { name: "mc", rules: MC_RULES };
    }
    if name == "gta" {
        return PROFILE_ALL;
    }
    PROFILE_NONE
}

pub struct ImgImport {
    pub module: String,
    pub nid: String,
    pub name: Option<String>,
    pub stub: u32,
}

pub struct ImgExport {
    pub module: String,
    pub nid: String,
    pub name: Option<String>,
    pub opd: u32,
    /// image::ExportKind: 0 function, 1 variable, 2 TLS.
    pub kind: u8,
}

/// A data import of this image: the list of guest words the loader must patch
/// with the address of `module::vnid`. Kept apart from `imports` on purpose --
/// `Image.stubs` maps a CODE address to an import index and is consulted on every
/// `bl`; a variable's ref address is data and never a call target.
pub struct ImgVarImport {
    pub module: String,
    pub nid: String,
    pub name: Option<String>,
    pub refs: Vec<crate::elf::ImportRef>,
}

#[derive(Clone)]
pub struct Jt {
    pub base: u32,
    pub count: usize,
    pub bound: usize,
    pub targets: Vec<u32>,
    pub default: Option<u32>,
    pub fn_entry: Option<u32>,
    pub strict_fn: Option<bool>,
}

pub struct Image {
    pub elf: Elf,
    pub imports: Vec<ImgImport>,
    pub variable_imports: Vec<ImgVarImport>,
    pub stubs: HashMap<u32, usize>,
    pub profile: Profile,
    pub manual_tables: BTreeMap<u32, Jt>,
    pub exports: Vec<ImgExport>,
    pub text_lo: u32,
    pub text_hi: u32,
    pub text_size: usize,
    pub text_off: usize,
    pub text_len: usize,
    pub toc: u32,
    pub opd: Vec<(u32, u32)>,
    /// discover(img) with no seeds, computed at most once (analysis.py memoises
    /// it on the image as _baseline_funcs).
    pub baseline: OnceLock<HashMap<u32, Function>>,
}

impl Image {
    pub fn new(path: &str, nids: &NidDb, profile: Profile) -> Result<Image, String> {
        let elf = Elf::open(path)?;
        let prx = elf::prx_param(&elf);
        let mut imports = Vec::new();
        let mut variable_imports = Vec::new();
        if let Some(p) = &prx {
            for m in elf::imports(&elf, p, nids) {
                for f in m.functions {
                    imports.push(ImgImport { module: m.module.clone(), nid: f.nid, name: f.name, stub: f.stub_target });
                }
                for v in m.variables {
                    variable_imports.push(ImgVarImport {
                        module: m.module.clone(),
                        nid: v.nid,
                        name: v.name,
                        refs: v.refs,
                    });
                }
            }
        }
        let mut stubs: HashMap<u32, usize> = HashMap::new();
        for (i, imp) in imports.iter().enumerate() {
            stubs.insert(imp.stub, i);
        }
        let mut exports: Vec<ImgExport> = Vec::new();
        let (text_lo, text_hi, toc, opd);
        if !elf.shdrs.is_empty() {
            let mut execs: Vec<(u64, u64)> = elf
                .shdrs
                .iter()
                .filter(|s| s.flags & 4 != 0 && s.size != 0)
                .map(|s| (s.addr, s.addr + s.size))
                .collect();
            execs.sort();
            text_lo = execs[0].0 as u32;
            text_hi = execs.iter().map(|e| e.1).max().unwrap() as u32;
            let o = elf::opd(&elf).ok_or_else(|| format!("{}: no OPD section", path))?;
            opd = o.entries;
            toc = opd[0].1;
        } else {
            let seg = elf
                .phdrs
                .iter()
                .find(|p| p.p_type == 1 && p.flags & 1 != 0)
                .ok_or_else(|| format!("{}: no executable segment", path))?;
            text_lo = seg.vaddr as u32;
            text_hi = (seg.vaddr + seg.filesz) as u32;
            let p = prx.as_ref().ok_or_else(|| format!("{}: no prx header", path))?;
            toc = p.toc.ok_or_else(|| format!("{}: no toc", path))?;
            let mut ents = Vec::new();
            for p in &elf.phdrs {
                if p.p_type != 1 || p.flags & 1 != 0 || p.filesz == 0 {
                    continue;
                }
                let blob = &elf.d[p.offset as usize..(p.offset + p.filesz) as usize];
                let mut k = 0usize;
                while k + 8 <= blob.len() {
                    let code = u32::from_be_bytes([blob[k], blob[k + 1], blob[k + 2], blob[k + 3]]);
                    let t = u32::from_be_bytes([blob[k + 4], blob[k + 5], blob[k + 6], blob[k + 7]]);
                    if t == toc && code >= text_lo && code < text_hi && code % 4 == 0 {
                        ents.push((code, t));
                    }
                    k += 4;
                }
            }
            opd = ents;
            if let Some(p) = &prx {
                for m in elf::exports(&elf, p, nids) {
                    for e in m.entries {
                        exports.push(ImgExport { module: m.module.clone(), nid: e.nid, name: e.name, opd: e.addr, kind: e.kind });
                    }
                }
            }
        }
        let text_size = (text_hi - text_lo) as usize;
        let text_off = elf.off(text_lo as u64).ok_or_else(|| format!("{}: text start not mapped", path))?;
        let text_len = text_size.min(elf.d.len() - text_off);
        Ok(Image {
            elf,
            imports,
            variable_imports,
            stubs,
            profile,
            manual_tables: BTreeMap::new(),
            exports,
            text_lo,
            text_hi,
            text_size,
            text_off,
            text_len,
            toc,
            opd,
            baseline: OnceLock::new(),
        })
    }

    #[inline]
    pub fn word(&self, addr: u32) -> u32 {
        let rel = addr.wrapping_sub(self.text_lo) as usize;
        if rel + 4 > self.text_len {
            panic!("Image.word: 0x{:08x} is outside the {} bytes of text", addr, self.text_len);
        }
        let o = self.text_off + rel;
        u32::from_be_bytes([self.elf.d[o], self.elf.d[o + 1], self.elf.d[o + 2], self.elf.d[o + 3]])
    }

    /// Image.word for an address that may fall BEFORE text_lo. Python computes
    /// addr - text_lo and passes it to struct.unpack_from as an offset into the
    /// text slice, so a negative offset counts from the END of the slice. Two
    /// detectors walk indexes below the function entry (analysis.py:443, 567)
    /// and reach text_lo - 4 on a function that starts at the segment base, so
    /// this behaviour is part of the reference, not an accident to fix.
    pub fn word_at(&self, addr: i64) -> u32 {
        let mut rel = addr - self.text_lo as i64;
        if rel < 0 {
            rel += self.text_len as i64;
        }
        if rel < 0 || (rel as usize) + 4 > self.text_len {
            panic!("Image.word_at: 0x{:x} is outside the text slice", addr);
        }
        let o = self.text_off + rel as usize;
        u32::from_be_bytes([self.elf.d[o], self.elf.d[o + 1], self.elf.d[o + 2], self.elf.d[o + 3]])
    }

    #[inline]
    pub fn in_text(&self, addr: u32) -> bool {
        self.text_lo <= addr && addr < self.text_hi && addr % 4 == 0
    }

    pub fn toc_word(&self, disp: i64) -> u32 {
        let addr = (self.toc as i64 + disp) as u32 as u64;
        match self.elf.read(addr, 4) {
            Some(b) if b.len() >= 4 => u32::from_be_bytes([b[0], b[1], b[2], b[3]]),
            _ => 0,
        }
    }
}

pub fn branch_target(pc: u32, w: u32) -> Option<u32> {
    let op = w >> 26;
    if op == 18 {
        let li = sext((w & 0x03FF_FFFC) as i64, 26);
        return Some(if w & 2 != 0 { li as u32 } else { (pc as i64 + li) as u32 });
    }
    if op == 16 {
        let bd = sext((w & 0xFFFC) as i64, 16);
        return Some(if w & 2 != 0 { bd as u32 } else { (pc as i64 + bd) as u32 });
    }
    None
}

pub fn bo_always(w: u32) -> bool {
    ((w >> 21) & 0x14) == 0x14
}

/// jump_table(): recover a PPC switch table from the code preceding a bctr.
pub fn jump_table(img: &Image, bctr: u32, cur_fn: Option<(u32, Option<u32>)>) -> Option<Jt> {
    let start = img.text_lo.max(bctr.saturating_sub(4 * 48));
    let mut window: Vec<(u32, u32)> = Vec::new();
    let mut a = start;
    while a < bctr {
        window.push((a, img.word(a)));
        a += 4;
    }
    if window.is_empty() {
        return None;
    }

    // 1. Bound and default.
    let mut bound: Option<u32> = None;
    let mut default_off: Option<u32> = None;
    if !window.is_empty() {
        let mut i = window.len() as i64 - 1;
        while i >= 0 {
            let (a, w) = window[i as usize];
            let op = w >> 26;
            if op == 10 || op == 11 {
                bound = Some((w & 0xFFFF) + 1);
                let mut j = i as usize + 1;
                while j < window.len() {
                    let (a2, w2) = window[j];
                    if (w2 >> 26) == 16 {
                        default_off = branch_target(a2, w2);
                        break;
                    }
                    if img.profile.has(Rule::Bgtlr)
                        && (w2 >> 26) == 19
                        && ((w2 >> 1) & 0x3FF) == 16
                        && (w2 & 1) == 0
                    {
                        default_off = Some(a2);
                        break;
                    }
                    j += 1;
                }
                let _ = a;
                break;
            }
            i -= 1;
        }
    }

    // 2. Base: lis/addi/addic, or a TOC load.
    let mut base: Option<u32> = None;
    let mut base_reg: Option<u32> = None;
    let mut base_from_toc = false;
    let mut lis_reg: Option<u32> = None;
    let mut lis_val: u32 = 0;
    for (_, w) in &window {
        let w = *w;
        let op = w >> 26;
        if op == 15 && ((w >> 16) & 0x1F) == 0 {
            lis_reg = Some((w >> 21) & 0x1F);
            lis_val = (w & 0xFFFF) << 16;
        } else if (op == 12 || op == 14) && lis_reg.is_some() && ((w >> 21) & 0x1F) == lis_reg.unwrap() {
            base = Some(lis_val.wrapping_add(w & 0xFFFF));
            base_reg = lis_reg;
            base_from_toc = false;
        } else if op == 24 && lis_reg.is_some() && ((w >> 21) & 0x1F) == lis_reg.unwrap() {
            base = Some(lis_val | (w & 0xFFFF));
            base_reg = lis_reg;
            base_from_toc = false;
        } else if op == 32 && ((w >> 16) & 0x1F) == 2 {
            let v = img.toc_word(sext((w & 0xFFFF) as i64, 16));
            if v != 0 {
                base = Some(v);
                base_reg = Some((w >> 21) & 0x1F);
                base_from_toc = true;
            }
        }
    }
    let base = base?;

    let positional = base == bctr.wrapping_add(4);
    let mut run_extent = false;
    if positional {
        bound = Some(4096);
    } else if default_off.is_none() && bound.is_none() {
        if base_from_toc {
            return None;
        }
        bound = Some(4096);
        run_extent = true;
    }
    let bound = match bound {
        Some(b) => b,
        None => 4096,
    };

    let mut scaled = false;
    let mut load_ok = false;
    for (_, w) in &window {
        let w = *w;
        let op = w >> 26;
        if op == 21 && ((w >> 11) & 0x1F) == 2 {
            scaled = true;
        }
        if op == 30 && img.profile.has(Rule::Rldic) && ((w >> 11) & 0x1F) == 2 {
            scaled = true;
        }
        if op == 31 && ((w >> 1) & 0x3FF) == 23 {
            load_ok = true;
        }
        if op == 32 && base_reg.is_some() && ((w >> 16) & 0x1F) == base_reg.unwrap() {
            load_ok = true;
        }
    }
    if !(scaled && load_ok) {
        return None;
    }

    let mut targets: Vec<u32> = Vec::new();
    for i in 0..bound as u64 {
        let addr = base as u64 + i * 4;
        let blob = match img.elf.read(addr, 4) {
            Some(b) if b.len() >= 4 => b,
            _ => break,
        };
        let raw = u32::from_be_bytes([blob[0], blob[1], blob[2], blob[3]]);
        let rel = (base as i64 + sext(raw as i64, 32)) as u32;
        let mut took = false;
        for cand in [raw, rel] {
            if img.in_text(cand) {
                targets.push(cand);
                took = true;
                break;
            }
        }
        if !took {
            break;
        }
    }
    if targets.is_empty() {
        return None;
    }
    if run_extent {
        if targets.len() < 3 {
            return None;
        }
        let lo_t = *targets.iter().min().unwrap();
        let hi_t = *targets.iter().max().unwrap();
        if hi_t - lo_t > 0x4000 {
            return None;
        }
    }
    if let Some((fn_lo, Some(fn_hi))) = cur_fn {
        if targets.iter().any(|t| !(*t >= fn_lo && *t <= fn_hi)) {
            return None;
        }
    }

    Some(Jt { base, count: targets.len(), bound: bound as usize, targets, default: default_off, fn_entry: None, strict_fn: None })
}

/// A switch table base is materialised at function entry and then only read.
fn register_is_table_base(img: &Image, reg: u32, bctr: u32, fn_entry: u32) -> bool {
    let n = (bctr as i64 - fn_entry as i64) / 4 + 2;
    let mut k: i64 = 1;
    while k < n {
        let w = img.word_at(bctr as i64 - 4 * k);
        let op = w >> 26;
        let rt = (w >> 21) & 0x1F;
        k += 1;
        if rt != reg {
            continue;
        }
        if op == 12 || op == 14 || op == 15 || op == 24 {
            return true;
        }
        if op == 32 || op == 34 || op == 36 || op == 37 || op == 40 || op == 42 || op == 44 || op == 46 || op == 47 || op == 31 {
            return false;
        }
    }
    false
}

/// table_dispatch_bctr(): a bctr that dispatches through a shared table register.
pub fn table_dispatch_bctr(img: &Image, bctr: u32, lo_fn: u32, hi_fn: u32) -> Option<Jt> {
    let mut ctr_reg: Option<u32> = None;
    for k in 1..9i64 {
        let w = img.word_at(bctr as i64 - 4 * k);
        if (w >> 26) == 31 && ((w >> 1) & 0x3FF) == 467 {
            ctr_reg = Some((w >> 21) & 0x1F);
            break;
        }
    }
    let ctr_reg = ctr_reg?;
    if ctr_reg == 0 {
        return None;
    }
    let mut base_reg: Option<u32> = None;
    for k in 2..41i64 {
        let w = img.word_at(bctr as i64 - 4 * k);
        if (w >> 26) == 31 && ((w >> 1) & 0x3FF) == 23 && ((w >> 21) & 0x1F) == ctr_reg {
            let cand = (w >> 16) & 0x1F;
            if register_is_table_base(img, cand, bctr, lo_fn) {
                base_reg = Some(cand);
                break;
            }
        }
    }
    let base_reg = base_reg?;
    if base_reg == 0 {
        return None;
    }
    let mut setter: Option<u32> = None;
    let mut a = bctr as i64 - 4;
    while a > lo_fn as i64 - 4 {
        let w = img.word_at(a);
        let op = w >> 26;
        if ((w >> 21) & 0x1F) == base_reg && (op == 12 || op == 14 || op == 15 || op == 24) {
            setter = Some(a as u32);
            break;
        }
        a -= 4;
    }
    let setter = setter?;
    let mut base: Option<u32> = None;
    let mut lis_reg: Option<u32> = None;
    let mut lis_val: u32 = 0;
    let stop = ((setter as u64 + 4).min(hi_fn as u64)) as u32;
    let mut a = lo_fn;
    while a < stop {
        let w = img.word(a);
        let op = w >> 26;
        if op == 15 && ((w >> 16) & 0x1F) == 0 {
            lis_reg = Some((w >> 21) & 0x1F);
            lis_val = (w & 0xFFFF) << 16;
        } else if (op == 12 || op == 14) && lis_reg.is_some() && ((w >> 21) & 0x1F) == lis_reg.unwrap() {
            base = Some(lis_val.wrapping_add(w & 0xFFFF));
        }
        a += 4;
    }
    let base = base?;
    let mut targets: Vec<u32> = Vec::new();
    for k in 0..256u64 {
        let blob = match img.elf.read(base as u64 + k * 4, 4) {
            Some(b) if b.len() >= 4 => b,
            _ => break,
        };
        let v = u32::from_be_bytes([blob[0], blob[1], blob[2], blob[3]]);
        if !img.in_text(v) {
            break;
        }
        targets.push(v);
    }
    if targets.is_empty() {
        return None;
    }
    Some(Jt { base, count: targets.len(), bound: 256, targets, default: None, fn_entry: None, strict_fn: None })
}

pub struct ManualTable {
    pub bctr: u32,
    pub base: u32,
    pub count: usize,
}

/// load_switch_tables(): the TOML subset the file actually uses.
pub fn load_switch_tables(path: &str) -> Vec<ManualTable> {
    let text = match std::fs::read_to_string(path) {
        Ok(t) => t,
        Err(_) => return Vec::new(),
    };
    let mut out: Vec<ManualTable> = Vec::new();
    let mut cur: Option<ManualTable> = None;
    for raw in text.lines() {
        let line = raw.split('#').next().unwrap_or("").trim();
        if line.is_empty() {
            continue;
        }
        if line == "[[table]]" {
            if let Some(c) = cur.take() {
                out.push(c);
            }
            // Each entry accumulates its own keys, as the Python dict does.
            cur = Some(ManualTable { bctr: 0, base: 0, count: 0 });
            continue;
        }
        if cur.is_none() || !line.contains('=') {
            continue;
        }
        let mut it = line.splitn(2, '=');
        let k = it.next().unwrap().trim();
        let v = it.next().unwrap().trim().trim_matches('"');
        let c = cur.as_mut().unwrap();
        if k == "bctr" || k == "base" {
            let n = parse_int_opt(v).unwrap_or(0);
            if k == "bctr" {
                c.bctr = n as u32;
            } else {
                c.base = n as u32;
            }
        } else if k == "count" {
            c.count = parse_int_opt(v).unwrap_or(0) as usize;
        }
    }
    if let Some(c) = cur.take() {
        out.push(c);
    }
    out
}

/// Python's int(s, 0): base from the prefix, sign allowed.
pub fn parse_int_opt(s: &str) -> Option<i64> {
    let s = s.trim();
    let (neg, body) = match s.strip_prefix('-') {
        Some(r) => (true, r),
        None => (false, s.trim_start_matches('+')),
    };
    let v = if let Some(h) = body.strip_prefix("0x").or_else(|| body.strip_prefix("0X")) {
        i64::from_str_radix(h, 16).ok()?
    } else if let Some(o) = body.strip_prefix("0o").or_else(|| body.strip_prefix("0O")) {
        i64::from_str_radix(o, 8).ok()?
    } else if let Some(b) = body.strip_prefix("0b").or_else(|| body.strip_prefix("0B")) {
        i64::from_str_radix(b, 2).ok()?
    } else {
        body.parse::<i64>().ok()?
    };
    Some(if neg { -v } else { v })
}

/// Python's int(s, 16), which accepts a 0x prefix and a sign.
pub fn parse_int_opt_hex(s: &str) -> Option<i64> {
    let s = s.trim();
    let (neg, body) = match s.strip_prefix('-') {
        Some(r) => (true, r),
        None => (false, s.trim_start_matches('+')),
    };
    let body = body.strip_prefix("0x").or_else(|| body.strip_prefix("0X")).unwrap_or(body);
    let v = i64::from_str_radix(body, 16).ok()?;
    Some(if neg { -v } else { v })
}

pub struct Function {
    pub entry: u32,
    pub insns: HashSet<u32>,
    /// min/max of insns, kept as they are inserted: discover() tests every
    /// function against the few new entry addresses each round, and without
    /// this the test walks all 2.2M instructions of the image every round.
    pub min_insn: u32,
    pub max_insn: u32,
    pub calls: HashSet<u32>,
    pub tail_calls: HashSet<u32>,
    pub jump_tables: BTreeMap<u32, Jt>,
    pub indirect_jumps: Vec<u32>,
    pub indirect_calls: u32,
    pub syscalls: Vec<u32>,
    pub errors: Vec<(String, u32, Option<u32>)>,
    pub data: HashSet<u32>,
    pub import_calls: HashSet<u32>,
}

impl Function {
    pub fn new(entry: u32) -> Function {
        Function {
            entry,
            insns: HashSet::new(),
            min_insn: 0,
            max_insn: 0,
            calls: HashSet::new(),
            tail_calls: HashSet::new(),
            jump_tables: BTreeMap::new(),
            indirect_jumps: Vec::new(),
            indirect_calls: 0,
            syscalls: Vec::new(),
            errors: Vec::new(),
            data: HashSet::new(),
            import_calls: HashSet::new(),
        }
    }
}

/// explore(): the control flow of one function, from its entry.
pub fn explore(img: &Image, entry: u32, entries: &HashSet<u32>, cfg: &Cfg) -> Function {
    let mut f = Function::new(entry);
    let mut work: Vec<u32> = vec![entry];
    while let Some(mut pc) = work.pop() {
        loop {
            if f.insns.contains(&pc) {
                break;
            }
            if !img.in_text(pc) {
                f.errors.push(("out_of_text".to_string(), pc, None));
                break;
            }
            if pc != entry && entries.contains(&pc) {
                f.tail_calls.insert(pc);
                break;
            }
            let w = img.word(pc);
            let m = match mnemonic(w) {
                Some(m) => m,
                None => {
                    f.errors.push(("invalid".to_string(), pc, Some(w)));
                    break;
                }
            };
            if f.insns.is_empty() {
                f.min_insn = pc;
                f.max_insn = pc;
            } else {
                f.min_insn = f.min_insn.min(pc);
                f.max_insn = f.max_insn.max(pc);
            }
            f.insns.insert(pc);
            let op = w >> 26;
            if op == 18 {
                let t = branch_target(pc, w).unwrap();
                if img.stubs.contains_key(&t) {
                    f.import_calls.insert(t);
                    if w & 1 != 0 {
                        pc += 4;
                        continue;
                    }
                    break;
                }
                if w & 1 != 0 {
                    f.calls.insert(t);
                    pc += 4;
                    continue;
                }
                if entries.contains(&t) && t != entry {
                    f.tail_calls.insert(t);
                } else {
                    work.push(t);
                }
                break;
            }
            if op == 16 {
                let t = branch_target(pc, w).unwrap();
                if w & 1 != 0 {
                    f.calls.insert(t);
                    pc += 4;
                    continue;
                }
                if entries.contains(&t) && t != entry {
                    f.tail_calls.insert(t);
                } else {
                    work.push(t);
                }
                if bo_always(w) {
                    break;
                }
                pc += 4;
                continue;
            }
            if op == 19 && (m == "bclr" || m == "bcctr") {
                if w & 1 != 0 {
                    f.indirect_calls += 1;
                    pc += 4;
                    continue;
                }
                if m == "bcctr" {
                    let mut jt: Option<Jt> = None;
                    if !cfg.no_auto_tables && img.profile.has(Rule::Tables) {
                        jt = jump_table(img, pc, Some((f.entry, None)));
                    }
                    if jt.is_none() && !cfg.no_auto_tables && img.profile.has(Rule::TableDispatch) {
                        let hi = ((f.entry as u64 + 0x4000).min(img.text_hi as u64)) as u32;
                        jt = table_dispatch_bctr(img, pc, f.entry, hi);
                    }
                    if jt.is_none() && img.profile.has(Rule::Manual) {
                        if let Some(mt) = img.manual_tables.get(&pc) {
                            jt = Some(mt.clone());
                        }
                    }
                    if let Some(j) = &mut jt {
                        j.fn_entry = Some(f.entry);
                    }
                    // A strict_fn table may only case-label instructions this
                    // function actually reached; anything else is a tail call,
                    // and the bctr stays an ordinary indirect jump.
                    if let Some(j) = &jt {
                        if j.strict_fn == Some(true) && j.targets.iter().any(|t| !f.insns.contains(t)) {
                            jt = None;
                        }
                    }
                    if let Some(j) = jt {
                        f.jump_tables.insert(pc, j.clone());
                        for k in 0..j.count as u64 {
                            let a = j.base as u64 + k * 4;
                            if a <= u32::MAX as u64 {
                                f.data.insert(a as u32);
                            }
                        }
                        for t in &j.targets {
                            work.push(*t);
                        }
                    } else {
                        f.indirect_jumps.push(pc);
                    }
                }
                if bo_always(w) {
                    break;
                }
                pc += 4;
                continue;
            }
            if w == 0x4400_0002 {
                f.syscalls.push(pc);
            }
            if w == 0x7FE0_0008 {
                break;
            }
            pc += 4;
        }
    }
    f
}

pub fn is_prologue(w: u32) -> bool {
    (w & 0xFFFF_0003) == 0xF821_0001 || w == 0x7C08_02A6
}

pub fn looks_like_function(img: &Image, a: u32, b: u32) -> bool {
    let mut ws = Vec::new();
    let mut x = a;
    while x < b {
        ws.push(img.word(x));
        x += 4;
    }
    let head = &ws[..ws.len().min(8)];
    if head.iter().any(|w| is_prologue(*w)) {
        return true;
    }
    if !ws.iter().all(|w| mnemonic(*w).is_some()) {
        return false;
    }
    let last_ok = ws.last().map(|w| *w == 0x4E80_0020).unwrap_or(false);
    let bad = ws.iter().any(|w| {
        let field = (w >> 23) & 0xFF;
        (0x70..0x90).contains(&field) && (w & 0xFFFF) == 0
    });
    last_ok && !bad
}

pub type LogFn<'a> = dyn Fn(&str) + Sync + 'a;

/// seeds_outside_functions(): drop seeds inside a function the lift already found.
pub fn seeds_outside_functions(
    img: &Image,
    seeds: &[u32],
    log: Option<&LogFn>,
    allow_split: Option<&HashSet<u32>>,
    cfg: &Cfg,
) -> HashSet<u32> {
    if seeds.is_empty() {
        return HashSet::new();
    }
    let base_funcs = img.baseline.get_or_init(|| {
        let (f, _) = discover(img, &[], None, None, cfg);
        f
    });
    let mut spans: Vec<(u32, u32, u32)> = base_funcs
        .iter()
        .filter(|(_, f)| !f.insns.is_empty())
        .map(|(a, f)| (f.min_insn, f.max_insn, *a))
        .collect();
    spans.sort();
    let starts: Vec<u32> = spans.iter().map(|s| s.0).collect();
    let mut keep: HashSet<u32> = HashSet::new();
    for s in seeds {
        let s = *s;
        let i = starts.partition_point(|x| *x <= s) as i64 - 1;
        let mut inside: Option<u32> = None;
        for j in [i, i - 1] {
            if j >= 0 && (j as usize) < spans.len() {
                let (lo_i, hi_i, a) = spans[j as usize];
                if a != s && lo_i <= s && s <= hi_i {
                    inside = Some(a);
                    break;
                }
            }
        }
        match inside {
            None => {
                keep.insert(s);
            }
            Some(a) => {
                if let Some(allow) = allow_split {
                    if allow.contains(&s) {
                        keep.insert(s);
                        if let Some(l) = log {
                            l(&format!("splitting function 0x{:08x} at 0x{:08x} (discovery)", a, s));
                        }
                        continue;
                    }
                }
                if let Some(l) = log {
                    l(&format!(
                        "seed 0x{:08x} is inside function 0x{:08x} -- rejected (a landing pad, not an entry)",
                        s, a
                    ));
                }
            }
        }
    }
    keep
}

/// discover(): every function reachable from the OPD, plus the seeds.
pub fn discover(
    img: &Image,
    extra: &[u32],
    log: Option<&LogFn>,
    allow_split: Option<&HashSet<u32>>,
    cfg: &Cfg,
) -> (HashMap<u32, Function>, HashSet<u32>) {
    let extra_set = seeds_outside_functions(img, extra, log, allow_split, cfg);
    let mut entries: HashSet<u32> = HashSet::new();
    for (c, _) in &img.opd {
        if img.in_text(*c) {
            entries.insert(*c);
        }
    }
    entries.extend(extra_set.iter().copied());
    let mut funcs: HashMap<u32, Function> = HashMap::new();
    let mut pending: HashSet<u32> = entries.clone();
    let mut round = 0usize;
    while !pending.is_empty() {
        round += 1;
        let mut sorted: Vec<u32> = pending.iter().copied().collect();
        sorted.sort_unstable();
        crate::par::trace(&format!("discover round {}: {} entries, {} explores", round, entries.len(), sorted.len()));
        let t_explore = std::time::Instant::now();
        let found = par_map(&sorted, cfg.threads, |e| explore(img, *e, &entries, cfg));
        crate::par::trace(&format!("discover round {}: explores took {:.3}s", round, t_explore.elapsed().as_secs_f64()));
        for (e, f) in sorted.iter().zip(found.into_iter()) {
            funcs.insert(*e, f);
        }
        let mut new: HashSet<u32> = HashSet::new();
        for f in funcs.values() {
            for t in f.calls.iter().chain(f.tail_calls.iter()) {
                if img.in_text(*t) && !entries.contains(t) {
                    new.insert(*t);
                }
            }
        }
        entries.extend(new.iter().copied());
        // stale = every function whose instructions contain an address that
        // just became an entry, except itself. The extent test rejects almost
        // every function in O(log |new|) without touching its instruction set.
        let mut new_sorted: Vec<u32> = new.iter().copied().collect();
        new_sorted.sort_unstable();
        let mut stale: HashSet<u32> = HashSet::new();
        for (e, f) in funcs.iter() {
            if f.insns.is_empty() {
                continue;
            }
            let mut i = new_sorted.partition_point(|x| *x < f.min_insn);
            while i < new_sorted.len() && new_sorted[i] <= f.max_insn {
                let a = new_sorted[i];
                if a != *e && f.insns.contains(&a) {
                    stale.insert(*e);
                    break;
                }
                i += 1;
            }
        }
        pending = new;
        pending.extend(stale);
    }
    (funcs, entries)
}

/// The union of every instruction and table word a function reached, as a bit
/// per 4-byte word of the code segment. analysis.islands only tests membership.
pub struct Covered {
    pub lo: u32,
    pub bits: Vec<u64>,
}

impl Covered {
    pub fn new(lo: u32, hi: u32) -> Covered {
        let n = ((hi - lo) / 4 + 1) as usize;
        Covered { lo, bits: vec![0u64; (n + 63) / 64] }
    }
    #[inline]
    pub fn insert(&mut self, a: u32) {
        if a < self.lo || (a - self.lo) % 4 != 0 {
            return;
        }
        let i = ((a - self.lo) / 4) as usize;
        let w = i / 64;
        if w < self.bits.len() {
            self.bits[w] |= 1u64 << (i % 64);
        }
    }
    #[inline]
    pub fn contains(&self, a: u32) -> bool {
        if a < self.lo || (a - self.lo) % 4 != 0 {
            return false;
        }
        let i = ((a - self.lo) / 4) as usize;
        let w = i / 64;
        if w >= self.bits.len() {
            return false;
        }
        self.bits[w] & (1u64 << (i % 64)) != 0
    }
}

/// islands(): runs of code-like words no function claimed, at least 16 bytes.
pub fn islands(img: &Image, funcs: &HashMap<u32, Function>, threads: usize) -> (Vec<(u32, u32)>, Covered) {
    // The union is built in parallel over the functions and OR-ed afterwards:
    // 2.2M bit sets a iteration of the island loop is 40 ms of the 60 that the
    // whole scan costs.
    let funcs: Vec<&Function> = funcs.values().collect();
    let chunk = ((funcs.len() + threads * 4 - 1) / (threads * 4).max(1)).max(64);
    let chunks: Vec<&[&Function]> = funcs.chunks(chunk).collect();
    let parts = par_map(&chunks, threads, |c| {
        let mut cov = Covered::new(img.text_lo, img.text_hi);
        for f in c.iter() {
            for i in &f.insns {
                cov.insert(*i);
            }
            for i in &f.data {
                cov.insert(*i);
            }
        }
        cov
    });
    let mut covered = Covered::new(img.text_lo, img.text_hi);
    for p in parts {
        for (i, w) in p.bits.iter().enumerate() {
            covered.bits[i] |= *w;
        }
    }
    let nwords = ((img.text_hi - img.text_lo) / 4) as usize;
    crate::par::trace(&format!("islands: scan {} words over {} functions", nwords, funcs.len()));
    // Classify in parallel, then walk the classes in order: a run is a fact
    // about consecutive words, so the merge has to be sequential, but reading
    // and decoding the words does not.
    let chunk = ((nwords + threads * 4 - 1) / (threads * 4)).max(64);
    let chunks: Vec<(usize, usize)> = (0..nwords).step_by(chunk).map(|s| (s, (s + chunk).min(nwords))).collect();
    let parts = par_map(&chunks, threads, |(s, e)| {
        let mut out: Vec<(u32, u32)> = Vec::new();
        let mut run: Option<(u32, u32)> = None;
        for k in *s..*e {
            let a = img.text_lo + (k as u32) * 4;
            let w = img.word(a);
            if covered.contains(a) || w == 0 || w == 0x6000_0000 {
                if let Some(r) = run.take() {
                    out.push(r);
                }
                continue;
            }
            if mnemonic(w).is_some() {
                run = match run {
                    Some(r) => Some((r.0, a + 4)),
                    None => Some((a, a + 4)),
                };
            } else if let Some(r) = run.take() {
                out.push(r);
            }
        }
        // A run still open at the end of a CHUNK is reported, so the merge below
        // can join it with the run the next chunk starts with. The LAST chunk is
        // the exception: analysis.islands never flushes the run it has open when
        // the scan ends, so a run that reaches text_hi is dropped. That is why
        // the tail of a text segment no function reaches is not an island --
        // reproduced, not fixed: flushing it lifted 345 functions Minecraft's own
        // lift does not contain.
        if *e < nwords {
            if let Some(r) = run.take() {
                out.push(r);
            }
        }
        (out, *s, *e)
    });
    let mut merged: Vec<(u32, u32)> = Vec::new();
    for (runs, _s, _e) in parts {
        for (a, b) in runs {
            match merged.last_mut() {
                Some(last) if last.1 == a => last.1 = b,
                _ => merged.push((a, b)),
            }
        }
    }
    let out: Vec<(u32, u32)> = merged.into_iter().filter(|(a, b)| b - a >= 16).collect();
    (out, covered)
}

/// lift(): every function reachable from the OPD, the seeds, and the unclaimed
/// islands.
pub fn lift(
    img: &Image,
    seeds: &[u32],
    log: Option<&LogFn>,
    allow_split: Option<&HashSet<u32>>,
    cfg: &Cfg,
) -> (HashMap<u32, Function>, HashSet<u32>) {
    let mut seeds_v: Vec<u32> = seeds.to_vec();
    let (mut funcs, mut entries) = discover(img, &seeds_v, log, allow_split, cfg);
    let mut extra: HashSet<u32> = HashSet::new();
    loop {
        let (isl, _) = islands(img, &funcs, cfg.threads);
        let verdicts = par_map(&isl, cfg.threads, |(a, b)| looks_like_function(img, *a, *b));
        let found: HashSet<u32> = isl
            .iter()
            .zip(verdicts.iter())
            .filter(|(_, ok)| **ok)
            .map(|((a, _), _)| *a)
            .filter(|a| !extra.contains(a))
            .collect();
        if found.is_empty() {
            break;
        }
        extra.extend(found.iter().copied());
        seeds_v.extend(found.iter().copied());
        let r = discover(img, &seeds_v, log, allow_split, cfg);
        funcs = r.0;
        entries = r.1;
    }
    (funcs, entries)
}
