#!/usr/bin/env python3
"""Extrait les six pistes du MIDI de la « Danse des chevaliers » (S. Prokofiev, Roméo et Juliette op. 64, n° 13) publié
sur IMSLP (PMLP79478, fichier de Pierre Gouin, Les Éditions Outremontaises 2017, CC BY-SA 4.0) :
https://imslp.org/wiki/Romeo_and_Juliet_(ballet),_Op.64_(Prokofiev,_Sergey)
→ assets/knights.json. Le fichier change souvent de tempo (ralentis, trio plus lent) : les temps sont convertis en
secondes puis en noires à 100 bpm, ce qui garde le rubato d'origine avec un tempo de projet unique ; « map » donne la
correspondance noires du MIDI → noires du projet (bornes des sections). L'orchestration est faite par l'application
(src/demo_knights.cpp).
Usage : python3 -I tools/knights_extract.py Danse_chevaliers.mid assets/knights.json"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import midi_read  # noqa: E402

BPM = 100.0
div, tracks, tempos, _ = midi_read.parse(sys.argv[1])
ev = sorted({(t / div, u) for t, u in tempos})
pts = []   # (noire MIDI, secondes) à chaque changement de tempo
sec, last_b, last_u = 0.0, 0.0, 500000
for b, u in ev:
    sec += (b - last_b) * last_u / 1e6
    pts.append((b, sec))
    last_b, last_u = b, u
END_U = last_u


def to_sec(b):
    s, pb, pu = 0.0, 0.0, 500000
    for (tb, ts), (_, u) in zip(pts, ev):
        if tb > b:
            break
        s, pb, pu = ts, tb, u
    return s + (b - pb) * pu / 1e6


def out(b):
    return to_sec(b) * BPM / 60.0


staves = [t for t in tracks if t["notes"]]
res = {"src": "IMSLP PMLP79478, MIDI de Pierre Gouin (Les Éditions Outremontaises, 2017), CC BY-SA 4.0",
       "q": 96, "bpm": BPM, "staves": [], "map": []}
for st in staves:
    res["staves"].append([[round(out(t) * 96), max(1, round((out(t + d) - out(t)) * 96)), m, v] for (t, d, m, v, ch) in st["notes"]])
for b in range(0, 520, 1):
    res["map"].append(round(out(b) * 96))
with open(sys.argv[2], "w") as f:
    json.dump(res, f, separators=(",", ":"))
print(len(staves), "pistes,", sum(len(s) for s in res["staves"]), "notes, durée", round(to_sec(506), 1), "s")
