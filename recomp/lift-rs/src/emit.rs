// emit.rs -- the instruction translators of recomp/ppu/codegen.py (Fields,
// gen_int, gen_fp, gen_vmx, gen_insn).
//
// Transcribed branch for branch in the Python's order. Where the Python builds
// a string with an f-string, this builds the same string with format!: the
// output is compared byte for byte, so nothing here may be tidied up.

pub fn g(n: u32) -> String {
    format!("ctx.gpr[{}]", n)
}
pub fn fp(n: u32) -> String {
    format!("ctx.fpr[{}]", n)
}
pub fn v(n: u32) -> String {
    format!("ctx.vr[{}]", n)
}
pub fn ra0(n: u32) -> String {
    if n == 0 {
        "0".to_string()
    } else {
        g(n)
    }
}

/// Python's repr() of float(1 << sc), for sc in 0..32. It is a table because
/// repr() switches to exponential form at 1e17 and below 1e-4, and a jump
/// table's scale is always one of these 32 values.
pub const FLOAT_POW: [&str; 32] = [
    "1.0", "2.0", "4.0", "8.0", "16.0", "32.0", "64.0", "128.0", "256.0", "512.0",
    "1024.0", "2048.0", "4096.0", "8192.0", "16384.0", "32768.0", "65536.0", "131072.0",
    "262144.0", "524288.0", "1048576.0", "2097152.0", "4194304.0", "8388608.0",
    "16777216.0", "33554432.0", "67108864.0", "134217728.0", "268435456.0",
    "536870912.0", "1073741824.0", "2147483648.0",
];

/// Python's repr() of 1.0 / (1 << sc), for sc in 0..32.
pub const FLOAT_INV: [&str; 32] = [
    "1.0", "0.5", "0.25", "0.125", "0.0625", "0.03125", "0.015625", "0.0078125",
    "0.00390625", "0.001953125", "0.0009765625", "0.00048828125", "0.000244140625",
    "0.0001220703125", "6.103515625e-05", "3.0517578125e-05", "1.52587890625e-05",
    "7.62939453125e-06", "3.814697265625e-06", "1.9073486328125e-06", "9.5367431640625e-07",
    "4.76837158203125e-07", "2.384185791015625e-07", "1.1920928955078125e-07",
    "5.960464477539063e-08", "2.9802322387695312e-08", "1.4901161193847656e-08",
    "7.450580596923828e-09", "3.725290298461914e-09", "1.862645149230957e-09",
    "9.313225746154785e-10", "4.656612873077393e-10",
];

pub fn sext(v: i64, bits: u32) -> i64 {
    if v & (1i64 << (bits - 1)) != 0 {
        v - (1i64 << bits)
    } else {
        v
    }
}

pub struct Fields {
    pub w: u32,
    pub rt: u32,
    pub ra: u32,
    pub rb: u32,
    pub rc: u32,
    pub rec: u32,
    pub oe: u32,
    pub simm: i64,
    pub uimm: u32,
    pub ds: i64,
    pub mb: u32,
    pub me: u32,
    pub md_sh: u32,
    pub md_mb: u32,
    pub spr: u32,
    pub crfd: u32,
    pub crfs: u32,
    pub l: u32,
    pub bo: u32,
    pub bi: u32,
}

impl Fields {
    pub fn new(w: u32) -> Fields {
        Fields {
            w,
            rt: (w >> 21) & 31,
            ra: (w >> 16) & 31,
            rb: (w >> 11) & 31,
            rc: (w >> 6) & 31,
            rec: w & 1,
            oe: (w >> 10) & 1,
            simm: sext((w & 0xFFFF) as i64, 16),
            uimm: w & 0xFFFF,
            ds: sext((w & 0xFFFC) as i64, 16),
            mb: (w >> 6) & 31,
            me: (w >> 1) & 31,
            md_sh: ((w >> 11) & 31) | (((w >> 1) & 1) << 5),
            md_mb: ((w >> 6) & 31) | (((w >> 5) & 1) << 5),
            spr: ((w >> 16) & 31) | (((w >> 11) & 31) << 5),
            crfd: (w >> 23) & 7,
            crfs: (w >> 18) & 7,
            l: (w >> 21) & 1,
            bo: (w >> 21) & 31,
            bi: (w >> 16) & 31,
        }
    }
}

pub fn rec(f: &Fields, dst: &str) -> String {
    if f.rec != 0 {
        format!(" ppu::cr0(ctx, {});", dst)
    } else {
        String::new()
    }
}

fn ea_d(f: &Fields) -> String {
    format!("uint32_t({} + {})", ra0(f.ra), f.simm)
}
fn ea_ds(f: &Fields) -> String {
    format!("uint32_t({} + {})", ra0(f.ra), f.ds)
}
fn ea_x(f: &Fields) -> String {
    format!("uint32_t({} + {})", ra0(f.ra), g(f.rb))
}
fn ea_du(f: &Fields) -> String {
    format!("uint32_t({} + {})", g(f.ra), f.simm)
}
fn ea_xu(f: &Fields) -> String {
    format!("uint32_t({} + {})", g(f.ra), g(f.rb))
}

/// INT_LOADS: mnemonic -> (load helper, C cast).
fn int_load(m: &str) -> Option<(&'static str, &'static str)> {
    match m {
        "lbz" => Some(("ld8", "uint64_t")),
        "lhz" => Some(("ld16", "uint64_t")),
        "lha" => Some(("ld16", "int16_t")),
        "lwz" => Some(("ld32", "uint64_t")),
        "lwa" => Some(("ld32", "int32_t")),
        "ld" => Some(("ld64", "uint64_t")),
        _ => None,
    }
}

/// INT_STORES: mnemonic -> (store helper, C cast).
fn int_store(m: &str) -> Option<(&'static str, &'static str)> {
    match m {
        "stb" => Some(("st8", "uint8_t")),
        "sth" => Some(("st16", "uint16_t")),
        "stw" => Some(("st32", "uint32_t")),
        "std" => Some(("st64", "uint64_t")),
        _ => None,
    }
}

fn load_expr(fn_: &str, cast: &str, ea: &str) -> String {
    if cast == "uint64_t" {
        format!("uint64_t(ppu::{}(base, {}))", fn_, ea)
    } else {
        format!("uint64_t(int64_t({}(ppu::{}(base, {}))))", cast, fn_, ea)
    }
}

fn pow2_mask(sh: u32) -> u64 {
    if sh >= 64 {
        u64::MAX
    } else {
        (1u64 << sh) - 1
    }
}

pub fn mask64(mb: i64, me: i64) -> u64 {
    let m1 = if mb >= 64 { 0 } else { u64::MAX >> mb };
    let m2 = if 63 - me >= 64 { 0 } else { (u64::MAX << (63 - me)) & u64::MAX };
    if mb <= me {
        m1 & m2
    } else {
        m1 | m2
    }
}

