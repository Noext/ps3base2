# Rejeu hors console du ring mappe (mock WebGPU)

Aucune carte, aucun pilote, aucun run de jeu. `mock_webgpu.cpp` repond a chaque
appel WebGPU du vrai `runtime/src/gpu/wgpu_backend.cpp` en enregistrant :

- les octets que chaque draw LIT (index, vertex, uniforms) : `.reads`, `.ubytes` ;
- le contenu des buffers a la soumission : `.staging` ;
- le flux de commandes : `.stream` ;
- l'image publiee (projection deterministe des octets lus) : `.ppm` ;
- les compteurs de transport : `wbuf` (QueueWriteBuffer), `write_bytes`, et la
  ligne `ringmap[...]` lue par l'accesseur de test compile sous
  `PS3BASE_WGPU_MOCK`.

Le mock REFUSE ce qu'un device refuserait : buffer mappe lie ou dessine
(`mapped_in_use`), `QueueWriteBuffer` dans un buffer mappe, ecriture dans un
buffer libere (`written_after_release`), buffer mappe libere sans unmap
(`released_mapped`).

    tools/replay-ringmap/run.sh                 # base 76ae9448 vs arbre courant
    BASE=28a08209 tools/replay-ringmap/run.sh   # bras temoin d'un autre point

Prerequis : `g++` et les en-tetes `webgpu/webgpu.h` + `webgpu/wgpu.h`
(`WGPU_DIR`, defaut `/w/deps/wgpu-native/include`), et `runtime/src/frametimeline.cpp`.
Materiel de test uniquement : rien de ce dossier n'entre dans la DLL.
