#include <wr/wr_soldats.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wr::anim {
static constexpr float PI = 3.14159265f;
static float vers(float x, float but, float k) { return x + (but - x) * k; }
static float angle(float a) { return std::remainder(a, 2 * PI); }
static Quat lacetQ(float a) { return autour({0, 1, 0}, a); }

// ------------------------------------------------------------------------------------------------ mouvements
int Mouvements::trouver(const std::string& n) const { for (size_t i = 0; i < clips.size(); ++i) if (clips[i].nom == n) return int(i); return -1; }
void Mouvements::lire(int clip, float image, bool boucle, PoseOs& p, Position* racine) const {
  const Mouvement& c = clips[size_t(clip)]; const float n = float(c.images - 1); if (!std::isfinite(image)) image = 0;
  if (boucle && n > 0) { image = std::fmod(image, n); if (image < 0) image += n; } else image = std::clamp(image, 0.f, n);
  const int a = std::min(int(image), c.images - 1), b = std::min(a + 1, c.images - 1); const float w = image - float(a);
  const auto cle = [&](int k, PoseOs& o, Position& r) { const int16_t* v = c.d.data() + size_t(k) * MOTS_MOUVEMENT;
    for (size_t j = 0; j < NB_OS; ++j, v += 4) o.q[j] = normer({float(v[0]), float(v[1]), float(v[2]), float(v[3])});
    o.bassin = {v[0] * 1e-3f, v[1] * 1e-3f, v[2] * 1e-3f}; r = {v[3] * 1e-3f, v[4] * 1e-3f, v[5] * 1e-3f}; };
  PoseOs x, y; Position u, v; cle(a, x, u); cle(b, y, v); p = melanger(x, y, w);
  if (racine) *racine = {vers(u.x, v.x, w), vers(u.z, v.z, w), vers(u.cap, v.cap, w)};
}
void Mouvements::ranger() {
  static const char* const SENS[4] = {"pes_avant_", "pes_arriere_", "pes_cote_g_", "pes_cote_d_"}; mur = trouver("mgs2_mur_attente"); saut[0] = trouver("wd2_franchir_arret"); saut[1] = trouver("wd2_franchir_trot");
  for (int k = 1; k < melee::NB_MOVES; ++k) for (int v = 0; v < 2; ++v) { const int c = trouver("wd2_cac_" + std::to_string(k) + (v ? "_v" : "_a")); cac[k][v] = c >= 0 && clips[size_t(c)].images == melee::TIMINGS[k].last - melee::TIMINGS[k].first + 1 ? c : -1; }
  const auto hanches = [&](int c, float image) { PoseOs p; lire(c, image, false, p); const Monde w = deployer(a, p); return (w.p[CUISSE_G] + w.p[CUISSE_D]) * 0.5f; };
  for (size_t k = 0; k < size_t(veh::Move::Count); ++k) { const veh::Timing& t = veh::MOVES[k]; const int c = *t.clip ? trouver(t.clip) : -1; veh[k] = c >= 0 && clips[size_t(c)].images == int(t.last - t.first) + 1 ? c : -1; vehBassin[k] = veh[k] >= 0 ? hanches(c, veh::leaving(veh::Move(k)) ? 0.f : t.seated - t.first) : Point{}; }
  for (size_t k = 0; k < size_t(veh::Seat::Count); ++k) { assis[k] = *veh::SEATS[k] ? trouver(veh::SEATS[k]) : -1; assisBassin[k] = assis[k] >= 0 ? hanches(assis[k], 0) : Point{}; }
  for (int s = 0; s < 4; ++s) { nPes[s] = 0; for (int k = 1; k <= 4; ++k) if (const int c = trouver(SENS[s] + std::to_string(k)); c >= 0 && clips[size_t(c)].vitesse > 0.3f && clips[size_t(c)].images > 2 && (!nPes[s] || clips[size_t(c)].vitesse > clips[size_t(pes[s][nPes[s] - 1])].vitesse)) pes[s][nPes[s]++] = c; }
  for (int f = 0; f < handling::NB_FAMILIES; ++f) for (int a = 0; a < handling::NB_ACTS; ++a) { const handling::Clip& h = handling::clip_of(handling::Family(f), handling::Act(a)); const int c = trouver(std::string(h.name)); man[f][a] = c >= 0 && clips[size_t(c)].images == h.t.frames && !clips[size_t(c)].main.empty() ? c : -1; 
    if (man[f][a] >= 0 && h.t.insert > 0) { const Point ch = maniement(c, float(h.t.insert)).paume; float d = 1e9f; for (int i = 0; i < h.t.take; ++i) if (const float x = norme(maniement(c, float(i)).paume - ch); x < d) { d = x; prise[f][a] = float(i); } prisEcart[f][a] = d; } }
}
Maniement Mouvements::maniement(int clip, float image) const {
  const Mouvement& c = clips[size_t(clip)]; image = std::isfinite(image) ? std::clamp(image, 0.f, float(c.images - 1)) : 0.f; const int a = int(image), b = std::min(a + 1, c.images - 1); const int16_t *x = c.main.data() + size_t(a) * MOTS_MAIN, *y = c.main.data() + size_t(b) * MOTS_MAIN; float v[MOTS_MAIN]; for (size_t i = 0; i < MOTS_MAIN; ++i) v[i] = vers(float(x[i]), float(y[i]), image - float(a)) * 1e-3f;
  const auto q = [](const int16_t* z) { return normer({float(z[12]), float(z[13]), float(z[14]), float(z[15])}); }; return {{v[0], v[1], v[2]}, unite({v[3], v[4], v[5]}), unite({v[6], v[7], v[8]}), {v[9], v[10], v[11]}, slerp(q(x), q(y), image - float(a)), std::clamp(v[16], 0.f, 1.f)};
}
void mesurerCycles(const Armature& a, Mouvement& m, Point sens) {   // première harmonique la plus forte de l'écart entre les chevilles, dans le sens de la marche
  Mouvements t; t.a = a; t.clips.push_back(m); const int n = m.images - 1; if (n < 2) return; std::vector<float> s;
  for (int i = 0; i < n; ++i) { PoseOs p; t.lire(0, float(i), false, p); const Monde w = deployer(a, p); const Point d = w.p[PIED_G] - w.p[PIED_D]; s.push_back(d.x * sens.x + d.z * sens.z); }
  float mieux = 0;
  for (int c = 1; c <= 12; ++c) { float re = 0, im = 0; for (int i = 0; i < n; ++i) { const float o = 2 * PI * float(c * i) / float(n); re += s[size_t(i)] * std::cos(o); im += s[size_t(i)] * std::sin(o); }
    const float f = std::hypot(re, im); if (f > mieux * 1.05f) { mieux = f; m.cycles = c; m.phase = std::atan2(im, re) / (2 * PI); } }   // pied gauche le plus en avant à cette phase
}

// ------------------------------------------------------------------------------------------------ fichiers : en-tête, puis données brutes petit-boutistes
namespace {
struct Ecrit { std::vector<uint8_t> o; template <class T> void val(const T& v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); o.insert(o.end(), p, p + sizeof v); }
  template <class T> void tab(const std::vector<T>& v) { val(uint32_t(v.size())); const auto* p = reinterpret_cast<const uint8_t*>(v.data()); o.insert(o.end(), p, p + v.size() * sizeof(T)); }
  void nom(const std::string& s) { tab(std::vector<char>(s.begin(), s.end())); } };
struct Lit { const std::vector<uint8_t>& o; size_t p = 0; bool ok = true;
  template <class T> void val(T& v) { if (o.size() - p < sizeof v) { ok = false; return; } std::memcpy(&v, o.data() + p, sizeof v); p += sizeof v; }
  template <class T> void tab(std::vector<T>& v) { uint32_t n = 0; val(n); if (!ok || (o.size() - p) / sizeof(T) < n) { ok = false; return; } v.resize(n); if (n) std::memcpy(v.data(), o.data() + p, n * sizeof(T)); p += n * sizeof(T); }
  void nom(std::string& s) { std::vector<char> v; tab(v); s.assign(v.begin(), v.end()); } };
bool armatureValide(const Armature& a) { for (size_t i = 0; i < NB_OS; ++i) if (i ? a.parent[i] < 0 || a.parent[i] >= int(i) : a.parent[0] != -1) return false; return true; }
}  // namespace
std::vector<uint8_t> ecrireMouvements(const Mouvements& m) {
  Ecrit e; e.val(uint32_t(0x564d5257)); e.val(uint32_t(2)); e.val(m.a); e.val(m.tenue); e.val(uint32_t(m.clips.size()));
  for (const Mouvement& c : m.clips) { e.nom(c.nom); e.val(c.images); e.val(c.fps); e.val(c.vitesse); e.val(c.cycles); e.val(c.phase); e.tab(c.d); e.tab(c.main); } return e.o;
}
bool lireMouvements(Mouvements& m, const std::vector<uint8_t>& o, std::string& err) {
  Lit l{o}; uint32_t magie = 0, ver = 0, n = 0; l.val(magie); l.val(ver); Mouvements r; l.val(r.a); l.val(r.tenue); l.val(n);
  if (!l.ok || magie != 0x564d5257 || ver < 1 || ver > 2 || !armatureValide(r.a)) { err = "mouvements : « WRMV » version 1 ou 2 attendu"; return false; }
  for (uint32_t i = 0; i < n && l.ok; ++i) { Mouvement c; l.nom(c.nom); l.val(c.images); l.val(c.fps); l.val(c.vitesse); l.val(c.cycles); l.val(c.phase); l.tab(c.d); if (ver > 1) l.tab(c.main);
    if (!l.ok || (!c.main.empty() && c.main.size() != size_t(c.images) * MOTS_MAIN) || c.images < 1 || c.cycles < 1 || !(c.fps > 0) || c.d.size() != size_t(c.images) * MOTS_MOUVEMENT) { err = "mouvements : clip « " + c.nom + " » illisible"; return false; } r.clips.push_back(std::move(c)); }
  if (!l.ok) { err = "mouvements : fichier tronqué"; return false; }
  for (const char* k : {"wd2_repos_combat", "wd2_repos_calme", "wd2_marche_fusil", "wd2_trot_tactique", "wd2_course_combat", "wd2_visee_tangage", "wd2_visee_accroupi_tangage", "wd2_recharge_fusil", "wd2_grenade_debout", "wd2_touche_torse",
                        "wd2_mort_avant_1", "wd2_mort_abri", "wd2_civil_repos", "wd2_civil_marche", "wd2_civil_fuite", "wd2_civil_accroupi"}) if (r.trouver(k) < 0) { err = std::string("mouvements : clip absent : ") + k; return false; }
  r.ranger(); m = std::move(r); return true;
}
std::vector<uint8_t> ecrireModele(const Modele& m) {
  Ecrit e; e.val(uint32_t(0x4d505257)); e.val(uint32_t(2)); e.nom(m.nom); e.val(m.a); e.val(m.repos); e.val(m.echelle); e.val(m.cheville); e.val(m.chevilleRef); e.val(m.doigts);
  for (const Maillage& l : m.lod) { e.tab(l.s); e.tab(l.i); } e.val(m.taille); e.tab(m.couleur); e.tab(m.normale); return e.o;
}
bool lireModele(Modele& m, const std::vector<uint8_t>& o, std::string& err) {
  Lit l{o}; uint32_t magie = 0, ver = 0; Modele r; l.val(magie); l.val(ver); if (!l.ok || magie != 0x4d505257 || ver < 1 || ver > 2) { err = "personnage : « WRPM » version 1 ou 2 attendu"; return false; }
  l.nom(r.nom); l.val(r.a); l.val(r.repos); l.val(r.echelle); l.val(r.cheville); l.val(r.chevilleRef); if (ver > 1) l.val(r.doigts); for (Maillage& x : r.lod) { l.tab(x.s); l.tab(x.i); } l.val(r.taille); l.tab(r.couleur); l.tab(r.normale);
  bool bon = l.ok && armatureValide(r.a) && r.taille >= 0 && r.taille <= 8192;
  if (bon) for (const Maillage& x : r.lod) { bon = bon && !x.s.empty() && x.i.size() % 3 == 0; for (uint32_t i : x.i) bon = bon && i < x.s.size(); for (const SommetPerso& s : x.s) for (uint8_t b : s.os) bon = bon && b < NB_MATRICES; }
  if (!bon) { err = "personnage : fichier illisible"; return false; } m = std::move(r); return true;
}

