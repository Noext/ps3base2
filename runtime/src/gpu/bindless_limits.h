#pragma once

#include <cstdint>

namespace gpu {

/* BINDLESS40 -- la taille des tableaux de la table de textures bindless.
 *
 * Une seule valeur, partagee par le backend (qui cree le bind group layout) et
 * par les deux decompileurs (qui declarent `uniform texture2D tex0[N]`). Les
 * deux doivent s accorder : un tableau declare plus grand que le layout fait
 * refuser le pipeline.
 *
 * 32 vient de la cible : le build 8db27659 a echoue en console avec
 *   In wgpuDeviceCreateBindGroupLayout: Binding index 40 is greater than the
 *   maximum number 40
 * parce qu il demandait maxBindingsPerBindGroup = 40 en dur alors que son
 * layout montait au binding 111. Le backend ne demande plus 40 (il demande la
 * valeur de l adaptateur, ou garde le defaut) et fragmente la table en fenetres
 * de 32 entrees, avec une marge sous les limites observees (40).
 *
 * 31 paires reelles + l index 0 reserve au dummy de l unite.
 */
constexpr uint32_t kBindlessShaderArray = 32;
constexpr uint32_t kBindlessShaderWinSlots = kBindlessShaderArray - 1;

}   // namespace gpu
