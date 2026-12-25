// Monter et descendre un escalier. Le cœur fait avancer le corps sur la pente de la volée ; ici chaque pied se pose sur une vraie marche. Aucun des jeux ouverts n'a de clip de montée marche par marche (Watch Dogs 2 n'ajuste que la posture) :
// le pas est donc calculé. Tout dépend de la distance parcourue, pas du temps : à toute allure un pied posé ne glisse pas. Un pied quitte sa marche quand les hanches l'ont dépassé, passe au-dessus des nez, se pose plus haut ou plus bas ; le bassin
// porte le poids d'une jambe sur l'autre ; le buste se penche pour monter, se tient droit pour descendre, les yeux sur les marches. Angles et parts DÉCLARÉS ; hauteur et giron des marches : ceux du bâtiment.
#include <algorithm>
#include <cmath>
#include <wr/wr_soldats.hpp>

namespace wr::anim {
void tournerOs(const Armature& a, PoseOs& p, int os, Quat r);   // wr_soldats_vehicules.cpp
namespace {
constexpr float PI = 3.14159265f, TALON = -0.05f, AVANT = 0.15f, ORTEILS = 0.115f;   // m devant la cheville : talon, bout de semelle, pli des orteils
float doux(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * x * (x * (6 * x - 15) + 10); }
float angle(float a) { return std::remainder(a, 2 * PI); }
Quat lacetQ(float a) { return autour({0, 1, 0}, a); }
}  // namespace

float EntreeSoldat::Marches::haut(float u) const { return u < 0 ? 0.f : hauteur * std::min(float(n), std::floor(u / giron) + 1); }

void Soldat::gravir(float dt, const EntreeSoldat& e, const Modele& m, float echelle, PoseOs& p) {
  const auto& E = e.marches; const float vx = vitesse_.x, vz = vitesse_.z, L0 = E.giron * float(E.n), v = std::hypot(vx, vz);
  const bool la = E.n > 0 && !e.mort && !e.couche && e.saut <= 0 && !e.cac && e.vehPosture == 0 && !e.vehGeste && v < 4.f; const Point D = la ? E.sens : gravSens_, W{D.z, 0, -D.x}; const float av = vx * D.x + vz * D.z;
  const bool pres = la && E.u > (av > 0.1f || grav_ > 0 ? -0.75f : -0.1f) && E.u < L0 + (av < -0.1f || grav_ > 0 ? 0.75f : 0.1f); if (!pres && grav_ <= 0) { gravTient_ = false; return; }
  const Quat Y = lacetQ(lacet_ + decal_); const auto monde = [&](Point q) { return ou_ + murP_ + tourner(Y, q) * echelle; }; Monde w = deployer(m.a, p); const float cheville = m.repos.p[PIED_G].y;
  if (la) { gravSens_ = E.sens; gravE_ = E; } const auto& G = gravE_; const float longG = G.giron * float(G.n); const float base = la ? e.y - E.y : gravBase_; gravBase_ = base; const float u = la ? E.u + dot(ou_ - Point{e.x, 0, e.z}, D) : dot(ou_ - gravO_, D);   /* là où on le voit, un peu en retard sur le jeu */ gravO_ = ou_ - D * u;   // u : le long de la montée, depuis la première marche
  const auto U = [&](Point q) { return dot(q - gravO_, D); };
  if (!gravTient_) { gravTient_ = true; gravBas_ = gravV_ = 0; gravClip_ = p.bassin.y - bassinPente_; for (int k = 0; k < 2; ++k) { Foulee& f = foulee_[k]; const Point q = monde(w.p[k ? PIED_D : PIED_G]); f = {}; f.ou = {q.x, base + G.haut(U(q)), q.z}; f.cap = lacet_ + decal_; } gravSensV_ = av < 0 ? -1.f : 1.f; }
  grav_ = std::clamp(grav_ + (pres ? dt / 0.22f : -dt / 0.25f), 0.f, 1.f); if (grav_ <= 0) { gravTient_ = false; return; } const float g = doux(grav_);
  if (std::fabs(av) > 0.12f) gravSensV_ = av > 0 ? 1.f : -1.f; const float sens = gravSensV_, face = tourner(Y, {0, 0, 1}).x * D.x + tourner(Y, {0, 0, 1}).z * D.z, bouge = doux(std::fabs(av) / 0.5f), cap = lacet_ + decal_;
  const float pas = std::fabs(av) > 0.95f ? 2.f : 1.f, longueur = G.giron * pas;                // une marche à la fois au pas, deux en courant
  // où poser : le milieu de la semelle au milieu d'une marche ; sur un palier, un pas ordinaire, jamais à cheval sur une arête
  const auto semelle = [&](float x) { const float c = 0.05f * face; const float i = std::floor(x / G.giron); return i < 0 ? std::min(x, -0.16f - c) : i >= float(G.n) ? std::max(x, L0 + 0.12f - c) : (i + 0.5f) * G.giron - c; };
  const auto lateral = [&](int k) { return dot(ou_ - gravO_, W) + (tourner(Y, {1, 0, 0}).x * W.x + tourner(Y, {1, 0, 0}).z * W.z) * (k ? -0.095f : 0.095f); };
  const auto cible = [&](int k, float x) { const float q = semelle(x), c = lateral(k); Point r = gravO_ + D * q + W * c; r.y = base + G.haut(q + 0.05f * face); return r; };
  for (int k = 0; k < 2; ++k) { Foulee& f = foulee_[k]; const Foulee& o = foulee_[1 - k]; const float q = U(f.ou), oq = U(o.vol < 1 ? o.but : o.ou), lat = dot(f.ou - gravO_, W) - lateral(k), tord = angle(cap - f.cap), retard = (u - q) * sens;
    if (f.vol < 1) continue; if (o.vol < (pas > 1 ? 0.62f : 0.92f)) continue; const bool marche = std::fabs(av) > 0.12f && retard > 0.42f * longueur && retard >= (u - oq) * sens - 1e-3f, seul = std::fabs(av) <= 0.12f && (std::fabs(retard) > 0.30f || std::fabs(lat) > 0.16f || std::fabs(tord) > 0.6f) && std::fabs(retard) >= std::fabs(u - oq) - 0.02f;
    if (!marche && !seul && std::fabs(lat) < 0.22f && std::fabs(tord) < 0.8f) continue;
    f.vol = 0; f.de = f.ou; f.deCap = f.cap; f.u0 = u; float x = marche ? oq + sens * longueur : u; if (marche) { const float i = std::floor((oq + 0.05f * face) / G.giron), j = std::floor((semelle(x) + 0.05f * face) / G.giron); if (j >= 0 && i * sens >= j * sens && i < float(G.n)) x = (i + sens + 0.5f) * G.giron; if (std::fabs(x - u) > 1.05f) x = u + sens * 0.5f; }
    f.but = cible(k, x); f.u1 = U(f.but) - sens * 0.42f * longueur; if ((f.u1 - f.u0) * sens < 0.10f) f.u1 = f.u0 + sens * 0.10f; f.duree = marche ? 0.62f : 0.42f; }
  Point but[2]; float leve[2], charge[2]; for (int k = 0; k < 2; ++k) { Foulee& f = foulee_[k]; const float vol0 = f.vol; if (f.vol < 1) { const float x = (u - f.u0) / (f.u1 - f.u0); f.vol = std::min(1.f, std::max(f.vol + dt / f.duree, std::min(x, f.vol + dt / 0.20f))); }
    const float t = f.vol; if (t < 1) { const float monte = f.but.y - f.de.y; const float x = std::min(1.f, monte < 0 ? t / 0.86f : std::max(0.f, (t - 0.05f) / 0.95f)), a = x * x * (3 - 2 * x), h = monte > 0 ? doux(t * 1.55f) : doux((t - 0.22f) / 0.78f); const Point xz = f.de + (f.but - f.de) * a; f.ou = {xz.x, f.de.y + monte * h + (monte > 0 ? 0.05f + 0.02f * pas : 0.03f) * std::sin(PI * t), xz.z}; f.cap = f.deCap + angle(cap - f.deCap) * a;
      // il passe les nez de marche : la hauteur voulue monte avant l'arête et retombe après, jamais d'un coup
      const float loin = U(f.ou) + std::max(face * TALON, face * AVANT), but = U(f.but) + std::max(face * TALON, face * AVANT), dep = U(f.de) + std::max(face * TALON, face * AVANT), pente = monte > 0 ? 1.5f : 2.4f; float env = -1e9f;
      for (int q = 0; q < G.n; ++q) { const float bord = float(q) * G.giron; if (bord > std::max(but, dep)) break; env = std::max(env, base + G.hauteur * float(q + 1) + 0.025f - pente * std::max(0.f, bord - loin)); }
      if (env > f.ou.y) f.ou.y += (env - f.ou.y) * doux(t / 0.28f) * (1 - doux((t - 0.72f) / 0.28f)); }
    else if (vol0 < 1) { f.ou = f.but; f.pose = 0; } f.pose += dt;
    // la semelle se déroule : le talon part quand les hanches passent devant ; en descente on arrive par la pointe
    const float retard = (u - U(f.ou)) * sens / std::max(0.2f, longueur), fin = f.vol < 1 ? 0.f : doux((retard - 0.12f) / 0.6f) * 0.62f * bouge * (sens * face > 0 ? 1.f : 0.3f); const float vise = f.vol < 1 ? (sens * face > 0 && sens < 0 ? 0.34f * std::sin(PI * std::min(1.f, 0.25f + 0.75f * t)) + 0.24f * t * t : t < 0.35f ? 0.45f * (1 - t / 0.35f) : -0.16f * std::sin(PI * (t - 0.35f) / 0.65f)) : fin;
    f.pli += (vise - f.pli) * (1 - std::exp(-dt * 16)); leve[k] = f.pli; charge[k] = f.vol < 1 ? 0.f : 1.f; }
  // la cheville tourne autour du pli des orteils : le bout de semelle ne s'enfonce pas
  const auto place = [&](int k) { const Foulee& f = foulee_[k]; const float a = leve[k], c = std::cos(a), s = std::sin(a); const Point avant = tourner(lacetQ(f.cap), {0, 0, 1}); const float bras = a > 0 ? ORTEILS : TALON; Point q = f.ou + avant * (bras * (1 - c) + cheville * s); q.y += cheville * c + bras * s; return tourner(inverse(Y), q - ou_ - murP_) * (1 / echelle); };
  for (int k = 0; k < 2; ++k) but[k] = place(k);
  // bassin : à hauteur des marches (la pente du cœur passe sous leurs nez), retenu par la jambe la plus tendue ; il passe au-dessus du pied qui porte
  float haut = 0; { float s = 0, n = 0; for (int k = 0; k < 2; ++k) { const float c = 0.15f + 0.85f * charge[k]; s += (foulee_[k].ou.y - ou_.y) * c; n += c; } haut = std::clamp(s / n, -0.16f, 0.24f) * 0.45f + 0.55f * G.hauteur * 0.5f * doux((u + 0.35f) / 0.9f) * (1 - doux((u - longG + 0.55f) / 0.9f)) - 0.02f * bouge; }
  { const float cote = charge[0] - charge[1]; const Point t{0.035f * cote, 0, 0}; gravPort_ = gravPort_ + (t - gravPort_) * (1 - std::exp(-dt * 8)); p.bassin = p.bassin + gravPort_ * g; p.bassin.y -= bassinPente_ * g;   // la pente, elle, l'abaissait autrement
    gravClip_ += (p.bassin.y - gravClip_) * (1 - std::exp(-dt * 2.5f)); const auto coude = [&](float x) { constexpr float C = 0.35f; return std::fabs(x) < C ? (x + C) * (x + C) / (4 * C) - std::max(0.f, x) : 0.f; };   // il ne rebondit pas comme sur du plat ; en bas et en haut de la volée la montée commence et finit en courbe
    p.bassin.y += (gravClip_ - p.bassin.y + (std::clamp(u, 0.f, longG) + coude(u) - coude(u - longG)) * G.hauteur / G.giron + base - ou_.y) * g; } w = deployer(m.a, p);
  const float l = norme(m.a.t[TIBIA_G]) + norme(m.a.t[PIED_G]); for (int k = 0; k < 2; ++k) if (charge[k] > 0) { const Point h = w.p[size_t(k ? CUISSE_D : CUISSE_G)]; const float d = std::hypot(but[k].x - h.x, but[k].z - h.z), r = 0.985f * l; haut = std::min(haut, but[k].y + std::sqrt(std::max(0.f, r * r - d * d)) - h.y); }
  { const float K = 12, acc = std::clamp(K * K * (haut - gravBas_) - 1.8f * K * gravV_, -22.f, 22.f); gravV_ += acc * dt; gravBas_ += gravV_ * dt; } p.bassin.y += gravBas_ * g;
  // le bassin avance la hanche qui monte et la soulève ; les vertèbres le rattrapent, les épaules restent de face
  { float tour = 0, bal = 0; for (int k = 0; k < 2; ++k) { const Foulee& f = foulee_[k]; const float a = f.vol < 1 ? std::sin(PI * f.vol) : 0.f; bal += (k ? -1.f : 1.f) * a; tour += (k ? 1.f : -1.f) * std::clamp((U(f.ou) - u) * sens, -0.5f, 0.5f); } gravTour_ += (std::clamp(tour * 0.16f * bouge, -0.12f, 0.12f) - gravTour_) * (1 - std::exp(-dt * 10)); gravBal_ += (bal * 0.06f * bouge - gravBal_) * (1 - std::exp(-dt * 10));
    const float penche = (sens * face > 0 ? sens > 0 ? 0.13f + 0.05f * (pas - 1) : -0.03f : 0.f) * bouge * (u > -0.6f && u < L0 + 0.3f ? 1.f : 0.f), tete = (E.n && e.alerte != Alertness::Combat && !e.vise ? sens > 0 ? 0.02f : 0.22f : 0.f) * bouge; gravPenche_ += (penche - gravPenche_) * (1 - std::exp(-dt * 6)); gravTete_ += (tete - gravTete_) * (1 - std::exp(-dt * 5));
    const Quat r = lacetQ(gravTour_ * g) * autour({0, 0, 1}, gravBal_ * g) * autour({1, 0, 0}, gravPenche_ * 0.35f * g); const Monde z = deployer(m.a, p); const Quat ventre = z.q[VENTRE]; p.q[BASSIN_] = normer(r * p.q[BASSIN_]); { const Monde y = deployer(m.a, p); p.q[VENTRE] = normer(inverse(y.q[BASSIN_]) * autour({1, 0, 0}, gravPenche_ * 0.75f * g) * ventre); }
    const Monde y = deployer(m.a, p); const float tient = gravTete_ - gravPenche_ * 0.8f; p.q[COU] = normer(inverse(y.q[POITRINE]) * autour({1, 0, 0}, tient * 0.4f * g) * y.q[COU]); const Monde x = deployer(m.a, p); p.q[CRANE] = normer(inverse(x.q[COU]) * autour({1, 0, 0}, tient * 0.6f * g) * x.q[CRANE]); }
  // mains vides, chaque bras répond au pied d'en face, celui qui est vraiment sur la marche ; le clip, lui, compte des pas de plat. L'épaule mène, le coude se ferme devant, l'avant-bras traîne un peu.
  { const bool libre = !e.arme && e.caisse.x <= 0 && e.leve == 0 && !e.battant && !sang_[0].moving && !sang_[1].moving && geste_ < 0.01f; gravNu_ += std::clamp((libre ? 1.f : 0.f) - gravNu_, -dt * 4, dt * 4); const float k = doux(gravNu_) * g * bouge, ecart = std::clamp((U(foulee_[1].ou) - U(foulee_[0].ou)) * sens * (sens * face > 0 ? 1.f : -1.f) / std::max(0.2f, longueur), -1.2f, 1.2f), ampl = 0.24f + 0.12f * pas;   // rad par pas d'écart, DÉCLARÉ
    gravBras_[0] += (ecart * ampl - gravBras_[0]) * (1 - std::exp(-dt * 12)); gravBras_[1] += (gravBras_[0] - gravBras_[1]) * (1 - std::exp(-dt * 14));
    if (k > 1e-3f) for (int d = 0; d < 2; ++d) { const float c = d ? -1.f : 1.f, haut = 0.06f + c * gravBras_[0], coude = 0.22f + 0.14f * (pas - 1) + 0.55f * std::max(0.f, c * gravBras_[1]); const int b = d ? BRAS_D_ : BRAS_G_;
      for (int o = 0; o < 2; ++o) { const Monde z = deployer(m.a, p); const Point s = z.p[size_t(b + o + 1)] - z.p[size_t(b + o)]; const float est = std::atan2(s.z, -s.y), veut = o ? haut + coude : haut; tournerOs(m.a, p, b + o, autour({1, 0, 0}, -angle(veut - est) * k)); } } }
  // jambes : cinématique inverse, genou jamais bloqué
  w = deployer(m.a, p); for (int k = 0; k < 2; ++k) { const int a = k ? CUISSE_D : CUISSE_G; const Point avant = w.p[size_t(a + 2)]; const Point h = w.p[size_t(a)]; Point q = avant + (but[k] - avant) * g; const Point d = q - h; const float n = norme(d), r = 0.99f * l, vol = foulee_[k].vol, S0 = 0.93f * r, air = vol < 1 ? doux(vol / 0.15f) * (1 - doux((vol - 0.80f) / 0.20f)) : 0.f; float tendue = std::min(n, r); if (n > S0) tendue += (S0 + (r - S0) * (1 - std::exp((S0 - n) / (r - S0))) - tendue) * air; if (tendue < n) q = h + d * (tendue / n); const Quat q0 = w.q[size_t(a + 2)], plat = lacetQ(angle(foulee_[k].cap - cap)) * autour({1, 0, 0}, leve[k]) * m.repos.q[size_t(a + 2)];   // en l'air, la jambe s'allonge sans claquer : près d'être tendue, le genou s'ouvrirait d'un coup
    for (int o : {a, a + 1}) { const Monde z = deployer(m.a, p); const Quat plie = lacetQ(angle(foulee_[k].cap - cap) * 0.6f) * autour({1, 0, 0}, o == a ? -0.6f : 0.6f) * m.repos.q[size_t(o)]; p.q[size_t(o)] = normer(inverse(z.q[size_t(m.a.parent[size_t(o)])]) * slerp(w.q[size_t(o)], plie, g)); }   // le genou plie toujours devant, dans l'axe du pied
    ikDeuxOs(m.a, p, a, a + 1, a + 2, q); const Monde z = deployer(m.a, p); p.q[size_t(a + 2)] = normer(inverse(z.q[size_t(a + 1)]) * slerp(q0, plat, g)); }
}
}  // namespace wr::anim
