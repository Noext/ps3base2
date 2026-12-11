// isa.rs -- recomp/ppu/isa.py, table for table.
//
// The suffix rules are why some tables are duplicated: isa.py returns
// "vcmpequb" + "." and "addc" + "o", which are built strings there and have to
// be static here, so the dotted/integer-overflow forms have their own tables.

pub const PRIMARY: &[(u32, &str)] = &[
    (2, "tdi"), (3, "twi"), (7, "mulli"), (8, "subfic"), (10, "cmpli"), (11, "cmpi"),
    (12, "addic"), (13, "addic."), (14, "addi"), (15, "addis"), (16, "bc"), (17, "sc"),
    (18, "b"), (20, "rlwimi"), (21, "rlwinm"), (23, "rlwnm"), (24, "ori"), (25, "oris"),
    (26, "xori"), (27, "xoris"), (28, "andi."), (29, "andis."), (32, "lwz"), (33, "lwzu"),
    (34, "lbz"), (35, "lbzu"), (36, "stw"), (37, "stwu"), (38, "stb"), (39, "stbu"),
    (40, "lhz"), (41, "lhzu"), (42, "lha"), (43, "lhau"), (44, "sth"), (45, "sthu"),
    (46, "lmw"), (47, "stmw"), (48, "lfs"), (49, "lfsu"), (50, "lfd"), (51, "lfdu"),
    (52, "stfs"), (53, "stfsu"), (54, "stfd"), (55, "stfdu"),
];

pub const OP19: &[(u32, &str)] = &[
    (0, "mcrf"), (16, "bclr"), (33, "crnor"), (50, "rfi"), (129, "crandc"), (150, "isync"),
    (193, "crxor"), (225, "crnand"), (257, "crand"), (289, "creqv"), (417, "crorc"),
    (449, "cror"), (528, "bcctr"),
];

pub const OP30_MD: &[(u32, &str)] = &[(0, "rldicl"), (1, "rldicr"), (2, "rldic"), (3, "rldimi")];
pub const OP30_MDS: &[(u32, &str)] = &[(8, "rldcl"), (9, "rldcr")];

/// OP31_XO, plain and with the overflow bit set.
pub const OP31_XO: &[(u32, &str, &str)] = &[
    (8, "subfc", "subfco"), (9, "mulhdu", "mulhduo"), (10, "addc", "addco"),
    (11, "mulhwu", "mulhwuo"), (40, "subf", "subfo"), (73, "mulhd", "mulhdo"),
    (75, "mulhw", "mulhwo"), (104, "neg", "nego"), (136, "subfe", "subfeo"),
    (138, "adde", "addeo"), (200, "subfze", "subfzeo"), (202, "addze", "addzeo"),
    (232, "subfme", "subfmeo"), (233, "mulld", "mulldo"), (234, "addme", "addmeo"),
    (235, "mullw", "mullwo"), (266, "add", "addo"), (457, "divdu", "divduo"),
    (459, "divwu", "divwuo"), (489, "divd", "divdo"), (491, "divw", "divwo"),
];

