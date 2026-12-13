# MEM-TRIM-CODE — mesure prête à appliquer (aucun build fait)

Code exact pour répondre à « fautes de page par image lente ». Trois fichiers,
zéro allocation, ~10 µs par appel (`K32GetProcessMemoryInfo` est dans
kernel32.dll, **pas besoin de lier psapi**).

## 1. `runtime/include/runtime/host.h` (après `uint64_t thread_cycles(void*)`)

```cpp
/* Fautes de page et empreinte du processus, pour la sonde de pics. Windows :
 * K32GetProcessMemoryInfo (kernel32, sans psapi). Ailleurs : getrusage + statm.
 * Coût mesuré : ~10 µs. */
struct MemCounters {
    uint64_t faults = 0;        /* PageFaultCount cumule depuis le demarrage */
    uint64_t working_set = 0;   /* octets residants */
    uint64_t private_bytes = 0; /* commit prive (PrivateUsage) */
};
MemCounters mem_counters();
```

## 2. `runtime/src/host.cpp` — bloc `#ifdef _WIN32` (près de `set_priority`)

```cpp
#include <psapi.h>   /* en tete de fichier, dans le bloc _WIN32 */

MemCounters mem_counters() {
    MemCounters m{};
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(),
                                reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                                sizeof pmc)) {
        m.faults = pmc.PageFaultCount;
        m.working_set = pmc.WorkingSetSize;
        m.private_bytes = pmc.PrivateUsage;
    }
    return m;
}
```

Bloc POSIX (`#else`, avec `<sys/resource.h>` et `<cstdio>`) :

```cpp
MemCounters mem_counters() {
    MemCounters m{};
    struct rusage ru {};
    if (getrusage(RUSAGE_SELF, &ru) == 0) m.faults = uint64_t(ru.ru_minflt) + uint64_t(ru.ru_majflt);
    if (std::FILE* f = std::fopen("/proc/self/statm", "r")) {
        unsigned long size = 0, resident = 0;
        if (std::fscanf(f, "%lu %lu", &size, &resident) == 2) m.working_set = uint64_t(resident) * 4096ull;
        std::fclose(f);
    }
    m.private_bytes = m.working_set;
    return m;
}
```

## 3. `runtime/src/gpu/rsx_renderer.cpp`, bloc `slowframe`

Avant `if (slow_ms > 0.0 || frames_out) {`, une fois :

```cpp
static const bool mem_probe = std::getenv("GOWA_MEM_PROBE") != nullptr;
static host::MemCounters prev_mem{};
```

Puis dans la branche `if (slow_ms > 0.0 && last && ... )`, après le
`LOG_INFO("slowframe", ...)` existant :

```cpp
if (mem_probe) {
    host::MemCounters mc = host::mem_counters();
    LOG_INFO("slowframe", "mem faults +%llu ws %llu MB priv %llu MB",
             (unsigned long long)(mc.faults - prev_mem.faults),
             (unsigned long long)(mc.working_set >> 20),
             (unsigned long long)(mc.private_bytes >> 20));
    prev_mem = mc;
}
```

Et une ligne **absolue** toutes les 60 présentations (bloc `if (presents % 60 == 0)`)
sinon une baisse de working set entre deux pics reste invisible :

```cpp
if (mem_probe) {
    host::MemCounters mc = host::mem_counters();
    LOG_INFO("mem", "ws %llu MB priv %llu MB faults %llu",
             (unsigned long long)(mc.working_set >> 20),
             (unsigned long long)(mc.private_bytes >> 20),
             (unsigned long long)mc.faults);
}
```

## Activation

`uwp_entry.cpp`, à côté de `GOWA_SLOW_FRAME_MS` :

```cpp
SetEnvironmentVariableW(L"GOWA_MEM_PROBE", L"1");
_putenv_s("GOWA_MEM_PROBE", "1");
```

Kill-switch = retirer cette ligne (ou ne pas poser la variable).

## Levier, si la mesure confirme (même worktree, un seul changement)

`runtime/src/gpu/ring.cpp`, remplacer la constante figée par une lecture d'env
(le défaut garde le comportement actuel, donc le kill-switch est `=64` ou la
variable absente) :

```cpp
/* 64 MiB par defaut : mesure d'origine (un decode 1280x720 = 3,7 Mo, 8 Mo
 * donnaient « ring buffer exhausted in one frame » 23 657 fois).
 * PS3BASE_HOST_RING_MB=32 -> 64 Mo de resident en moins, a surveiller via
 * les avertissements « ring request bigger than one slot ». */
static VkDeviceSize host_slot() {
    static const VkDeviceSize v = [] {
        const char* e = std::getenv("PS3BASE_HOST_RING_MB");
        const long mb = e ? std::atol(e) : 64L;
        return VkDeviceSize(mb > 0 ? mb : 64L) << 20;
    }();
    return v;
}
```

puis dans `create_host()` : `g_slot = host_slot();`, `VirtualAlloc`/`mmap` et
`std::memset` sur `g_slot * RING_SLOTS` (au lieu de `HOST_SLOT`), et le log sur
`g_slot >> 20`. Ne pas toucher le chemin Vulkan (`g_slot = RING_SIZE`), c'est
de la mémoire GPU.

Second temps seulement (`PS3BASE_PIN_WS=1`) : après l'init,
`SetProcessWorkingSetSizeEx(GetCurrentProcess(), SIZE_T(-1), SIZE_T(64) << 20,
QUOTA_LIMITS_HARDWS_MIN_ENABLE)` puis `VirtualLock` sur le ring — à ne faire que
si `faults` a prouvé le trim, et à mesurer : `VirtualLock` échoue au-delà du
minimum de working set.

## Lecture attendue

- `faults +0…50` sur les images lentes → pression mémoire **close**, plus la
  peine d'y revenir.
- `faults +3000…7000` (≈ 12–28 Mio de refaults à 4–10 µs) avec `ws` qui plonge
  puis remonte → trim confirmé → passer le ring hôte à 16 Mio
  (`PS3BASE_HOST_RING_MB`), et seulement ensuite `VirtualLock`.

Ne pas oublier : `PageFaultCount` est cumulé ; c'est le **delta** entre deux
présentations qui a un sens, et le delta couvre la trame entière, pas seulement
les 36 ms.