// ------------------------------------------------------------------------------------------------ animation
// Franchissement. Le cœur fait avancer le corps en ligne droite ; le clip, lui, ralentit et accélère : l'affichage suit le clip, calé sur l'obstacle, et retombe juste.
static float distanceClip(const Mouvements* M, bool course, float t) {      // m du bassin à l'obstacle, − avant
  const int c = M ? M->saut[course] : -1; const VaultTiming& R = course ? VAULT_RUN : VAULT_STAND; if (c < 0) return t < R.over ? -VAULT_BEFORE_M * (1 - t / R.over) : VAULT_AFTER_M * (t - R.over) / (1 - R.over);
  PoseOs p; Position r; M->lire(c, t * float(M->clips[size_t(c)].images - 1), false, p, &r); return r.z;
}
void Soldat::calerSaut(float dt, const EntreeSoldat& e, const Mouvements* M) {
  const VaultTiming& R = e.sautCourse ? VAULT_RUN : VAULT_STAND; const bool debut = e.saut > 0 && (saut_ <= 0 || e.saut < sautDerniere_ - 0.2f);
  if (e.saut <= 0 || e.mort) { if (saut_ > 0 && saut_ < 1 && !e.mort) saut_ = std::min(1.f, saut_ + dt / R.duration_s); if (saut_ >= 1 || e.mort) saut_ = 0; if (e.saut <= 0) { sautDerniere_ = 0; if (saut_ <= 0) return; } if (e.mort) return; }
  else { sautCap_ = e.sautCap; const float av = e.sautAvant, lin = e.saut < R.over ? -av * (1 - e.saut / R.over) : VAULT_AFTER_M * (e.saut - R.over) / (1 - R.over); sautPoint_ = {e.x - std::sin(sautCap_) * lin, e.y, e.z - std::cos(sautCap_) * lin}; sautDist_ = av;
    saut_ = debut ? e.saut : std::min(1.f, saut_ + dt / R.duration_s); saut_ += std::clamp(e.saut - saut_, -0.2f, 0.2f) * std::min(1.f, dt * 6); sautDerniere_ = e.saut; }   // le cœur avance par pas de 50 ms, l'affichage en continu
  float d = distanceClip(M, e.sautCourse, saut_); if (d < 0) d *= sautDist_ / VAULT_BEFORE_M; const Point but{sautPoint_.x + std::sin(sautCap_) * d, sautPoint_.y, sautPoint_.z + std::cos(sautCap_) * d}; const float k = std::min(1.f, dt * 12 + fSaut_.value); ou_ = ou_ + (but - ou_) * k; lacet_ = angle(lacet_ + angle(sautCap_ - lacet_) * std::min(1.f, dt * 14));
}
// Corps entier de Watch Dogs 2, sauf le bras droit qui garde l'arme ; main gauche à plat sur l'appui. Sans le clip : genoux levés, bassin au-dessus (DÉCLARÉ).
bool Soldat::sauter(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, PoseOs& p) {
  BlendContext c; c.speed_mps = std::hypot(vitesse_.x, vitesse_.z); c.stress = e.stress; const bool oui = saut_ > 0; const BlendRule R = resolve_blend_rule(oui ? Stance::Moving : Stance::Vault, oui ? Stance::Vault : Stance::Moving, c);
  fSaut_.to(oui ? 1.f : 0.f, compute_circumstantial_duration(R, c.speed_mps, e.stress, e.alerte == Alertness::Combat), R.curve); fSaut_.tick(dt); const float w = fSaut_.value; if (w <= 0) return false;
  const float t = oui ? saut_ : 1; const int k = M ? M->saut[e.sautCourse] : -1; PoseOs x = p;
  if (k >= 0) M->lire(k, t * float(M->clips[size_t(k)].images - 1), false, x);
  else { const float h = std::sin(PI * t), s = h * h * 0.62f; x.bassin.y += s; const Monde q = deployer(m.a, x); for (int a : {CUISSE_G, CUISSE_D}) { Point pied = q.p[size_t(a + 2)]; pied.y += s * 0.75f; pied.z += a == CUISSE_G ? 0.1f : -0.1f; ikDeuxOs(m.a, x, a, a + 1, a + 2, pied); } }
  // le bras droit garde son orientation par rapport au corps
  const Monde a = deployer(M ? M->a : m.a, p); Monde b = deployer(M ? M->a : m.a, x); if (e.arme) x.q[EPAULE_D] = inverse(b.q[POITRINE]) * a.q[EPAULE_D]; const uint16_t masque = uint16_t(e.arme ? FullBody & ~(RightArm | RightHand) : FullBody);
  PoseOs r = blend_masked(p, x, masque, w); if (e.arme) r.q[EPAULE_D] = slerp(p.q[EPAULE_D], x.q[EPAULE_D], w); p = r; return true;
}
// Corps à corps : le clip entier de Watch Dogs 2, dans la scène commune aux deux hommes. L'écart de départ (place et cap) se résorbe en un quart de seconde environ.
bool Soldat::luttant(float dt, const EntreeSoldat& e, const Mouvements* M, PoseOs& p) {
  const int c = M && e.cac && e.cac < melee::NB_MOVES ? M->cac[e.cac][e.cacVictime] : -1;
  if (c >= 0) { const Mouvement& m = M->clips[size_t(c)]; const bool debut = c != cacClip_ || e.cacT < cacT_ - 0.3f; const float fin = float(m.images - 1) / m.fps; if (debut) cacT_ = e.cacT; else { cacT_ = std::min(fin, cacT_ + dt); cacT_ += std::clamp(e.cacT - cacT_, -0.2f, 0.2f) * std::min(1.f, dt * 6); }
    Position r; M->lire(c, cacT_ * m.fps, false, cacPose_, &r); const float s = std::sin(e.cacCap), k = std::cos(e.cacCap); const Point but{e.cacX + r.x * k + r.z * s, ou_.y, e.cacZ - r.x * s + r.z * k}; const float cap = e.cacCap + r.cap;
    if (debut) { cacErr_ = {ou_.x - but.x, 0, ou_.z - but.z}; cacErrCap_ = angle(lacet_ - cap); if (norme(cacErr_) > 3 || (e.mort && mort_ < 0 && cacT_ >= fin)) { cacErr_ = {}; cacErrCap_ = 0; } cacAvant_ = derniere_; fCac_ = {}; }
    const float f = std::exp(-dt * 10); cacErr_ = cacErr_ * f; cacErrCap_ *= f; ou_ = {but.x + cacErr_.x, ou_.y, but.z + cacErr_.z}; lacet_ = angle(cap + cacErrCap_); }
  cacClip_ = c; fCac_.to(c >= 0 ? 1.f : 0.f, 0.15f, BlendCurve::Smooth); fCac_.tick(dt); if (fCac_.value <= 0) return false; p = melanger(c >= 0 ? cacAvant_ : p, cacPose_, fCac_.value); return true;
}
// Posture → règle → durée. Chaque poids part de sa valeur du moment : une transition coupée en route ne saute pas.
void Soldat::fondus(float dt, const EntreeSoldat& e, float v, const Reglages& r) {
  const bool vise = e.vise && !e.mort && !e.adosse && v < 4.8f, bas = (e.accroupi || e.peur) && !e.mort, mur = e.adosse && !e.mort; BlendContext c; c.speed_mps = v; c.armed = e.arme; c.alert = e.alerte; c.stress = e.stress; c.obstacle_m = mur ? 0.f : 1e9f; c.support_foot = v < 0.25f ? -1 : phase_ - std::floor(phase_) < 0.5f ? 0 : 1; c.cancellable = !e.mort;
  const Stance s = e.mort ? Stance::Dead : mur ? Stance::Cover : vise ? Stance::Aiming : v > 0.25f ? Stance::Moving : Stance::Calm; const bool alerte = e.alerte == Alertness::Combat;
  const auto regle = [&](Stance de, Stance a, float angle, BlendCurve& k) { if (!r.circonstances) { k = BlendCurve::Linear; return r.fondu; } BlendContext q = c; q.turn_deg = angle; const BlendRule R = resolve_blend_rule(de, a, q); k = R.curve; return compute_circumstantial_duration(R, v, e.stress, alerte); };
  BlendCurve k; float d = regle(posture_, s, 0, k); if (s == Stance::Dead && posture_ != Stance::Dead) { mortDuree_ = d; mortCourbe_ = k; }
  fVise_.to(vise ? 1.f : 0.f, d, k); fMur_.to(mur ? 1.f : 0.f, d, k); fAccroupi_.to(bas ? 1.f : 0.f, std::max(d, r.circonstances ? e.arme ? 0.14f : 0.4f : r.fondu), k);   // plier les genoux prend un peu plus de temps que lever une arme (DÉCLARÉ) ; sans arme en main il descend bien plus bas
  for (Fade* f : {&fVise_, &fMur_, &fAccroupi_}) f->tick(dt); vise_ = fVise_.value; adosse_ = fMur_.value; accroupi_ = fAccroupi_.value; if (mur) mur_ = e.mur; posture_ = s;
  // sens des jambes : suivi tel quel sous 22,5°, fondu au-delà
  const float but = v > 0.25f ? angle(std::atan2(vitesse_.x, vitesse_.z) - lacet_) : sens_, saut = std::fabs(angle(but - sens_)); constexpr float PAS = PI / 8;
  if (v <= 0.25f) sensT_ = 1; else if (sensT_ >= 1 && saut > PAS) { sensDe_ = sens_; sensT_ = 0; sensDuree_ = regle(Stance::Moving, Stance::Moving, saut * 180 / PI, sensCourbe_); }
  static constexpr float CENTRE[4] = {0, PI, PI / 2, -PI / 2}; int pole = pole_; if (std::fabs(angle(but - CENTRE[pole_])) > PI / 4 + 0.15f) for (int q = 0; q < 4; ++q) if (std::fabs(angle(but - CENTRE[q])) <= PI / 4) pole = q;   // marge : pas d'hésitation entre deux allures
  if (v > 0.25f && pole != pole_ && poleT_ >= 1) { poleAvant_ = pole_; pole_ = pole; poleT_ = 0; sensDuree_ = regle(Stance::Moving, Stance::Moving, 90, sensCourbe_); } if (poleT_ < 1) poleT_ = std::min(1.f, poleT_ + dt / sensDuree_);
  if (sensT_ < 1) { sensT_ = std::min(1.f, sensT_ + dt / sensDuree_); sens_ = angle(sensDe_ + angle(but - sensDe_) * ease(sensCourbe_, sensT_)); } else sens_ = but;
}
// Jambes de PES : l'allure du quadrant le plus proche (avant, arrière, pas de côté), hanches tournées du reste (45° au plus). Mélanger deux quadrants
// croise les foulées et fait patiner (MESURÉ) : on ne les mélange que le temps du fondu. Rend les foulées par seconde.
float Soldat::jambesPes(const Mouvements& M, float vm, PoseOs& p) {
  static constexpr float CENTRE[4] = {0, PI, PI / 2, -PI / 2}; const auto longueur = [&](int k) { const Mouvement& m = M.clips[size_t(k)]; return m.vitesse * float(m.images - 1) / (m.fps * float(m.cycles)); };
  const auto lire = [&](int k, PoseOs& o) { const Mouvement& m = M.clips[size_t(k)]; M.lire(k, float(m.images - 1) * (phase_ + m.phase) / float(m.cycles), true, o); };
  const Quat buste = p.q[BASSIN_] * p.q[VENTRE];
  const auto allure = [&](int cote, PoseOs& o) { const int* A = M.pes[cote]; const int n = M.nPes[cote]; int i = 0; while (i + 1 < n && vm > M.clips[size_t(A[i + 1])].vitesse) ++i; const float v0 = M.clips[size_t(A[i])].vitesse; PoseOs x; lire(A[i], x); float pas = longueur(A[i]);
    if (i + 1 < n && vm > v0) { const float w = (vm - v0) / (M.clips[size_t(A[i + 1])].vitesse - v0); PoseOs y; lire(A[i + 1], y); x = melanger(x, y, w); pas = vers(pas, longueur(A[i + 1]), w); }
    const float lent = std::min(1.f, vm / v0); o = p; for (int b = 0; b < VENTRE; ++b) o.q[size_t(b)] = slerp(p.q[size_t(b)], x.q[size_t(b)], lent); o.bassin = p.bassin + (x.bassin - p.bassin) * lent;   // sous la plus petite allure, la foulée raccourcit vers la pose arrêtée
    const float reste = std::clamp(angle(sens_ - CENTRE[cote]), -1.f, 1.f); const Quat h = lacetQ(reste * 0.7f) * o.q[BASSIN_]; o.q[HANCHE] = inverse(h) * lacetQ(reste * 0.3f) * h * o.q[HANCHE]; o.q[BASSIN_] = h; o.q[VENTRE] = inverse(h) * buste; return pas * lent; };   // le buste garde son orientation
  PoseOs x; float pas = allure(pole_, x); if (poleT_ < 1) { PoseOs y; const float w = ease(sensCourbe_, poleT_), q = allure(poleAvant_, y); x = melanger(y, x, w); x.q[VENTRE] = inverse(x.q[BASSIN_]) * buste; pas = vers(q, pas, w); }
  p = x; return vm / std::max(0.05f, pas);
}
// Le pied posé reste où il s'est posé. Il lâche quand la cheville monte ou que l'écart dépasse ce qu'une jambe rattrape sans se tordre.
void Soldat::verrouiller(float dt, const Modele& m, float cap, PoseOs& p) {
  const Monde w = deployer(m.a, p); const Quat Y = lacetQ(cap); const float l = norme(m.a.t[TIBIA_G]) + norme(m.a.t[PIED_G]) - 2e-3f;
  for (int k = 0; k < 2; ++k) { Pied& f = pied_[k]; const int a = k ? CUISSE_D : CUISSE_G; const Point c = w.p[size_t(a + 2)], brut = ou_ + tourner(Y, c); const float vite = dt > 1e-4f ? std::hypot(brut.x - f.brut.x, brut.z - f.brut.z) / dt : 0; f.brut = brut;
    const float ecart = std::hypot(f.monde.x - brut.x, f.monde.z - brut.z), v = std::hypot(vitesse_.x, vitesse_.z); const bool bas = c.y < m.cheville + (f.tenu ? 0.05f : 0.035f) && (f.tenu || vite < 0.3f + 0.45f * v);
    if (f.poids > 0 && ecart > 0.6f) f = {false, 0, {}, brut}; const bool pose = bas && ecart * (f.tenu ? 1.f : 0.f) < 0.16f + 0.02f * v;
    if (pose && !f.tenu) f.monde = brut + (f.monde - brut) * f.poids; f.tenu = pose; f.poids = pose ? 1.f : std::max(0.f, f.poids - dt / 0.1f); if (f.poids <= 0) continue;   // accroché là où il se trouve : aucun saut
    Point q = tourner(inverse(Y), Point{brut.x + (f.monde.x - brut.x) * f.poids, brut.y, brut.z + (f.monde.z - brut.z) * f.poids} - ou_); const Point h = w.p[size_t(a)]; const float dy = q.y - h.y, dh = std::hypot(q.x - h.x, q.z - h.z), mx = std::sqrt(std::max(0.f, l * l - dy * dy));
    if (dh > mx && dh > 1e-4f) { q.x = h.x + (q.x - h.x) * mx / dh; q.z = h.z + (q.z - h.z) * mx / dh; } ikDeuxOs(m.a, p, a, a + 1, a + 2, q); }
}
// les clips avec et sans arme ne tiennent pas le corps pareil : bassin, dos, tête et jambes passent de l'un à l'autre en même temps que les bras, sans saut
void Soldat::changerCorps(PoseOs& p, bool debut) {
  if (debut) { for (size_t k = 0; k < NB_OS; ++k) { Quat d = finCorps_.q[k] * inverse(p.q[k]); if (d.w < 0) d = {-d.x, -d.y, -d.z, -d.w}; ecartCorps_.q[k] = d; } ecartCorps_.bassin = finCorps_.bassin - p.bassin; corpsPris_ = 0; }
  else if (corpsPris_ < 1) corpsPris_ = dosPris_;
  if (corpsPris_ < 1) { const float k = 1 - ease(BlendCurve::Smooth, corpsPris_); for (size_t b = 0; b < NB_OS; ++b) if (b < size_t(BRAS_G_) || b > size_t(MAIN_D) || b == size_t(EPAULE_D)) p.q[b] = normer(slerp(Quat{}, ecartCorps_.q[b], k) * p.q[b]); p.bassin = p.bassin + ecartCorps_.bassin * k; }
  finCorps_ = p;
}
void Soldat::vivant(float dt, const EntreeSoldat& e, const Mouvements& M, const Reglages& r, PoseOs& p) {
  const auto clip = [&](const char* n) { return M.trouver(n); }; const float v = std::hypot(vitesse_.x, vitesse_.z);
  const bool pes = r.pes && e.arme && M.jambesPes(); if (pes) { recule_ = false; jambes_ = 0; }
  // direction de la marche par rapport au cap : on marche en arrière au-delà de 100°, avec une marge pour ne pas osciller
  else if (v > 0.25f) { const float a = angle(std::atan2(vitesse_.x, vitesse_.z) - lacet_); if (std::fabs(a) > (recule_ ? 1.4f : 1.9f)) recule_ = true; else recule_ = false; jambes_ += angle((recule_ ? angle(a + PI) : a) - jambes_) * std::min(1.f, dt * r.reponse); }
  else jambes_ = vers(jambes_, 0, std::min(1.f, dt * r.reponse));
  jambes_ = std::clamp(jambes_, -r.torsionMax * 1.3f, r.torsionMax * 1.3f);
  // allures : repos, marche, trot, course ; sous la marche, le mélange avec le repos raccourcit le pas
  struct Allure { int c; float v; }; const Allure A[3] = {{clip(e.arme ? "wd2_marche_fusil" : "wd2_civil_marche"), 0}, {clip(e.arme ? "wd2_trot_tactique" : "wd2_civil_marche"), 0}, {clip(e.arme ? "wd2_course_combat" : "wd2_civil_fuite"), 0}};
  const float pietine = v < 0.25f ? std::min(0.45f, std::max(0.f, std::fabs(virage_) - 0.5f) * 0.4f) : 0;   // tourne sur place : petits pas
  const float vm = std::max(v, pietine); float cadence = 0; PoseOs x, y; const float repos = temps_ * 30;
  M.lire(clip(e.arme ? "wd2_repos_calme" : "wd2_civil_repos"), repos + float(graine_ % 300), true, p);
  if (e.arme && vise_ > 0) { M.lire(clip("wd2_repos_combat"), repos + float(graine_ % 300), true, x); p = melanger(p, x, vise_); }
  const auto allure = [&](int k, PoseOs& o) { const Mouvement& c = M.clips[size_t(A[k].c)]; M.lire(A[k].c, float(c.images - 1) * (phase_ + c.phase) / float(c.cycles), true, o); };
  const auto rythme = [&](int k) { const Mouvement& c = M.clips[size_t(A[k].c)]; return float(c.cycles) * c.fps / float(std::max(1, c.images - 1)); };   // foulées par seconde
  const auto vit = [&](int k) { return std::max(0.5f, M.clips[size_t(A[k].c)].vitesse); };
  if (vm > 0.05f) {
    if (vm <= vit(0)) { allure(0, x); p = melanger(p, x, vm / vit(0)); cadence = rythme(0); }
    else { int k = vm > vit(1) && A[1].c != A[0].c ? 1 : 0; const int s = A[k + 1].c == A[k].c ? k + 2 : k + 1; const float w = std::clamp((vm - vit(k)) / std::max(0.1f, vit(s) - vit(k)), 0.f, 1.f);
      allure(k, x); allure(s, y); p = melanger(x, y, w); cadence = vers(rythme(k), rythme(s), w) * std::max(1.f, vm / vit(s)); }
  }
  if (pes && vm > 0.05f) cadence = jambesPes(M, vm, p);
  phase_ = std::fmod(phase_ + (recule_ ? -1.f : 1.f) * cadence * dt + 27720.f, 27720.f);   // 27720 : multiple de 1 à 12, la phase reboucle sans saut
  // recroquevillé : le civil qui a peur ; tous les autres s'accroupissent en soldat, l'arme en main ou non
  peur_ = vu_ ? vers(peur_, !e.arme && e.peur ? 1.f : 0.f, 1 - std::exp(-dt * 8)) : !e.arme && e.peur ? 1.f : 0.f; const float terre = accroupi_ * peur_, bas = accroupi_ * (1 - peur_);
  if (terre > 0) { M.lire(clip("wd2_civil_accroupi"), 60 + std::fmod(repos, 300.f), false, x); p = melanger(p, x, terre); }
  const float marche = std::min(1.f, vm / 1.2f);
  if (bas > 0) {   // à l'arrêt : la pose accroupie du clip ; en marche : bassin baissé, pieds tenus par l'IK
    M.lire(clip("wd2_visee_accroupi_tangage"), 90, false, x); if (!e.arme) for (int i = EPAULE_G; i < NB_OS; ++i) x.q[size_t(i)] = p.q[size_t(i)]; const Monde w = deployer(M.a, p); PoseOs plie = p; plie.bassin.y -= r.abaisse;
    ikDeuxOs(M.a, plie, CUISSE_G, TIBIA_G, PIED_G, w.p[PIED_G]); ikDeuxOs(M.a, plie, CUISSE_D, TIBIA_D, PIED_D, w.p[PIED_D]); p = melanger(p, melanger(x, plie, marche), bas); }
  // calque du haut du corps : le ventre porte tout, on garde son orientation dans le repère du personnage
  const auto calque = [&](const PoseOs& s, float poids, Quat plus) { if (poids <= 0) return; PoseOs h = p; h.q[VENTRE] = inverse(p.q[BASSIN_]) * plus * s.q[BASSIN_] * s.q[VENTRE]; for (int i = POITRINE; i < NB_OS; ++i) h.q[size_t(i)] = s.q[size_t(i)]; p = melanger(p, h, poids); };
  if (e.arme) { M.lire(clip("wd2_repos_combat"), repos + float(graine_ % 300), true, x); calque(x, vise_, autour({1, 0, 0}, -std::clamp(e.tangage, -0.9f, 0.9f))); }
  if (adosse_ > 0 && M.mur >= 0) {   // dos au mur : jambes, tronc et tête de MGS2 ; les bras gardent le port de l'arme
    M.lire(M.mur, repos + float(graine_ % 300), true, x); for (int i = EPAULE_G; i < NB_OS; ++i) x.q[size_t(i)] = p.q[size_t(i)]; p = melanger(p, x, adosse_); }
  if (gesteClip_ >= 0) { M.lire(gesteClip_, gesteT_, false, x); if (gesteFondu_ < 1) { gesteFondu_ = std::min(1.f, gesteFondu_ + dt / 0.12f); x = melanger(gesteDe_, x, ease(BlendCurve::Smooth, gesteFondu_)); } gestePose_ = x; calque(x, geste_, Quat{}); }
  if (choc_ < 1) { M.lire(clip("wd2_touche_torse"), choc_ * 24, false, x); calque(x, 0.6f * std::sin(PI * choc_), Quat{}); }
  // jambes dans le sens de la marche, buste vers le cap
  if (std::fabs(jambes_) > 1e-3f) { const Quat t = lacetQ(jambes_ * 0.7f), buste = p.q[BASSIN_] * p.q[VENTRE], hanches = t * p.q[BASSIN_]; p.q[HANCHE] = inverse(hanches) * lacetQ(jambes_ * 0.3f) * hanches * p.q[HANCHE];
    p.q[BASSIN_] = hanches; p.q[VENTRE] = inverse(hanches) * buste; }
  if (r.buste) {   // micro-couche : le buste penche dans le virage et respire ; un pivot sur place compte comme un pas lent
    EntreeBuste b; b.vitesse = std::max(v, 0.8f); b.lacetVitesse = std::clamp(virage_, -6.f, 6.f); b.acceleration = accel_; b.visee = vise_; b.souffle = (1 - marche) * std::max(adosse_, vise_ * 0.5f); static const ReglagesBuste R; buste_.tick(dt, b, R);
    const Quat q = p.q[BASSIN_]; p.q[VENTRE] = normer(inverse(q) * buste_.rotation() * q * p.q[VENTRE]); }
}

