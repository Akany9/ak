// Escouades de la faction du joueur : liste, choix, ordres, repères au sol. Lecture de g1_escouades() et appel de g1_ordre() :
// aucune règle ici, c'est le cœur qui accepte ou refuse.
import * as THREE from "three";
import { ORDRES_NOMS, ETATS_ORDRE } from "../plateforme/g1_coeur.js";
const $ = (s) => document.querySelector(s);

export class Escouades {
  constructor(coeur, scene, hauteur) {
    this.coeur = coeur; this.scene = scene; this.hauteur = hauteur; this.choix = -1; this.discret = false; this.liste = []; this.numeros = new Map(); this.buts = []; this.html = "";
    this.fleche = new THREE.Mesh(new THREE.ConeGeometry(0.25, 0.5, 4).rotateX(Math.PI), new THREE.MeshBasicMaterial({ color: 0xf2c230 })); this.fleche.visible = false; scene.add(this.fleche);
    this.anneau = new THREE.RingGeometry(1.2, 1.6, 32).rotateX(-Math.PI / 2);
  }
  nom(id) { if (!this.numeros.has(id)) this.numeros.set(id, this.numeros.size + 1); return `Escouade ${this.numeros.get(id)}`; }
  suivante(sens) { const L = this.liste.filter(e => e.commandable); if (L.length) this.choix = L[(L.findIndex(e => e.id === this.choix) + sens + L.length) % L.length].id; }
  ordonner(ordre, point) { if (this.choix >= 0) this.coeur.ordre(this.choix, ordre, this.discret, point); }
  maj(echelle, flir, fige) {   // fige : vue stratégique, les escouades n'agissent qu'au retour
    const L = this.liste = this.coeur.escouades(); L.forEach(e => this.nom(e.id));
    if (!L.some(e => e.id === this.choix)) this.choix = (L.filter(e => e.commandable).sort((a, b) => a.distance - b.distance)[0] ?? L[0])?.id ?? -1;   // au départ : la plus proche qui obéit
    const html = L.length ? `<small>Tab : choisir · 1 à 8, 0 : ordres${this.discret ? " · <b>tir à vue seulement</b> (V)" : ""}</small>` + L.map(e => `<div class="${e.id === this.choix ? "choisie" : ""} ${e.commandable ? "" : "muette"}">${this.nom(e.id)} ${e.vivants}/${e.effectif} · ${e.distance.toFixed(0)} m · ${ORDRES_NOMS[e.ordre]}${e.etat ? " · " + (fige && e.etat === 1 ? "au retour en vue tactique" : ETATS_ORDRE[e.etat]) : ""}${e.contact ? ' <span class="contact">contact</span>' : ""}</div>`).join("") : "";
    if (html !== this.html) $("#escouades").innerHTML = this.html = html; $("#escouades").style.display = L.length ? "block" : "none";
    const c = L.find(e => e.id === this.choix); this.fleche.visible = !!c && !flir; if (c) { this.fleche.position.set(c.x, c.y + 2.6 * echelle, c.z); this.fleche.scale.setScalar(echelle); }
    const avec = flir ? [] : L.filter(e => e.ordre > 0);
    while (this.buts.length < avec.length) { const m = new THREE.Mesh(this.anneau, new THREE.MeshBasicMaterial({ transparent: true, opacity: 0.85, depthTest: false })); this.scene.add(m); this.buts.push(m); }
    this.buts.forEach((m, i) => { const e = avec[i]; m.visible = !!e; if (!e) return; m.position.set(e.cible.x, this.hauteur(e.cible.x, e.cible.z) + 0.15, e.cible.z); m.scale.setScalar(echelle); m.material.color.setHex(e.etat >= 4 ? 0xe2463b : e.id === this.choix ? 0xf2c230 : 0x5dade2); });
  }
}
