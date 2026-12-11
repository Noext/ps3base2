// lift-rs -- the PPU lift of ps3base2, in Rust, on every core.
//
// It replaces two Python tools and keeps their command lines:
//
//   lift-rs --elf <image.elf> [--out <seeds.txt>] [--name <n>] [--json]
//           [--tables] [--code-addresses]        (tools/static_seeds.py)
//
//   lift-rs <images.json> <nid_db.json> <out_dir> [chunk_bytes]
//                                                 (recomp/ppu/codegen.py)
//
// argv[1] decides: the seeds tool starts with a flag, the code generator with a
// path. The outputs are the ones the Python writes, byte for byte -- that is
// the whole contract, see docs/lift-rs.md.

// The data structures here mirror the Python's field for field, including the
// parts this lift does not read: Prx.attr, Opd.addr, Phdr.memsz and Fields.bo
// are kept so a reader can diff the two models, and so that a future use finds
// the field instead of re-deriving it from the header. Nothing is deleted to
// silence a warning.
#![allow(dead_code)]

mod analysis;
mod codegen;
mod elf;
mod emit;
mod fsutil;
mod isa;
mod json;
mod par;
mod seeds;

fn usage() {
    eprintln!("usage:");
    eprintln!("  lift-rs --elf <image.elf> [--out <seeds.txt>] [--name <name>] [--json] [--tables] [--code-addresses]");
    eprintln!("  lift-rs <images.json> <nid_db.json> <out_dir> [chunk_bytes]");
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let rc = if args.first().map(|a| a.starts_with("--")).unwrap_or(false) {
        if args.iter().any(|a| a == "-h" || a == "--help") {
            usage();
            std::process::exit(0);
        }
        match seeds::static_seeds_main(&args) {
            Ok(()) => 0,
            Err(e) => {
                eprintln!("static-seeds: {}", e);
                1
            }
        }
    } else {
        if args.is_empty() || args.iter().any(|a| a == "-h" || a == "--help") {
            usage();
            std::process::exit(if args.is_empty() { 2 } else { 0 });
        }
        match codegen::codegen_main(&args) {
            Ok(()) => 0,
            Err(e) => {
                eprintln!("ppu-codegen: {}", e);
                1
            }
        }
    };
    std::process::exit(rc);
}