void Soldat::procedural(float dt, const EntreeSoldat& e, const Modele& m, const Reglages& r, PoseOs& p) {   // allure DÉCLARÉE : pendules et IK
  const float v = std::hypot(vitesse_.x, vitesse_.z), w = std::min(1.f, v / 1.4f), amp = std::min(0.42f, 0.24f + 0.09f * v) * w; phase_ = std::fmod(phase_ + dt * v / std::max(0.1f, 4 * amp), 1.f);   // le pied posé recule à la vitesse du corps
  if (v > 0.25f) { const float a = angle(std::atan2(vitesse_.x, vitesse_.z) - lacet_); recule_ = std::fabs(a) > (recule_ ? 1.4f : 1.9f); jambes_ += angle((recule_ ? angle(a + PI) : a) - jambes_) * std::min(1.f, dt * r.reponse); } else jambes_ = vers(jambes_, 0, std::min(1.f, dt * r.reponse));
  const Monde& R = m.repos; const float H = R.p[BASSIN_].y, bas = 0.38f * accroupi_; p = PoseOs{}; p.bassin = {0, H - bas - 0.03f * w, 0};
  p.q[BASSIN_] = lacetQ(std::clamp(jambes_, -r.torsionMax, r.torsionMax)); p.q[VENTRE] = inverse(p.q[BASSIN_]) * autour({1, 0, 0}, 0.05f + 0.12f * std::min(1.f, v / 5) + 0.25f * accroupi_ - (e.arme ? vise_ * std::clamp(e.tangage, -0.8f, 0.8f) : 0));
  for (int g = 0; g < 2; ++g) { const float f = 2 * PI * (phase_ * (recule_ ? -1.f : 1.f) + 0.5f * float(g)), c = g ? -1.f : 1.f; const Point but = tourner(p.q[BASSIN_], {R.p[g ? PIED_D : PIED_G].x + 0.03f * c * accroupi_, 0, std::cos(f) * amp + accroupi_ * (1 - w) * (g ? -0.18f : 0.2f)});
    const Quat ouvre = autour({1, 0, 0}, -0.35f - accroupi_), ferme = autour({1, 0, 0}, 0.7f + accroupi_ * 1.6f); p.q[g ? CUISSE_D : CUISSE_G] = ouvre; p.q[g ? TIBIA_D : TIBIA_G] = ferme; p.q[g ? PIED_D : PIED_G] = inverse(ouvre * ferme);
    ikDeuxOs(m.a, p, g ? CUISSE_D : CUISSE_G, g ? TIBIA_D : TIBIA_G, g ? PIED_D : PIED_G, {but.x, R.p[PIED_G].y + 0.16f * w * std::max(0.f, -std::sin(f)), but.z}); }
  const auto bras = [&](bool d, Point but, Quat main) { const int a = d ? BRAS_D_ : BRAS_G_; p.q[size_t(a)] = autour({0, 0, 1}, d ? -0.25f : 0.25f); p.q[size_t(a + 1)] = autour({1, 0, 0}, -0.6f); ikDeuxOs(m.a, p, a, a + 1, a + 2, but); const Monde q = deployer(m.a, p); p.q[size_t(a + 2)] = inverse(q.q[size_t(a + 1)]) * main; };
  const Monde q = deployer(m.a, p); const Point t = q.p[POITRINE]; const Quat T = q.q[POITRINE];
  if (e.arme && !e.mort) { const Quat arme = slerp(T * autour({0, 1, 0}, 0.9f) * autour({1, 0, 0}, 0.5f), T, vise_); const Point pd = t + tourner(T, Point{-0.13f, vers(-0.02f, 0.14f, vise_), 0.2f}); bras(true, pd, arme); if (main_ > 0) { bras(false, pd + tourner(arme, Point{0.05f, -0.02f, 0.36f}), arme); for (size_t b : {BRAS_G_, AVANT_BRAS_G, MAIN_G}) p.q[b] = slerp(Quat{}, p.q[b], main_); } }
  else for (int d = 0; d < 2; ++d) { const float s = std::cos(2 * PI * (phase_ + 0.5f * float(1 - d))) * 0.3f * w; bras(d == 1, q.p[d ? BRAS_D_ : BRAS_G_] + tourner(T, Point{d ? -0.09f : 0.09f, -0.52f, 0.04f + s}), T); }
}

