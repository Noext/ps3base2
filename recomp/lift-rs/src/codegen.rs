// codegen.rs -- recomp/ppu/codegen.py: the Emitter and the driver.
//
// The driver is the Python's main(), in the same order, writing the same files.
// What differs is where the time goes: explore() per entry, the island scan and
// the body of every function run on all cores (par_map), while the file layout,
// the ordering of the walks and every string stay exactly the Python's.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::path::Path;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;

use crate::analysis::{
    branch_target, bo_always, profile_for, Cfg, Function, Image, PROFILE_ALL,
};
use crate::elf::NidDb;
use crate::emit::gen_insn;
use crate::fsutil::{abspath, dirname, join};
use crate::isa::mnemonic;
use crate::json;
use crate::par::par_map;
use crate::seeds;

const NL: &str = "\n";
const HEADER: &str = "#include \"ppu/ops.h\"\n#include \"funcs.h\"\n\n";

pub fn fname(addr: u32) -> String {
    format!("f_{:08x}", addr)
}

pub struct Emitter<'a> {
    img: &'a Image,
    entries: &'a HashSet<u32>,
    import_base: usize,
    image_index: usize,
    text_lo: u32,
}

impl<'a> Emitter<'a> {
    pub fn new(img: &'a Image, entries: &'a HashSet<u32>, import_base: usize, image_index: usize) -> Emitter<'a> {
        Emitter { img, entries, import_base, image_index, text_lo: img.text_lo }
    }

    fn call(&self, target: u32, ret: u32) -> String {
        if let Some(idx) = self.img.stubs.get(&target) {
            return format!(
                "ctx.lr = 0x{:x}; ppu::call_import(ctx, base, {});",
                ret,
                self.import_base + idx
            );
        }
        if self.entries.contains(&target) {
            return format!("ctx.lr = 0x{:x}; {}(ctx, base);", ret, fname(target));
        }
        format!("ctx.lr = 0x{:x}; ppu::call_indirect(ctx, base, 0x{:x});", ret, target)
    }

    fn jump_out(&self, target: u32, _f: &Function) -> String {
        if let Some(idx) = self.img.stubs.get(&target) {
            return format!(
                "ppu::call_import(ctx, base, {}); return;",
                self.import_base + idx
            );
        }
        if self.entries.contains(&target) {
            return format!("{}(ctx, base); return;", fname(target));
        }
        format!("ppu::call_indirect(ctx, base, 0x{:x}); return;", target)
    }

    fn goto(&self, target: u32, f: &Function) -> String {
        if f.insns.contains(&target) && !(self.entries.contains(&target) && target != f.entry) {
            return format!("goto L_{:x};", target);
        }
        self.jump_out(target, f)
    }

    fn falls_through(&self, w: u32, m: &str) -> bool {
        let op = w >> 26;
        if op == 18 {
            return w & 1 != 0;
        }
        if op == 16 {
            return w & 1 != 0 || !bo_always(w);
        }
        if m == "bclr" || m == "bcctr" {
            return w & 1 != 0 || !bo_always(w);
        }
        if w == 0x7FE0_0008 {
            return false;
        }
        true
    }

    fn control(&self, pc: u32, w: u32, m: &str, f: &Function) -> Option<String> {
        let op = w >> 26;
        if op == 18 {
            let t = branch_target(pc, w).unwrap();
            if w & 1 != 0 {
                return Some(self.call(t, pc.wrapping_add(4)));
            }
            return Some(self.goto(t, f));
        }
        if op == 16 {
            let t = branch_target(pc, w).unwrap();
            let bo = (w >> 21) & 31;
            let bi = (w >> 16) & 31;
            let act = if w & 1 != 0 { self.call(t, pc.wrapping_add(4)) } else { self.goto(t, f) };
            if bo_always(w) && bo & 4 != 0 {
                return Some(act);
            }
            return Some(format!("if (ppu::bc_cond(ctx, {}, {})) {{ {} }}", bo, bi, act));
        }
        if m == "bclr" || m == "bcctr" {
            let bo = (w >> 21) & 31;
            let bi = (w >> 16) & 31;
            let cond = if bo_always(w) && bo & 4 != 0 {
                None
            } else {
                Some(format!("ppu::bc_cond(ctx, {}, {})", bo, bi))
            };
            let act = if m == "bclr" {
                if w & 1 != 0 {
                    format!(
                        "{{ uint64_t t = ctx.lr; ctx.lr = 0x{:x}; ppu::call_indirect(ctx, base, uint32_t(t)); }}",
                        pc.wrapping_add(4)
                    )
                } else {
                    "return;".to_string()
                }
            } else if w & 1 != 0 {
                format!(
                    "ctx.lr = 0x{:x}; ppu::call_indirect(ctx, base, uint32_t(ctx.ctr));",
                    pc.wrapping_add(4)
                )
            } else if let Some(jt) = f.jump_tables.get(&pc) {
                let mut seen: Vec<u32> = jt.targets.clone();
                seen.sort_unstable();
                seen.dedup();
                let cases: Vec<String> = seen
                    .iter()
                    .filter(|t| f.insns.contains(t))
                    .map(|t| format!("case 0x{:x}: goto L_{:x};", t, t))
                    .collect();
                format!(
                    "switch (uint32_t(ctx.ctr)) {{ {} default: ppu::call_indirect(ctx, base, uint32_t(ctx.ctr)); return; }}",
                    cases.join(" ")
                )
            } else {
                "ppu::call_indirect(ctx, base, uint32_t(ctx.ctr)); return;".to_string()
            };
            return Some(match cond {
                Some(c) => format!("if ({}) {{ {} }}", c, act),
                None => act,
            });
        }
        None
    }

    /// Emitter.function: one lifted function as C, plus its unimplemented
    /// mnemonics so the driver can report them once at the end.
    pub fn function(&self, f: &Function) -> (String, Vec<(String, usize)>) {
        let mut insns: Vec<u32> = f.insns.iter().copied().collect();
        insns.sort_unstable();
        let mut labels: HashSet<u32> = HashSet::new();
        labels.insert(f.entry);
        for pc in &insns {
            let w = self.img.word(*pc);
            let op = w >> 26;
            if (op == 16 || op == 18) && w & 1 == 0 {
                if let Some(t) = branch_target(*pc, w) {
                    if f.insns.contains(&t) {
                        labels.insert(t);
                    }
                }
            }
        }
        for jt in f.jump_tables.values() {
            for t in &jt.targets {
                if f.insns.contains(t) {
                    labels.insert(*t);
                }
            }
        }
        let name = fname(f.entry);
        let mut out: Vec<String> = Vec::new();
        out.push(format!("static void {}_body(ppu::Context& ctx, uint8_t* base) {{", name));
        if !insns.is_empty() && insns[0] != f.entry {
            out.push(format!("    goto L_{:x};", f.entry));
        }
        let mut unimpl: Vec<(String, usize)> = Vec::new();
        for n in 0..insns.len() {
            let pc = insns[n];
            let w = self.img.word(pc);
            let m = mnemonic(w);
            if labels.contains(&pc) {
                out.push(format!("L_{:x}:", pc));
            }
            let falls;
            let body = match m.and_then(|m| self.control(pc, w, m, f)) {
                Some(b) => {
                    falls = m.map(|m| self.falls_through(w, m)).unwrap_or(true);
                    b
                }
                None => {
                    let mut b = match m.and_then(|m| gen_insn(m, w)) {
                        Some(b) => b,
                        None => {
                            let key = match m {
                                Some(m) => m.to_string(),
                                None => "None".to_string(),
                            };
                            match unimpl.iter_mut().find(|(k, _)| *k == key) {
                                Some(e) => e.1 += 1,
                                None => unimpl.push((key, 1)),
                            }
                            format!("ppu::unimplemented(ctx, base, 0x{:x}, 0x{:08x}u);", pc, w)
                        }
                    };
                    b = b.replace("PC", &format!("0x{:x}", pc));
                    falls = true;
                    b
                }
            };
            out.push(format!("    {}", body));
            let nxt = pc.wrapping_add(4);
            if falls && (n + 1 >= insns.len() || insns[n + 1] != nxt) {
                if f.insns.contains(&nxt) {
                    out.push(format!("    goto L_{:x};", nxt));
                } else {
                    out.push(format!("    {}", self.jump_out(nxt, f)));
                }
            }
        }
        out.push("}".to_string());
        out.push(format!("void {}(ppu::Context& ctx, uint8_t* base) {{", name));
        out.push(format!(
            "    if (ppu::hook_flags[{}][0x{:x}]) [[unlikely]] {{",
            self.image_index,
            (f.entry.wrapping_sub(self.text_lo)) >> 2
        ));
        out.push(format!("        ppu::hook_call(ctx, base, 0x{:x}, {}_body);", f.entry, name));
        out.push("        return;".to_string());
        out.push("    }".to_string());
        out.push(format!("    {}_body(ctx, base);", name));
        out.push("}".to_string());
        (out.join(NL), unimpl)
    }
}