pub fn gen_int(m: &str, f: &Fields) -> Option<String> {
    let (rt, ra, rb) = (f.rt, f.ra, f.rb);
    match m {
        "lbz" | "lhz" | "lha" | "lwz" => {
            let (fn_, cast) = int_load(m).unwrap();
            return Some(format!("{} = {};", g(rt), load_expr(fn_, cast, &ea_d(f))));
        }
        "lbzu" | "lhzu" | "lhau" | "lwzu" => {
            let (fn_, cast) = int_load(&m[..m.len() - 1]).unwrap();
            return Some(format!(
                "{{ uint32_t ea = {}; {} = {}; {} = {} + {}; }}",
                ea_du(f),
                g(rt),
                load_expr(fn_, cast, "ea"),
                g(ra),
                g(ra),
                f.simm
            ));
        }
        "lbzx" | "lhzx" | "lhax" | "lwzx" | "lwax" | "ldx" => {
            let (fn_, cast) = int_load(&m[..m.len() - 1]).unwrap();
            return Some(format!("{} = {};", g(rt), load_expr(fn_, cast, &ea_x(f))));
        }
        "lbzux" | "lhzux" | "lhaux" | "lwzux" | "lwaux" | "ldux" => {
            let (fn_, cast) = int_load(&m[..m.len() - 2]).unwrap();
            return Some(format!(
                "{{ uint32_t ea = {}; {} = {}; {} = {} + {}; }}",
                ea_xu(f),
                g(rt),
                load_expr(fn_, cast, "ea"),
                g(ra),
                g(ra),
                g(rb)
            ));
        }
        "ld" | "lwa" => {
            let (fn_, cast) = int_load(m).unwrap();
            return Some(format!("{} = {};", g(rt), load_expr(fn_, cast, &ea_ds(f))));
        }
        "ldu" => {
            return Some(format!(
                "{{ uint32_t ea = uint32_t({} + {}); {} = ppu::ld64(base, ea); {} = {} + {}; }}",
                g(ra),
                f.ds,
                g(rt),
                g(ra),
                g(ra),
                f.ds
            ));
        }
        "stb" | "sth" | "stw" => {
            let (fn_, cast) = int_store(m).unwrap();
            return Some(format!("ppu::{}(base, {}, {}({}));", fn_, ea_d(f), cast, g(rt)));
        }
        "stbu" | "sthu" | "stwu" => {
            let (fn_, cast) = int_store(&m[..m.len() - 1]).unwrap();
            return Some(format!(
                "{{ uint32_t ea = {}; ppu::{}(base, ea, {}({})); {} = {} + {}; }}",
                ea_du(f),
                fn_,
                cast,
                g(rt),
                g(ra),
                g(ra),
                f.simm
            ));
        }
        "stbx" | "sthx" | "stwx" | "stdx" => {
            let (fn_, cast) = int_store(&m[..m.len() - 1]).unwrap();
            return Some(format!("ppu::{}(base, {}, {}({}));", fn_, ea_x(f), cast, g(rt)));
        }
        "stbux" | "sthux" | "stwux" | "stdux" => {
            let (fn_, cast) = int_store(&m[..m.len() - 2]).unwrap();
            return Some(format!(
                "{{ uint32_t ea = {}; ppu::{}(base, ea, {}({})); {} = {} + {}; }}",
                ea_xu(f),
                fn_,
                cast,
                g(rt),
                g(ra),
                g(ra),
                g(rb)
            ));
        }
        "std" => return Some(format!("ppu::st64(base, {}, {});", ea_ds(f), g(rt))),
        "stdu" => {
            return Some(format!(
                "{{ uint32_t ea = uint32_t({} + {}); ppu::st64(base, ea, {}); {} = {} + {}; }}",
                g(ra),
                f.ds,
                g(rt),
                g(ra),
                g(ra),
                f.ds
            ));
        }
        "lhbrx" => return Some(format!("{} = __builtin_bswap16(ppu::ld16(base, {}));", g(rt), ea_x(f))),
        "lwbrx" => return Some(format!("{} = __builtin_bswap32(ppu::ld32(base, {}));", g(rt), ea_x(f))),
        "ldbrx" => return Some(format!("{} = __builtin_bswap64(ppu::ld64(base, {}));", g(rt), ea_x(f))),
        "sthbrx" => {
            return Some(format!("ppu::st16(base, {}, __builtin_bswap16(uint16_t({})));", ea_x(f), g(rt)))
        }
        "stwbrx" => {
            return Some(format!("ppu::st32(base, {}, __builtin_bswap32(uint32_t({})));", ea_x(f), g(rt)))
        }
        "stdbrx" => return Some(format!("ppu::st64(base, {}, __builtin_bswap64({}));", ea_x(f), g(rt))),
        "lmw" => {
            return Some(format!(
                "{{ uint32_t ea = {}; for (int i = {}; i < 32; i++, ea += 4) ctx.gpr[i] = ppu::ld32(base, ea); }}",
                ea_d(f),
                rt
            ))
        }
        "stmw" => {
            return Some(format!(
                "{{ uint32_t ea = {}; for (int i = {}; i < 32; i++, ea += 4) ppu::st32(base, ea, uint32_t(ctx.gpr[i])); }}",
                ea_d(f),
                rt
            ))
        }
        "lwarx" => return Some(format!("{} = ppu::lwarx(ctx, base, {});", g(rt), ea_x(f))),
        "ldarx" => return Some(format!("{} = ppu::ldarx(ctx, base, {});", g(rt), ea_x(f))),
        "stwcx." => {
            return Some(format!(
                "ctx.cr[0] = {{0, 0, uint8_t(ppu::stwcx(ctx, base, {}, uint32_t({}))), ctx.xer_so}};",
                ea_x(f),
                g(rt)
            ))
        }
        "stdcx." => {
            return Some(format!(
                "ctx.cr[0] = {{0, 0, uint8_t(ppu::stdcx(ctx, base, {}, {})), ctx.xer_so}};",
                ea_x(f),
                g(rt)
            ))
        }
        "addi" => return Some(format!("{} = {} + {};", g(rt), ra0(ra), f.simm)),
        "addis" => return Some(format!("{} = {} + {};", g(rt), ra0(ra), f.simm << 16)),
        "addic" | "addic." => {
            let mut s = format!(
                "{{ uint64_t a = {}; uint64_t r = a + {}; ctx.xer_ca = r < a; {} = r; }}",
                g(ra),
                f.simm,
                g(rt)
            );
            if m == "addic." {
                s.push_str(&format!(" ppu::cr0(ctx, {});", g(rt)));
            }
            return Some(s);
        }
        "subfic" => {
            return Some(format!(
                "{{ uint64_t a = {}; uint64_t r = uint64_t({}) - a; ctx.xer_ca = a <= uint64_t({}); {} = r; }}",
                g(ra),
                f.simm,
                f.simm,
                g(rt)
            ))
        }
        "mulli" => return Some(format!("{} = uint64_t(int64_t({}) * {});", g(rt), g(ra), f.simm)),
        "ori" | "oris" | "xori" | "xoris" | "andi." | "andis." => {
            let imm: u32 = if m.ends_with("is") || m == "andis." { f.uimm << 16 } else { f.uimm };
            let op = match m.as_bytes()[0] {
                b'o' => "|",
                b'x' => "^",
                _ => "&",
            };
            let mut s = format!("{} = {} {} 0x{:x}ull;", g(ra), g(rt), op, imm);
            if m.starts_with("and") {
                s.push_str(&format!(" ppu::cr0(ctx, {});", g(ra)));
            }
            return Some(s);
        }
        "cmpi" | "cmpli" | "cmp" | "cmpl" => {
            let (a, b, fn_) = match m {
                "cmpi" => {
                    if f.l != 0 {
                        (format!("int64_t({})", g(ra)), format!("{}", f.simm), "cr_set")
                    } else {
                        (format!("int64_t(int32_t({}))", g(ra)), format!("{}", f.simm), "cr_set")
                    }
                }
                "cmpli" => {
                    if f.l != 0 {
                        (g(ra), format!("0x{:x}ull", f.uimm), "cr_setu")
                    } else {
                        (format!("uint64_t(uint32_t({}))", g(ra)), format!("0x{:x}ull", f.uimm), "cr_setu")
                    }
                }
                "cmp" => {
                    if f.l != 0 {
                        (
                            format!("int64_t({})", g(ra)),
                            format!("int64_t({})", g(rb)),
                            "cr_set",
                        )
                    } else {
                        (
                            format!("int64_t(int32_t({}))", g(ra)),
                            format!("int64_t(int32_t({}))", g(rb)),
                            "cr_set",
                        )
                    }
                }
                _ => {
                    if f.l != 0 {
                        (g(ra), g(rb), "cr_setu")
                    } else {
                        (
                            format!("uint64_t(uint32_t({}))", g(ra)),
                            format!("uint64_t(uint32_t({}))", g(rb)),
                            "cr_setu",
                        )
                    }
                }
            };
            return Some(format!("ppu::{}(ctx, {}, {}, {});", fn_, f.crfd, a, b));
        }
        _ => {}
    }

    const OE_BASES: [&str; 16] = [
        "add", "addc", "adde", "addze", "addme", "subf", "subfc", "subfe", "subfze", "subfme", "neg",
        "mullw", "mulld", "divw", "divwu", "divd",
    ];
    const OE_BASES2: [&str; 2] = ["divd", "divdu"];
    let mut base_m: &str = m;
    if m.ends_with('o') {
        let stripped = &m[..m.len() - 1];
        if OE_BASES.contains(&stripped) || OE_BASES2.contains(&stripped) {
            base_m = stripped;
        }
    }
    let oe = base_m != m;

    if matches!(
        base_m,
        "add" | "subf" | "neg" | "addc" | "subfc" | "adde" | "subfe" | "addze" | "subfze" | "addme" | "subfme"
    ) {
        let a = g(ra);
        let b = g(rb);
        let (x, y, ci, ca): (String, String, &str, bool) = match base_m {
            "add" => (a, b, "0", false),
            "subf" => (format!("~{}", a), b, "1", false),
            "neg" => (format!("~{}", a), "0".to_string(), "1", false),
            "addc" => (a, b, "0", true),
            "subfc" => (format!("~{}", a), b, "1", true),
            "adde" => (a, b, "ctx.xer_ca", true),
            "subfe" => (format!("~{}", a), b, "ctx.xer_ca", true),
            "addze" => (a, "0".to_string(), "ctx.xer_ca", true),
            "subfze" => (format!("~{}", a), "0".to_string(), "ctx.xer_ca", true),
            "addme" => (a, "~0ull".to_string(), "ctx.xer_ca", true),
            _ => (format!("~{}", a), "~0ull".to_string(), "ctx.xer_ca", true),
        };
        let mut s = format!(
            "{{ uint64_t x = {}; uint64_t y = {}; uint8_t co; uint64_t r = ppu::add_ca(x, y, {}, co);",
            x, y, ci
        );
        if ca {
            s.push_str(" ctx.xer_ca = co;");
        }
        if oe {
            s.push_str(" ppu::set_ov(ctx, ppu::add_ov(x, y, r));");
        }
        s.push_str(&format!(" {} = r; }}", g(rt)));
        s.push_str(&rec(f, &g(rt)));
        return Some(s);
    }

    if matches!(base_m, "mullw" | "mulld" | "divw" | "divwu" | "divd" | "divdu") {
        let expr = match base_m {
            "mullw" => format!(
                "uint64_t(int64_t(int32_t({})) * int64_t(int32_t({})))",
                g(ra),
                g(rb)
            ),
            "mulld" => format!("{} * {}", g(ra), g(rb)),
            "divw" => format!("ppu::divw({}, {})", g(ra), g(rb)),
            "divwu" => format!("ppu::divwu({}, {})", g(ra), g(rb)),
            "divd" => format!("ppu::divd({}, {})", g(ra), g(rb)),
            _ => format!("ppu::divdu({}, {})", g(ra), g(rb)),
        };
        let mut s = format!("{} = {};", g(rt), expr);
        if oe {
            let ov = match base_m {
                "mullw" => format!(
                    "int64_t({}) != int64_t(int32_t({}))",
                    g(rt),
                    g(rt)
                ),
                "mulld" => "false".to_string(),
                "divw" => format!(
                    "(int32_t({}) == 0 || (int32_t({}) == INT32_MIN && int32_t({}) == -1))",
                    g(rb),
                    g(ra),
                    g(rb)
                ),
                "divwu" => format!("uint32_t({}) == 0", g(rb)),
                "divd" => format!(
                    "({} == 0 || (int64_t({}) == INT64_MIN && int64_t({}) == -1))",
                    g(rb),
                    g(ra),
                    g(rb)
                ),
                _ => format!("{} == 0", g(rb)),
            };
            if base_m.starts_with("div") {
                s = format!("{{ bool ov = {}; {} = {}; ppu::set_ov(ctx, ov); }}", ov, g(rt), expr);
            } else {
                s.push_str(&format!(" ppu::set_ov(ctx, {});", ov));
            }
        }
        s.push_str(&rec(f, &g(rt)));
        return Some(s);
    }

    if matches!(m, "mulhw" | "mulhwu" | "mulhd" | "mulhdu") {
        return Some(format!("{} = ppu::{}({}, {});{}", g(rt), m, g(ra), g(rb), rec(f, &g(rt))));
    }

    let logic: Option<String> = match m {
        "and" => Some(format!("{} & {}", g(rt), g(rb))),
        "andc" => Some(format!("{} & ~{}", g(rt), g(rb))),
        "or" => Some(format!("{} | {}", g(rt), g(rb))),
        "orc" => Some(format!("{} | ~{}", g(rt), g(rb))),
        "xor" => Some(format!("{} ^ {}", g(rt), g(rb))),
        "nand" => Some(format!("~({} & {})", g(rt), g(rb))),
        "nor" => Some(format!("~({} | {})", g(rt), g(rb))),
        "eqv" => Some(format!("~({} ^ {})", g(rt), g(rb))),
        "extsb" => Some(format!("uint64_t(int64_t(int8_t({})))", g(rt))),
        "extsh" => Some(format!("uint64_t(int64_t(int16_t({})))", g(rt))),
        "extsw" => Some(format!("uint64_t(int64_t(int32_t({})))", g(rt))),
        "cntlzw" => Some(format!("uint64_t(std::countl_zero(uint32_t({})))", g(rt))),
        "cntlzd" => Some(format!("uint64_t(std::countl_zero({}))", g(rt))),
        "slw" => Some(format!("ppu::slw({}, {})", g(rt), g(rb))),
        "srw" => Some(format!("ppu::srw({}, {})", g(rt), g(rb))),
        "sld" => Some(format!("ppu::sld({}, {})", g(rt), g(rb))),
        "srd" => Some(format!("ppu::srd({}, {})", g(rt), g(rb))),
        "sraw" => Some(format!("ppu::sraw(ctx, {}, {})", g(rt), g(rb))),
        "srad" => Some(format!("ppu::srad(ctx, {}, {})", g(rt), g(rb))),
        _ => None,
    };
    if let Some(l) = logic {
        return Some(format!("{} = {};{}", g(ra), l, rec(f, &g(ra))));
    }
    if m == "srawi" {
        let sh = f.rb;
        return Some(format!(
            "{{ int32_t v = int32_t({}); ctx.xer_ca = v < 0 && (uint32_t(v) & 0x{:x}u) != 0; {} = uint64_t(int64_t(v >> {})); }}{}",
            g(rt),
            pow2_mask(sh),
            g(ra),
            sh,
            rec(f, &g(ra))
        ));
    }
    if m == "sradi" {
        let sh = f.md_sh;
        return Some(format!(
            "{{ int64_t v = int64_t({}); ctx.xer_ca = v < 0 && (uint64_t(v) & 0x{:x}ull) != 0; {} = uint64_t(v >> {}); }}{}",
            g(rt),
            pow2_mask(sh),
            g(ra),
            sh,
            rec(f, &g(ra))
        ));
    }
    if m == "rlwinm" {
        let mask = format!("0x{:x}ull", mask64((f.mb + 32) as i64, (f.me + 32) as i64));
        return Some(format!("{} = ppu::rotl32({}, {}) & {};{}", g(ra), g(rt), f.rb, mask, rec(f, &g(ra))));
    }
    if m == "rlwnm" {
        let mask = format!("0x{:x}ull", mask64((f.mb + 32) as i64, (f.me + 32) as i64));
        return Some(format!(
            "{} = ppu::rotl32({}, uint32_t({}) & 31) & {};{}",
            g(ra),
            g(rt),
            g(rb),
            mask,
            rec(f, &g(ra))
        ));
    }
    if m == "rlwimi" {
        let mk = mask64((f.mb + 32) as i64, (f.me + 32) as i64);
        return Some(format!(
            "{} = (ppu::rotl32({}, {}) & 0x{:x}ull) | ({} & 0x{:x}ull);{}",
            g(ra),
            g(rt),
            f.rb,
            mk,
            g(ra),
            (!mk) & 0xFFFF_FFFF_FFFF_FFFF,
            rec(f, &g(ra))
        ));
    }
    if matches!(m, "rldicl" | "rldicr" | "rldic" | "rldimi") {
        let sh = f.md_sh;
        let mb = f.md_mb;
        let mk = match m {
            "rldicl" => mask64(mb as i64, 63),
            "rldicr" => mask64(0, mb as i64),
            _ => mask64(mb as i64, 63 - sh as i64),
        };
        if m == "rldimi" {
            return Some(format!(
                "{} = (ppu::rotl64({}, {}) & 0x{:x}ull) | ({} & 0x{:x}ull);{}",
                g(ra),
                g(rt),
                sh,
                mk,
                g(ra),
                (!mk) & 0xFFFF_FFFF_FFFF_FFFF,
                rec(f, &g(ra))
            ));
        }
        return Some(format!("{} = ppu::rotl64({}, {}) & 0x{:x}ull;{}", g(ra), g(rt), sh, mk, rec(f, &g(ra))));
    }
    if m == "rldcl" || m == "rldcr" {
        let mb = f.md_mb;
        let mk = if m == "rldcl" { mask64(mb as i64, 63) } else { mask64(0, mb as i64) };
        return Some(format!(
            "{} = ppu::rotl64({}, uint32_t({}) & 63) & 0x{:x}ull;{}",
            g(ra),
            g(rt),
            g(rb),
            mk,
            rec(f, &g(ra))
        ));
    }

    if m == "mfspr" {
        if f.spr == 8 {
            return Some(format!("{} = ctx.lr;", g(rt)));
        }
        if f.spr == 9 {
            return Some(format!("{} = ctx.ctr;", g(rt)));
        }
        if f.spr == 1 {
            return Some(format!("{} = ppu::xer_get(ctx);", g(rt)));
        }
        if f.spr == 256 {
            return Some(format!("{} = 0;", g(rt)));
        }
        if f.spr == 268 || f.spr == 269 {
            return Some(format!(
                "{} = {};",
                g(rt),
                if f.spr == 268 { "ppu::timebase()" } else { "ppu::timebase() >> 32" }
            ));
        }
        return None;
    }
    if m == "mtspr" {
        if f.spr == 8 {
            return Some(format!("ctx.lr = {};", g(rt)));
        }
        if f.spr == 9 {
            return Some(format!("ctx.ctr = {};", g(rt)));
        }
        if f.spr == 1 {
            return Some(format!("ppu::xer_put(ctx, {});", g(rt)));
        }
        if f.spr == 256 {
            return Some(";".to_string());
        }
        return None;
    }
    if m == "mftb" {
        return Some(format!(
            "{} = {};",
            g(rt),
            if f.spr == 268 { "ppu::timebase()" } else { "ppu::timebase() >> 32" }
        ));
    }
    if m == "mfcr" {
        if (f.w >> 20) & 1 != 0 {
            let fxm = (f.w >> 12) & 0xFF;
            let mut mk: u32 = 0;
            for i in 0..8 {
                if fxm & (0x80 >> i) != 0 {
                    mk |= 0xF << (28 - 4 * i);
                }
            }
            return Some(format!("{} = ppu::cr_get(ctx) & 0x{:x}u;", g(rt), mk));
        }
        return Some(format!("{} = ppu::cr_get(ctx);", g(rt)));
    }
    if m == "mtcrf" {
        return Some(format!(
            "ppu::cr_put(ctx, 0x{:x}, uint32_t({}));",
            (f.w >> 12) & 0xFF,
            g(rt)
        ));
    }
    if m == "mcrf" {
        return Some(format!("ctx.cr[{}] = ctx.cr[{}];", f.crfd, f.crfs));
    }
    if matches!(
        m,
        "crand" | "cror" | "crxor" | "crnand" | "crnor" | "creqv" | "crandc" | "crorc"
    ) {
        let a = format!("ppu::crbit(ctx, {})", f.ra);
        let b = format!("ppu::crbit(ctx, {})", f.rb);
        let e = match m {
            "crand" => format!("{} && {}", a, b),
            "cror" => format!("{} || {}", a, b),
            "crxor" => format!("{} != {}", a, b),
            "crnand" => format!("!({} && {})", a, b),
            "crnor" => format!("!({} || {})", a, b),
            "creqv" => format!("{} == {}", a, b),
            "crandc" => format!("{} && !{}", a, b),
            _ => format!("{} || !{}", a, b),
        };
        return Some(format!("ppu::crbit_set(ctx, {}, {});", f.rt, e));
    }
    if m == "sync" {
        return Some(
            if !(f.l != 0 && (f.w >> 21) & 3 == 1) {
                "std::atomic_thread_fence(std::memory_order_seq_cst);".to_string()
            } else {
                "std::atomic_thread_fence(std::memory_order_acq_rel);".to_string()
            },
        );
    }
    if m == "eieio" {
        return Some("std::atomic_thread_fence(std::memory_order_release);".to_string());
    }
    if m == "isync" {
        return Some("std::atomic_thread_fence(std::memory_order_acquire);".to_string());
    }
    if matches!(m, "dcbt" | "dcbtst" | "dcbst" | "dcbf" | "icbi") {
        return Some(";".to_string());
    }
    if m == "dcbz" {
        return Some(format!("ppu::dcbz(base, {});", ea_x(f)));
    }
    if matches!(m, "tw" | "twi" | "td" | "tdi") {
        let to = f.rt;
        let b = if m.ends_with('i') { format!("{}", f.simm) } else { g(f.rb) };
        let (a, b2, ua, ub);
        if m.starts_with("tw") {
            a = format!("int32_t({})", g(ra));
            b2 = format!("int32_t({})", b);
            ua = format!("uint32_t({})", g(ra));
            ub = format!("uint32_t({})", b);
        } else {
            a = format!("int64_t({})", g(ra));
            b2 = format!("int64_t({})", b);
            ua = g(ra);
            ub = format!("uint64_t({})", b);
        }
        if to == 31 {
            return Some("ppu::trap(ctx, base, PC);".to_string());
        }
        let mut conds: Vec<String> = Vec::new();
        if to & 16 != 0 {
            conds.push(format!("{} < {}", a, b2));
        }
        if to & 8 != 0 {
            conds.push(format!("{} > {}", a, b2));
        }
        if to & 4 != 0 {
            conds.push(format!("{} == {}", a, b2));
        }
        if to & 2 != 0 {
            conds.push(format!("{} < {}", ua, ub));
        }
        if to & 1 != 0 {
            conds.push(format!("{} > {}", ua, ub));
        }
        if conds.is_empty() {
            return Some(";".to_string());
        }
        return Some(format!("if ({}) ppu::trap(ctx, base, PC);", conds.join(" || ")));
    }
    if m == "sc" {
        return Some("ctx.cia = PC; ppu::syscall(ctx, base);".to_string());
    }
    if m == "mfmsr" {
        return Some(format!("{} = 0x8000000000000000ull;", g(rt)));
    }
    None
}