pub const OP31_X: &[(u32, &str)] = &[
    (0, "cmp"), (4, "tw"), (6, "lvsl"), (7, "lvebx"), (19, "mfcr"), (20, "lwarx"), (21, "ldx"),
    (23, "lwzx"), (24, "slw"), (26, "cntlzw"), (27, "sld"), (28, "and"), (32, "cmpl"), (38, "lvsr"),
    (39, "lvehx"), (53, "ldux"), (54, "dcbst"), (55, "lwzux"), (58, "cntlzd"), (60, "andc"),
    (68, "td"), (71, "lvewx"), (83, "mfmsr"), (84, "ldarx"), (86, "dcbf"), (87, "lbzx"),
    (103, "lvx"), (119, "lbzux"), (124, "nor"), (135, "stvebx"), (144, "mtcrf"), (149, "stdx"),
    (150, "stwcx."), (151, "stwx"), (167, "stvehx"), (181, "stdux"), (183, "stwux"),
    (199, "stvewx"), (214, "stdcx."), (215, "stbx"), (231, "stvx"), (246, "dcbtst"), (247, "stbux"),
    (278, "dcbt"), (279, "lhzx"), (284, "eqv"), (311, "lhzux"), (316, "xor"), (339, "mfspr"),
    (341, "lwax"), (343, "lhax"), (359, "lvxl"), (371, "mftb"), (373, "lwaux"), (375, "lhaux"),
    (407, "sthx"), (412, "orc"), (439, "sthux"), (444, "or"), (467, "mtspr"), (476, "nand"),
    (487, "stvxl"), (519, "lvlx"), (532, "ldbrx"), (533, "lswx"), (534, "lwbrx"), (535, "lfsx"),
    (536, "srw"), (539, "srd"), (551, "lvrx"), (567, "lfsux"), (597, "lswi"), (598, "sync"),
    (599, "lfdx"), (631, "lfdux"), (647, "stvlx"), (660, "stdbrx"), (661, "stswx"), (662, "stwbrx"),
    (663, "stfsx"), (679, "stvrx"), (695, "stfsux"), (725, "stswi"), (727, "stfdx"), (759, "stfdux"),
    (775, "lvlxl"), (790, "lhbrx"), (792, "sraw"), (794, "srad"), (807, "lvrxl"), (824, "srawi"),
    (854, "eieio"), (903, "stvlxl"), (918, "sthbrx"), (922, "extsh"), (935, "stvrxl"),
    (954, "extsb"), (982, "icbi"), (983, "stfiwx"), (986, "extsw"), (1014, "dcbz"),
];

pub const OP31_XS: &[(u32, &str)] = &[(413, "sradi")];

pub const OP58: &[(u32, &str)] = &[(0, "ld"), (1, "ldu"), (2, "lwa")];
pub const OP62: &[(u32, &str)] = &[(0, "std"), (1, "stdu")];

pub const OP59_A: &[(u32, &str)] = &[
    (18, "fdivs"), (20, "fsubs"), (21, "fadds"), (22, "fsqrts"), (24, "fres"), (25, "fmuls"),
    (28, "fmsubs"), (29, "fmadds"), (30, "fnmsubs"), (31, "fnmadds"),
];

pub const OP63_A: &[(u32, &str)] = &[
    (18, "fdiv"), (20, "fsub"), (21, "fadd"), (22, "fsqrt"), (23, "fsel"), (25, "fmul"),
    (26, "frsqrte"), (28, "fmsub"), (29, "fmadd"), (30, "fnmsub"), (31, "fnmadd"),
];

pub const OP63_X: &[(u32, &str)] = &[
    (0, "fcmpu"), (12, "frsp"), (14, "fctiw"), (15, "fctiwz"), (32, "fcmpo"), (38, "mtfsb1"),
    (40, "fneg"), (64, "mcrfs"), (70, "mtfsb0"), (72, "fmr"), (134, "mtfsfi"), (136, "fnabs"),
    (264, "fabs"), (583, "mffs"), (711, "mtfsf"), (814, "fctid"), (815, "fctidz"), (846, "fcfid"),
];

pub const OP4_VA: &[(u32, &str)] = &[
    (32, "vmhaddshs"), (33, "vmhraddshs"), (34, "vmladduhm"), (36, "vmsumubm"), (37, "vmsummbm"),
    (38, "vmsumuhm"), (39, "vmsumuhs"), (40, "vmsumshm"), (41, "vmsumshs"), (42, "vsel"),
    (43, "vperm"), (44, "vsldoi"), (46, "vmaddfp"), (47, "vnmsubfp"),
];