// Poignets : la rotation de la main par rapport à l'avant-bras, séparée en torsion (autour de l'avant-bras) et en bascule (flexion, déviation).
struct AxesPoignet { Point bras, flexion, deviation; };
static AxesPoignet axesPoignet(const Modele& m, int g) {                     // dans la pose de repos
  const size_t b = g ? MAIN_D : MAIN_G; AxesPoignet r; r.bras = unite(m.repos.p[b] - m.repos.p[b - 1]); Point f = m.doigts[size_t(g * 10 + 4)].plier; if (norme(f) < 0.5f) f = {0, 0, g ? 1.f : -1.f};
  r.flexion = unite(f - r.bras * dot(f, r.bras)); r.deviation = croix(r.bras, r.flexion); const Point petit = m.doigts[size_t(g * 10 + 8)].pivot - m.doigts[size_t(g * 10 + 2)].pivot; if (dot(croix(r.deviation, r.bras), petit) < 0) r.deviation = r.deviation * -1.f; return r;
}
Poignet poignet(const Modele& m, const Monde& w, int g) {
  const size_t b = g ? MAIN_D : MAIN_G; const AxesPoignet A = axesPoignet(m, g); Quat d = normer(inverse(w.q[b - 1] * inverse(m.repos.q[b - 1])) * w.q[b] * inverse(m.repos.q[b])); if (d.w < 0) d = {-d.x, -d.y, -d.z, -d.w};
  const float s = d.x * A.bras.x + d.y * A.bras.y + d.z * A.bras.z; Poignet r; r.torsion = 2 * std::atan2(s, d.w); const Quat t = autour(A.bras, r.torsion); Quat q = normer(inverse(t) * d); if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
  const Point v{q.x, q.y, q.z}; const float n = norme(v), k = n > 1e-6f ? 2 * std::atan2(n, q.w) / n : 0; r.flexion = dot(v, A.flexion) * k; r.deviation = dot(v, A.deviation) * k; r.torsion = angle(r.torsion); return r;
}
// Roulis de l'avant-bras (main − 1) ou du bras (main − 2) par rapport à la charnière du coude. Main au repos, pouce en avant, le coude plie vers le pouce : la charnière est l'axe de déviation du poignet.
float roulis(const Modele& m, const Monde& w, int g, int haut, float* pli) {
  const size_t b = g ? MAIN_D : MAIN_G, o = b - 1 - size_t(haut); const Point bras = unite(w.p[b - 1] - w.p[b - 2]), avant = unite(w.p[b] - w.p[b - 1]), n = croix(bras, avant), axe = haut ? bras : avant; const float s = norme(n); if (pli) *pli = s; if (s < 1e-3f) return 0;
  const Point h = tourner(w.q[o] * inverse(m.repos.q[o]), axesPoignet(m, g).deviation * -1.f), a = unite(h - axe * dot(h, axe)), c = n * (1 / s); return std::atan2(dot(croix(a, c), axe), dot(a, c));
}
Quat mainPour(const Modele& m, const Monde& w, int g, Poignet a) {
  const size_t b = g ? MAIN_D : MAIN_G; const AxesPoignet A = axesPoignet(m, g); const Point v = A.flexion * a.flexion + A.deviation * a.deviation; const float n = norme(v);
  return w.q[b - 1] * inverse(m.repos.q[b - 1]) * autour(A.bras, a.torsion) * (n > 1e-6f ? autour(v, n) : Quat{}) * m.repos.q[b];
}
// Pose une main par sa paume : centre, normale (vers ce qu'elle touche) et sens des doigts souhaité ; libre : part laissée à l'avant-bras, pour que le poignet reste droit.
void poserMain(const Modele& m, PoseOs& p, int g, Point centre, Point N, Point doigts, float libre) {
  const int b = g ? MAIN_D : MAIN_G; const Phalange& maj = m.doigts[size_t(g * 10 + 4)]; const Point base = maj.pivot - m.repos.p[size_t(b)], a0 = unite(base), n0 = unite(croix(maj.plier, a0)); N = unite(N);
  Point av; for (int k = 0; k < 3; ++k) {   // l'IK déplace le coude, donc la direction de l'avant-bras : on recommence depuis sa nouvelle place
    const Monde w = deployer(m.a, p); av = unite(centre - w.p[size_t(b - 1)]) * libre + doigts * (1 - libre); av = unite(av - N * dot(av, N)); ikDeuxOs(m.a, p, b - 2, b - 1, b, centre - av * (norme(base) * 0.8f) - N * 0.03f); }
  const Quat q1 = arc(a0, av); const Point n1 = tourner(q1, n0); const Quat q = autour(av, std::atan2(dot(croix(n1, N), av), dot(n1, N))) * q1; const Monde z = deployer(m.a, p); p.q[size_t(b)] = normer(inverse(z.q[size_t(b - 1)]) * q * m.repos.q[size_t(b)]);
}
// L'avant-bras suit la charnière du coude, la main garde son orientation, puis le poignet est ramené dans ce qu'un poignet peut faire.
// avant : poignet de l'image précédente ; pas : rotation permise dans l'image. Au-delà de la butée, la main reste du côté où elle était.
static Poignet ajusterPoignet(const Modele& m, PoseOs& p, int g, const Poignet& avant, float pas) {
  const size_t b = g ? MAIN_D : MAIN_G; Monde w = deployer(m.a, p); float pli = 0; const float ro = roulis(m, w, g, 0, &pli), k = std::clamp((pli - 0.15f) / 0.25f, 0.f, 1.f); const Quat main = w.q[b];
  w.q[b - 1] = autour(w.p[b] - w.p[b - 1], ro * k * k * (3 - 2 * k)) * w.q[b - 1]; w.q[b] = main; Poignet a = poignet(m, w, g); if (std::fabs(a.torsion) > 2.2f && a.torsion * avant.torsion < 0) a.torsion = -a.torsion; a = borner(a);
  const auto suivre = [&](float x, float y) { return y + std::clamp(x - y, -pas, pas); }; a = {suivre(a.flexion, avant.flexion), suivre(a.deviation, avant.deviation), suivre(a.torsion, avant.torsion)}; p.q[b - 1] = normer(inverse(w.q[b - 2]) * w.q[b - 1]); p.q[b] = normer(inverse(w.q[b - 1]) * mainPour(m, w, g, a)); return a;
}
Poignet borner(Poignet a, const LimitesPoignet& l) { return {std::clamp(a.flexion, -l.extension, l.flexion), std::clamp(a.deviation, -l.radiale, l.ulnaire), std::clamp(a.torsion, -l.torsion, l.torsion)}; }