pub fn gen_fp(m: &str, f: &Fields) -> Option<String> {
    let (d, a, b, c) = (f.rt, f.ra, f.rb, f.rc);
    match m {
        "lfs" | "lfd" => {
            return Some(format!(
                "{} = ppu::ldf{}(base, {});",
                fp(d),
                if m == "lfs" { "32" } else { "64" },
                ea_d(f)
            ))
        }
        "lfsu" | "lfdu" => {
            return Some(format!(
                "{{ uint32_t ea = {}; {} = ppu::ldf{}(base, ea); {} = {} + {}; }}",
                ea_du(f),
                fp(d),
                if m == "lfsu" { "32" } else { "64" },
                g(a),
                g(a),
                f.simm
            ))
        }
        "lfsx" | "lfdx" => {
            return Some(format!(
                "{} = ppu::ldf{}(base, {});",
                fp(d),
                if m == "lfsx" { "32" } else { "64" },
                ea_x(f)
            ))
        }
        "lfsux" | "lfdux" => {
            return Some(format!(
                "{{ uint32_t ea = {}; {} = ppu::ldf{}(base, ea); {} = {} + {}; }}",
                ea_xu(f),
                fp(d),
                if m == "lfsux" { "32" } else { "64" },
                g(a),
                g(a),
                g(b)
            ))
        }
        "stfs" | "stfd" => {
            return Some(format!(
                "ppu::stf{}(base, {}, {});",
                if m == "stfs" { "32" } else { "64" },
                ea_d(f),
                fp(d)
            ))
        }
        "stfsu" | "stfdu" => {
            return Some(format!(
                "{{ uint32_t ea = {}; ppu::stf{}(base, ea, {}); {} = {} + {}; }}",
                ea_du(f),
                if m == "stfsu" { "32" } else { "64" },
                fp(d),
                g(a),
                g(a),
                f.simm
            ))
        }
        "stfsx" | "stfdx" => {
            return Some(format!(
                "ppu::stf{}(base, {}, {});",
                if m == "stfsx" { "32" } else { "64" },
                ea_x(f),
                fp(d)
            ))
        }
        "stfsux" | "stfdux" => {
            return Some(format!(
                "{{ uint32_t ea = {}; ppu::stf{}(base, ea, {}); {} = {} + {}; }}",
                ea_xu(f),
                if m == "stfsux" { "32" } else { "64" },
                fp(d),
                g(a),
                g(a),
                g(b)
            ))
        }
        "stfiwx" => return Some(format!("ppu::st32(base, {}, uint32_t(ppu::f2u({})));", ea_x(f), fp(d))),
        _ => {}
    }
    let (aa, bb, cc) = (fp(a), fp(b), fp(c));
    let s: Option<String> = match m {
        "fadd" => Some(format!("ppu::fnan({} + {}, {}, {})", aa, bb, aa, bb)),
        "fsub" => Some(format!("ppu::fnan({} - {}, {}, {})", aa, bb, aa, bb)),
        "fmul" => Some(format!("ppu::fnan({} * {}, {}, {})", aa, cc, aa, cc)),
        "fdiv" => Some(format!("ppu::fnan({} / {}, {}, {})", aa, bb, aa, bb)),
        "fadds" => Some(format!("ppu::frsp(ppu::fnan({} + {}, {}, {}))", aa, bb, aa, bb)),
        "fsubs" => Some(format!("ppu::frsp(ppu::fnan({} - {}, {}, {}))", aa, bb, aa, bb)),
        "fmuls" => Some(format!("ppu::frsp(ppu::fnan({} * {}, {}, {}))", aa, cc, aa, cc)),
        "fdivs" => Some(format!("ppu::frsp(ppu::fnan({} / {}, {}, {}))", aa, bb, aa, bb)),
        "fsqrt" => Some(format!("ppu::fnan(std::sqrt({}), {})", bb, bb)),
        "fsqrts" => Some(format!("ppu::frsp(ppu::fnan(std::sqrt({}), {}))", bb, bb)),
        "fmadd" => Some(format!("ppu::fnan(std::fma({}, {}, {}), {}, {}, {})", aa, cc, bb, aa, bb, cc)),
        "fmsub" => Some(format!("ppu::fnan(std::fma({}, {}, -{}), {}, {}, {})", aa, cc, bb, aa, bb, cc)),
        "fnmadd" => Some(format!("ppu::fneg_r(std::fma({}, {}, {}), {}, {}, {})", aa, cc, bb, aa, bb, cc)),
        "fnmsub" => Some(format!("ppu::fneg_r(std::fma({}, {}, -{}), {}, {}, {})", aa, cc, bb, aa, bb, cc)),
        "fmadds" => Some(format!(
            "ppu::frsp(ppu::fnan(std::fma({}, {}, {}), {}, {}, {}))",
            aa, cc, bb, aa, bb, cc
        )),
        "fmsubs" => Some(format!(
            "ppu::frsp(ppu::fnan(std::fma({}, {}, -{}), {}, {}, {}))",
            aa, cc, bb, aa, bb, cc
        )),
        "fnmadds" => Some(format!(
            "ppu::frsp(ppu::fneg_r(std::fma({}, {}, {}), {}, {}, {}))",
            aa, cc, bb, aa, bb, cc
        )),
        "fnmsubs" => Some(format!(
            "ppu::frsp(ppu::fneg_r(std::fma({}, {}, -{}), {}, {}, {}))",
            aa, cc, bb, aa, bb, cc
        )),
        "fsel" => Some(format!("ppu::fsel({}, {}, {})", aa, cc, bb)),
        "fres" => Some(format!("ppu::frsp(ppu::fres({}))", bb)),
        "frsqrte" => Some(format!("ppu::frsqrte({})", bb)),
        "frsp" => Some(format!("ppu::frsp({})", bb)),
        "fmr" => Some(bb.clone()),
        "fneg" => Some(format!("ppu::u2f(ppu::f2u({}) ^ 0x8000000000000000ull)", bb)),
        "fabs" => Some(format!("ppu::u2f(ppu::f2u({}) & 0x7FFFFFFFFFFFFFFFull)", bb)),
        "fnabs" => Some(format!("ppu::u2f(ppu::f2u({}) | 0x8000000000000000ull)", bb)),
        "fctiw" => Some(format!("ppu::fctiw({}, false)", bb)),
        "fctiwz" => Some(format!("ppu::fctiw({}, true)", bb)),
        "fctid" => Some(format!("ppu::fctid({}, false)", bb)),
        "fctidz" => Some(format!("ppu::fctid({}, true)", bb)),
        "fcfid" => Some(format!("ppu::fcfid({})", bb)),
        _ => None,
    };
    if let Some(s) = s {
        let mut out = format!("{} = {};", fp(d), s);
        if f.rec != 0 {
            out.push_str(
                " ctx.cr[1] = {uint8_t(ctx.fpscr >> 31 & 1), uint8_t(ctx.fpscr >> 30 & 1), uint8_t(ctx.fpscr >> 29 & 1), uint8_t(ctx.fpscr >> 28 & 1)};",
            );
        }
        return Some(out);
    }
    if m == "fcmpu" || m == "fcmpo" {
        return Some(format!("ppu::fcmp(ctx, {}, {}, {});", f.crfd, fp(a), fp(b)));
    }
    if m == "mffs" {
        return Some(format!("{} = ppu::u2f(ctx.fpscr);", fp(d)));
    }
    if m == "mtfsf" {
        let fm = (f.w >> 17) & 0xFF;
        let mut mk: u32 = 0;
        for i in 0..8 {
            if fm & (0x80 >> i) != 0 {
                mk |= 0xF << (28 - 4 * i);
            }
        }
        return Some(format!(
            "ctx.fpscr = (ctx.fpscr & ~0x{:x}u) | (uint32_t(ppu::f2u({})) & 0x{:x}u);",
            mk,
            fp(b),
            mk
        ));
    }
    if m == "mtfsfi" {
        let fld = f.crfd;
        let imm = (f.w >> 12) & 15;
        let sh = 28 - 4 * fld;
        return Some(format!(
            "ctx.fpscr = (ctx.fpscr & ~(0xFu << {})) | (0x{:x}u << {});",
            sh, imm, sh
        ));
    }
    if m == "mtfsb0" || m == "mtfsb1" {
        let bit = 31 - f.rt;
        return Some(if m == "mtfsb0" {
            format!("ctx.fpscr = ctx.fpscr & ~(1u << {});", bit)
        } else {
            format!("ctx.fpscr = ctx.fpscr | (1u << {});", bit)
        });
    }
    if m == "mcrfs" {
        let sh = 28 - 4 * f.crfs;
        return Some(format!(
            "{{ uint32_t n = ctx.fpscr >> {} & 15; ctx.cr[{}] = {{uint8_t(n >> 3 & 1), uint8_t(n >> 2 & 1), uint8_t(n >> 1 & 1), uint8_t(n & 1)}}; }}",
            sh, f.crfd
        ));
    }
    None
}

