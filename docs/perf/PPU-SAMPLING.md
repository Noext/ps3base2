# PPU-SAMPLING — où part le CPU du MainThread

**Point d'entrée unique.** Les 22 703 entrées de `out-gta/ppu` (dont 2 621 en 0x3x)
sortent toutes du wrapper émis par `Emitter.function` : `recomp/ppu/codegen.py:756`
(`void f_<addr>`), corps appelé l.766. Insérer **après 756**, avant le test
`hook_flags`, couvre aussi le chemin `hook_call` :

    ppu::cur_fn.store(0x<entry>, std::memory_order_relaxed);

**Coût.** ~7 M appels/s (PPU-FIX ; ≈304 k/image à 23 im/s). Un store relaxed vaut
1–2 cycles : 7–14 M cy/s = **0,2–0,3 % d'un cœur**, ~0,1 ms/image. Un atomic
partagé fait rebondir la ligne entre threads (20–50 cy, 4–10 %) : prendre
`thread_local`, lisible du handler SIGPROF du thread échantillonné. Le ring
indirect fait déjà plus cher (`ppu_runtime.cpp:369`).

**Variantes.** Échantillonner 1/N ou filtrer 200 fonctions exige un compteur et
une branche, ≥ le store : aucune économie. Le moins cher est zéro store :
SIGPROF + `dladdr(uc_mcontext.RIP)` — le code porte `f_XXXX_body` et les labels
`L_XXXX` (addr2line), au prix de l'inlining. `syscall_hist` (`thread.h:35`,
`ppu_runtime.cpp:986`) donne déjà la part syscalls, gratuitement.

**Trancher (top 30 = self-time).** Jeu qui calcule : ≥25 fonctions distinctes en
0x00010200–0x006fdb5c, part max <15 %. Helpers : sentinelles posées à l'entrée de
`rsv::store_range` (`reservation.cpp:275`), `ppu::lwarx/stwcx`
(`ppu_ops.cpp:111/149`), `call_import`/`hle::` ; ou PC hôte hors `f_*_body`. Si
0x33xxxxxx (libgcm_sys) domine, c'est le driver Sony lifté, pas nos helpers ;
0x3000xxxx = liblv2/attente. Aucun build, aucun run, aucune console.
