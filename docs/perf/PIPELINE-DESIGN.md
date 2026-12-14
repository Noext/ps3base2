# PIPELINE — deux trames en vol (conception)

**État** (`RENDEZVOUS.md`). `MainThread` (`f_00027300`) émet N (anneau RAGE
1 Mio : écriture `+664`, commit `+660`), pose `+657=1`, puis **acquiert** B
(`0x41B13580`, handle `0x7E4588`, import 81) : **2,91 ms**. `RenderQueue`
(`f_000570d4`) draine `get +652 → put +660` (`f_00056eec`, 4 o/entrée), émet
le FIFO puis le flip (0x102 → `gpu::rsx::present`), rebobine `+652/+660/+664`
sur la base, remet `+657=0` et **pose** B (import 72). Producteur parqué
pendant tout le drain et le flip ⇒ profondeur réelle **1**.

**Pipeline** : N+1 s'écrit pendant le drain/flip de N. **1.** B devient un
crédit de profondeur 2 (`cellSync2SemaphoreInitialize` : 2, plafond au
`Release`) — seul point qui retient le producteur. **2.** Rebobinage
**différé** : seulement si `get==put==+664` sous le mutex `+640` (1 Mio ≈ 17
trames de marge) ; aujourd'hui il n'est sûr *que parce que* le producteur est
parqué. **3.** Surfaces : N+1 écrit le buffer non affiché ⇒ id de flip juste
(`flip_id.h`), `mismatch==0`. **4.** Dépendances : aucune (`cellGcmFinish` non
importé, aucune relecture de surface, FIFO asynchrone).

**Garde-fous.** Jamais écraser la surface affichée (`mismatch>0` ⇒ repli d'une
trame). Crédit plafonné à 2 + attente anneau plein `f_00057a70` : dépassement ⇒
**gel**, jamais corruption. Finish/relecture ⇒ **non pipeliné pour la trame**.
Compteur `pipeline: depth=%d fallback=%d`. `g_rsx.flips` reste le compte
**présenté** (lu par la cadence `f_00018f7c`).

**Gain / latence.** −2,91 ms (7,9 % de 36,8 ms) ⇒ p50 ≈ 33,9 ms, à la cible,
image intacte. Coût : +1 trame (~37 ms) de latence d'entrée — le jeu est
sensible aux entrées, pas aux timers ; audio et timebase intacts. Validation :
hash des trames identique, ABBA même build.

| # | livrable | mesure | retour |
|---|---|---|---|
| a | id de flip (`0xFEAC`, `0xE944+id`) → `flip: id0/id1/mismatch` | trame inchangée | env off |
| b | rebobinage différé (hook `0x570d4`) → `ring: reseat=deferred` | p50 ±0,2, hashes identiques | env off |
| c | crédit 2 sur B → `pipeline: depth=2 fallback=K` | p50 −2,9, hashes identiques | env off |

(c) n'est autorisé qu'une fois (a) montrant deux ids alternés et (b)
`reseat=deferred` sur 100 % des trames.