fn vx_float(m: &str, a: &str, b: &str) -> Option<String> {
    let s = match m {
        "vaddfp" => format!("_mm_add_ps(ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf))", a, b),
        "vsubfp" => format!("_mm_sub_ps(ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf))", a, b),
        "vmaxfp" => format!("ppu::vmax(ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf))", a, b),
        "vminfp" => format!("ppu::vmin(ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf))", a, b),
        "vrfin" => format!("_mm_round_ps({}.vf, _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC)", b),
        "vrfiz" => format!("_mm_round_ps({}.vf, _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC)", b),
        "vrfip" => format!("_mm_round_ps({}.vf, _MM_FROUND_TO_POS_INF | _MM_FROUND_NO_EXC)", b),
        "vrfim" => format!("_mm_round_ps({}.vf, _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC)", b),
        _ => return None,
    };
    Some(s)
}

fn vx_int(m: &str) -> Option<&'static str> {
    Some(match m {
        "vaddubm" => "_mm_add_epi8", "vadduhm" => "_mm_add_epi16", "vadduwm" => "_mm_add_epi32",
        "vsububm" => "_mm_sub_epi8", "vsubuhm" => "_mm_sub_epi16", "vsubuwm" => "_mm_sub_epi32",
        "vaddubs" => "_mm_adds_epu8", "vadduhs" => "_mm_adds_epu16", "vaddsbs" => "_mm_adds_epi8",
        "vaddshs" => "_mm_adds_epi16", "vsububs" => "_mm_subs_epu8", "vsubuhs" => "_mm_subs_epu16",
        "vsubsbs" => "_mm_subs_epi8", "vsubshs" => "_mm_subs_epi16", "vmaxub" => "_mm_max_epu8",
        "vmaxuh" => "_mm_max_epu16", "vmaxuw" => "_mm_max_epu32", "vmaxsb" => "_mm_max_epi8",
        "vmaxsh" => "_mm_max_epi16", "vmaxsw" => "_mm_max_epi32", "vminub" => "_mm_min_epu8",
        "vminuh" => "_mm_min_epu16", "vminuw" => "_mm_min_epu32", "vminsb" => "_mm_min_epi8",
        "vminsh" => "_mm_min_epi16", "vminsw" => "_mm_min_epi32", "vavgub" => "_mm_avg_epu8",
        "vavguh" => "_mm_avg_epu16", "vand" => "_mm_and_si128", "vor" => "_mm_or_si128",
        "vxor" => "_mm_xor_si128", "vcmpequb" => "_mm_cmpeq_epi8", "vcmpequh" => "_mm_cmpeq_epi16",
        "vcmpequw" => "_mm_cmpeq_epi32", "vcmpgtsb" => "_mm_cmpgt_epi8",
        "vcmpgtsh" => "_mm_cmpgt_epi16", "vcmpgtsw" => "_mm_cmpgt_epi32",
        _ => return None,
    })
}