/// OP4_VC, plain and with the record bit set (isa.py appends ".").
pub const OP4_VC: &[(u32, &str, &str)] = &[
    (6, "vcmpequb", "vcmpequb."), (70, "vcmpequh", "vcmpequh."), (134, "vcmpequw", "vcmpequw."),
    (198, "vcmpeqfp", "vcmpeqfp."), (454, "vcmpgefp", "vcmpgefp."), (518, "vcmpgtub", "vcmpgtub."),
    (582, "vcmpgtuh", "vcmpgtuh."), (646, "vcmpgtuw", "vcmpgtuw."), (710, "vcmpgtfp", "vcmpgtfp."),
    (774, "vcmpgtsb", "vcmpgtsb."), (838, "vcmpgtsh", "vcmpgtsh."), (902, "vcmpgtsw", "vcmpgtsw."),
    (966, "vcmpbfp", "vcmpbfp."),
];

pub const OP4_VX: &[(u32, &str)] = &[
    (0, "vaddubm"), (2, "vmaxub"), (4, "vrlb"), (8, "vmuloub"), (10, "vaddfp"), (12, "vmrghb"),
    (14, "vpkuhum"), (64, "vadduhm"), (66, "vmaxuh"), (68, "vrlh"), (72, "vmulouh"), (74, "vsubfp"),
    (76, "vmrghh"), (78, "vpkuwum"), (128, "vadduwm"), (130, "vmaxuw"), (132, "vrlw"),
    (140, "vmrghw"), (142, "vpkuhus"), (206, "vpkuwus"), (258, "vmaxsb"), (260, "vslb"),
    (264, "vmulosb"), (266, "vrefp"), (268, "vmrglb"), (270, "vpkshus"), (322, "vmaxsh"),
    (324, "vslh"), (328, "vmulosh"), (330, "vrsqrtefp"), (332, "vmrglh"), (334, "vpkswus"),
    (384, "vaddcuw"), (386, "vmaxsw"), (388, "vslw"), (394, "vexptefp"), (396, "vmrglw"),
    (398, "vpkshss"), (452, "vsl"), (458, "vlogefp"), (462, "vpkswss"), (512, "vaddubs"),
    (514, "vminub"), (516, "vsrb"), (520, "vmuleub"), (522, "vrfin"), (524, "vspltb"),
    (526, "vupkhsb"), (576, "vadduhs"), (578, "vminuh"), (580, "vsrh"), (584, "vmuleuh"),
    (586, "vrfiz"), (588, "vsplth"), (590, "vupkhsh"), (640, "vadduws"), (642, "vminuw"),
    (644, "vsrw"), (650, "vrfip"), (652, "vspltw"), (654, "vupklsb"), (708, "vsr"), (714, "vrfim"),
    (718, "vupklsh"), (768, "vaddsbs"), (770, "vminsb"), (772, "vsrab"), (776, "vmulesb"),
    (778, "vcfux"), (780, "vspltisb"), (782, "vpkpx"), (832, "vaddshs"), (834, "vminsh"),
    (836, "vsrah"), (840, "vmulesh"), (842, "vcfsx"), (844, "vspltish"), (846, "vupkhpx"),
    (896, "vaddsws"), (898, "vminsw"), (900, "vsraw"), (906, "vctuxs"), (908, "vspltisw"),
    (970, "vctsxs"), (974, "vupklpx"), (1024, "vsububm"), (1026, "vavgub"), (1028, "vand"),
    (1034, "vmaxfp"), (1036, "vslo"), (1088, "vsubuhm"), (1090, "vavguh"), (1092, "vandc"),
    (1098, "vminfp"), (1100, "vsro"), (1152, "vsubuwm"), (1154, "vavguw"), (1156, "vor"),
    (1220, "vxor"), (1282, "vavgsb"), (1284, "vnor"), (1346, "vavgsh"), (1408, "vsubcuw"),
    (1410, "vavgsw"), (1536, "vsububs"), (1540, "mfvscr"), (1544, "vsum4ubs"), (1600, "vsubuhs"),
    (1604, "mtvscr"), (1608, "vsum4shs"), (1664, "vsubuws"), (1672, "vsum2sws"), (1792, "vsubsbs"),
    (1800, "vsum4sbs"), (1856, "vsubshs"), (1920, "vsubsws"), (1928, "vsumsws"),
];