// Se baisser, partie par partie (table lift_blend) : hanches, dos, tête, un pied qui avance pendant que l'autre talon se lève. plus : m de descente en plus ; avance : m dont le corps va vers la caisse ; g : le pied qui part.
// Va de a vers b, part k, en gardant le côté pris au départ (trajet) : deux poses presque opposées ne font pas sauter le bras.
static Quat versCote(const Quat& a, const Quat& b, float k, Quat& trajet) {
  Quat d = normer(b * inverse(a)); const bool libre = k <= 0.001f || k >= 0.999f; if (libre ? d.w < 0 : d.x * trajet.x + d.y * trajet.y + d.z * trajet.z + d.w * trajet.w < 0) d = {-d.x, -d.y, -d.z, -d.w}; trajet = d;
  const float s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z); if (s < 1e-5f) return a; return normer(autour({d.x / s, d.y / s, d.z / s}, 2 * std::atan2(s, d.w) * k) * a);
}
struct Pli { float hanches = 1, dos = 1, tete = 1, pas = 1, corps = 1; };   // corps : part de l'avance
static PoseOs plier(const Modele& m, const PoseOs& p, const Pli& k, float plus, float avance, int g) {
  const float transit = 4 * k.pas * (1 - k.pas), cote = g ? 1.f : -1.f; const Monde w = deployer(m.a, p); PoseOs b = p; const Point X{1, 0, 0};
  b.bassin = b.bassin + Point{0.03f * cote * transit, -(0.36f * m.repos.p[BASSIN_].y + plus) * k.hanches, avance * k.corps - 0.12f * k.hanches}; b.q[BASSIN_] = autour(X, 0.35f * k.dos) * b.q[BASSIN_];   // le poids passe sur le pied d'appui
  const auto tourne = [&](size_t os, size_t par, float a) { const Monde z = deployer(m.a, b); b.q[os] = autour(tourner(inverse(z.q[par]), X), a) * b.q[os]; };
  tourne(VENTRE, BASSIN_, 0.45f * k.dos); tourne(POITRINE, VENTRE, 0.25f * k.dos); tourne(COU, POITRINE, 0.4f * k.tete * (1 - k.dos) - 0.6f * k.dos * (1 - k.tete) - 0.15f * k.dos * k.tete);   // regarde la caisse, puis devant lui
  for (int f = 0; f < 2; ++f) { const int c = f ? CUISSE_D : CUISSE_G, t = c + 1, q = c + 2; const bool part = f == g; const float hy = w.p[size_t(q)].y, talon = part ? 0.35f * transit : 0.45f * std::clamp(k.hanches, 0.f, 1.f) * k.pas;
    ikDeuxOs(m.a, b, c, t, q, w.p[size_t(q)] + Point{0, 0.12f * std::sin(talon) - hy * (1 - std::cos(talon)), 0.12f * (1 - std::cos(talon)) + hy * std::sin(talon)} + (part ? Point{0, 0.05f * transit, (0.1f + avance) * k.pas} : Point{})); const Monde z = deployer(m.a, b); b.q[size_t(q)] = normer(inverse(z.q[size_t(t)]) * autour(X, talon) * w.q[size_t(q)]); } return b;
}
constexpr float BRAS_S = 0.35f, CARRY_GAP = 0.19f, CARRY_ENDS = 0.95f;   // s pour que les bras changent de pose de base quand ils perdent ou retrouvent l'arme ; m entre la poitrine et la caisse ; largeur au-delà de laquelle les bras ne vont plus aux deux bouts. DÉCLARÉS
void Soldat::pas(float dt, const EntreeSoldat& e, const Modele& m, const Mouvements* M, float echelle, float* o, const Reglages& r) {
  dt = dt > 0 ? std::min(dt, 0.1f) : 0; const float k = 1 - std::exp(-dt * r.lissage);
  const bool vu0 = vu_; bool dejaMort = false;   // vu mort dès la première fois : au sol, sans rejouer la chute
  if (!vu_ || std::fabs(e.x - ou_.x) > 20 || std::fabs(e.z - ou_.z) > 20) { ou_ = {e.x, e.y, e.z}; lacet_ = e.lacet; vitesse_ = {}; pv_ = e.pv; dejaMort = !vu_ && e.mort; vu_ = true; }
  const Point avant = ou_; const float l0 = lacet_; ou_ = {vers(ou_.x, e.x, k), vers(ou_.y, e.y, k), vers(ou_.z, e.z, k)}; lacet_ = angle(lacet_ + angle(e.lacet - lacet_) * k);
  if (e.saut > 0 || saut_ > 0) { const Point suivi = ou_; const float ls = lacet_; ou_ = avant; lacet_ = l0; calerSaut(dt, e, M); if (saut_ <= 0) { ou_ = suivi; lacet_ = ls; } }
  PoseOs lutte = derniere_; const bool cac = M && (e.cac || fCac_.value > 0) && luttant(dt, e, M, lutte), abord = !cac && !e.mort && embarquer(dt, e, m, M, k, avant, l0, lutte), tirAssis = abord && M && e.arme && e.vise && e.vehPosture == uint8_t(veh::Seat::Passenger), scene = (cac && cacClip_ >= 0) || (abord && !tirAssis); if (!e.cac) cacClip_ = -1; if (e.mort) { fVeh_ = {}; vehCle_ = -1; }
  if (dt > 1e-4f) { const float kv = 1 - std::exp(-dt * 10); vitesse_ = vitesse_ + (Point{(ou_.x - avant.x) / dt, 0, (ou_.z - avant.z) / dt} - vitesse_) * kv; virage_ = vers(virage_, angle(lacet_ - l0) / dt, kv); }
  temps_ = std::fmod(temps_ + dt, 3600.f); const float v = std::hypot(vitesse_.x, vitesse_.z);
  if (dt > 1e-4f) { accel_ = vers(accel_, std::clamp((v - vAvant_) / dt, -5.f, 5.f), 1 - std::exp(-dt * 6)); vAvant_ = v; } fondus(dt, e, v, r);
  // coups partis : recul (DÉCLARÉ) amorti, cycle de la culasse, geste du verrou
  if (e.tirs > 0 && !e.mort) { reculV_ += (e.famille == handling::Family::Pistol ? 9.f : e.famille == handling::Family::Smg ? 5.f : 7.f) * std::min(1.6f, 0.7f + 0.3f * float(e.tirs)); cycle_ = 0; if (e.verrou == 1 || e.verrou == 2) verrouT_ = 0; } else cycle_ += dt;
  reculV_ += (-recul_ * 260 - reculV_ * 24) * dt; recul_ = std::clamp(recul_ + reculV_ * dt, -0.1f, 0.6f); if (e.recharge > 0 || e.mort || e.armeId != armeId_) verrouT_ = 9; else if (verrouT_ < 1) verrouT_ += dt / (e.verrou == 2 ? 0.6f : BOLT_S); else verrouT_ = 9;
  if (e.pv < pv_ - 0.5f && !e.mort) choc_ = 0; pv_ = e.pv; if (choc_ < 1) choc_ += dt / 0.45f;
  PoseOs p; Position racine;
  if (e.mort && mort_ < 0 && !scene) { mort_ = dejaMort ? 1e3f : 0.f; if (M) { static const char* const MORTS[] = {"wd2_mort_avant_1", "wd2_mort_avant_2", "wd2_mort_arriere_1", "wd2_mort_tete", "wd2_mort_tete_2"};
      mortClip_ = M->trouver(accroupi_ > 0.5f && e.arme ? "wd2_mort_abri" : MORTS[graine_ % 5]); if (mortClip_ < 0) mortClip_ = M->trouver("wd2_mort_avant_1"); } }
  if (!e.mort) { mort_ = -1; mortClip_ = -1; } else if (!scene) mort_ += dt;
  // rechargement et grenade : gestes du haut du corps, main gauche libérée
  const VaultTiming& V = e.sautCourse ? VAULT_RUN : VAULT_STAND; const ActiveClipState corps{1, e.mort ? AnimPriority::Terminal : saut_ > 0 ? AnimPriority::Contextual : AnimPriority::Locomotion, saut_, V.cancel_from}; AnimRequest geste; geste.priority = AnimPriority::UpperLayer; const bool permis = can_preempt(corps, geste);
  const bool recharge = e.recharge > 0 && permis, lance = e.lancer > 0 && permis, radio = e.radio && permis && !recharge && !lance && e.arme; if (recharge) rechargeMax_ = std::max(rechargeMax_, e.recharge); else rechargeMax_ = 0;
  // maniement : ranger l'arme pendant que le cœur en change, puis sortir la nouvelle ; un tir, un rechargement ou une grenade coupe court
  const auto man = [&](handling::Act a) { return M ? M->man[size_t(e.famille)][size_t(a)] : -1; }; const bool range = e.arme && e.change > 0 && permis && !recharge && !lance && e.dosId < 0 && man(handling::Act::Stow) >= 0; changeMax_ = range ? std::max(changeMax_, e.change) : 0;
  if (e.armeId != armeId_) { if (vu0 && armeId_ >= 0 && e.armeId >= 0 && e.arme && e.dosId < 0 && man(handling::Act::Draw) >= 0) sortir_ = handling::DRAW_S; armeId_ = e.armeId; }
  if (!permis || recharge || lance || range || !e.arme) sortir_ = 0; else sortir_ = std::max(0.f, sortir_ - dt); const bool sort = sortir_ > 0, gestes = recharge || lance || radio || range || sort; bool chargeur = false;
  if (M && gestes) { int c = lance ? M->trouver("wd2_grenade_debout") : recharge ? man(e.vide ? handling::Act::ReloadEmpty : handling::Act::ReloadPartial) : range ? man(handling::Act::Stow) : sort ? man(handling::Act::Draw) : M->trouver("wd2_radio"); if (recharge && gesteClip_ >= 0 && gesteT_ > 0 && rechargeMax_ > e.recharge && (gesteClip_ == man(handling::Act::ReloadEmpty) || gesteClip_ == man(handling::Act::ReloadPartial))) c = gesteClip_; if (recharge && c < 0) c = M->trouver("wd2_recharge_fusil");
    if (c != gesteClip_) { if (sort && geste_ > 0.05f) gesteFondu_ = 0; if (gesteClip_ >= 0 && geste_ > 0.05f) { gesteDe_ = gestePose_; gesteFondu_ = 0; brasDe_ = brasFin_; brasFondu_ = 0; } gesteClip_ = c; gesteT_ = 0; }
    const float fin = float(M->clips[size_t(c)].images - 1); gesteT_ = recharge ? fin * (1 - e.recharge / rechargeMax_) : range ? fin * (1 - e.change / changeMax_) : sort ? fin * (1 - sortir_ / handling::DRAW_S) : gesteT_ + dt * 30;
    if (recharge) { const handling::Timing& t = handling::clip_of(e.famille, c == man(handling::Act::ReloadEmpty) ? handling::Act::ReloadEmpty : handling::Act::ReloadPartial).t; chargeur = gesteT_ >= float(t.take) && gesteT_ < float(t.insert); } }
  else if (gesteClip_ >= 0) gesteT_ += dt * 30;
  const float dg = r.circonstances ? compute_circumstantial_duration({}, v, e.stress, e.alerte == Alertness::Combat) : r.fondu; fGeste_.to(gestes ? 1.f : 0.f, dg, r.circonstances ? BlendCurve::Smooth : BlendCurve::Linear); fGeste_.tick(dt); geste_ = fGeste_.value; if (geste_ <= 0 && !gestes) gesteClip_ = -1;
  const bool suivie = M && gesteClip_ >= 0 && !M->clips[size_t(gesteClip_)].main.empty(); const Maniement mg = suivie ? M->maniement(gesteClip_, gesteT_) : Maniement{};   // la main gauche suit l'arme, image par image
  if (!vu0) { fMain_.value = fMain_.target = main_; } HandContext hc; hc.armed = e.arme && !e.mort; hc.reloading = recharge; hc.magazine = chargeur; hc.throwing = lance; hc.radio = radio; hc.vaulting = saut_ > 0 && saut_ < V.cancel_from; hc.running = v > 3; hc.sidearm = e.poing; hc.tending = e.soin && permis && !recharge && !lance; hc.grappling = scene && !(e.mort && e.cacVictime); if (scene) hc.armed = false;
  // caisse : la table donne où en est chaque partie du corps
  const bool chargeable = e.caisse.x > 0 && !e.mort && !scene; if (chargeable) { caisse_ = e.caisse; loin_ = e.leve > 0 ? e.caisseLoin : 0.5f; } porte_.tick(dt, chargeable ? e.leve : 0, chargeable, e.caisseKg, e.leveS, e.vise || e.tirs > 0 ? 9.f : v, !vu0, e.leveVehicule);
  if (chargeable && e.leve != 0) { auBord_ = e.leveVehicule; if (auBord_) { bord_ = tourner(inverse(lacetQ(lacet_)), e.leveOu - Point{e.x, e.y, e.z}); bord_.x = std::clamp(bord_.x, -0.3f, 0.3f); loin_ = bord_.z - caisse_.z * 0.5f; } }
  { const float bas = auBord_ ? std::clamp((0.72f - bord_.y) / 0.72f, 0.f, 1.f) : 1.f, plusBas = auBord_ ? tend_ : 0, cran = vu0 && std::fabs(porte_[LiftChannel::Hips]) + std::fabs(porte_[LiftChannel::Spine]) > 0.03f ? 3 * dt : 1.f; creux_ += std::clamp(std::min(1.f, bas + plusBas * (bord_.y < 0.9f ? 1.f : 0.f)) - creux_, -cran, cran); penchant_ += std::clamp((auBord_ ? std::min(1.f, 0.35f + 0.65f * bas + plusBas) : 1.f) - penchant_, -cran, cran); }   // plancher haut : il reste debout et se penche à peine
  if (e.mort || scene) porte_ = {}; const auto part = [&](LiftChannel c) { return porte_[c]; };
  // bretelles : A, l'arme en main (ou qu'il vient d'ôter de ses mains), B, celle du dos. Quand le cœur en change, A part d'abord et B vient ensuite ; à l'échange, chacune poursuit son geste sous l'autre nom
  SlingBlend &A = sang_[0], &B = sang_[1]; { const bool une = e.dosId == e.armeId; const int autre = une ? -1 : e.dosId;
    const SlingContext ctx{v, e.stress, accroupi_, e.couche, e.alerte != Alertness::Calm || e.vise, e.bretelleRapide}; styleB_ = vu0 ? mix_style(styleB_, style_of(ctx), 1 - std::exp(-dt * 6)) : style_of(ctx); const auto duree = [&](const SlingBlend& q, bool dos) { return (q.pistol ? dos ? HOLSTER_S : DRAW_PISTOL_S : dos ? SLING_S : UNSLING_S) * sling_tempo(ctx, q.pistol ? 0.f : q.kg) * (e.bretelleRapide && !q.pistol ? 0.75f : 1.f); };
    if (A.id != e.armeId) { std::swap(A, B); if (A.id != e.armeId) { const bool vient = vu0 && B.id >= 0 && e.armeId >= 0 && e.arme && e.dosId >= 0; A.rest(e.armeId, e.poing, e.armeKg, vient || !e.arme); if (vient) { A.go(false, duree(A, false) * 0.7f, e.stress); A.u = 0.25f; } } }
    if (B.id != autre) B.rest(autre, e.dosPoing, e.dosKg, true); A.kg = e.armeKg; if (autre >= 0) B.kg = e.dosKg;
    const bool encombre = std::max(part(LiftChannel::LeftArm), part(LiftChannel::RightArm)) > 0.5f, change = e.arme && e.change > 0 && autre >= 0 && permis; echange_ = change ? std::max(echange_, e.change) : 0; const float x = change ? 1 - e.change / echange_ : 0;
    const bool range = !e.arme || encombre || change, garde = !(change && x >= (B.pistol ? 0.3f : A.pistol ? 0.28f : 0.42f));
    if (scene || !vu0 || (e.dosId < 0 && !A.back)) { A.rest(A.id, A.pistol, A.kg, !e.arme); B.rest(B.id, B.pistol, B.kg, true); }
    else if (!e.mort) {
      if (A.back != range) { float s = duree(A, range); if (change) s = A.pistol ? echange_ * 0.42f : B.pistol ? std::max(echange_, s * 0.8f) : echange_ * 0.62f; else if (range && e.leve > 0) s = std::min(s, 0.42f * e.leveS); A.go(range, s, e.stress); }   // la caisse n'attend pas
      if (B.back != garde) B.go(garde, garde ? duree(B, true) * 0.8f : e.change + 0.15f, e.stress);
      if (e.tirs > 0) presse_ = 1; else presse_ = std::max(0.f, presse_ - 2 * dt); const float s0 = A[SlingChannel::Weapon], s1 = B[SlingChannel::Weapon]; A.tick(dt, A.back ? 1.f : 1 + 1.5f * presse_ + (recharge || lance ? 1.f : 0.f) + (e.vise && !change && echange_ <= 0 ? 0.2f : 0.f)); B.tick(dt);   // il tire, vise ou recharge : elle finit d'arriver plus vite
      const auto pose = [&](const SlingBlend& q, float avant) { if (q.back && avant < 0.985f && q[SlingChannel::Weapon] >= 0.985f && !q.pistol) { balanceV_[0] -= 0.35f * q.kg / 4.2f; balanceV_[1] += 0.45f * q.kg / 4.2f; } }; pose(A, s0); pose(B, s1); }   // elle bute contre le dos
    tenueB_ = std::clamp(tenueB_ + (scene || e.mort ? -8 : 8) * dt, 0.f, 1.f); }
  const float dB = B.back ? 0.f : B[SlingChannel::RightArm], dA = A.back ? 0.f : A[SlingChannel::RightArm], droites[2] = {std::clamp(A[SlingChannel::RightArm] * (1 - dB), 0.f, 1.f) * tenueB_, std::clamp(B[SlingChannel::RightArm] * (1 - dA), 0.f, 1.f) * tenueB_}, gauches[2] = {std::clamp(A[SlingChannel::LeftArm], 0.f, 1.f) * tenueB_, std::clamp(B[SlingChannel::LeftArm], 0.f, 1.f) * tenueB_}, gaucheB = std::max(gauches[0], gauches[1]);   // celle qui vient a priorité dans la main droite
  const float prises[2] = {part(LiftChannel::LeftArm) * (1 - gaucheB), part(LiftChannel::RightArm) * (1 - std::max(droites[0], droites[1]))}; hc.carrying = std::max(prises[0], prises[1]) > 0.3f; mains_ = resolve_hands(hc);
  fMain_.to((mains_.left == HandPose::RifleForegrip || (recharge && suivie)) && !lance ? 1.f : 0.f, mains_.left == HandPose::OpenBrace ? HAND_BLEND_S : dg, BlendCurve::Smooth); fMain_.tick(dt); main_ = fMain_.value; if (gaucheB > 0.4f) mains_.left = HandPose::RadioHandset; if (droites[0] > 0.5f || droites[1] > 0.5f) mains_.right = (droites[0] > droites[1] ? A : B).pistol ? HandPose::PistolGrip : HandPose::RifleTrigger;

  { const FingerAngles but[2] = {finger_angles(mains_.left), finger_angles(mains_.right)}; const float kd = vu0 ? 1 - std::exp(-dt * 3 / HAND_BLEND_S) : 1.f; for (size_t g = 0; g < 2; ++g) for (size_t j = 0; j < but[g].size(); ++j) doigts_[g][j] = vers(doigts_[g][j], but[g][j], kd);
    const float ks = vu0 ? 1 - std::exp(-dt * 7) : 1.f; dos_ = vers(dos_, scene ? 1.f : 0.f, vu0 ? 1 - std::exp(-dt * 14) : 1.f); poing_ = vers(poing_, e.poing ? 1.f : 0.f, ks); soin_ = vers(soin_, hc.tending ? 1.f : 0.f, ks); if (e.soin) soinQuoi_ = e.soin;
    if (arme_ && !e.arme) { gelB_ = 1; tenueQ_ = vueQ_; tenueP_ = vueP_; }   // elle part de là où il la tenait, même si les bras, eux, retombent déjà
    if (arme_ != e.arme && vu0) dosPris_ = 0; else dosPris_ = vu0 ? std::min(1.f, dosPris_ + dt / BRAS_S) : 1.f; arme_ = e.arme; }

  if (M) {
    if (mortClip_ >= 0) { const Mouvement& c = M->clips[size_t(mortClip_)]; M->lire(mortClip_, mort_ * c.fps, false, p, &racine); if (mort_ < mortDuree_) p = melanger(derniere_, p, ease(mortCourbe_, mort_ / mortDuree_)); }
    else { if (scene) { p = finCorps_ = lutte; corpsPris_ = 1; } else { vivant(dt, e, *M, r, p); changerCorps(p, dosPris_ <= 0); sauter(dt, e, m, M, p); if (cac) p = melanger(p, cacPose_, fCac_.value); if (!cac && fVeh_.value > 0) p = melanger(p, vehPose_, fVeh_.value);
        if (tirAssis) { p = blend_masked(p, lutte, LowerBody, 1); const Monde z = deployer(M->a, p); p.q[VENTRE] = normer(inverse(z.q[BASSIN_]) * lacetQ(std::clamp(angle(e.lacet - lacet_), -1.3f, 1.3f)) * z.q[VENTRE]); } } derniere_ = p; }
    // bassin : même hauteur relative des cuisses que dans le clip, à la taille de ce corps
    const Monde w = deployer(M->a, p); const Point c = (w.p[CUISSE_G] + w.p[CUISSE_D]) * 0.5f; PoseOs z = p; z.bassin = {}; const Monde u = deployer(m.a, z); const Point d = (u.p[CUISSE_G] + u.p[CUISSE_D]) * 0.5f;
    p.bassin = Point{c.x * m.echelle, m.cheville + m.echelle * (c.y - m.chevilleRef), c.z * m.echelle} - d;
    if (r.pieds && mortClip_ < 0 && fSaut_.value <= 0 && !cac && !abord && fVeh_.value <= 0) verrouiller(dt, m, lacet_ + angle(mur_ - lacet_) * adosse_, p); else pied_[0] = pied_[1] = {};
  } else if (abord) { p = lutte; derniere_ = p; } else { procedural(dt, e, m, r, p); derniere_ = p; if (fVeh_.value > 0) p = melanger(p, vehPose_, fVeh_.value); if (!e.mort) sauter(dt, e, m, nullptr, p);
    if (e.mort) { const float t = std::min(1.f, mort_ / 0.7f), s = t * t; const Quat q = autour({1, 0, 0}, (graine_ & 1 ? 1.45f : -1.45f) * s); p.q[BASSIN_] = q * p.q[BASSIN_]; p.bassin = tourner(q, p.bassin); p.bassin.y = std::max(p.bassin.y, 0.14f); } }

  if (!e.mort) mainsVehicule(dt, e, m, p);
  if (recul_ != 0 && !e.mort) { p.q[POITRINE] = p.q[POITRINE] * inverse(m.repos.q[POITRINE]) * autour({1, 0, 0}, -0.10f * recul_) * m.repos.q[POITRINE]; }
  if (const float c = part(LiftChannel::Brace); c > 0) p.q[POITRINE] = p.q[POITRINE] * inverse(m.repos.q[POITRINE]) * autour({1, 0, 0}, -0.11f * c) * m.repos.q[POITRINE];   // le poids en avant : le dos se redresse
  if (const auto c = [&](SlingChannel k) { return (A[k] + B[k]) * tenueB_; }; A.moving || B.moving) { const auto tourne = [&](size_t b, Quat R) { p.q[b] = p.q[b] * inverse(m.repos.q[b]) * R * m.repos.q[b]; }; const float t = c(SlingChannel::Torso) * styleB_.twist, h = c(SlingChannel::Shoulder), d = c(SlingChannel::Head) * styleB_.dip;   // le buste ouvre le flanc droit, l'épaule gauche va chercher la bretelle, la tête s'efface à droite sans quitter l'avant des yeux
    tourne(POITRINE, autour({0, 1, 0}, -0.24f * t) * autour({0, 0, 1}, 0.05f * t + 0.03f * h) * autour({1, 0, 0}, 0.06f * t)); tourne(EPAULE_G, autour({0, 0, 1}, 0.20f * h)); tourne(EPAULE_D, autour({0, 1, 0}, 0.14f * t)); tourne(COU, autour({0, 1, 0}, 0.18f * t) * autour({0, 0, 1}, 0.14f * d) * autour({1, 0, 0}, 0.22f * d)); }
  // où est la caisse et où vont les mains : étroite, une main sous chaque bout ; large, les deux paumes dessous (au sol : contre son bas). haut : 0 au sol, 1 portée. Rend ce qui manque aux bras, m
  struct Prise { Point boite, but[2], n[2], d[2]; }; const auto saisir = [&](const Monde& z, float haut, Prise& q) { const auto mix = [&](Point a, Point b) { return a + (b - a) * haut; }; float manque = 0;
    const float portee = std::max(0.f, 0.95f - 0.6f * caisse_.y + z.p[BASSIN_].y - m.repos.p[BASSIN_].y); q.boite = {0, portee * haut, z.p[POITRINE].z + CARRY_GAP + caisse_.z * 0.5f};
    if (auBord_) { const float a = std::clamp(part(LiftChannel::Reach), 0.f, 1.f); q.boite = {bord_.x * a, bord_.y + (portee - bord_.y) * haut + 0.05f * 4 * a * (1 - a), q.boite.z + (std::max(bord_.z, q.boite.z) - q.boite.z) * a}; }   // elle passe au-dessus du rebord
    for (int g = 0; g < 2; ++g) { const float c = g ? -1.f : 1.f, pres = std::min(0.f, 0.13f - caisse_.z * 0.5f); const bool bout = caisse_.x < CARRY_ENDS; q.but[g] = bout ? mix({c * caisse_.x * 0.5f, 0.08f, pres}, {c * caisse_.x * 0.5f, 0.03f, pres}) : mix({c * 0.24f, 0.07f, -caisse_.z * 0.5f}, {c * 0.24f, 0, pres});
      q.n[g] = unite(bout ? mix({-0.98f * c, 0.2f, 0}, {-0.75f * c, 0.66f, 0}) : mix({0, 0.3f, 0.95f}, {0, 1, 0})); q.d[g] = unite(bout ? mix({0, -0.5f, 0.87f}, {0, 0.1f, 1}) : mix({-0.2f * c, -0.95f, 0.25f}, {-0.2f * c, 0, 0.98f}));
      const size_t b = g ? MAIN_D : MAIN_G; const Point poing = q.boite + q.but[g] - q.n[g] * 0.03f - q.d[g] * 0.07f, ep = z.p[b - 2]; const float R = 0.95f * (norme(z.p[b - 1] - ep) + norme(z.p[b] - z.p[b - 1])), h = std::hypot(poing.x - ep.x, poing.z - ep.z); manque = std::max(manque, ep.y - std::sqrt(std::max(0.f, R * R - h * h)) - poing.y); } return manque; };
  const auto horsPortee = [&](const Monde& z, const Prise& q, Point boite) { float pire = 0; for (int g = 0; g < 2; ++g) { const size_t b = g ? MAIN_D : MAIN_G; pire = std::max(pire, norme(boite + q.but[g] - q.n[g] * 0.03f - q.d[g] * 0.07f - z.p[b - 2]) - 0.97f * (norme(z.p[b - 1] - z.p[b - 2]) + norme(z.p[b] - z.p[b - 1]))); } return pire; };
  constexpr size_t BRAS[6] = {BRAS_G_, AVANT_BRAS_G, MAIN_G, BRAS_D_, AVANT_BRAS_D, MAIN_D}; if (dosPris_ < 1 && !e.mort && !scene) for (size_t k = 0; k < 6; ++k) { Quat& q = p.q[BRAS[k]]; if (dosPris_ <= 0) ecartBras_[k] = finBras_[k] * inverse(q); q = normer(slerp(Quat{}, ecartBras_[k], 1 - ease(BlendCurve::Smooth, dosPris_)) * q); }   // l'arme quitte les mains, ou y revient : les bras y vont sans saut
  const Pli pli{part(LiftChannel::Hips) * creux_, part(LiftChannel::Spine) * penchant_, part(LiftChannel::Head), part(LiftChannel::Step) * std::max(0.f, 1 - v / 0.6f), auBord_ ? part(LiftChannel::Step) : part(LiftChannel::Hips)};
  penche_ = {}; if (std::fabs(pli.hanches) + std::fabs(pli.dos) + std::fabs(pli.tete) + pli.pas > 1e-3f) { const Monde z = deployer(m.a, p); float plus = 0, avance = 0; const int g = int(graine_ >> 3 & 1); Prise q;
    for (int i = 0; i < 3; ++i) { const Monde b = deployer(m.a, plier(m, p, {creux_, penchant_, 1, 1}, plus, avance, g)); const float manque = saisir(b, 0, q); plus = std::clamp(plus + (auBord_ ? 0.f : manque), 0.f, 0.22f * m.repos.p[BASSIN_].y); avance = std::clamp(avance + loin_ - (b.p[POITRINE].z + (auBord_ ? 0.3f : CARRY_GAP)), 0.f, 0.24f); }   // plus bas si ses bras sont courts, plus près si elle est loin
    if (auBord_ && e.leve != 0) { tend_ = 0; const float bas = std::clamp((0.72f - bord_.y) / 0.72f, 0.f, 1.f); for (; tend_ < 0.8f; tend_ += 0.05f) { const Monde b = deployer(m.a, plier(m, p, {std::min(1.f, bas + tend_ * (bord_.y < 0.9f ? 1.f : 0.f)), std::min(1.f, 0.35f + 0.65f * bas + tend_), 1, 1}, 0, avance, g)); saisir(b, 0, q); if (horsPortee(b, q, bord_) < 0.01f) break; } }   // s'il ne l'atteint pas, il se penche davantage
    p = plier(m, p, pli, plus, avance, g); penche_ = tourner(lacetQ(lacet_), deployer(m.a, p).p[CRANE] - z.p[CRANE]); }
  Quat chQ; Point chP;
  // arme dans la main droite, main gauche sur le fût
  const auto auDos = [&](const Monde& z, bool pi, Quat& q, Point& o) { const size_t b = pi ? BASSIN_ : POITRINE; const Quat B = z.q[b] * inverse(m.repos.q[b]); const Point canon = pi ? Point{0, -1, 0} : unite(Point{0.5f, 0.87f, 0}), haut{0, 0, -1};   // fusil en travers du dos, arme de poing à l'étui (places DÉCLARÉES)
    const Quat q1 = arc({0, 0, 1}, canon); const Point y1 = tourner(q1, {0, 1, 0}); q = B * autour(canon, std::atan2(dot(croix(y1, haut), canon), dot(y1, haut))) * q1; o = z.p[b] + tourner(B, pi ? Point{-0.19f, -0.02f, 0} : Point{-0.03f, 0.02f, -0.15f}); };
  // de la main (q0, p0) au dos ou à l'étui, part s : par le flanc droit, canon en l'air ; jamais à travers le corps
  const auto chemin = [&](const Monde& z, Quat q0, Point p0, const SlingBlend& L, Quat& q, Point& o) { const float s = std::clamp(L[SlingChannel::Weapon], 0.f, 1.f), g = styleB_.wide; auDos(z, L.pistol, q, o); const size_t b = L.pistol ? BASSIN_ : POITRINE; const Quat C = z.q[b] * inverse(m.repos.q[b]);
    if (s < 1) { const float bas = std::clamp(e.couche, 0.f, 1.f); const auto rep = [&](Point canon, Point haut) { canon = unite(canon); const Quat a = arc({0, 0, 1}, canon); const Point y1 = tourner(a, {0, 1, 0}); return C * autour(canon, std::atan2(dot(croix(y1, haut), canon), dot(y1, haut))) * a; }; const Point p1 = z.p[b] + tourner(C, L.pistol ? Point{-0.27f, 0.06f, 0.20f} : Point{-0.34f * g, -0.13f, 0.26f}), p2 = z.p[b] + tourner(C, L.pistol ? Point{-0.22f, 0.20f, 0.02f} : Point{-0.44f * g, -0.09f - 0.5f * bas, -0.30f - 0.4f * bas});
      const Quat q1 = L.pistol ? rep({-0.05f, -0.45f, 0.9f}, {0, 0.9f, 0.45f}) : rep({-0.10f, 0.72f, 0.69f}, {-0.2f, 0.69f, -0.72f}), q2 = L.pistol ? rep({-0.03f, -0.9f, 0.4f}, {0, 0.4f, 0.9f}) : rep({-0.14f - 0.6f * bas, 0.98f, 0.02f}, {-0.25f, 0, -1}), a = slerp(q0, q1, s), b1 = slerp(q1, q2, s), c = slerp(q2, q, s); const float r = 1 - s; q = slerp(slerp(a, b1, s), slerp(b1, c, s), s); o = p0 * (r * r * r) + p1 * (3 * r * r * s) + p2 * (3 * r * s * s) + o * (s * s * s); }   // le canon monte d'abord devant l'épaule droite, puis bascule derrière ; couché, il reste plus bas et s'écarte de la tête
    if (b == POITRINE || s > 0) { const float k = L.pistol ? 0.25f * s : s; const Quat T = z.q[POITRINE] * inverse(m.repos.q[POITRINE]), S = T * autour({1, 0, 0}, -balance_[0] * k) * autour({0, 0, 1}, balance_[1] * k) * inverse(T); const Point ep = z.p[POITRINE] + tourner(T, {0.08f, 0.2f, 0}); q = S * q; if (!L.pistol) o = ep + tourner(S, o - ep); } };   // elle ballotte au bout de sa bretelle
  const Quat tq = M ? M->tenue.q : Quat{}; const Point tp = M ? M->tenue.p : Point{0, -0.02f, 0.07f};   // l'arme dans la main droite
  const bool enRoute = A.moving || A.back || B.moving; if (!enRoute && e.arme) gelB_ = 0; Quat qBase, qB[2]; Point pBase, pB[2]; bool place = false;
  Monde w = deployer(m.a, p); Quat qa; Point pa; bool fige = false; const auto arme = [&] { if (fige) return; if (M) { qa = w.q[MAIN_D] * M->tenue.q; pa = w.p[MAIN_D] + tourner(w.q[MAIN_D], M->tenue.p);
      if (suivie && mg.libre > 0) { const Quat B = w.q[POITRINE] * inverse(m.repos.q[POITRINE]); const float k2 = mg.libre * geste_; qa = slerp(qa, B * mg.armeQ, k2); pa = pa + (w.p[MAIN_D] + tourner(B, mg.arme) - pa) * k2; }   // prise au dos ou à l'étui, tenue par le fût
      if (recul_ > 0) pa = pa - tourner(qa, {0, 0, 0.03f * recul_});
      if (dos_ > 0.01f) { Quat q; Point o; auDos(w, e.poing, q, o); qa = slerp(qa, q, dos_); pa = pa + (o - pa) * dos_;   // les deux mains prises
        pa.y = std::max(pa.y, 0.05f * dos_); } } else { qa = w.q[MAIN_D]; pa = w.p[MAIN_D] + tourner(qa, {0, -0.02f, 0.07f}); } if (place && (A.moving || A.back)) { qa = qB[0]; pa = pB[0]; } }; arme();
  const float pasPoignet = vu0 ? 12 * dt : 10.f;   // 12 rad/s DÉCLARÉ
  const bool porteur = (chargeable || std::max(prises[0], prises[1]) > 0) && !e.mort && !scene;
  if (enRoute) { { const PoseOs p1 = p; if (!porteur && !e.mort) ajusterPoignet(m, p, 1, poignet_[1], pasPoignet); w = deployer(m.a, p); arme(); qBase = qa; pBase = pa; p = p1; w = deployer(m.a, p); }
    { const Quat C = w.q[POITRINE] * inverse(m.repos.q[POITRINE]); if (gelB_ > 0) { const float g = ease(BlendCurve::Smooth, gelB_); qBase = slerp(qBase, C * tenueQ_, g); pBase = pBase + (w.p[POITRINE] + tourner(C, tenueP_) - pBase) * g; } if (e.arme) gelB_ = std::max(0.f, gelB_ - dt / BRAS_S); } for (size_t k = 0; k < 6; ++k) finBras_[k] = p.q[BRAS[k]];
    for (int a = 0; a < 2; ++a) { const SlingBlend& L = a ? B : A; if (L.id < 0) continue; chemin(w, qBase, pBase, L, qB[a], pB[a]); if (droites[a] <= 0) continue;
      PoseOs t = p; const Quat h = qB[a] * inverse(tq); ikDeuxOs(m.a, t, BRAS_D_, AVANT_BRAS_D, MAIN_D, pB[a] - tourner(h, tp)); const Monde z = deployer(m.a, t); t.q[MAIN_D] = normer(inverse(z.q[AVANT_BRAS_D]) * h); for (size_t k = 3; k < 6; ++k) p.q[BRAS[k]] = versCote(p.q[BRAS[k]], t.q[BRAS[k]], droites[a], trajetB_[a][k]); }
    place = true; w = deployer(m.a, p); arme(); }
  const SlingBlend& pres = B.id >= 0 && B[SlingChannel::Weapon] < A[SlingChannel::Weapon] ? B : A; const float loinB = enRoute ? ease(BlendCurve::Smooth, std::clamp(pres[SlingChannel::Weapon] * 1.6f, 0.f, 1.f)) : 0;   // la main gauche ne tient le fût que de l'arme la plus proche des mains
  if ((!e.mort || scene) && !porteur) { poignet_[1] = ajusterPoignet(m, p, 1, poignet_[1], pasPoignet); w = deployer(m.a, p); arme(); }
  if (M && e.arme && main_ > 0.02f && !scene) { PoseOs t = p; const Quat qv = qa; const Point pv = pa; if (enRoute && &pres == &B) { qa = qB[1]; pa = pB[1]; } const Point pompe{0, 0, e.verrou == 2 ? -e.course * gesteVerrou(verrouT_) : 0.f}, fut = M->tenue.mainGauche + (Point{0.035f, -0.075f, -0.045f} - M->tenue.mainGauche) * poing_ + pompe;
    if (m.aDoigts()) { const auto mel = [&](Point a, Point b) { return a + (b - a) * poing_; };   // fusil : paume sous le fût ; pistolet : paume contre la main droite, doigts par-dessus les siens. Points DÉCLARÉS, dans le repère de l'arme
      poserMain(m, t, 0, pa + tourner(qa, pompe + mel({0.016f, -0.008f, M->tenue.mainGauche.z + 0.05f}, {0.028f, -0.045f, 0.03f})), tourner(qa, mel({-0.55f, 0.83f, 0}, {-0.95f, 0.1f, -0.2f})), tourner(qa, mel({-0.2f, -0.1f, 0.95f}, {-0.1f, -0.25f, 0.95f})), 0.6f); }
    else ikDeuxOs(m.a, t, BRAS_G_, AVANT_BRAS_G, MAIN_G, pa + tourner(qa, fut)); p = melanger(p, t, main_ * (suivie ? 1 - geste_ : 1.f) * (1 - gaucheB) * (1 - loinB)); qa = qv; pa = pv; w = deployer(m.a, p); arme(); }
  // près de l'arme dans le clip, la main gauche la suit ; loin (elle pend, ou fouille une poche), elle garde sa place par rapport au corps, déjà dans la pose
  const float ecart = norme(mg.paume - Point{0, 0, std::clamp(mg.paume.z, -0.2f, 0.6f)}), colle = suivie ? ease(BlendCurve::Smooth, std::clamp((0.38f - ecart) / 0.16f, 0.f, 1.f)) : 0;
  pieces_.chargeur = 0; pieces_.neuf = false; int acte = -1; if (suivie && recharge) for (int a = 0; a < 2; ++a) if (gesteClip_ == M->man[size_t(e.famille)][a]) acte = a;
  const handling::Timing tm = acte >= 0 ? handling::clip_of(e.famille, handling::Act(acte)).t : handling::Timing{0, -1, -1, -1}; Point ajust;
  if (acte >= 0 && tm.insert > 0 && norme(e.puits) > 1e-4f) { const Point im = M->maniement(gesteClip_, float(tm.insert)).paume; ajust = e.puits + Point{0, e.puits.y > 0.09f ? 0.06f : -0.06f, 0} - im; ajust.x = 0; const float n = norme(ajust); if (n > 0.22f) ajust = ajust * (0.22f / n); }   // la main va au chargeur de cette arme-ci, pas à celui de l'arme du clip
  if (suivie && e.arme && !e.mort && !scene && geste_ > 0.02f) { PoseOs t = p; const Point n = tourner(qa, mg.normale), d = tourner(qa, mg.doigts), creux = d * 0.075f + n * 0.03f, corps = w.p[MAIN_G] + creux, but = corps + (pa + tourner(qa, mg.paume + ajust) - corps) * colle;   // une seule cible, donc un seul coude
    if (tm.insert > 0) { const float t1 = M->prise[size_t(e.famille)][acte], pris = float(tm.take), mid = (t1 + pris) * 0.5f, entre = float(tm.insert); const bool ancien = gesteT_ >= t1 && gesteT_ < pris, neuf = gesteT_ >= pris && gesteT_ < entre, tient = neuf || (ancien && gesteT_ < mid && M->prisEcart[size_t(e.famille)][acte] < 0.15f && e.famille != handling::Family::Launcher);
      if (e.famille == handling::Family::Launcher ? gesteT_ < pris : ancien) pieces_.chargeur = 1;
      pieces_.neuf = gesteT_ >= pris;
      if (tient) { pieces_.chargeur = 2; const Maniement g0 = M->maniement(gesteClip_, neuf ? entre : t1); const auto rep = [](Point z, Point y) { const Quat a = arc({0, 0, 1}, z); const Point y1 = tourner(a, {0, 1, 0}); y = unite(y - z * dot(y, z)); return autour(z, std::atan2(dot(croix(y1, y), z), dot(y1, y))) * a; };   // repère de la main : il porte le chargeur tel qu'il le tenait dans l'arme
        chQ = qa * rep(mg.doigts, mg.normale) * inverse(rep(g0.doigts, g0.normale)); chP = but - tourner(chQ, g0.paume + ajust); } }
    if (m.aDoigts()) poserMain(m, t, 0, but, n, d, 0.25f); else ikDeuxOs(m.a, t, BRAS_G_, AVANT_BRAS_G, MAIN_G, but - creux); p = melanger(p, t, geste_); w = deployer(m.a, p); arme(); }
  if (brasFondu_ < 1) { const bool debut = brasFondu_ <= 0; brasFondu_ = std::min(1.f, brasFondu_ + dt / 0.25f); const float k = ease(BlendCurve::Smooth, brasFondu_); for (size_t b : {BRAS_G_, AVANT_BRAS_G, MAIN_G}) { if (debut) brasDe_.q[b] = brasDe_.q[b] * inverse(p.q[b]); p.q[b] = normer(slerp(Quat{}, brasDe_.q[b], 1 - k) * p.q[b]); } w = deployer(m.a, p); arme(); }   // d'un geste à l'autre l'arme n'est plus la même : le bras gauche y va, il ne saute pas (écart figé, qui s'efface : pas de changement de côté en route)
  brasFin_ = p;
  if (e.arme && !scene) { const Quat C = inverse(w.q[POITRINE] * inverse(m.repos.q[POITRINE])); const bool part = A.moving || A.back; vueQ_ = C * (part ? qBase : qa); vueP_ = tourner(C, (part ? pBase : pa) - w.p[POITRINE]); }
  // la main gauche et la bretelle : devant l'arme, par-dessus la tête, sur l'épaule, puis tirée sur la poitrine
  if (enRoute && gaucheB > 0 && !e.mort) { const Quat C = w.q[POITRINE] * inverse(m.repos.q[POITRINE]), K = w.q[CRANE] * inverse(m.repos.q[CRANE]); const auto sur = [&](Point q) { return w.p[POITRINE] + tourner(C, q); }; const Point devant = sur({0.02f, -0.02f, 0.30f}); for (int a = 0; a < 2; ++a) if (gauches[a] > 0) { const float x = std::clamp((a ? B : A)[SlingChannel::Strap], 0.f, 1.5f) * 2; const int i = std::min(2, int(x)); const float u = x - float(i);
      const Point P[4] = {devant + (pBase + tourner(qBase, {0.02f, -0.07f, 0.30f}) - devant) * main_, w.p[CRANE] + tourner(K, {0.07f, 0.11f + 0.13f * styleB_.loft, 0.13f}), sur({0.13f, 0.23f, 0.09f}), sur({0.07f, 0.03f, 0.20f})}, N[4] = {tourner(qBase, {-0.6f, 0.8f, 0}), tourner(C, {-0.3f, -0.8f, -0.5f}), tourner(C, {-0.2f, -0.7f, -0.7f}), tourner(C, {0, 0, -1})}, D[4] = {tourner(qBase, {0, 0, 1}), tourner(C, {-0.75f, 0.55f, -0.35f}), tourner(C, {-0.5f, 0.6f, -0.6f}), tourner(C, {-0.85f, 0.5f, 0})};
      const auto fil = [&](const Point* c) { const Point &b = c[i], &d = c[i + 1], z0 = i ? c[i - 1] : b * 2 - d, z1 = i < 2 ? c[i + 2] : d * 2 - b; return (b * 2 + (d - z0) * u + (z0 * 2 - b * 5 + d * 4 - z1) * (u * u) + (b * 3 - z0 - d * 3 + z1) * (u * u * u)) * 0.5f; };   // Catmull-Rom : pas d'arrêt aux points de passage
      const auto paume = [&](int k) { const Point z = unite(N[k]), d = unite(D[k] - z * dot(D[k], z)); const Quat r = arc({0, 0, 1}, z); const Point x1 = tourner(r, {1, 0, 0}); return autour(z, std::atan2(dot(croix(x1, d), z), dot(x1, d))) * r; };   // la paume tourne d'un point à l'autre : mêler deux directions opposées la retournerait d'un coup
      const Quat tour = versCote(paume(i), paume(i + 1), i < 2 ? ease(BlendCurve::Smooth, u) : u, trajetFil_[a][size_t(i)]);
      PoseOs t = p; const Point but = fil(P); if (m.aDoigts()) poserMain(m, t, 0, but, tourner(tour, {0, 0, 1}), tourner(tour, {1, 0, 0}), 0.5f); else ikDeuxOs(m.a, t, BRAS_G_, AVANT_BRAS_G, MAIN_G, but); for (size_t k = 0; k < 3; ++k) p.q[BRAS[k]] = versCote(p.q[BRAS[k]], t.q[BRAS[k]], gauches[a], trajetB_[a][k]); }
    w = deployer(m.a, p); arme(); }
  // geste du verrou : l'arme reste où elle est, la main droite va au levier, l'ouvre, le referme, revient à la poignée (DÉCLARÉ : aucun clip local ne le montre)
  if (M && e.verrou == 1 && verrouT_ < 1 && e.arme && !e.mort && !scene && m.aDoigts() && norme(e.levier) > 1e-4f) { const float va = ease(BlendCurve::Smooth, std::clamp(verrouT_ / 0.25f, 0.f, 1.f)) * (1 - ease(BlendCurve::Smooth, std::clamp((verrouT_ - 0.8f) / 0.2f, 0.f, 1.f))), leve = ease(BlendCurve::Smooth, std::clamp((verrouT_ - 0.25f) / 0.13f, 0.f, 1.f)) - ease(BlendCurve::Smooth, std::clamp((verrouT_ - 0.75f) / 0.08f, 0.f, 1.f));
    if (va > 0.01f) { PoseOs t = p; const Point c = e.levier + Point{-0.02f, 0.03f * leve, -e.course * gesteVerrou(verrouT_)}; fige = true; poserMain(m, t, 1, pa + tourner(qa, c), tourner(qa, {0.7f, 0.5f, -0.3f}), tourner(qa, {0.25f, 0.2f, 0.95f}), 0.5f); p = melanger(p, t, va); w = deployer(m.a, p); } }
  pieces_.culasse = !e.arme || e.famille == handling::Family::Launcher ? 0.f : e.verrou == 1 || e.verrou == 2 ? gesteVerrou(verrouT_) : e.verrou == 3 ? 0.f : cycle_ < 0.07f ? std::sin(PI * std::clamp(cycle_ / 0.07f, 0.f, 1.f)) : acte == 0 && tm.chamber > 0 && gesteT_ >= 0 ? (gesteT_ < float(tm.chamber) ? 1.f : std::max(0.f, 1 - (gesteT_ - float(tm.chamber)) / 3)) : e.vide && !recharge && e.famille != handling::Family::MachineGun ? 1.f : 0.f;   // vide : la culasse reste ouverte
  if (soin_ > 0.02f && !e.mort) {   // geste DÉCLARÉ : aucun clip local ne le montre. La main gauche travaille sur la cuisse blessée, ou va à la bouche
    const float t = temps_ * 5, va = 0.5f + 0.5f * std::sin(temps_ * 2.2f); const Point os = unite(w.p[TIBIA_G] - w.p[CUISSE_G]), haut = tourner(w.q[BASSIN_] * inverse(m.repos.q[BASSIN_]), Point{0.25f, 1, 0.8f}), dessus = unite(haut - os * dot(haut, os));   // au-dessus de la cuisse, quelle que soit sa pente
    Point but = (w.p[CUISSE_G] + w.p[TIBIA_G]) * 0.5f + dessus * (0.155f + 0.012f * std::sin(t)) + os * (0.03f * std::cos(t));
    if (soinQuoi_ == 2) but = w.p[CRANE] + tourner(w.q[CRANE] * inverse(m.repos.q[CRANE]), Point{0.05f, 0.0f, 0.17f}) + Point{0, -0.22f * (1 - va), 0.04f * (1 - va)};
    PoseOs t2 = p; if (m.aDoigts()) { if (soinQuoi_ == 2) poserMain(m, t2, 0, but, w.p[CRANE] - but + Point{0, -0.05f, 0}, tourner(w.q[POITRINE] * inverse(m.repos.q[POITRINE]), Point{-0.8f, 0.6f, 0}), 0.3f); else poserMain(m, t2, 0, but - dessus * 0.05f, dessus * -1.f, os, 0.6f); } else ikDeuxOs(m.a, t2, BRAS_G_, AVANT_BRAS_G, MAIN_G, but);
    p = melanger(p, t2, soin_); w = deployer(m.a, p); arme(); }
  // caisse à deux bras (gestes DÉCLARÉS). Elle suit le bassin, donc le pas et l'accroupissement ; jamais plus bas que n'atteignent ces bras-là
  Point boite; if (porteur) { const float monte = std::clamp(part(LiftChannel::Crate), 0.f, 1.f); PoseOs t = p; Prise q; const float manque = saisir(w, monte, q); boite = q.boite; Point v{0, manque * std::min(1.f, monte * 9), 0}; if (porte_.vehicule()) { v = {}; for (int i = 0; i < 4; ++i) for (int g = 0; g < 2; ++g) { const size_t b = g ? MAIN_D : MAIN_G; const Point d = boite + v + q.but[g] - q.n[g] * 0.03f - q.d[g] * 0.07f - w.p[b - 2]; const float R = 0.97f * (norme(w.p[b - 1] - w.p[b - 2]) + norme(w.p[b] - w.p[b - 1])), n = norme(d); if (n > R) v = v - d * (1 - R / n); } }   // jamais plus loin que ses bras
    const Point d = v - hisse_; const float n = norme(d), cran = (d.y < 0 && !porte_.vehicule() ? 3.06f : 1.8f) * dt; hisse_ = vu0 && (pli.hanches > 0 || auBord_) && n > cran ? hisse_ + d * (cran / n) : v; boite = boite + hisse_;
    for (int g = 0; g < 2; ++g) if (m.aDoigts()) poserMain(m, t, g, boite + q.but[g], q.n[g], q.d[g], 0.4f); else { const int b = g ? MAIN_D : MAIN_G; ikDeuxOs(m.a, t, b - 2, b - 1, b, boite + q.but[g] - q.n[g] * 0.03f); }
    for (size_t k = 0; k < 6; ++k) p.q[BRAS[k]] = versCote(p.q[BRAS[k]], t.q[BRAS[k]], std::clamp(prises[k / 3], 0.f, 1.f), trajetBras_[k]); w = deployer(m.a, p); poignet_[1] = ajusterPoignet(m, p, 1, poignet_[1], pasPoignet); w = deployer(m.a, p); arme(); }
  if (!e.mort || scene) { poignet_[0] = ajusterPoignet(m, p, 0, poignet_[0], pasPoignet); w = deployer(m.a, p); arme(); } else for (int g = 0; g < 2; ++g) poignet_[g] = borner(poignet(m, w, g));
  const Monde debout = w; Point monteB;
  if (e.couche > 0 && !e.mort && !scene) {   // à plat ventre (DÉCLARÉ : aucun clip local) : bassin, jambes et dos basculent ; épaules, bras, tête et arme gardent leur visée, posés sur les coudes
    const float c = ease(BlendCurve::Smooth, std::clamp(e.couche, 0.f, 1.f)); const Quat B = autour({1, 0, 0}, 1.57f * c); const Point bas{w.p[BASSIN_].x * (1 - c), vers(w.p[BASSIN_].y, 0.15f, c), vers(w.p[BASSIN_].z, -0.35f, c)}; rampe_ = std::fmod(rampe_ + v * dt * 5.5f, 2 * PI); const float amp = std::min(1.f, v * 2.5f) * c;
    const auto milieu = [&](const Monde& z) { return (z.p[BRAS_G_] + z.p[BRAS_D_]) * 0.5f; }; const Point s0 = milieu(w); Monde n = w;
    const auto os = [&](size_t b, size_t par, Quat tour) { const Quat Q = tour * B; n.q[b] = normer(slerp(w.q[b], Q * m.repos.q[b], c)); n.p[b] = par == NB_OS ? bas : n.p[par] + tourner(n.q[par] * inverse(m.repos.q[par]), m.repos.p[b] - m.repos.p[par]); };
    os(BASSIN_, NB_OS, {}); os(HANCHE, BASSIN_, {}); os(VENTRE, BASSIN_, autour({1, 0, 0}, -0.16f * c)); os(POITRINE, VENTRE, autour({1, 0, 0}, -0.42f * c));
    for (int g = 0; g < 2; ++g) { const float cote = g ? -1.f : 1.f, pli = amp * std::max(0.f, std::sin(rampe_ + (g ? PI : 0.f))), ouvre = 0.16f * c + 0.85f * pli; const size_t h = g ? CUISSE_D : CUISSE_G;   // il rampe : un genou monte sur le côté, puis l'autre
      const Quat cuisse = autour({0, 1, 0}, -cote * ouvre), tibia = autour({0, 1, 0}, -cote * (0.16f * c - 0.75f * pli)); os(h, BASSIN_, cuisse); os(h + 1, h, tibia); os(h + 2, h + 1, tibia * autour({1, 0, 0}, 1.05f * c)); }
    for (size_t b : {EPAULE_G, EPAULE_D, COU}) { n.p[b] = n.p[POITRINE] + tourner(n.q[POITRINE] * inverse(m.repos.q[POITRINE]), m.repos.p[b] - m.repos.p[POITRINE]); }
    const Quat Q = n.q[POITRINE] * inverse(m.repos.q[POITRINE]); const Point s1 = n.p[POITRINE] + tourner(Q, milieu(m.repos) - m.repos.p[POITRINE]), dep = (s1 - s0) * c; const auto monter = [&](Point q) { return q + dep; };
    for (size_t b : {BRAS_G_, AVANT_BRAS_G, MAIN_G, BRAS_D_, AVANT_BRAS_D, MAIN_D}) n.p[b] = monter(w.p[b]); for (int g = 0; g < 2; ++g) { const size_t e0 = g ? EPAULE_D : EPAULE_G; n.q[e0] = normer(slerp(w.q[e0], Q * m.repos.q[e0], c)); }
    n.q[COU] = normer(slerp(w.q[COU], w.q[COU] * inverse(m.repos.q[COU]) * autour({1, 0, 0}, 0.5f * c) * m.repos.q[COU], c)); n.p[CRANE] = n.p[COU] + tourner(n.q[COU] * inverse(m.repos.q[COU]), m.repos.p[CRANE] - m.repos.p[COU]);
    pa = monter(pa); chP = monter(chP); monteB = dep; w = n; }
  if (!enRoute) for (size_t k = 0; k < 6; ++k) finBras_[k] = p.q[BRAS[k]];
  const auto fin = [&](const SlingBlend& L, Quat& q, Point& t) { chemin(w, qBase, pBase + monteB, L, q, t); if (e.couche > 0 && !e.mort && !scene && L[SlingChannel::Weapon] < 1) { Quat a; Point b; chemin(debout, qBase, pBase, L, a, b); const float k = ease(BlendCurve::Smooth, std::clamp(L[SlingChannel::Weapon], 0.f, 1.f)); q = slerp(a, q, k); t = b + monteB + (t - b - monteB) * k; if (!L.pistol) { const float s = std::clamp(L[SlingChannel::Weapon], 0.f, 1.f); t.x -= 0.12f * e.couche * 6.75f * s * (1 - s) * (1 - s); } } };   // couché, le buste bascule mais pas les bras : du repère des bras à celui du dos
  if (place && e.couche > 0 && !e.mort && !scene) for (int a = 0; a < 2; ++a) if (droites[a] > 0) {   // couché : la main droite suit l'arme là où elle est vraiment
    Quat q; Point t; fin(a ? B : A, q, t); const Quat h = q * inverse(tq); const Point ep = w.p[BRAS_D_], c0 = w.p[AVANT_BRAS_D], m0 = w.p[MAIN_D]; const float l1 = norme(c0 - ep), l2 = norme(m0 - c0); Point but = m0 + (t - tourner(h, tp) - m0) * droites[a], d = but - ep; const float L = std::clamp(norme(d), std::fabs(l1 - l2) + 0.02f, 0.995f * (l1 + l2)); d = unite(d); but = ep + d * L;
    const float x = (l1 * l1 - l2 * l2 + L * L) / (2 * L); Point n = c0 - ep; n = unite(n - d * dot(n, d)); const Point c1 = ep + d * x + n * std::sqrt(std::max(0.f, l1 * l1 - x * x)); w.q[BRAS_D_] = arc(unite(c0 - ep), unite(c1 - ep)) * w.q[BRAS_D_]; w.q[AVANT_BRAS_D] = arc(unite(m0 - c0), unite(but - c1)) * w.q[AVANT_BRAS_D]; w.q[MAIN_D] = normer(slerp(w.q[MAIN_D], h, droites[a])); w.p[AVANT_BRAS_D] = c1; w.p[MAIN_D] = but; }
  if (place && (A.moving || A.back)) fin(A, qa, pa);
  monde_ = w;
  // T(ou) · Ry(lacet) · échelle · T(racine) · os · inverse(repos)
  const Quat Y = lacetQ(lacet_ + angle(mur_ - lacet_) * adosse_), Z = lacetQ(racine.cap); const Point dec{racine.x * m.echelle, 0, racine.z * m.echelle};
  const auto ecrire = [&](Quat q, Point t, Point origine) { q = Y * q; t = tourner(Y, t); const Point X = tourner(q, {1, 0, 0}), U = tourner(q, {0, 1, 0}), V = tourner(q, {0, 0, 1}), O = X * -origine.x + U * -origine.y + V * -origine.z + t;
    const float R[3][4] = {{X.x, U.x, V.x, O.x}, {X.y, U.y, V.y, O.y}, {X.z, U.z, V.z, O.z}}; const float P[3] = {ou_.x - std::sin(mur_) * r.contact * adosse_, ou_.y, ou_.z - std::cos(mur_) * r.contact * adosse_}; for (int a = 0; a < 3; ++a) { for (int b = 0; b < 4; ++b) *o++ = R[a][b] * echelle; o[-1] += P[a]; } };
  for (size_t b = 0; b < NB_OS; ++b) ecrire(Z * w.q[b] * inverse(m.repos.q[b]), dec + tourner(Z, w.p[b]), m.repos.p[b]);
  ecrire(Z * qa, dec + tourner(Z, pa), {});
  { float* const suite = o; const auto vers_ = [&](float* d, Quat q, Point t) { o = d; ecrire(Z * q, dec + tourner(Z, t), {}); };
    if (pieces_.chargeur == 2) vers_(pieces_.chargeurM, chQ, chP); vers_(pieces_.torse, w.q[POITRINE] * inverse(m.repos.q[POITRINE]), w.p[POITRINE]);
    pieces_.caisse = porteur && chargeable && !(porte_.prend() && porte_.u < LIFT_GRIP); if (pieces_.caisse) vers_(pieces_.caisseM, lacetQ(PI), boite);
    // arme au dos : elle traîne derrière les accélérations du corps, tenue par sa bretelle
    if (dt > 1e-4f) { const float A[2] = {accel_, virage_ * v}; for (int k = 0; k < 2; ++k) { const float but = std::clamp(-A[k] * SLING_PULL, -SLING_MAX, SLING_MAX); for (int s = 0; s < 4; ++s) { balanceV_[k] += ((but - balance_[k]) * e.dosRaideur - balanceV_[k] * SLING_DAMPING) * dt / 4; balance_[k] = std::clamp(balance_[k] + balanceV_[k] * dt / 4, -SLING_MAX, SLING_MAX); } } }
    pieces_.dos = e.dosId >= 0 && !scene; const SlingBlend& D = e.dosId == e.armeId ? A : B; if (pieces_.dos) { Quat q; Point t; if (enRoute) fin(D, q, t); else { SlingBlend L; L.rest(e.dosId, e.dosPoing, e.dosKg, true); chemin(w, {}, {}, L, q, t); } vers_(pieces_.dosM, q, t); }
    const auto passee = [](const SlingBlend& L) { return ease(BlendCurve::Smooth, std::clamp(L[SlingChannel::Strap], 0.f, 1.f)); }; pieces_.passe[0] = std::max(passee(A), dos_); pieces_.passe[1] = passee(D); const auto serre = [&](int a) { return gauches[a] * std::clamp((1.2f - sang_[a][SlingChannel::Strap]) / 0.2f, 0.f, 1.f); }; pieces_.tient[0] = serre(0); pieces_.tient[1] = serre(e.dosId == e.armeId ? 0 : 1); { const Quat H = w.q[MAIN_G] * inverse(m.repos.q[MAIN_G]); vers_(pieces_.mainM, H, w.p[MAIN_G] + tourner(H, (m.doigts[4].pivot - m.repos.p[MAIN_G]) * 0.8f)); }
    o = suite; }
  for (int g = 0; g < 2; ++g) { const size_t b = g ? MAIN_D : MAIN_G; const Quat H = w.q[b] * inverse(m.repos.q[b]); const FingerAngles& A = doigts_[size_t(g)];   // repos → phalange pliée → main
    for (int f = 0; f < 5; ++f) { Quat q; Point t; for (int k = 0; k < 2; ++k) { const Phalange& ph = m.doigts[size_t(g * 10 + f * 2 + k)]; Quat s; if (norme(ph.plier) > 0.5f) s = autour(ph.plier, A[size_t(f * 2 + k)] * PI / 180); if (!f && !k && norme(ph.opposer) > 0.5f) s = autour(ph.opposer, A[10] * PI / 180) * s;
        t = t + tourner(q, ph.pivot - tourner(s, ph.pivot)); q = q * s; ecrire(Z * H * q, dec + tourner(Z, w.p[b] + tourner(H, t - m.repos.p[b])), {}); } } }
  for (int g = 0; g < 2; ++g) { const size_t a = g ? AVANT_BRAS_D : AVANT_BRAS_G; const Point axe = unite(m.repos.p[a + 1] - m.repos.p[a]);   // la torsion du poignet se répartit le long de l'avant-bras
    for (int k = 0; k < 2; ++k) ecrire(Z * w.q[a] * inverse(m.repos.q[a]) * autour(axe, poignet_[g].torsion * (k ? 1.f : 0.5f)), dec + tourner(Z, w.p[a]), m.repos.p[a]); }
}
}  // namespace wr::anim