pub fn gen_vmx(m: &str, f: &Fields) -> Option<String> {
    let (d, a, b, c) = (v(f.rt), v(f.ra), v(f.rb), v(f.rc));
    let base_m = if m.ends_with('.') { &m[..m.len() - 1] } else { m };
    let dot = m.ends_with('.');
    match m {
        "lvx" | "lvxl" | "lvebx" | "lvehx" | "lvewx" => {
            return Some(format!("{} = ppu::ldv(base, {});", d, ea_x(f)))
        }
        "stvx" | "stvxl" => return Some(format!("ppu::stv(base, {}, {});", ea_x(f), d)),
        "stvebx" => {
            return Some(format!(
                "{{ uint32_t ea = {}; ppu::st8(base, ea, {}.u8[15 - (ea & 15)]); }}",
                ea_x(f),
                d
            ))
        }
        "stvehx" => {
            return Some(format!(
                "{{ uint32_t ea = {} & ~1u; ppu::st16(base, ea, {}.u16[7 - ((ea & 15) >> 1)]); }}",
                ea_x(f),
                d
            ))
        }
        "stvewx" => {
            return Some(format!(
                "{{ uint32_t ea = {} & ~3u; ppu::st32(base, ea, {}.u32[3 - ((ea & 15) >> 2)]); }}",
                ea_x(f),
                d
            ))
        }
        "lvsl" => return Some(format!("{} = ppu::lvsl({});", d, ea_x(f))),
        "lvsr" => return Some(format!("{} = ppu::lvsr({});", d, ea_x(f))),
        "lvlx" | "lvlxl" => return Some(format!("{} = ppu::lvlx(base, {});", d, ea_x(f))),
        "lvrx" | "lvrxl" => return Some(format!("{} = ppu::lvrx(base, {});", d, ea_x(f))),
        "stvlx" | "stvlxl" => return Some(format!("ppu::stvlx(base, {}, {});", ea_x(f), d)),
        "stvrx" | "stvrxl" => return Some(format!("ppu::stvrx(base, {}, {});", ea_x(f), d)),
        _ => {}
    }
    if let Some(fun) = vx_int(base_m) {
        let mut s = format!("{}.vi = {}({}.vi, {}.vi);", d, fun, a, b);
        if dot {
            s.push_str(&format!(" ppu::vcr6(ctx, {}.vi);", d));
        }
        return Some(s);
    }
    if matches!(m, "vcmpgtub" | "vcmpgtuh" | "vcmpgtuw" | "vcmpgtub." | "vcmpgtuh." | "vcmpgtuw.") {
        let (bits, sx) = match base_m.as_bytes()[base_m.len() - 1] {
            b'b' => ("8", "_mm_set1_epi8(int8_t(0x80))".to_string()),
            b'h' => ("16", "_mm_set1_epi16(int16_t(0x8000))".to_string()),
            _ => ("32", "_mm_set1_epi32(int32_t(0x80000000u))".to_string()),
        };
        let mut s = format!(
            "{}.vi = _mm_cmpgt_epi{}(_mm_xor_si128({}.vi, {}), _mm_xor_si128({}.vi, {}));",
            d, bits, a, sx, b, sx
        );
        if dot {
            s.push_str(&format!(" ppu::vcr6(ctx, {}.vi);", d));
        }
        return Some(s);
    }
    if matches!(base_m, "vcmpeqfp" | "vcmpgefp" | "vcmpgtfp") {
        let op = match base_m {
            "vcmpeqfp" => "_mm_cmpeq_ps",
            "vcmpgefp" => "_mm_cmpge_ps",
            _ => "_mm_cmpgt_ps",
        };
        let mut s = format!("{}.vf = {}({}.vf, {}.vf);", d, op, a, b);
        if dot {
            s.push_str(&format!(" ppu::vcr6(ctx, {}.vi);", d));
        }
        return Some(s);
    }
    if base_m == "vcmpbfp" {
        let mut s = format!(
            "{{ __m128 le = _mm_cmple_ps({}.vf, {}.vf); __m128 ge = _mm_cmpge_ps({}.vf, _mm_sub_ps(_mm_setzero_ps(), {}.vf)); {}.vi = _mm_or_si128(_mm_andnot_si128(_mm_castps_si128(le), _mm_set1_epi32(int32_t(0x80000000u))), _mm_andnot_si128(_mm_castps_si128(ge), _mm_set1_epi32(0x40000000))); }}",
            a, b, a, b, d
        );
        if dot {
            s.push_str(&format!(" ctx.cr[6] = {{0, 0, uint8_t(_mm_testz_si128({}.vi, {}.vi)), 0}};", d, d));
        }
        return Some(s);
    }
    if let Some(s) = vx_float(m, &a, &b) {
        let srcs = if matches!(m, "vaddfp" | "vsubfp" | "vmaxfp" | "vminfp") {
            format!("{}.vf, {}.vf, {}.vf", a, b, b)
        } else {
            format!("{}.vf, {}.vf, {}.vf", b, b, b)
        };
        return Some(format!("{}.vf = ppu::vfix(ctx, {}, {});", d, s, srcs));
    }
    if m == "vmaddfp" {
        return Some(format!(
            "{}.vf = ppu::vfix0(ctx, _mm_fmadd_ps(ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf)));",
            d, a, c, b
        ));
    }
    if m == "vnmsubfp" {
        return Some(format!(
            "{}.vf = ppu::vfix0(ctx, _mm_xor_ps(_mm_fmsub_ps(ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf), ppu::vin(ctx, {}.vf)), _mm_castsi128_ps(_mm_set1_epi32(int32_t(0x80000000u)))));",
            d, a, c, b
        ));
    }
    if m == "vexptefp" || m == "vlogefp" {
        return Some(format!(
            "{{ ppu::v128 t = {}; for (int i = 0; i < 4; i++) t.u32[i] = ppu::{}(t.u32[i], ctx.vscr_nj); {} = t; }}",
            b, m, d
        ));
    }
    if m == "vrefp" || m == "vrsqrtefp" {
        let fn_ = if m == "vrefp" { "ppu::vrefp" } else { "ppu::vrsqrtefp" };
        return Some(format!(
            "{{ ppu::v128 t; t.vf = ppu::vin(ctx, {}.vf); for (int i = 0; i < 4; i++) t.f32[i] = {}(t.f32[i]); {}.vf = ppu::vfix(ctx, t.vf, {}.vf, {}.vf, {}.vf); }}",
            b, fn_, d, b, b, b
        ));
    }
    if m == "vandc" {
        return Some(format!("{}.vi = _mm_andnot_si128({}.vi, {}.vi);", d, b, a));
    }
    if m == "vnor" {
        return Some(format!(
            "{}.vi = _mm_xor_si128(_mm_or_si128({}.vi, {}.vi), _mm_set1_epi32(-1));",
            d, a, b
        ));
    }
    if m == "vsel" {
        return Some(format!(
            "{}.vi = _mm_or_si128(_mm_andnot_si128({}.vi, {}.vi), _mm_and_si128({}.vi, {}.vi));",
            d, c, a, c, b
        ));
    }
    if m == "vperm" {
        return Some(format!("{}.vi = ppu::vperm({}.vi, {}.vi, {}.vi);", d, a, b, c));
    }
    if m == "vsldoi" {
        let sh = (f.w >> 6) & 15;
        return Some(if sh != 0 {
            format!("{}.vi = _mm_alignr_epi8({}.vi, {}.vi, {});", d, a, b, 16 - sh)
        } else {
            format!("{} = {};", d, a)
        });
    }
    if m == "vspltw" {
        let i = 3 - (f.ra & 3);
        return Some(format!("{}.vi = _mm_shuffle_epi32({}.vi, {});", d, b, i * 0x55));
    }
    if m == "vsplth" {
        let i = 7 - (f.ra & 7);
        return Some(format!("{}.vi = _mm_set1_epi16(int16_t({}.u16[{}]));", d, b, i));
    }
    if m == "vspltb" {
        let i = 15 - (f.ra & 15);
        return Some(format!("{}.vi = _mm_set1_epi8(int8_t({}.u8[{}]));", d, b, i));
    }
    if matches!(m, "vspltisb" | "vspltish" | "vspltisw") {
        let val = sext(f.ra as i64, 5);
        let wdt = match m {
            "vspltisb" => "8",
            "vspltish" => "16",
            _ => "32",
        };
        return Some(format!("{}.vi = _mm_set1_epi{}({});", d, wdt, val));
    }
    if matches!(m, "vmrghb" | "vmrghh" | "vmrghw" | "vmrglb" | "vmrglh" | "vmrglw") {
        let hl = if m.as_bytes()[4] == b'h' { "hi" } else { "lo" };
        let wdt = match m.as_bytes()[5] {
            b'b' => "8",
            b'h' => "16",
            _ => "32",
        };
        return Some(format!("{}.vi = _mm_unpack{}_epi{}({}.vi, {}.vi);", d, hl, wdt, b, a));
    }
    if m == "vpkswss" {
        return Some(format!("{}.vi = _mm_packs_epi32({}.vi, {}.vi);", d, b, a));
    }
    if m == "vpkshss" {
        return Some(format!("{}.vi = _mm_packs_epi16({}.vi, {}.vi);", d, b, a));
    }
    if m == "vpkswus" {
        return Some(format!("{}.vi = _mm_packus_epi32({}.vi, {}.vi);", d, b, a));
    }
    if m == "vpkshus" {
        return Some(format!("{}.vi = _mm_packus_epi16({}.vi, {}.vi);", d, b, a));
    }
    if m == "vpkuwus" {
        return Some(format!(
            "{}.vi = _mm_packus_epi32(_mm_min_epu32({}.vi, _mm_set1_epi32(0xFFFF)), _mm_min_epu32({}.vi, _mm_set1_epi32(0xFFFF)));",
            d, b, a
        ));
    }
    if m == "vpkuhus" {
        return Some(format!(
            "{}.vi = _mm_packus_epi16(_mm_min_epu16({}.vi, _mm_set1_epi16(0xFF)), _mm_min_epu16({}.vi, _mm_set1_epi16(0xFF)));",
            d, b, a
        ));
    }
    if m == "vpkuwum" {
        return Some(format!(
            "{}.vi = _mm_packus_epi32(_mm_and_si128({}.vi, _mm_set1_epi32(0xFFFF)), _mm_and_si128({}.vi, _mm_set1_epi32(0xFFFF)));",
            d, b, a
        ));
    }
    if m == "vpkuhum" {
        return Some(format!(
            "{}.vi = _mm_packus_epi16(_mm_and_si128({}.vi, _mm_set1_epi16(0xFF)), _mm_and_si128({}.vi, _mm_set1_epi16(0xFF)));",
            d, b, a
        ));
    }
    if matches!(m, "vupkhsb" | "vupkhsh" | "vupklsb" | "vupklsh") {
        let src = if m.as_bytes()[4] == b'h' {
            format!("_mm_srli_si128({}.vi, 8)", b)
        } else {
            format!("{}.vi", b)
        };
        let fn_ = if m.as_bytes()[m.len() - 1] == b'b' {
            "_mm_cvtepi8_epi16"
        } else {
            "_mm_cvtepi16_epi32"
        };
        return Some(format!("{}.vi = {}({});", d, fn_, src));
    }
    if matches!(
        m,
        "vslb" | "vslh" | "vslw" | "vsrb" | "vsrh" | "vsrw" | "vsrab" | "vsrah" | "vsraw" | "vrlb"
            | "vrlh" | "vrlw"
    ) {
        let last = m.as_bytes()[m.len() - 1];
        let (n, cnt, fld) = match last {
            b'b' => (8u32, 16u32, ("u8", "s8", "uint8_t")),
            b'h' => (16, 8, ("u16", "s16", "uint16_t")),
            _ => (32, 4, ("u32", "s32", "uint32_t")),
        };
        let (u, s, t) = fld;
        let op = &m[1..m.len() - 1];
        let e = match op {
            "sl" => format!("{}(x.{}[i] << (y.{}[i] & {}))", t, u, u, n - 1),
            "sr" => format!("{}(x.{}[i] >> (y.{}[i] & {}))", t, u, u, n - 1),
            "sra" => format!("{}(x.{}[i] >> (y.{}[i] & {}))", t, s, u, n - 1),
            _ => format!(
                "{}((x.{}[i] << (y.{}[i] & {})) | (x.{}[i] >> (({} - (y.{}[i] & {})) & {})))",
                t,
                u,
                u,
                n - 1,
                u,
                n,
                u,
                n - 1,
                n - 1
            ),
        };
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < {}; i++) r.{}[i] = {}; {} = r; }}",
            a, b, cnt, u, e, d
        ));
    }
    if m == "vsl" || m == "vsr" {
        let op = if m == "vsl" { "<<" } else { ">>" };
        let inv = if m == "vsl" { ">>" } else { "<<" };
        let (i1, i0) = if m == "vsl" { ("1", "0") } else { ("0", "1") };
        return Some(format!(
            "{{ ppu::v128 x = {}; uint32_t s = {}.u8[0] & 7; if (s) {{ ppu::v128 r; r.u64[{}] = (x.u64[{}] {} s) | (x.u64[{}] {} (64 - s)); r.u64[{}] = x.u64[{}] {} s; {} = r; }} else {} = x; }}",
            a, b, i1, i1, op, i0, inv, i0, i0, op, d, d
        ));
    }
    if m == "vslo" || m == "vsro" {
        let j = if m == "vslo" { "i - int(s)" } else { "i + int(s)" };
        return Some(format!(
            "{{ ppu::v128 x = {}; uint32_t s = ({}.u8[0] >> 3) & 15; ppu::v128 r{{}}; for (int i = 0; i < 16; i++) {{ int j = {}; r.u8[i] = (j >= 0 && j < 16) ? x.u8[j] : 0; }} {} = r; }}",
            a, b, j, d
        ));
    }
    if m == "vcfsx" || m == "vcfux" {
        let sc = f.ra;
        let conv = if m == "vcfsx" {
            format!("_mm_cvtepi32_ps({}.vi)", b)
        } else {
            // codegen.py:601 -- two templates in the Python, one per mnemonic.
            format!(
                "_mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_srli_epi32({}.vi, 16)), _mm_set1_ps(65536.0f)), _mm_cvtepi32_ps(_mm_and_si128({}.vi, _mm_set1_epi32(0xFFFF))))",
                b, b
            )
        };
        return Some(format!(
            "{}.vf = _mm_mul_ps({}, _mm_set1_ps({}f));",
            d,
            conv,
            FLOAT_INV[(sc & 31) as usize]
        ));
    }
    if m == "vctsxs" || m == "vctuxs" {
        let sc = f.ra;
        let p = FLOAT_POW[(sc & 31) as usize];
        if m == "vctsxs" {
            return Some(format!(
                "{{ ppu::v128 t = {}; for (int i = 0; i < 4; i++) {{ double v = double(t.f32[i]) * {}; t.s32[i] = std::isnan(t.f32[i]) ? 0 : v >= 2147483647.0 ? INT32_MAX : v <= -2147483648.0 ? INT32_MIN : int32_t(v); }} {} = t; }}",
                b, p, d
            ));
        }
        return Some(format!(
            "{{ ppu::v128 t = {}; for (int i = 0; i < 4; i++) {{ double v = double(t.f32[i]) * {}; t.u32[i] = std::isnan(t.f32[i]) ? 0 : v >= 4294967295.0 ? UINT32_MAX : v <= 0.0 ? 0 : uint32_t(v); }} {} = t; }}",
            b, p, d
        ));
    }
    if m == "mfvscr" {
        return Some(format!(
            "{}.vi = _mm_set_epi32(0, 0, 0, int32_t(ctx.vscr_nj << 16 | ctx.vscr_sat));",
            d
        ));
    }
    if m == "mtvscr" {
        return Some(format!(
            "ctx.vscr_nj = {}.u32[0] >> 16 & 1; ctx.vscr_sat = {}.u32[0] & 1;",
            b, b
        ));
    }
    if matches!(
        m,
        "vmuloub" | "vmulouh" | "vmulosb" | "vmulosh" | "vmuleub" | "vmuleuh" | "vmulesb" | "vmulesh"
    ) {
        let signed = m.as_bytes()[5] == b's';
        let half = m.as_bytes()[m.len() - 1] == b'h';
        let src = if half {
            if signed { "s16" } else { "u16" }
        } else if signed {
            "s8"
        } else {
            "u8"
        };
        let dst = if half {
            if signed { "s32" } else { "u32" }
        } else if signed {
            "s16"
        } else {
            "u16"
        };
        let cnt = if half { 4 } else { 8 };
        let odd = m.as_bytes()[4] == b'o';
        let idx = if odd { "2 * i" } else { "2 * i + 1" };
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < {}; i++) r.{}[i] = x.{}[{}] * y.{}[{}]; {} = r; }}",
            a, b, cnt, dst, src, idx, src, idx, d
        ));
    }
    if matches!(m, "vmhaddshs" | "vmhraddshs" | "vmladduhm") {
        if m == "vmladduhm" {
            return Some(format!("{}.vi = _mm_add_epi16(_mm_mullo_epi16({}.vi, {}.vi), {}.vi);", d, a, b, c));
        }
        let rnd = if m == "vmhraddshs" { " + 0x4000" } else { "" };
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, z = {}, r; for (int i = 0; i < 8; i++) {{ int32_t v = ((int32_t(x.s16[i]) * y.s16[i]{}) >> 15) + z.s16[i]; r.s16[i] = int16_t(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }} {} = r; }}",
            a, b, c, rnd, d
        ));
    }
    if matches!(m, "vmsumubm" | "vmsummbm" | "vmsumuhm" | "vmsumuhs" | "vmsumshm" | "vmsumshs") {
        let half = m.as_bytes()[6] == b'h';
        let sa = match m {
            "vmsumubm" => "u8",
            "vmsummbm" => "s8",
            "vmsumuhm" | "vmsumuhs" => "u16",
            _ => "s16",
        };
        let sb = match m {
            "vmsumubm" => "u8",
            "vmsummbm" => "u8",
            "vmsumuhm" | "vmsumuhs" => "u16",
            _ => "s16",
        };
        let per = if half { 2 } else { 4 };
        let sat = m.ends_with('s');
        let acc = if sat { "int64_t" } else { "uint32_t" };
        let tail = if sat && m == "vmsumshs" {
            "r.s32[i] = int32_t(s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s);".to_string()
        } else if sat {
            "r.u32[i] = uint32_t(s > UINT32_MAX ? UINT32_MAX : s);".to_string()
        } else {
            "r.u32[i] = uint32_t(s);".to_string()
        };
        let init = if m == "vmsumshs" {
            "int64_t(z.s32[i])".to_string()
        } else if sat {
            "int64_t(z.u32[i])".to_string()
        } else {
            "z.u32[i]".to_string()
        };
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, z = {}, r; for (int i = 0; i < 4; i++) {{ {} s = {}; for (int j = 0; j < {}; j++) s += {}(x.{}[i * {} + j]) * {}(y.{}[i * {} + j]); {} }} {} = r; }}",
            a, b, c, acc, init, per, acc, sa, per, acc, sb, per, tail, d
        ));
    }
    if matches!(m, "vsum4ubs" | "vsum4sbs" | "vsum4shs" | "vsum2sws" | "vsumsws") {
        if m == "vsumsws" {
            return Some(format!(
                "{{ ppu::v128 x = {}, y = {}, r{{}}; int64_t s = y.s32[0]; for (int i = 0; i < 4; i++) s += x.s32[i]; r.s32[0] = int32_t(s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s); {} = r; }}",
                a, b, d
            ));
        }
        if m == "vsum2sws" {
            return Some(format!(
                "{{ ppu::v128 x = {}, y = {}, r{{}}; for (int k = 0; k < 2; k++) {{ int64_t s = int64_t(y.s32[2 * k]) + x.s32[2 * k] + x.s32[2 * k + 1]; r.s32[2 * k] = int32_t(s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s); }} {} = r; }}",
                a, b, d
            ));
        }
        let (src, per) = match m {
            "vsum4ubs" => ("u8", 4),
            "vsum4sbs" => ("s8", 4),
            _ => ("s16", 2),
        };
        if m == "vsum4ubs" {
            return Some(format!(
                "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < 4; i++) {{ uint64_t s = y.u32[i]; for (int j = 0; j < 4; j++) s += x.u8[i * 4 + j]; r.u32[i] = uint32_t(s > UINT32_MAX ? UINT32_MAX : s); }} {} = r; }}",
                a, b, d
            ));
        }
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < 4; i++) {{ int64_t s = y.s32[i]; for (int j = 0; j < {}; j++) s += x.{}[i * {} + j]; r.s32[i] = int32_t(s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s); }} {} = r; }}",
            a, b, per, src, per, d
        ));
    }
    if m == "vaddcuw" || m == "vsubcuw" {
        if m == "vaddcuw" {
            return Some(format!(
                "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < 4; i++) r.u32[i] = uint32_t(uint64_t(x.u32[i]) + y.u32[i] > UINT32_MAX); {} = r; }}",
                a, b, d
            ));
        }
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < 4; i++) r.u32[i] = uint32_t(x.u32[i] >= y.u32[i]); {} = r; }}",
            a, b, d
        ));
    }
    if matches!(
        m,
        "vadduws" | "vaddsws" | "vsubuws" | "vsubsws" | "vavguw" | "vavgsb" | "vavgsh" | "vavgsw"
    ) {
        let (field, body) = match m {
            "vadduws" => ("u32", "uint64_t s = uint64_t(x.u32[i]) + y.u32[i]; r.u32[i] = uint32_t(s > UINT32_MAX ? UINT32_MAX : s);".to_string()),
            "vaddsws" => ("s32", "int64_t s = int64_t(x.s32[i]) + y.s32[i]; r.s32[i] = int32_t(s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s);".to_string()),
            "vsubuws" => ("u32", "r.u32[i] = x.u32[i] > y.u32[i] ? x.u32[i] - y.u32[i] : 0;".to_string()),
            "vsubsws" => ("s32", "int64_t s = int64_t(x.s32[i]) - y.s32[i]; r.s32[i] = int32_t(s > INT32_MAX ? INT32_MAX : s < INT32_MIN ? INT32_MIN : s);".to_string()),
            "vavguw" => ("u32", "r.u32[i] = uint32_t((uint64_t(x.u32[i]) + y.u32[i] + 1) >> 1);".to_string()),
            "vavgsw" => ("s32", "r.s32[i] = int32_t((int64_t(x.s32[i]) + y.s32[i] + 1) >> 1);".to_string()),
            "vavgsh" => ("s16", "r.s16[i] = int16_t((int32_t(x.s16[i]) + y.s16[i] + 1) >> 1);".to_string()),
            _ => ("s8", "r.s8[i] = int8_t((int32_t(x.s8[i]) + y.s8[i] + 1) >> 1);".to_string()),
        };
        let cnt = match &field[1..] {
            "32" => 4,
            "16" => 8,
            _ => 16,
        };
        return Some(format!(
            "{{ ppu::v128 x = {}, y = {}, r; for (int i = 0; i < {}; i++) {{ {} }} {} = r; }}",
            a, b, cnt, body, d
        ));
    }
    if m == "vpkpx" || m == "vupkhpx" || m == "vupklpx" {
        return None;
    }
    None
}

pub fn gen_insn(m: &str, w: u32) -> Option<String> {
    let f = Fields::new(w);
    if let Some(s) = gen_int(m, &f) {
        return Some(s);
    }
    if let Some(s) = gen_fp(m, &f) {
        return Some(s);
    }
    if let Some(s) = gen_vmx(m, &f) {
        return Some(s);
    }
    None
}
