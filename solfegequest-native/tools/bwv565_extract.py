#!/usr/bin/env python3
"""Extrait les trois portées (main droite, main gauche, pédalier) du MIDI de la Toccata et fugue en ré mineur BWV 565
(J.-S. Bach) publié par le Mutopia Project (édition Bach-Gesellschaft 1867, domaine public) :
https://www.mutopiaproject.org/ftp/BachJS/BWV565/ToccataFugue/ToccataFugue.mid
→ assets/bwv565.json : {"src":…, "staves":[[t, d, m, v]…]×3} en 96es de noire (entiers). L'orchestration est
faite par l'application (src/demo565.cpp).
Usage : python3 -I tools/bwv565_extract.py ToccataFugue.mid assets/bwv565.json"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import midi_read  # noqa: E402

div, tracks, _, _ = midi_read.parse(sys.argv[1])
staves = [t for t in tracks if t["notes"]][:3]
out = {"src": "Mutopia Project, BWV 565, Bach-Gesellschaft Ausgabe 1867 (domaine public)", "q": 96, "staves": []}
for st in staves:
    out["staves"].append([[round(t * 96), max(1, round(d * 96)), m, v] for (t, d, m, v, ch) in st["notes"]])
with open(sys.argv[2], "w") as f:
    json.dump(out, f, separators=(",", ":"))
print(sum(len(s) for s in out["staves"]), "notes")
