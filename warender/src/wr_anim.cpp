#include <wr/wr_anim.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace wr::anim {

bool Clip::ancre(int pied, float image) const {
  for (const Appui& a : appuis) if (a.pied == pied && image >= float(a.debut) && (image <= float(a.fin) || (boucle && a.fin == images - 1))) return true;
  return false;
}

int Banque::ajouter(Clip c) {
  const int i = int(clips.size()); if (!index.emplace(c.nom, i).second) return -1;
  clips.push_back(std::move(c)); return i;
}
int Banque::trouver(const std::string& nom) const { const auto it = index.find(nom); return it == index.end() ? -1 : it->second; }

// Même règle que ClipLib::tableClip : colonne remplie la plus proche, du même côté. Une colonne 0° vide l'emporte si elle est la
// plus proche : tout droit, il n'y a pas de clip de transition à jouer.
int Banque::cellule(int ligne, float deg) const {
  const auto it = table.find(ligne); if (it == table.end()) return -1;
  const float a = std::fabs(deg); int best = -1; float ecart = 1e9f;
  for (int k = 0; k <= 8; ++k) {
    const int c = it->second[size_t(deg >= 0 ? 9 + k : 8 - k)]; if (c < 0 && k > 0) continue;
    const float e = std::fabs(a - 22.5f * float(k)); if (e < ecart - 1e-4f) { ecart = e; best = c; }
  }
  return best;
}

std::string valider(const Clip& c) {
  const int fin = c.images - 1;
  if (c.nom.empty()) return "nom vide";
  if (c.images < 1 || !(c.fps > 0)) return "images ou fps invalide";
  if (c.periode < 0 || c.periode > c.images || (c.periode > 0 && c.periode < c.images - 1)) return "période de boucle invalide";
  if (c.masque == 0 || (c.masque & ~CORPS)) return "masque invalide";
  if ((c.masque & BAS) && c.masque != CORPS) return "masque : un clip qui pilote le bas pilote tout le corps ; sinon, haut seul";
  if (c.couche == Couche::Locomotion && c.masque != CORPS) return "la locomotion pilote tout le corps";
  if (c.sortie < 0 || c.sortie > fin) return "image de sortie hors du clip";
  const Fenetre& f = c.cancel;
  if ((f.ouverture < 0) != (f.fermeture < 0)) return "fenêtre d'interruption incomplète";
  if (f.ouverture >= 0 && (f.ouverture > f.fermeture || f.fermeture > fin)) return "fenêtre d'interruption hors du clip";
  for (const Appui& a : c.appuis) if (a.debut < 0 || a.debut > a.fin || a.fin > fin || a.pied < 0 || a.pied > 1) return "appui hors du clip";
  return {};
}

std::vector<Appui> detecterAppuis(std::span<const Point> gauche, std::span<const Point> droit, float fps, const Declares& d) {
  std::vector<Appui> r; if (!(fps > 0)) return r;
  float sol = 1e9f; for (const auto& s : {gauche, droit}) for (const Point& q : s) sol = std::min(sol, q.y);   // cheville la plus basse du clip, les deux pieds confondus
  for (int pied = 0; pied < 2; ++pied) {
    const auto p = pied ? droit : gauche; const int n = int(p.size()); if (n < 2) continue;
    int debut = -1;
    for (int i = 0; i <= n; ++i) {
      bool pose = false;
      if (i < n) {
        const Point &a = p[size_t(std::max(0, i - 1))], &b = p[size_t(std::min(n - 1, i + 1))];
        const float dt = float(std::min(n - 1, i + 1) - std::max(0, i - 1)) / fps, dx = b.x - a.x, dz = b.z - a.z;
        pose = p[size_t(i)].y <= sol + d.appuiHauteur && std::sqrt(dx * dx + dz * dz) / dt <= d.appuiVitesse;
      }
      if (pose && debut < 0) debut = i;
      if (!pose && debut >= 0) { if (i - debut >= d.appuiImagesMin) r.push_back({debut, i - 1, pied}); debut = -1; }
    }
  }
  std::stable_sort(r.begin(), r.end(), [](const Appui& a, const Appui& b) { return a.debut < b.debut; });
  return r;
}

// ------------------------------------------------------------------------------------------------ graphe
static int allure(const Declares& d, float v) {
  int k = 0; for (int i = 1; i < 5; ++i) if (std::fabs(v - d.allures[i]) < std::fabs(v - d.allures[k])) k = i;
  return k;
}

Graphe::Graphe(const Banque& b, const Declares& d) : B_(b), D_(d) { jouer(corps_, b.boucles[0], 0); }

float Graphe::fonduSortie() const { return std::max(D_.fonduSortieMin, std::min(D_.fonduSortieMax, D_.fonduSortie)); }