fn look(t: &[(u32, &'static str)], k: u32) -> Option<&'static str> {
    t.iter().find(|(a, _)| *a == k).map(|(_, s)| *s)
}

/// Binary search over a table sorted by key (see the tests at the bottom).
fn look_sorted(t: &[(u32, &'static str)], k: u32) -> Option<&'static str> {
    match t.binary_search_by_key(&k, |(a, _)| *a) {
        Ok(i) => Some(t[i].1),
        Err(_) => None,
    }
}

fn look2(t: &[(u32, &'static str, &'static str)], k: u32, alt: bool) -> Option<&'static str> {
    t.iter().find(|(a, _, _)| *a == k).map(|(_, s, d)| if alt { *d } else { *s })
}

pub fn mnemonic(w: u32) -> Option<&'static str> {
    let op = w >> 26;
    if let Some(m) = look(PRIMARY, op) {
        if op == 17 && w != 0x44000002 {
            return None;
        }
        return Some(m);
    }
    if op == 4 {
        if let Some(va) = look(OP4_VA, w & 0x3F) {
            return Some(va);
        }
        if let Some(vc) = look2(OP4_VC, w & 0x3FF, w & 0x400 != 0) {
            return Some(vc);
        }
        return look_sorted(OP4_VX, w & 0x7FF);
    }
    if op == 19 {
        return look(OP19, (w >> 1) & 0x3FF);
    }
    if op == 30 {
        let m = (w >> 1) & 0xF;
        if let Some(s) = look(OP30_MDS, m) {
            return Some(s);
        }
        return look(OP30_MD, (w >> 2) & 0x7);
    }
    if op == 31 {
        if let Some(x) = look_sorted(OP31_X, (w >> 1) & 0x3FF) {
            return Some(x);
        }
        if let Some(xs) = look(OP31_XS, (w >> 2) & 0x1FF) {
            return Some(xs);
        }
        return look2(OP31_XO, (w >> 1) & 0x1FF, w & 0x400 != 0);
    }
    if op == 58 {
        return look(OP58, w & 3);
    }
    if op == 62 {
        return look(OP62, w & 3);
    }
    if op == 59 {
        return look(OP59_A, (w >> 1) & 0x1F);
    }
    if op == 63 {
        if let Some(x) = look_sorted(OP63_X, (w >> 1) & 0x3FF) {
            return Some(x);
        }
        return look(OP63_A, (w >> 1) & 0x1F);
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sorted(t: &[(u32, &str)]) -> bool {
        t.windows(2).all(|w| w[0].0 < w[1].0)
    }

    #[test]
    fn binary_searched_tables_are_sorted() {
        assert!(sorted(OP4_VX), "OP4_VX must stay sorted: it is binary searched");
        assert!(sorted(OP31_X), "OP31_X must stay sorted: it is binary searched");
        assert!(sorted(OP63_X), "OP63_X must stay sorted: it is binary searched");
    }

    #[test]
    fn suffix_forms_match_isa_py() {
        // addc with OE set is "addco" in isa.py (xo + "o").
        assert_eq!(mnemonic((31 << 26) | (1 << 10) | (10 << 1)), Some("addco"));
        assert_eq!(mnemonic((31 << 26) | (10 << 1)), Some("addc"));
        // vcmpequw with the record bit is "vcmpequw.".
        assert_eq!(mnemonic((4 << 26) | 0x400 | 134), Some("vcmpequw."));
        assert_eq!(mnemonic((4 << 26) | 134), Some("vcmpequw"));
    }
}
