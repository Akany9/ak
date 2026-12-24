// Ce que la main actionne dans un véhicule (clé, commodos, tirettes, manivelles, poignées) et ce que l'on peint dessus (couleur, vernis, inscriptions, images).
#include <algorithm>
#include <cmath>
#include "g1/maths.hpp"
#include "g1/monde.hpp"

namespace g1 {
static float vers(float x, float but, float pas) { return x < but ? std::min(but, x + pas) : std::max(but, x - pas); }
static bool allume(const Vehicule& v, int b) { return v.actifs >> b & 1; }

// sens : −1, 0 (bascule) ou 1. Assis seulement ; les commandes du conducteur ne répondent qu'à lui, chacun a sa manivelle et sa poignée.
bool Parc::actionner(int b, int sens) {
  const Unite& u = m_.unites[size_t(m_.joueur)]; if (u.vehicule < 0 || b < 0 || b >= NB_BOUTONS || u.monte > 0) return false; Vehicule& v = V[size_t(u.vehicule)]; const VehiculeCfg& c = cfg(v); if (v.epave) return false;
  const bool elec = v.essence >= 0 && v.moteur > 0; const int porte = porteDuSiege(v, u.siege);
  if (b >= PoigneeAvG) return false;   // celles-là se tirent du dehors : Parc::ouvrir
  if (b >= TireAvG) { if (porte != PorteAvG + (b - TireAvG)) return false; return ouvrir(-1); }
  if (!c.commandes[size_t(b)].genre) return false;
  if (b >= GlaceAvG) {
    const int k = b - GlaceAvG; if (porte != PorteAvG + k) return !m_.refuserSac("la manivelle est hors de portée") && false; if (v.vitres >> (k & 1 ? VitresD : VitresG) & 1) return !m_.refuserSac("la glace est brisée") && false;
    float& g = v.glacesVoulues[size_t(k)]; g = sens > 0 ? 1.f : sens < 0 ? 0.f : g > 0.5f ? 0.f : 1.f; evenement(v, "glace", g, k); return true;
  }
  if (u.siege != 0) return !m_.refuserSac("c'est le conducteur qui l'a sous la main") && false;
  switch (b) {
    case Cle: if (v.marche) { v.marche = false; v.cale = false; v.demarreur = 0; evenement(v, "contact", 0, b); return true; } if (v.moteur <= 0.02f || v.essence <= 0) return !m_.refuserSac(v.essence <= 0 ? "réservoir vide" : "le moteur ne prend pas") && false; v.marche = true; v.cale = false; evenement(v, "demarre"); return true;
    case Feux: v.phares = sens ? sens > 0 : !v.phares; if (!v.phares) v.actifs &= uint16_t(~(1u << FeuxRoute)); break;
    case FeuxRoute: v.actifs ^= uint16_t(1u << b); if (allume(v, b)) v.phares = true; break;
    case Clignotant: v.cligno = int8_t(sens == v.cligno ? 0 : sens); v.clignoT = 0; v.clignoArme = false; break;
    case EssuieGlace: v.essuie = uint8_t(sens < 0 ? (v.essuie ? v.essuie - 1 : 0) : (v.essuie + 1) % 3); break;
    case LaveGlace: v.boutons[LaveGlace] = 1; if (!v.essuie) v.essuieT = std::max(v.essuieT, 0.001f); break;   // le balai fait un aller-retour
    case AllumeCigare: v.boutons[AllumeCigare] = 1; break;
    case FreinMain: return false;   // il suit la touche de frein, comme avant
    case LevierVitesses: return false;   // il suit le rapport engagé
    default: if (!elec) return false; v.actifs ^= uint16_t(1u << b); if (b == Detresse) v.clignoT = 0; break;
  }
  evenement(v, "bouton", b == Clignotant ? v.cligno : b == EssuieGlace ? v.essuie : b == Feux ? v.phares : b == LaveGlace || b == AllumeCigare ? 1 : allume(v, b), b); return true;
}

// une fois par tic
void Parc::habitacle(Vehicule& v, double dt) {
  const VehiculeCfg& c = cfg(v); if (c.genre != Genre::Roues) return; const float h = float(dt); auto& B = v.boutons;
  for (int k = 0; k < 4; ++k) v.glaces[size_t(k)] = vers(v.glaces[size_t(k)], v.glacesVoulues[size_t(k)], h / 2.2f);   // trois tours et demi de manivelle
  // clignotants : 90 éclats par minute ; le commodo revient seul quand le volant se redresse
  const bool detresse = allume(v, Detresse); if (v.epave) { v.cligno = 0; v.essuie = 0; v.actifs = 0; }
  if (v.cligno || detresse) { v.clignoT += h; if (v.clignoT >= 0.667f) v.clignoT -= 0.667f; v.clignoAllume = v.clignoT < 0.36f; } else { v.clignoT = 0; v.clignoAllume = false; }
  if (v.cligno) { const float a = v.angleVolant * float(v.cligno); if (a > 1.2f) v.clignoArme = true; else if (v.clignoArme && a < 0.35f) { v.cligno = 0; v.clignoArme = false; } }
  // essuie-glace : une période par aller-retour, 45 ou 65 par minute ; arrêté, le balai finit sa course
  if (v.essuie || v.essuieT > 0) { v.essuieT += h * (v.essuie == 2 ? 1.08f : 0.75f); if (v.essuieT >= 1) v.essuieT = v.essuie ? v.essuieT - 1 : 0; }
  const auto but = [&](int b, float x, float vite) { B[size_t(b)] = vers(B[size_t(b)], x, h * vite); };
  but(Cle, v.demarreur > 0 ? 1.f : v.marche ? 0.6f : 0.f, 5); but(Feux, v.phares, 7); but(FeuxRoute, allume(v, FeuxRoute), 7); but(Clignotant, float(v.cligno), 8); but(EssuieGlace, float(v.essuie) * 0.5f, 7); but(LaveGlace, 0, 3); but(AllumeCigare, 0, 0.12f);
  but(Starter, v.marche && v.temperature < 45 ? 1.f : 0.f, 4); for (int b : {int(Detresse), int(Degivrage), int(Brouillard), int(Ventilateur)}) but(b, allume(v, b), 9);
  but(LevierVitesses, v.bascule > 0 ? 0.5f : v.rapport < 0 ? 0.f : v.rapport & 1 ? 1.f : 0.f, 6); but(FreinMain, v.freinMain, 5);
  for (int k = 0; k < 4; ++k) { B[size_t(GlaceAvG + k)] = v.glaces[size_t(k)]; const size_t p = size_t(PorteAvG + k); const bool dedans = v.porteSiege >= 0 && porteDuSiege(v, v.porteSiege) == int(p) && !v.occupants.empty() && size_t(v.porteSiege) < v.occupants.size() && v.occupants[size_t(v.porteSiege)] < 0; B[size_t(TireAvG + k)] = dedans ? v.poignees[p] : 0; B[size_t(PoigneeAvG + k)] = dedans ? 0 : v.poignees[p]; }
}
// la commande que le regard désigne : rayon de l'œil, monde ; −1 si rien
int Parc::boutonVise(const V3& o, const V3& d, double portee) const {
  const Unite& u = m_.unites[size_t(m_.joueur)]; if (u.vehicule < 0) return -1; const Vehicule& v = V[size_t(u.vehicule)]; const VehiculeCfg& c = cfg(v); const Axes A = axesDe(v); const V3 l = A.versLocal(o - origine(v)), k = A.versLocal(d); int b = -1; double mieux = 1;
  for (int i = 0; i < PoigneeAvG; ++i) { const Commande& q = c.commandes[size_t(i)]; if (!q.genre || i == LevierVitesses || i == FreinMain) continue; const V3 r = q.centre - l; const double t = pt(r, k); if (t < 0.1 || t > portee) continue; const V3 e = r - k * t; const double ecart = std::sqrt(pt(e, e)) / (i >= GlaceAvG ? 0.07 : 0.03); if (ecart < mieux) { mieux = ecart; b = i; } }
  return b;
}
bool Parc::peindre(int i, uint32_t c1, int64_t c2) { if (i < 0 || size_t(i) >= V.size()) return false; Vehicule& v = V[size_t(i)]; v.couleur = c1 & 0xffffff; if (c2 >= 0) { v.couleur2 = uint32_t(c2) & 0xffffff; v.couleur2Mise = true; } ++v.apparence; return true; }
int Parc::decalquer(int i, const Decalque& d) {
  if (i < 0 || size_t(i) >= V.size() || d.image.empty() || d.largeur <= 0 || d.hauteur <= 0 || V[size_t(i)].decalques.size() >= 16) return -1; Vehicule& v = V[size_t(i)]; Decalque q = d; const double n = std::sqrt(pt(d.n, d.n)); if (n < 1e-6) return -1; q.n = d.n * (1 / n);
  V3 h = d.haut - q.n * pt(d.haut, q.n); double l = std::sqrt(pt(h, h)); if (l < 1e-3) { h = V3{0, 0, 1} - q.n * q.n.z; l = std::sqrt(pt(h, h)); } q.haut = h * (1 / l); v.decalques.push_back(q); ++v.apparence; return int(v.decalques.size()) - 1;
}
bool Parc::effacerDecalque(int i, int k) { if (i < 0 || size_t(i) >= V.size()) return false; Vehicule& v = V[size_t(i)]; if (k < 0) v.decalques.clear(); else if (size_t(k) < v.decalques.size()) v.decalques.erase(v.decalques.begin() + k); else return false; ++v.apparence; return true; }
}  // namespace g1