const RegleFondu* Graphe::regle(int de, int vers) const {
  static constexpr const char* COUCHES[] = {"locomotion", "tactique", "contextuelle"};
  const auto va = [&](const std::string& s, int i) { if (s == "*") return true; if (i < 0) return s == "rien"; const Clip& c = clip(i); return s == COUCHES[size_t(c.couche)] || (s.starts_with("famille:") && s.compare(8, s.npos, c.famille) == 0); };
  for (const RegleFondu& r : D_.fondus) if (va(r.de, de) && va(r.vers, vers)) return &r;
  return nullptr;
}

float Graphe::imageSurAppui(int b) const {
  if (b < 0 || corps_.cur.clip < 0) return 0;
  const Clip& c = clip(corps_.cur.clip); const bool g = c.ancre(0, corps_.cur.image), d = c.ancre(1, corps_.cur.image); if (g == d) return 0;
  for (const Appui& a : clip(b).appuis) if (a.pied == int(d)) return float(a.debut);
  return 0;
}

void Graphe::jouer(Voie& v, int c, float fondu, float image) {
  const RegleFondu* r = regle(v.cur.clip, c); if (r && r->duree >= 0) fondu = r->duree;
  if (v.poids() < 1) ++v.coupes;
  v.lisse = r && r->lisse;
  v.prec = v.cur; v.cur = {c, image}; v.ecoule = 0; v.duree = v.prec.clip < 0 && &v == &corps_ ? 0 : fondu;
}

bool Graphe::enAction() const { return corps_.cur.clip >= 0 && clip(corps_.cur.clip).couche != Couche::Locomotion; }

bool Graphe::interruptible(const Voie& v) const {
  if (v.cur.clip < 0) return true;
  const Clip& c = clip(v.cur.clip); if (c.boucle) return true;
  return c.cancel.ouverture >= 0 && v.cur.image >= float(c.cancel.ouverture) && v.cur.image <= float(c.cancel.fermeture);
}

std::vector<Reponse> Graphe::arbitrer(std::span<const int> demandes) {
  std::vector<Reponse> r(demandes.size(), Reponse::Invalide); std::vector<size_t> ordre(demandes.size()); std::iota(ordre.begin(), ordre.end(), size_t(0));
  const auto connu = [&](size_t i) { return demandes[i] >= 0 && size_t(demandes[i]) < B_.clips.size() && clip(demandes[i]).couche != Couche::Locomotion; };
  std::stable_sort(ordre.begin(), ordre.end(), [&](size_t a, size_t b) { return (connu(a) ? int(clip(demandes[a]).couche) : -1) > (connu(b) ? int(clip(demandes[b]).couche) : -1); });
  bool corpsPris = false, hautPris = false;
  for (size_t i : ordre) {
    if (!connu(i)) continue;   // la locomotion ne se demande pas : elle suit la commande
    const int c = demandes[i]; const bool entier = clip(c).masque == CORPS;
    if (corpsPris || (hautPris && (!entier || clip(haut_.cur.clip).couche >= clip(c).couche))) { r[i] = Reponse::VoieOccupee; continue; }
    // la locomotion se coupe à n'importe quelle image ; une action, seulement dans sa fenêtre
    if ((enAction() && !interruptible(corps_)) || !interruptible(haut_)) { r[i] = Reponse::FenetreFermee; continue; }
    if (entier) { relacherHaut(); jouer(corps_, c, D_.fonduEntree); corpsPris = true; }
    else { jouer(haut_, c, D_.fonduEntree); hautPris = true; }
    r[i] = Reponse::Accepte;
  }
  return r;
}

void Graphe::relacherHaut() { if (haut_.cur.clip >= 0) jouer(haut_, -1, fonduSortie()); }
void Graphe::relacherCorps() { if (enAction() && clip(corps_.cur.clip).boucle) rendreMain(fonduSortie()); }

// Cellule d'Animetable (allure, angle) : départ si le corps était à l'arrêt, virage s'il courait, sinon boucle de l'allure.
void Graphe::rendreMain(float fondu) {
  const int v = allure(D_, cmd_.vitesse); const Clip* c = corps_.cur.clip >= 0 ? &clip(corps_.cur.clip) : nullptr;
  const int avant = !c ? 0 : c->couche == Couche::Locomotion ? but_ : c->allureSortie >= 0 ? c->allureSortie : allure(D_, c->racine.vitesse);
  int t = -1;
  if (v > 0 && avant == 0) t = B_.cellule(B_.lignes.depart[v], cmd_.angleDeg);
  else if (v == 0 && avant > 0) t = B_.cellule(B_.lignes.arret[std::min(avant, 4)], 0);
  else if (v > 0 && std::fabs(cmd_.angleDeg) >= D_.virageAngleMin) t = B_.cellule(B_.lignes.virage[v], cmd_.angleDeg);
  but_ = v;
  if (t >= 0) { jouer(corps_, t, fondu); return; }
  const int b = B_.boucles[size_t(v)]; float image = 0;
  if (c && b >= 0 && c->couche == Couche::Locomotion && c->boucle) image = corps_.cur.image / c->tour() * clip(b).tour();   // même pied d'appui
  else if (const RegleFondu* r = regle(corps_.cur.clip, b); r && r->pied) image = imageSurAppui(b);
  jouer(corps_, b, fondu, image);
}