struct Spec {
    name: String,
    elf: String,
    file: String,
}

struct ImgOut {
    name: String,
    file: String,
    prx: bool,
    text_lo: u32,
    text_hi: u32,
    toc: u32,
    entry: u64,
}

struct ImpOut {
    module: String,
    nid: String,
    name: String,
    image: usize,
}

struct ExpOut {
    module: String,
    nid: String,
    name: String,
    image: usize,
    opd: u32,
    kind: u8,
}

struct RefOut {
    ty: u32,
    addr: u32,
    addend: u32,
}

struct VarOut {
    module: String,
    nid: String,
    name: String,
    image: usize,
    ref_first: usize,
    ref_count: usize,
}

struct LandmarkOut {
    image_name: String,
    label: String,
    symbol: String,
    addr: u32,
    entry: u32,
    offset: u32,
}

/// The code range of an image, from its first 0x400 bytes only: this is the
/// cheap check codegen.py does before the loop, so a stale dynamic seed is
/// reported once instead of per image.
fn header_span(d: &[u8]) -> Option<(u32, u32)> {
    if d.len() < 0x40 || &d[0..4] != b"\x7fELF" {
        return None;
    }
    let be16 = |o: usize| u16::from_be_bytes([d[o], d[o + 1]]);
    let be32 = |o: usize| u32::from_be_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
    let mut b8 = [0u8; 8];
    let be64 = |o: usize| {
        let mut b = [0u8; 8];
        b.copy_from_slice(&d[o..o + 8]);
        u64::from_be_bytes(b)
    };
    let _ = &mut b8;
    let phoff = be64(0x20) as usize;
    let phes = be16(0x36) as usize;
    let phn = be16(0x38) as usize;
    let mut lo: Option<u32> = None;
    let mut hi: Option<u32> = None;
    for i in 0..phn {
        let o = phoff + i * phes;
        if o + 0x30 > d.len() {
            return None;
        }
        let t = be32(o);
        let fl = be32(o + 4);
        let va = be64(o + 0x10) as u32;
        let msz = be64(o + 0x28) as u32;
        if t != 1 || fl & 1 == 0 || msz == 0 {
            continue;
        }
        lo = Some(lo.map(|v| v.min(va)).unwrap_or(va));
        hi = Some(hi.map(|v| v.max(va.wrapping_add(msz))).unwrap_or(va.wrapping_add(msz)));
    }
    Some((lo?, hi?))
}

