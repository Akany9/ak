# Immeuble haussmannien (Blender, PBR)

Immeuble de rapport en pierre de taille, 7 travées, d'après le **1 boulevard Saint-Michel, Paris 5e** (Gustave Lecomte, 1860).

| Fichier | Rôle |
|---|---|
| `immeuble_haussmannien.blend` | scène Blender 5.x : collections par corps d'ouvrage, 10 caméras, ciel, patine |
| `immeuble_haussmannien.glb` | modèle glTF pour le moteur — **non versionné** (43 Mo), régénéré en quelques secondes |
| `textures/*_couleur.jpg`, `*_normale.png`, `*_orm.jpg` | couleur, normale (OpenGL, +Y), AO / rugosité / métal dans R / V / B |

```sh
pip install bpy numpy scipy pillow                                       # Blender 5.x en module Python (3.13)
python3 outils/haussmann/textures.py assets/haussmann/textures           # 14 jeux de textures, environ 10 s
python3 outils/haussmann/immeuble.py assets/haussmann                    # .blend et .glb, environ 6 s
python3 outils/haussmann/rendu.py assets/haussmann/immeuble_haussmannien.blend face.jpg Face 1200 1500 32
```

Rendus et géométraux : `docs/captures/haussmann/`.

## Cotes

Proportions relevées au pixel sur la vue de face, puis mises à l'échelle en posant la corniche à **20 m** (maximum du décret du
27 juillet 1859 sur les voies d'au moins 20 m). Les cotes absolues dépendent de cette hypothèse : ce n'est pas un relevé de géomètre.

| Niveau | Plancher (m) | Baies l × h (m) | Traits |
|---|---|---|---|
| Rez-de-chaussée | 0,00 | porte 1,92 × 3,38 | devantures en applique, porte cochère à oculus |
| Entresol | 4,00 | 1,25 × 1,75 | refends, arcs segmentaires, consoles du balcon |
| Étage noble | 6,75 | 1,25 × 3,93 | balcon filant (0,80 m), impostes, agrafes sculptées |
| 3e | 11,76 | 1,25 × 2,82 | garde-corps par fenêtre, corniche à modillons |
| Attique | 16,10 | 1,25 × 2,75 | second balcon filant, clés passantes, denticules |
| Combles | 20,00 → 26,55 | lucarnes | brisis galbé en zinc à tasseaux, lambrequins, œils |

Travée 2,56 m, façade 18,56 m, profondeur 12 m (la profondeur est supposée).

## Sources

- Élévation, coupe des niveaux, principe du plan : [fiche « L'immeuble 1, boulevard Saint-Michel »](https://www.citedelarchitecture.fr/sites/default/files/documents/2017-09/fo_boulevardsaintmichel_def.pdf),
  Cité de l'architecture et du patrimoine. La vue de face est une photo de la **maquette au 1/33** de l'immeuble réel (© CAPA / MMF).
- Matières et modénature, photos de rue : [81 bd Haussmann](https://commons.wikimedia.org/wiki/File:Paris_Haussmann_81.jpg),
  [10 rue de Turin](https://commons.wikimedia.org/wiki/File:10_rue_de_Turin,_Paris_-_immeuble.jpg).

Aucune de ces images n'est dans le dépôt ni dans les textures, toutes calculées.

## Interprétations

- Plan d'étage : le principe vient de la maquette (réceptions en enfilade sur rue, refend, couloir, pièces et escalier sur cour) ;
  les positions exactes des cloisons sont supposées et l'aile sur cour n'est pas modélisée.
- Façade sur cour, motifs de ferronnerie et ornements : composés dans l'esprit de l'époque, pas copiés de l'original.
- Panneaux de **faïence** des devantures : ajout, absent de la référence.
- La patine (AO et ruissellements) n'existe que dans le `.blend` ; le `.glb` garde des matériaux glTF standard.
- 345 000 triangles uniques, 1,14 M avec les instances : modèle de premier plan, à compléter par des LOD pour un usage en jeu.