void Graphe::locomotion() {
  const int v = allure(D_, cmd_.vitesse); const Clip* c = corps_.cur.clip >= 0 ? &clip(corps_.cur.clip) : nullptr;
  if (v == 0 && but_ == 0 && c && c->boucle && std::fabs(cmd_.angleDeg) >= D_.pivotAngleMin) {   // pivot sur place
    const int t = B_.cellule(B_.lignes.pivot, cmd_.angleDeg); if (t >= 0 && t != B_.boucles[0]) { jouer(corps_, t, D_.fonduTransition); return; } }
  if (!c || c->boucle) { if (v != but_ || (v > 0 && std::fabs(cmd_.angleDeg) >= D_.virageAngleMin && B_.cellule(B_.lignes.virage[v], cmd_.angleDeg) >= 0)) rendreMain(D_.fonduBoucle); return; }
  if (corps_.cur.image >= float(c->sortie)) { but_ = v; const int b = B_.boucles[size_t(v)]; const RegleFondu* r = regle(corps_.cur.clip, b); jouer(corps_, b, D_.fonduBoucle, r && r->pied ? imageSurAppui(b) : 0); }
  else if (interruptible(corps_) && (v == 0) != (but_ == 0)) rendreMain(D_.fonduTransition);   // arrêt demandé pendant un départ, et l'inverse
}

// Les boucles de PES ont leurs appuis aux mêmes phases : deux allures voisines se mélangent image à image, et la foulée suit la vitesse.
void Graphe::accorder(Lecture& l, float pas) const {
  if (l.clip < 0) return;
  const int k = int(std::find(B_.boucles.begin(), B_.boucles.end(), l.clip) - B_.boucles.begin()); const float v = cmd_.vitesse;
  if (k < 1 || k > 4 || !(v > 0)) return;
  const int n = v > D_.allures[k] ? k + 1 : k - 1; const bool voisine = n >= 1 && n <= 4 && B_.boucles[size_t(n)] >= 0; float but = voisine ? (v - D_.allures[k]) / (D_.allures[n] - D_.allures[k]) : 0;
  but = std::clamp(but, 0.f, 1.f);
  if (voisine && l.mix != B_.boucles[size_t(n)]) { if (l.mix < 0 || l.poidsMix <= pas) { l.mix = B_.boucles[size_t(n)]; l.poidsMix = pas >= 1 ? but : 0; } else but = 0; }   // changement de voisine : en passant par zéro
  l.poidsMix += std::clamp(but - l.poidsMix, -pas, pas);
  const float i0 = clip(l.clip).tour(), i1 = l.mix >= 0 ? clip(l.mix).tour() : i0; l.cadence = i0 / (i0 + (i1 - i0) * l.poidsMix);
  if (!voisine) l.cadence *= std::clamp(v / D_.allures[k], D_.cadenceMin, D_.cadenceMax);
}

void Graphe::tick(float dt, const Commande& c) {
  cmd_ = c; accorder(corps_.cur, dt / std::max(0.01f, D_.fonduBoucle));
  const auto avancer = [&](Voie& v) {
    for (Lecture* l : {&v.cur, &v.prec}) { if (l->clip < 0) continue;
      const Clip& k = clip(l->clip); l->image += dt * k.fps * l->cadence;
      if (k.boucle) l->image = std::fmod(l->image, k.tour()); else l->image = std::min(l->image, float(k.images - 1)); }
    v.ecoule += dt; if (v.ecoule >= v.duree) v.prec = {};
  };
  avancer(corps_); avancer(haut_);
  if (haut_.cur.clip >= 0) { const Clip& h = clip(haut_.cur.clip); if (!h.boucle && haut_.cur.image >= float(h.sortie)) relacherHaut(); }
  if (!enAction()) locomotion();
  else { const Clip& a = clip(corps_.cur.clip); if (!a.boucle && corps_.cur.image >= float(a.sortie)) rendreMain(fonduSortie()); }
  if (corps_.cur.mix < 0) accorder(corps_.cur, 1);                         // boucle qui vient de démarrer : poids voulu tout de suite
}

float Graphe::poidsHaut() const { const float w = haut_.poids(); return (haut_.cur.clip >= 0 ? w : 0.f) + (haut_.prec.clip >= 0 ? 1.f - w : 0.f); }

float Graphe::poidsBoucles() const {
  const float w = corps_.poids(); const auto l = [&](const Lecture& x) { return x.clip >= 0 && clip(x.clip).boucle && clip(x.clip).couche == Couche::Locomotion ? 1.f : 0.f; };
  return l(corps_.cur) * w + l(corps_.prec) * (1 - w);
}

bool Graphe::piedAncre(int pied) const {   // clip dominant du fondu
  const Lecture& l = corps_.poids() >= 0.5f || corps_.prec.clip < 0 ? corps_.cur : corps_.prec;
  return l.clip >= 0 && clip(l.clip).ancre(pied, l.image);
}

}  // namespace wr::anim