pub fn codegen_main(args: &[String]) -> Result<(), String> {
    if args.len() < 3 {
        return Err("usage: codegen.py <manifest> <nid_db.json> <out_dir> [chunk_bytes]".to_string());
    }
    let manifest_path = args[0].clone();
    let nid_db_path = args[1].clone();
    let out_dir = args[2].clone();
    let chunk_bytes = args.get(3).map(|s| s.as_str()).unwrap_or("0x19000");

    let cfg = Cfg::from_env(crate::par::default_threads());

    // The NID database: module -> NID -> symbol.
    let nid_json = json::parse_file(&nid_db_path)?;
    let mut nid_map: HashMap<String, HashMap<String, String>> = HashMap::new();
    for (module, table) in nid_json.as_obj() {
        let mut m = HashMap::new();
        for (nid, sym) in table.as_obj() {
            m.insert(nid.clone(), sym.as_str().to_string());
        }
        nid_map.insert(module.clone(), m);
    }
    let nids = NidDb(nid_map);

    let seeds_path = join(&join(&dirname(&abspath(&out_dir)), "gen"), "indirect_seeds.txt");
    let seed_addrs = seeds::load_seeds(&seeds_path);
    if !seed_addrs.is_empty() {
        println!("seeds: {} indirect target(s) from {}", seed_addrs.len(), seeds_path);
    }

    // Landmarks: recomp/landmarks.txt (committed, a property of the module) and
    // <out>/gen/landmarks.txt (scratch, per lift).
    let gen_dir = join(&dirname(&abspath(&out_dir)), "gen");
    let mut landmark_paths: Vec<String> = Vec::new();
    match find_recomp_landmarks() {
        Some(p) => landmark_paths.push(p),
        // codegen.py finds recomp/landmarks.txt from its own file, so it is
        // always there. The binary has to be found by walking up from itself,
        // and a copy outside recomp/ would silently produce a table.cpp without
        // the landmark table: say so instead.
        None => eprintln!(
            "ppu-codegen: recomp/landmarks.txt not found from {} -- the landmark table will be empty",
            std::env::current_exe().map(|p| p.to_string_lossy().to_string()).unwrap_or_default()
        ),
    }
    landmark_paths.push(join(&gen_dir, "landmarks.txt"));
    let mut landmarks: Vec<(String, i64, String)> = Vec::new();
    for lp in &landmark_paths {
        let got = seeds::load_landmarks(lp);
        if !got.is_empty() {
            println!("landmarks: {} from {}", got.len(), lp);
            landmarks.extend(got);
        }
    }

    let root = dirname(&abspath(&manifest_path));
    let manifest_json = json::parse_file(&manifest_path)?;
    let mut manifest: Vec<Spec> = Vec::new();
    for item in manifest_json.as_arr() {
        manifest.push(Spec {
            name: item.get("name").map(|v| v.as_str().to_string()).unwrap_or_default(),
            elf: item.get("elf").map(|v| v.as_str().to_string()).unwrap_or_default(),
            file: item.get("file").map(|v| v.as_str().to_string()).unwrap_or_default(),
        });
    }
    std::fs::create_dir_all(&out_dir).map_err(|e| format!("{}: {}", out_dir, e))?;
    if let Ok(rd) = std::fs::read_dir(&out_dir) {
        for e in rd.flatten() {
            let p = e.path();
            match p.extension().and_then(|x| x.to_str()) {
                Some("cpp") | Some("h") => {
                    let _ = std::fs::remove_file(&p);
                }
                _ => {}
            }
        }
    }
    let chunk = crate::analysis::parse_int_opt_hex(chunk_bytes).unwrap_or(0x19000) as u64;
    // The size bound of one generated .cpp, in bytes of C. 0 keeps the Python's
    // grouping exactly (that is what check-parity.sh compares against).
    //
    // 1024 KB is measured, not guessed: every translation unit re-parses funcs.h
    // and ppu/ops.h, which costs 1.65 s before a single line of the file is
    // compiled, so a cap that is too small loses more to headers than it gains in
    // balance (256 KB: 357.5 s against the Python's 325.4 s on R&C 2). At 1 MB the
    // giant function stops sharing its file with thirty others and the critical
    // path becomes the function alone: 256.0 s. See docs/lift-rs.md, "The size of
    // one file".
    let max_file: usize = std::env::var("LIFT_RS_MAX_FILE_KB")
        .ok()
        .and_then(|v| v.trim().parse::<usize>().ok())
        .unwrap_or(1024)
        * 1024;

    let mut all_funcs: Vec<(u32, String)> = Vec::new();
    let mut images: Vec<ImgOut> = Vec::new();
    let mut imports: Vec<ImpOut> = Vec::new();
    let mut exports: Vec<ExpOut> = Vec::new();
    let mut var_refs: Vec<RefOut> = Vec::new();
    let mut var_imports: Vec<VarOut> = Vec::new();
    let mut unimpl: Vec<(String, usize)> = Vec::new();
    let mut resolved_landmarks: Vec<LandmarkOut> = Vec::new();
    // all_spans is keyed by function ENTRY and spans every image, so a later
    // image's function at the same address replaces it: the Python dict does
    // exactly that and the span table is built from it.
    let mut all_spans: BTreeMap<u32, (u32, u32, usize)> = BTreeMap::new();

    let mut image_spans: Vec<(String, u32, u32)> = Vec::new();
    for spec in &manifest {
        let path = join(&root, &spec.elf);
        if !Path::new(&path).exists() {
            continue;
        }
        let mut buf = vec![0u8; 0x400];
        let n = {
            use std::io::Read;
            match std::fs::File::open(&path) {
                Ok(mut f) => f.read(&mut buf).unwrap_or(0),
                Err(_) => 0,
            }
        };
        if let Some((lo, hi)) = header_span(&buf[..n]) {
            image_spans.push((spec.name.clone(), lo, hi));
        }
    }
    if !seed_addrs.is_empty() && !image_spans.is_empty() {
        for a in &seed_addrs {
            if !image_spans.iter().any(|(_, lo, hi)| *lo <= *a && *a < *hi) {
                println!(
                    "dynamic seed 0x{:08x} names no current image -- stale (the modules moved); the discovery loop re-records it at the right base",
                    a
                );
            }
        }
    }

    let tables_path = join(&gen_dir, "switch_tables.toml");
    let manual = crate::analysis::load_switch_tables(&tables_path);
    if !manual.is_empty() {
        println!(
            "switch tables: {} hand-written entr(y/ies) from {}",
            manual.len(),
            tables_path
        );
    }

    for (idx, spec) in manifest.iter().enumerate() {
        let is_title = spec.name == manifest[0].name;
        let profile = if is_title { profile_for(&spec.name, &cfg) } else { PROFILE_ALL };
        let path = join(&root, &spec.elf);
        crate::par::trace(&format!("{}: image load start ({})", spec.name, path));
        let mut img = Image::new(&path, &nids, profile)?;
        crate::par::trace(&format!("{}: image loaded, text 0x{:x}-0x{:x}", spec.name, img.text_lo, img.text_hi));
        for mt in &manual {
            if !img.in_text(mt.bctr) {
                continue;
            }
            let mut targets: Vec<u32> = Vec::new();
            for k in 0..mt.count as u64 {
                match img.elf.read(mt.base as u64 + k * 4, 4) {
                    Some(b) if b.len() >= 4 => {
                        let v = u32::from_be_bytes([b[0], b[1], b[2], b[3]]);
                        if !img.in_text(v) {
                            break;
                        }
                        targets.push(v);
                    }
                    _ => break,
                }
            }
            println!(
                "{:<16} switch table at bctr 0x{:08x}: {} target(s) from 0x{:08x}",
                spec.name,
                mt.bctr,
                targets.len(),
                mt.base
            );
            img.manual_tables.insert(
                mt.bctr,
                crate::analysis::Jt {
                    base: mt.base,
                    count: targets.len(),
                    bound: mt.count,
                    targets,
                    default: None,
                    fn_entry: None,
                    strict_fn: None,
                },
            );
        }

        let static_seeds = if cfg.static_seeds {
            seeds::load_static_seeds(&out_dir, &spec.name, img.text_lo, img.text_hi)
        } else {
            Vec::new()
        };
        let dyn_seeds: Vec<u32> = seed_addrs
            .iter()
            .copied()
            .filter(|a| img.text_lo <= *a && *a < img.text_hi)
            .collect();
        let static_set: HashSet<u32> = static_seeds.iter().copied().collect();
        let mine: Vec<u32> = {
            let mut s: HashSet<u32> = dyn_seeds.iter().copied().collect();
            s.extend(static_set.iter().copied());
            let mut v: Vec<u32> = s.into_iter().collect();
            v.sort_unstable();
            v
        };
        let allow_split: HashSet<u32> = dyn_seeds
            .iter()
            .copied()
            .filter(|a| !static_set.contains(a))
            .collect();
        if !static_seeds.is_empty() {
            println!(
                "{:<16} {:>6} static seed(s), {} dynamic",
                spec.name,
                static_seeds.len(),
                seed_addrs.len()
            );
        }
        let rejected = AtomicUsize::new(0);
        let splits = AtomicUsize::new(0);
        let seen: Mutex<HashSet<String>> = Mutex::new(HashSet::new());
        let name_for_log = spec.name.clone();
        let log = |m: &str| {
            if m.contains("(discovery)") {
                let mut s = seen.lock().unwrap();
                if s.contains(m) {
                    return;
                }
                s.insert(m.to_string());
                splits.fetch_add(1, Ordering::Relaxed);
                println!("{:<16} {}", name_for_log, m);
                return;
            }
            let n = rejected.fetch_add(1, Ordering::Relaxed) + 1;
            if n <= 5 {
                println!("{:<16} {}", name_for_log, m);
            }
        };
        crate::par::trace(&format!("{}: lift start ({} seeds, {} manual tables)", spec.name, mine.len(), img.manual_tables.len()));
        let t_lift = std::time::Instant::now();
        let (funcs, entries) = crate::analysis::lift(&img, &mine, Some(&log), Some(&allow_split), &cfg);
        crate::par::trace(&format!("{}: lift done in {:.3}s, {} functions", spec.name, t_lift.elapsed().as_secs_f64(), funcs.len()));
        if splits.load(Ordering::Relaxed) > 0 {
            println!(
                "{:<16} {} interior seed(s) split a function (discovery)",
                spec.name,
                splits.load(Ordering::Relaxed)
            );
        }
        if rejected.load(Ordering::Relaxed) > 5 {
            println!(
                "{:<16} ... and {} more interior seeds rejected",
                spec.name,
                rejected.load(Ordering::Relaxed) - 5
            );
        }

        let mut spans_img: Vec<(u32, u32, u32)> = funcs
            .iter()
            .filter(|(_, f)| !f.insns.is_empty())
            .map(|(a, f)| (f.min_insn, f.max_insn, *a))
            .collect();
        spans_img.sort_unstable();
        for (lo, hi, entry) in &spans_img {
            all_spans.insert(*entry, (*lo, *hi, idx));
        }
        let mut export_symbols: HashMap<u32, String> = HashMap::new();
        for exp in &img.exports {
            let blob = match img.elf.read(exp.opd as u64, 8) {
                Some(b) if b.len() >= 8 => b,
                _ => continue,
            };
            let code = u32::from_be_bytes([blob[0], blob[1], blob[2], blob[3]]);
            if let Some(n) = &exp.name {
                export_symbols.entry(code).or_insert_with(|| n.clone());
            }
        }
        for (lname, loff, llabel) in &landmarks {
            if *lname != spec.name {
                continue;
            }
            let laddr = ((img.text_lo as i64 + *loff) & 0xFFFF_FFFF) as u32;
            let mut owner = 0u32;
            for (slo, shi, sentry) in &spans_img {
                if *slo <= laddr && laddr <= *shi && *sentry <= laddr {
                    owner = *sentry;
                    break;
                }
            }
            let symbol = export_symbols.get(&owner).cloned().unwrap_or_default();
            let offset = if owner != 0 { laddr - owner } else { 0 };
            println!(
                "{:<16} landmark {} -> 0x{:08x} {}",
                spec.name,
                format!("{}+0x{:x}", lname, loff),
                laddr,
                if owner != 0 {
                    format!(
                        "in {}{}+0x{:x}",
                        if symbol.is_empty() { String::new() } else { format!("{} ", symbol) },
                        format!("f_{:08x}", owner),
                        laddr - owner
                    )
                } else {
                    "NOT IN ANY LIFTED FUNCTION".to_string()
                }
            );
            resolved_landmarks.push(LandmarkOut {
                image_name: spec.name.clone(),
                label: llabel.clone(),
                symbol,
                addr: laddr,
                entry: owner,
                offset,
            });
        }

        let em = Emitter::new(&img, &entries, imports.len(), idx);
        for imp in &img.imports {
            imports.push(ImpOut {
                module: imp.module.clone(),
                nid: imp.nid.clone(),
                name: imp.name.clone().unwrap_or_default(),
                image: idx,
            });
        }
        for exp in &img.exports {
            exports.push(ExpOut {
                module: exp.module.clone(),
                nid: exp.nid.clone(),
                name: exp.name.clone().unwrap_or_default(),
                image: idx,
                opd: exp.opd,
                kind: exp.kind,
            });
        }
        // Data imports go to their own tables, after exports[]: imports[] keeps
        // its order, so import_base + idx in every emitted body keeps its value.
        for v in &img.variable_imports {
            let first = var_refs.len();
            for r in &v.refs {
                var_refs.push(RefOut { ty: r.ty, addr: r.addr, addend: r.addend });
            }
            var_imports.push(VarOut {
                module: v.module.clone(),
                nid: v.nid.clone(),
                name: v.name.clone().unwrap_or_default(),
                image: idx,
                ref_first: first,
                ref_count: v.refs.len(),
            });
        }
        let mut order: Vec<u32> = funcs.keys().copied().collect();
        order.sort_unstable();
        let t_emit = std::time::Instant::now();
        // Every body, once, in address order. The grouping below only decides
        // which file a body lands in -- never how the body is written.
        let bodies = par_map(&order, cfg.threads, |e| em.function(&funcs[e]));
        for (_, un) in &bodies {
            for (k, v) in un {
                match unimpl.iter_mut().find(|(kk, _)| kk == k) {
                    Some(e) => e.1 += v,
                    None => unimpl.push((k.clone(), *v)),
                }
            }
        }
        // Two groupings, and the choice is the whole difference between this
        // lift's files and the Python's:
        //
        //   max_file == 0  the Python's: bucket by (entry - text_lo) / chunk, one
        //                  file per bucket, so the file NUMBER is the guest
        //                  address range. Output-identical to codegen.py.
        //   max_file > 0   bound the emitted size instead: accumulate bodies
        //                  until the next one would push the file past the cap.
        //                  A cut is always BETWEEN two functions, so every body is
        //                  byte for byte the one the Python writes; only the
        //                  distribution into files changes. It exists because the
        //                  Python's buckets put a 1.92 MB function in the same file
        //                  as thirty others, and that file alone is the critical
        //                  path of a 16-core build.
        let mut groups: Vec<(usize, usize, u64)> = Vec::new();
        if max_file == 0 {
            let mut start = 0usize;
            let bucket_of = |e: u32| e.wrapping_sub(img.text_lo) as u64 / chunk;
            for i in 1..=order.len() {
                if i == order.len() || bucket_of(order[i]) != bucket_of(order[i - 1]) {
                    groups.push((start, i, bucket_of(order[start])));
                    start = i;
                }
            }
        } else {
            let mut start = 0usize;
            let mut cur = 0usize;
            for i in 0..order.len() {
                let len = bodies[i].0.len() + 2;
                if i > start && cur + len > max_file {
                    groups.push((start, i, groups.len() as u64));
                    start = i;
                    cur = 0;
                }
                cur += len;
            }
            if start < order.len() {
                groups.push((start, order.len(), groups.len() as u64));
            }
        }
        for (start, end, index) in &groups {
            let mut content = String::with_capacity(HEADER.len() + (end - start) * 512);
            content.push_str(HEADER);
            for i in *start..*end {
                if i > *start {
                    content.push_str(NL);
                    content.push_str(NL);
                }
                content.push_str(&bodies[i].0);
            }
            content.push_str(NL);
            let path = join(&out_dir, &format!("{}_{:03}.cpp", spec.name, index));
            std::fs::write(&path, content).map_err(|e| format!("{}: {}", path, e))?;
        }
        let files = groups.len();
        crate::par::trace(&format!("{}: emit of {} files took {:.3}s", spec.name, files, t_emit.elapsed().as_secs_f64()));
        all_funcs.extend(order.iter().map(|e| (*e, fname(*e))));
        images.push(ImgOut {
            name: spec.name.clone(),
            file: spec.file.clone(),
            prx: !img.exports.is_empty(),
            text_lo: img.text_lo,
            text_hi: img.text_hi,
            toc: img.toc,
            entry: img.elf.entry,
        });
        println!(
            "{:14} functions {:>6} files {:>3} imports {:>4} exports {:>4}",
            spec.name,
            order.len(),
            files,
            img.imports.len(),
            img.exports.len()
        );
    }

    all_funcs.sort();

    // funcs.h
    let mut lines: Vec<String> = vec![
        "#pragma once".to_string(),
        "#include \"ppu/context.h\"".to_string(),
        String::new(),
    ];
    for (_, n) in &all_funcs {
        lines.push(format!("void {}(ppu::Context& ctx, uint8_t* base);", n));
    }
    let mut funcs_h = lines.join(NL);
    funcs_h.push_str(NL);
    let p = join(&out_dir, "funcs.h");
    std::fs::write(&p, funcs_h).map_err(|e| format!("{}: {}", p, e))?;

    // table.cpp
    let mut t: Vec<String> = vec![
        "#include \"ppu/context.h\"".to_string(),
        "#include \"funcs.h\"".to_string(),
        "#include \"runtime/image.h\"".to_string(),
        String::new(),
        "namespace image {".to_string(),
        String::new(),
    ];
    t.push("}  // namespace image".to_string());
    t.push(String::new());
    t.push("namespace ppu {".to_string());
    for (i, im) in images.iter().enumerate() {
        let n = (im.text_hi - im.text_lo + 3) / 4;
        t.push(format!("uint8_t hook_flags_storage_{}[{}] = {{}};", i, n));
    }
    t.push(String::new());
    t.push("extern uint8_t* const hook_flags[] = {".to_string());
    for i in 0..images.len() {
        t.push(format!("    hook_flags_storage_{},", i));
    }
    t.push("};".to_string());
    t.push(format!("extern const uint32_t hook_flag_image_count = {};", images.len()));
    t.push(String::new());
    t.push("}  // namespace ppu".to_string());
    t.push(String::new());
    t.push("namespace image {".to_string());
    t.push("const ImageEntry images[] = {".to_string());
    for im in &images {
        t.push(format!(
            "    {{\"{}\", \"{}\", {}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}}},",
            im.name,
            im.file,
            if im.prx { "true" } else { "false" },
            im.text_lo,
            im.text_hi,
            im.toc,
            im.entry
        ));
    }
    t.push("};".to_string());
    t.push(format!("const uint32_t image_count = {};", images.len()));
    t.push(String::new());
    resolved_landmarks.sort_by_key(|l| l.addr);
    t.push("const LandmarkEntry landmarks[] = {".to_string());
    for l in &resolved_landmarks {
        t.push(format!(
            "    {{\"{}\", \"{}\", \"{}\", 0x{:08x}, 0x{:08x}, 0x{:08x}}},",
            l.image_name, l.label, l.symbol, l.addr, l.entry, l.offset
        ));
    }
    t.push("};".to_string());
    t.push(format!("const uint32_t landmark_count = {};", resolved_landmarks.len()));
    t.push(String::new());
    let mut spans: Vec<(u32, u32, u32, usize)> = all_spans
        .iter()
        .map(|(a, (lo, hi, idx))| (*lo, *hi, *a, *idx))
        .collect();
    spans.sort_unstable();
    t.push("const FunctionSpan function_spans[] = {".to_string());
    for (lo, hi, entry, idx) in &spans {
        t.push(format!("    {{0x{:08x}, 0x{:08x}, 0x{:08x}, {}}},", lo, hi, entry, idx));
    }
    t.push("};".to_string());
    t.push(format!("const uint32_t function_span_count = {};", spans.len()));
    t.push(String::new());
    t.push("const FuncEntry functions[] = {".to_string());
    for (addr, name) in &all_funcs {
        t.push(format!("    {{0x{:x}, {}}},", addr, name));
    }
    t.push("};".to_string());
    t.push(format!("const uint32_t function_count = {};", all_funcs.len()));
    t.push(String::new());
    t.push("const ImportEntry imports[] = {".to_string());
    for imp in &imports {
        t.push(format!(
            "    {{\"{}\", 0x{}u, \"{}\", {}}},",
            imp.module, imp.nid, imp.name, imp.image
        ));
    }
    t.push("};".to_string());
    t.push(format!("const uint32_t import_count = {};", imports.len()));
    t.push(String::new());
    t.push("const ExportEntry exports[] = {".to_string());
    for exp in &exports {
        /* The kind is written only when it is not a function. That keeps every
         * function line byte-identical to a table generated before the field
         * existed -- 1457 lines on the Lego port -- and makes a table diff show
         * exactly the variable entries. */
        let kind = if exp.kind == 0 { String::new() } else { format!(", {}", exp.kind) };
        t.push(format!(
            "    {{\"{}\", 0x{}u, \"{}\", {}, 0x{:x}{}}},",
            exp.module, exp.nid, exp.name, exp.image, exp.opd, kind
        ));
    }
    t.push("};".to_string());
    t.push(format!("const uint32_t export_count = {};", exports.len()));
    t.push(String::new());
    // Data imports, in their own tables. The runtime patches each ref at image
    // load with the address the provider's export entry already carries; nothing
    // here is ever passed to resolve() or call_import().
    // Emitted only when an image actually imports a variable: a title with none
    // then produces a byte-identical table.cpp, which is what keeps the Python
    // parity check alive (check-parity.sh) and makes the non-regression a diff.
    if !var_imports.is_empty() {
        t.push("const ImportVarRef import_var_refs[] = {".to_string());
        for r in &var_refs {
            t.push(format!("    {{{}, 0x{:08x}, {}}},", r.ty, r.addr, r.addend));
        }
        t.push("};".to_string());
        t.push(format!("const uint32_t import_var_ref_count = {};", var_refs.len()));
        t.push(String::new());
        t.push("const ImportVarEntry import_vars[] = {".to_string());
        for v in &var_imports {
            t.push(format!(
                "    {{\"{}\", 0x{}u, \"{}\", {}, {}, {}}},",
                v.module, v.nid, v.name, v.image, v.ref_first, v.ref_count
            ));
        }
        t.push("};".to_string());
        t.push(format!("const uint32_t import_var_count = {};", var_imports.len()));
        t.push(String::new());
    }
    t.push("}".to_string());
    let mut table_cpp = t.join(NL);
    table_cpp.push_str(NL);
    let p = join(&out_dir, "table.cpp");
    std::fs::write(&p, table_cpp).map_err(|e| format!("{}: {}", p, e))?;

    // layout.txt
    let mut layout = String::new();
    for im in &images {
        layout.push_str(&format!("{} 0x{:08x} 0x{:08x}\n", im.name, im.text_lo, im.text_hi));
    }
    let p = join(&out_dir, "layout.txt");
    std::fs::write(&p, layout).map_err(|e| format!("{}: {}", p, e))?;

    println!(
        "total functions {} imports {} exports {}",
        all_funcs.len(),
        imports.len(),
        exports.len()
    );
    unimpl.sort_by(|a, b| b.1.cmp(&a.1));
    println!("unimplemented: {:?}", unimpl);
    if !var_imports.is_empty() {
        println!("variable imports {} refs {}", var_imports.len(), var_refs.len());
    }
    Ok(())
}

/// recomp/landmarks.txt: the committed landmarks sit beside recomp/ppu/, and
/// codegen.py finds them from its own file. The binary lives under
/// recomp/lift-rs, so walk up to the directory that holds them.
fn find_recomp_landmarks() -> Option<String> {
    if let Ok(exe) = std::env::current_exe() {
        let mut d = exe.parent().map(|p| p.to_path_buf());
        for _ in 0..5 {
            match &d {
                Some(dir) => {
                    let cand = dir.join("landmarks.txt");
                    if cand.is_file() {
                        return Some(cand.to_string_lossy().to_string());
                    }
                    d = dir.parent().map(|p| p.to_path_buf());
                }
                None => break,
            }
        }
    }
    let baked = Path::new(env!("CARGO_MANIFEST_DIR")).join("..").join("landmarks.txt");
    if baked.is_file() {
        return Some(baked.to_string_lossy().to_string());
    }
    None
}
