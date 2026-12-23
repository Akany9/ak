// wr_soldats sans aucun fichier d'asset : mannequin, armes, allure procédurale, lecture des formats. Avec un argument (assets/personnages) : contrôle aussi les vrais mouvements.
#include <wr/wr_soldats.hpp>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
using namespace wr::anim;
static int rates = 0, faits = 0;
static void verifier(bool ok, const std::string& n) { ++faits; if (!ok) { ++rates; std::printf("RATÉ : %s\n", n.c_str()); } }
struct Bilan { bool fini = true; float bas = 1e9f, haut = -1e9f, glisse = 0, saut = 0; int poses = 0; };
// Joue `duree` s ; mesure en coordonnées monde les chevilles, la glisse du pied posé, le plus grand saut de main d'une image à l'autre.
template <class F> static Bilan jouer(const Modele& m, const Mouvements* M, float duree, F f, const Reglages& R = {}) {
  Soldat s(7); Bilan b; float o[NB_MATRICES * 12]; Point avant[2], main; const float dt = 1 / 60.f; const int n = int(duree / dt); std::vector<float> w_;
  for (int i = 0; i < n; ++i) { EntreeSoldat e; f(float(i) * dt, e); s.pas(dt, e, m, M, 1, o, R); for (float x : o) b.fini &= std::isfinite(x);
    const auto monde = [&](int os) { const float* q = o + os * 12; const Point p = m.repos.p[size_t(os)]; return Point{q[0] * p.x + q[1] * p.y + q[2] * p.z + q[3], q[4] * p.x + q[5] * p.y + q[6] * p.z + q[7], q[8] * p.x + q[9] * p.y + q[10] * p.z + q[11]}; };
    const Point g = monde(PIED_G), d = monde(PIED_D), h = monde(MAIN_D), t = monde(CRANE); if (i > n / 3) { const float sol = m.cheville + 0.05f + (M ? 0.f : 0.1f); float w = 1e9f; if (g.y < sol) w = std::hypot(g.x - avant[0].x, g.z - avant[0].z); if (d.y < sol) w = std::min(w, std::hypot(d.x - avant[1].x, d.z - avant[1].z)); if (w < 1e8f) { w_.push_back(w / dt); ++b.poses; }   // pied d'appui : le plus lent de ceux qui touchent
      b.bas = std::min({b.bas, g.y, d.y}); b.haut = std::max(b.haut, t.y); b.saut = std::max(b.saut, norme(h - main)); }
    avant[0] = g; avant[1] = d; main = h; }
  std::sort(w_.begin(), w_.end()); b.glisse = w_.size() < size_t(n) / 10 ? 1e9f : w_[w_.size() * 3 / 10]; return b;   // 3e décile : en course, le pied qui atterrit rase aussi le sol
}
static void suite(const Modele& m, const Mouvements* M, const std::string& n) {
  const auto droit = [](float v) { return [v](float t, EntreeSoldat& e) { e.z = v * t; e.vise = true; }; };
  Bilan b = jouer(m, M, 3, droit(0)); verifier(b.fini && b.haut > 1.3f && b.bas > 0.02f && b.bas < 0.16f, n + " : debout, pieds au sol"); verifier(b.saut < 0.02f, n + " : visée stable");
  for (float v : {1.5f, 2.f, 2.5f, 3.95f, 4.5f, 5.38f}) { b = jouer(m, M, 5, droit(v)); std::printf("  %-10s %.1f m/s : pied posé %.2f m/s, cheville au plus bas %.3f m, main %.3f m par image\n", n.c_str(), double(v), double(b.glisse), double(b.bas), double(b.saut)); verifier(b.fini && b.glisse < 0.35f * v && b.bas > 0 && b.saut < 0.25f, n + " : marche sans patiner à " + std::to_string(v)); }
  b = jouer(m, M, 5, [](float t, EntreeSoldat& e) { e.z = -1.5f * t; e.vise = true; }); verifier(b.fini && b.glisse < 0.6f, n + " : recul"); b = jouer(m, M, 5, [](float t, EntreeSoldat& e) { e.x = 1.5f * t; e.vise = true; }); verifier(b.fini && b.bas > 0, n + " : pas de côté");
  b = jouer(m, M, 3, [](float, EntreeSoldat& e) { e.accroupi = e.vise = true; }); const float acc = b.haut; verifier(b.fini && acc < 1.45f && b.bas > 0, n + " : accroupi"); b = jouer(m, M, 5, [](float t, EntreeSoldat& e) { e.mort = t > 1; e.pv = t > 1 ? 0.f : 100.f; e.y = 5; }); verifier(b.fini && b.saut < 0.5f, n + " : mort continue");
  b = jouer(m, M, 6, [](float t, EntreeSoldat& e) { e.vise = true; e.recharge = t < 3 ? 3 - t : 0; e.lancer = t > 4 && t < 5 ? 5 - t : 0; e.tangage = 0.5f * std::sin(t); }); verifier(b.fini && b.haut > 1.3f && b.saut < 0.2f, n + " : recharge et grenade, buste droit");
  Soldat s(3); float o[NB_MATRICES * 12]; EntreeSoldat e; e.mort = true; for (int i = 0; i < 240; ++i) s.pas(1 / 60.f, e, m, M, 1, o); verifier(s.monde().p[CRANE].y < 0.6f, n + " : mort au sol"); Soldat c(1); e = {}; c.pas(NAN, e, m, M, 1, o); for (int i = 0; i < 3; ++i) c.pas(0, e, m, M, 1, o); e.x = 900; c.pas(0.016f, e, m, M, 1, o); verifier(std::fabs(c.position().x - 900) < 0.1f, n + " : téléportation suivie sans glisser");
}
// ---- franchissement : appui de 1 m sous une ouverture de 1 à 2 m, mur de 0,4 m ; départ à une distance quelconque
static void franchissement(const Modele& m, const Mouvements* M, const std::string& n) {
  for (int cas = 0; cas < 4; ++cas) { const bool course = cas & 1; const float av = cas < 2 ? 1.4f : 0.9f; const VaultTiming& R = course ? VAULT_RUN : VAULT_STAND; const float v0 = course ? 3.5f : 0.f; Soldat s(5); float o[NB_MATRICES * 12]; float tete = 0, pied = 9, saut = 0, mainG = 9, recul = 0, fin = 0, avant = -9; Point md, bassin; bool fini = true, bras = false, attend = true; const float dt = 1 / 60.f, T0 = 1;
    for (int i = 0; i < 260; ++i) { const float t = float(i) * dt, u = (std::floor(t * 20) / 20 - T0) / R.duration_s; EntreeSoldat e; e.vise = true; e.recharge = t > T0 ? 1.f : 0.f;   // l'état du jeu change à 20 Hz
      if (u < 0) e.z = -av + v0 * (std::floor(t * 20) / 20 - T0); else if (u < 1) { e.saut = std::max(1e-3f, u); e.sautAvant = av; e.sautCourse = course; e.z = u < R.over ? -av * (1 - u / R.over) : VAULT_AFTER_M * (u - R.over) / (1 - R.over); } else e.z = VAULT_AFTER_M + v0 * (u - 1) * R.duration_s;
      s.pas(dt, e, m, M, 1, o); for (float x : o) fini &= std::isfinite(x); const auto monde = [&](int os) { const float* q = o + os * 12; const Point p = m.repos.p[size_t(os)]; return Point{q[0] * p.x + q[1] * p.y + q[2] * p.z + q[3], q[4] * p.x + q[5] * p.y + q[6] * p.z + q[7], q[8] * p.x + q[9] * p.y + q[10] * p.z + q[11]}; };
      const Point c = monde(CRANE), g = monde(PIED_G), d = monde(PIED_D), h = monde(MAIN_D), l = monde(MAIN_G), b = monde(BASSIN_); if (i > 30) { saut = std::max(saut, norme(h - md)); recul = std::max(recul, avant - b.z); } avant = b.z; md = h; fin = b.z; const float w = (t - T0) / R.duration_s;
      if (std::fabs(c.z) < 0.25f) tete = std::max(tete, c.y); for (Point q : {g, d}) if (std::fabs(q.z) < 0.2f) pied = std::min(pied, q.y - m.cheville); if (w > 0.35f && w < 0.6f) { mainG = std::min(mainG, std::hypot(l.z, l.y - 1.1f)); bras |= s.mains().left == HandPose::OpenBrace; attend &= s.mains().right == HandPose::RifleTrigger; } }
    if (M || !cas) std::printf("  %-12s franchit (%s, %.1f m) : pied %.2f m au plus bas sur le mur, tête %.2f m, main gauche à %.2f m de l'appui, main droite %.3f m par image\n", n.c_str(), course ? "lancé" : "arrêté", double(av), double(pied), double(tete), double(mainG), double(saut));
    verifier(fini && bras && attend && saut < 0.25f && recul < 0.03f && std::fabs(fin - VAULT_AFTER_M - v0 * (260 * dt - T0 - R.duration_s)) < 0.5f, n + " : franchissement continu, main gauche sur l'appui, main droite sur l'arme, cas " + std::to_string(cas) + " " + std::to_string(recul) + " " + std::to_string(fin));
    if (M) verifier(pied > 0.9f && tete < 1.95f && mainG < 0.3f, n + " : passe entre l'appui et le linteau, cas " + std::to_string(cas)); }
}
static void arbitre() {
  ActiveClipState c; AnimRequest r; const auto P = [&](AnimPriority a, float t, float f, AnimPriority b) { c.priority = a; c.norm_time = t; c.cancel_window_from = f; r.priority = b; return can_preempt(c, r); }; using A = AnimPriority;
  verifier(!P(A::Terminal, 1, 0, A::Contextual) && P(A::Contextual, 0.1f, 0.9f, A::Terminal), "arbitre : la mort coupe tout, rien ne coupe la mort"); verifier(!P(A::Contextual, 0.5f, 0.85f, A::UpperLayer) && P(A::Contextual, 0.9f, 0.85f, A::UpperLayer) && !P(A::Contextual, 0.5f, 0.85f, A::Contextual), "arbitre : pas de tir ni de second saut avant la fenêtre d'annulation");
  verifier(P(A::UpperLayer, 0.1f, 1, A::Contextual) && P(A::Locomotion, 0, 1, A::UpperLayer) && !P(A::UpperLayer, 0.1f, 1, A::Locomotion), "arbitre : enjamber coupe un rechargement, marcher non"); r.force_cut = true; verifier(P(A::Contextual, 0, 1, A::Locomotion), "arbitre : coupe forcée");
  PoseOs a, b; for (int i = 0; i < NB_OS; ++i) b.q[size_t(i)] = autour({1, 0, 0}, 1); b.bassin.y = 1; const PoseOs q = blend_masked(a, b, uint16_t(FullBody & ~(RightArm | RightHand)), 1); int n = 0; for (int i = 0; i < NB_OS; ++i) n += std::fabs(q.q[size_t(i)].x) > 0.1f; verifier(n == NB_OS - 4 && q.bassin.y == 1 && q.q[MAIN_D].x == 0 && q.q[MAIN_G].x != 0, "masques : tout le corps sauf le bras et la main droits");
  HandContext h; h.reloading = h.radio = true; verifier(resolve_hands(h).left == HandPose::Relaxed && resolve_hands({}).left == HandPose::RifleForegrip && resolve_hands({false}).right == HandPose::Relaxed, "mains : recharger passe avant la radio"); h.reloading = false; verifier(resolve_hands(h).left == HandPose::RadioHandset && resolve_hands(h).right == HandPose::RifleTrigger, "mains : combiné à gauche, arme à droite");
}
// ---- table de fondus
static void table() {
  BlendContext c; const auto R = [&](Stance a, Stance b, float angle = 0, float stress = 0) { c.turn_deg = angle; c.stress = stress; return resolve_blend_rule(a, b, c); };
  verifier(R(Stance::Moving, Stance::Moving, 45).duration_s == 0.12f && R(Stance::Moving, Stance::Moving, 45).foot_sync && R(Stance::Moving, Stance::Moving, 10).duration_s == 0.16f, "table : virage à partir de 22,5°");
  verifier(R(Stance::Moving, Stance::Aiming).duration_s == 0.10f && R(Stance::Moving, Stance::Aiming).upper_only, "table : visée en marchant, haut du corps seul"); verifier(R(Stance::Moving, Stance::Cover).duration_s == 0.18f && R(Stance::Moving, Stance::Cover, 0, 0.8f).duration_s == 0.14f && R(Stance::Moving, Stance::Cover).warp_to_contact, "table : couverture, plus vite sous le feu");
  verifier(R(Stance::Moving, Stance::Vault).lower == ClipSource::WD2 && R(Stance::Vault, Stance::Moving).foot_sync, "table : franchissement"); c.cancellable = false; verifier(!R(Stance::Vault, Stance::Dead).allow_cancel && R(Stance::Vault, Stance::Dead).duration_s == 0.08f, "table : la mort coupe tout");
  BlendRule q; q.duration_s = 0.2f; const auto D = [&](float v, float s, bool a) { return compute_circumstantial_duration(q, v, s, a); }; verifier(std::fabs(D(0, 0, false) - 0.2f) < 1e-6f && std::fabs(D(0, 0, true) - 0.17f) < 1e-6f && std::fabs(D(5, 0.6f, true) - 0.2f * 0.85f * 0.75f * 0.8f) < 1e-6f, "durée : alerte, stress, vitesse"); q.duration_s = 0.09f; verifier(D(5, 1, true) == 0.08f, "durée : plancher de 0,08 s");
  Fade f; f.to(1, 0.1f, BlendCurve::EaseIn); float saut = 0, av = 0; for (int i = 0; i < 60; ++i) { if (i == 3) f.to(0, 0.1f, BlendCurve::Linear); if (i == 5) f.to(1, 0.1f, BlendCurve::EaseOut); f.tick(1 / 60.f); saut = std::max(saut, std::fabs(f.value - av)); av = f.value; } verifier(f.value == 1 && saut < 0.35f, "fondu coupé deux fois : sans saut, arrive au but");
}
// ---- jambes par sens de marche : boucles construites ici (pied posé qui recule exactement à la vitesse du corps), pour vérifier la composition sans aucune donnée de jeu
static Mouvement boucle(const Modele& m, const char* nom, float v, Point sens, float decale) {
  Mouvement k; k.nom = nom; k.images = 25; k.vitesse = v; const Monde& R = m.repos; const float H = R.p[BASSIN_].y - 0.09f, D = v * float(k.images - 1) / k.fps;   // une foulée ; appui : la moitié
  for (int i = 0; i < k.images; ++i) { PoseOs p; p.bassin = {0, H, 0}; for (int g = 0; g < 2; ++g) { const float f = std::fmod(float(i) / float(k.images - 1) + decale + 0.5f * float(g), 1.f), x = f < 0.5f ? 0.25f - f : -0.25f + (f - 0.5f), h = f < 0.5f ? 0 : 0.12f * std::sin((f - 0.5f) * 6.2831853f); const Quat ouvre = autour({1, 0, 0}, -0.35f), ferme = autour({1, 0, 0}, 0.7f); p.q[g ? CUISSE_D : CUISSE_G] = ouvre; p.q[g ? TIBIA_D : TIBIA_G] = ferme; p.q[g ? PIED_D : PIED_G] = inverse(ouvre * ferme);
      ikDeuxOs(m.a, p, g ? CUISSE_D : CUISSE_G, g ? TIBIA_D : TIBIA_G, g ? PIED_D : PIED_G, {R.p[g ? PIED_D : PIED_G].x + sens.x * x * D, R.p[PIED_G].y + h, sens.z * x * D}); }
    for (const Quat& q : p.q) for (float a : {q.x, q.y, q.z, q.w}) k.d.push_back(int16_t(std::lround(a * 32767))); for (float a : {p.bassin.x, p.bassin.y, p.bassin.z}) k.d.push_back(int16_t(std::lround(a * 1000))); k.d.insert(k.d.end(), 3, int16_t(0)); }
  if (v > 0.3f) mesurerCycles(m.a, k, sens); return k;
}
static void marcher(const Modele& m, const Mouvements& M, const std::string& n, float tolere) {
  for (int a = 0; a < 16; ++a) for (float v : {1.4f, 2.6f}) { const float x = std::sin(float(a) * 0.39269908f), z = std::cos(float(a) * 0.39269908f); const Bilan b = jouer(m, &M, 4, [&](float t, EntreeSoldat& e) { e.x = x * v * t; e.z = z * v * t; e.vise = true; });
    if (tolere > 0.2f && v < 2) std::printf("  %-10s vers %3d° : pied posé %.2f m/s\n", n.c_str(), int(a * 22.5), double(b.glisse)); verifier(b.fini && b.glisse < tolere * v, n + " : sans patiner, sens " + std::to_string(a) + " à " + std::to_string(v) + " m/s (" + std::to_string(b.glisse) + ")"); }
}
static void sens(const Modele& m) {
  Mouvements M; M.a = m.a; M.tenue.mainGauche = {0.05f, 0, 0.3f}; std::string e; for (const char* k : {"wd2_repos_combat", "wd2_repos_calme", "wd2_visee_tangage", "wd2_visee_accroupi_tangage", "wd2_recharge_fusil", "wd2_grenade_debout", "wd2_touche_torse", "wd2_mort_avant_1", "wd2_mort_abri", "wd2_civil_repos", "wd2_civil_accroupi"}) M.clips.push_back(boucle(m, k, 0, {}, 0));
  for (auto [k, v] : {std::pair{"wd2_marche_fusil", 1.98f}, {"wd2_trot_tactique", 3.95f}, {"wd2_course_combat", 5.38f}, {"wd2_civil_marche", 1.55f}, {"wd2_civil_fuite", 6.21f}}) M.clips.push_back(boucle(m, k, v, {0, 0, 1}, 0.3f));
  const auto P = [&](const char* k, float v, Point s, float d) { M.clips.push_back(boucle(m, k, v, s, d)); }; P("pes_avant_1", 1.1f, {0, 0, 1}, 0.1f); P("pes_avant_2", 2.9f, {0, 0, 1}, 0.6f); P("pes_arriere_1", 1.4f, {0, 0, -1}, 0.4f); P("pes_arriere_2", 2.9f, {0, 0, -1}, 0.2f); P("pes_cote_g_1", 1.35f, {1, 0, 0}, 0.8f); P("pes_cote_g_2", 2.9f, {1, 0, 0}, 0); P("pes_cote_d_1", 1.35f, {-1, 0, 0}, 0.3f);
  Mouvements L; const bool lu = lireMouvements(L, ecrireMouvements(M), e); verifier(lu && !L.jambesPes() == false && L.nPes[0] == 2 && L.nPes[3] == 1, "jambes par sens : clips reconnus par leur nom " + e); Modele c = m; c.cheville = c.chevilleRef = m.repos.p[PIED_G].y; marcher(c, L, "composition", 0.12f);
  Mouvements N = M; N.clips.erase(std::remove_if(N.clips.begin(), N.clips.end(), [](const Mouvement& c) { return c.nom.rfind("pes_cote", 0) == 0; }), N.clips.end()); verifier(lireMouvements(L, ecrireMouvements(N), e) && !L.jambesPes(), "sens manquant : retour aux jambes WD2");
}
// ---- table contre fondu fixe de 0,16 s : même parcours, écart à l'image, temps de calcul
static void comparer(const Modele& m, const Mouvements& M) {
  const auto parcours = [](float t, EntreeSoldat& e) { e.stress = t > 4 ? 0.8f : 0; e.alerte = t > 2 ? Alertness::Combat : Alertness::Calm; const float u = std::fmod(t, 8.f); e.lacet = 0;   // marche, vise en marchant, change de sens, court, s'adosse, tire
    e.z = u < 3 ? 2 * u : u < 4 ? 6 : u < 5.5f ? 6 + 5 * (u - 4) : 13.5f; e.x = u < 3 ? 0 : u < 4 ? 2 * (u - 3) : 2; e.vise = (u > 1.5f && u < 4) || u > 7; e.adosse = u > 5.8f && u < 7; e.mur = 3.1f; };
  Reglages A, B; B.circonstances = false; Soldat a(5), b(5); float oa[NB_MATRICES * 12], ob[NB_MATRICES * 12]; const float dt = 1 / 60.f; double som = 0; float pire = 0, sa = 0, sb = 0; int n = 0; Point pa, pb; double ta = 0, tb = 0;
  for (int i = 0; i < 480 * 10; ++i) { EntreeSoldat e; parcours(std::fmod(float(i) * dt, 8.f), e); if (i % 480 == 0) { a = Soldat(5); b = Soldat(5); } const auto t0 = std::chrono::steady_clock::now(); a.pas(dt, e, m, &M, 1, oa, A); const auto t1 = std::chrono::steady_clock::now(); b.pas(dt, e, m, &M, 1, ob, B); const auto t2 = std::chrono::steady_clock::now(); ta += std::chrono::duration<double, std::micro>(t1 - t0).count(); tb += std::chrono::duration<double, std::micro>(t2 - t1).count();
    float d = 0; for (int o = 0; o < NB_OS; ++o) d = std::max(d, norme(a.monde().p[size_t(o)] - b.monde().p[size_t(o)])); som += double(d); ++n; pire = std::max(pire, d); if (i % 480 > 1) { sa = std::max(sa, norme(a.monde().p[MAIN_D] - pa)); sb = std::max(sb, norme(b.monde().p[MAIN_D] - pb)); } pa = a.monde().p[MAIN_D]; pb = b.monde().p[MAIN_D]; }
  std::printf("  table / fixe 0,16 s : écart moyen %.1f cm, au plus %.1f cm ; main : %.1f / %.1f cm par image au plus ; %.1f / %.1f µs par personnage\n", som / n * 100, double(pire) * 100, double(sa) * 100, double(sb) * 100, ta / n, tb / n); verifier(pire > 0.02f && sa < 0.15f, "table et fondu fixe : écart visible, sans à-coup");
}
static std::vector<uint8_t> lire(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}); }
int main(int argc, char** argv) {
  const Modele m = mannequin(); verifier(m.lod[0].i.size() > m.lod[1].i.size() && m.lod[1].i.size() > m.lod[2].i.size() && !m.lod[2].i.empty(), "mannequin : trois niveaux"); suite(m, nullptr, "mannequin"); franchissement(m, nullptr, "mannequin"); arbitre(); table(); sens(m);
  for (const char* a : {"mosin_9130", "ppsh41", "dp28", "kar98k", "mp40", "mg42", "panzerfaust", "m1_garand", "thompson", "bar_m1918", "m1_carbine", "bazooka_m9", "tt33", "m1911a1", "beretta_m9", "inconnue"}) { const Maillage x = maillageArme(a); bool ok = !x.i.empty(); for (const auto& s : x.s) ok &= s.os[0] == OS_ARME && std::fabs(s.p[0]) < 0.3f && std::fabs(s.p[2]) < 1.2f; verifier(ok, std::string("arme : ") + a); }
  std::string e; const std::vector<uint8_t> o = ecrireModele(m); Modele r; verifier(lireModele(r, o, e) && ecrireModele(r) == o, "modèle : aller-retour"); bool sain = true; for (size_t n = 0; n < o.size(); n += 97) { Modele x; sain &= !lireModele(x, std::vector<uint8_t>(o.begin(), o.begin() + long(n)), e); std::vector<uint8_t> f = o; f[n] ^= 0x5a; lireModele(x, f, e); } verifier(sain, "modèle coupé : refusé sans plantage");
  Mouvements v; v.a = m.a; Mouvement c; c.nom = "essai"; c.images = 2; c.d.assign(2 * MOTS_MOUVEMENT, 0); v.clips.push_back(c); verifier(!lireMouvements(v, ecrireMouvements(v), e) && e.find("absent") != std::string::npos, "mouvements incomplets : refusés avec le nom du clip"); verifier(!lireMouvements(v, {}, e), "mouvements vides : refusés");
  if (argc > 1) { const std::string D = argv[1]; Mouvements M; verifier(lireMouvements(M, lire(D + "/mouvements.wrmv"), e), "mouvements : " + e); for (const auto& f : std::filesystem::directory_iterator(D)) if (f.path().extension() == ".wrpm") { Modele p; const bool ok = lireModele(p, lire(f.path().string()), e); verifier(ok, f.path().string() + " : " + e); if (ok) { suite(p, &M, p.nom); if (M.saut[0] >= 0) franchissement(p, &M, p.nom); } static bool fait = false; if (ok && !fait && M.jambesPes() && p.nom.rfind("civil", 0) != 0) { fait = true; marcher(p, M, p.nom, 0.45f); comparer(p, M); } } }
  std::printf("%d contrôles, %d ratés\n", faits, rates); return rates != 0;
}
