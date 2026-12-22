#include <wr/wr_ai.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace wr::ai {
namespace {
float u(float x) { return x > 0 ? (x < 1 ? x : 1.f) : 0.f; }                         // borne 0..1 ; NaN → 0
float proche(float d, float max) { return max > 0 ? u(1 - d / max) : 0.f; }          // 1 au contact, 0 à max et au-delà
float mele(float bas, float t) { return bas + (1 - bas) * u(t); }                     // bas quand t = 0, 1 quand t = 1
}  // namespace

Scores evaluer(const Situation& s, const Poids& p) {
  const float mire = u(s.ligneDeMire), expo = u(s.exposition), supp = u(s.suppression), sante = u(s.sante), mun = u(s.munitions);
  const float danger = 1 - (1 - expo) * (1 - supp) * (1 - p.fragilite * (1 - sante));   // un seul facteur élevé suffit
  const float loin = u((s.distance - p.distanceContact) / std::max(1.f, p.porteeUtile - p.distanceContact));
  const float portee = s.distance <= p.porteeUtile ? 1.f : u(2 - s.distance / std::max(1.f, p.porteeUtile));   // 0 à deux fois la portée
  Scores r{};
  // Couvrir   = danger × qualité de l'abri × proximité de l'abri
  r[size_t(Action::Couvrir)] = danger * u(s.qualiteAbri) * proche(s.distanceAbri, p.abriMax);
  // Flanquer  = chemin × angle à gagner × calme × santé × soutien
  r[size_t(Action::Flanquer)] = u(s.cheminFlanc) * (1 - u(s.angleFlanc)) * (1 - supp) * mele(0.5f, sante) * (s.allieFixe ? 1.f : p.flancSeul);
  // Supprimer = ligne de mire × munitions × portée × sang-froid × besoin
  r[size_t(Action::Supprimer)] = mire * mun * portee * (1 - 0.5f * danger) * (s.allieBouge ? 1.f : p.tirSansBesoin);
  // Avancer   = distance à gagner (ou cible perdue de vue) × sécurité × allié proche
  r[size_t(Action::Avancer)] = std::max(loin, 1 - mire) * (1 - danger) * mele(p.avanceSeul, proche(s.distanceAllie, p.allieMax));
  return r;
}

void deciderEscouade(std::span<Agent> E, float dt, const Poids& p) {
  const int maxFlanc = std::max(1, int(float(E.size()) * p.flanqueursMax));
  const auto mobile = [](Action a) { return a == Action::Flanquer || a == Action::Avancer; };
  for (size_t i = 0; i < E.size(); ++i) {
    Agent& a = E[i]; a.depuis += dt; int flanqueurs = 0; a.s.allieFixe = a.s.allieBouge = false;
    for (size_t k = 0; k < E.size(); ++k) if (k != i) { a.s.allieFixe |= E[k].action == Action::Supprimer; a.s.allieBouge |= mobile(E[k].action); flanqueurs += E[k].action == Action::Flanquer; }
    a.scores = evaluer(a.s, p); if (flanqueurs >= maxFlanc) a.scores[size_t(Action::Flanquer)] = 0;
    const bool urgence = a.s.suppression >= p.urgence && a.scores[size_t(Action::Couvrir)] > 0;
    if (a.action != Action::Aucune && a.depuis < p.engagement && !urgence) continue;
    Action best = Action::Aucune; float bs = 0;   // tous les scores nuls : aucune action, le jeu garde son comportement par défaut
    for (size_t k = 0; k < 4; ++k) { const float v = a.scores[k] > 0 ? a.scores[k] + (Action(k) == a.action ? p.inertie : 0.f) : 0.f; if (v > bs) { bs = v; best = Action(k); } }
    if (urgence) best = Action::Couvrir;
    if (best != a.action) { a.action = best; a.depuis = 0; }
  }
}

bool chargerPoids(Poids& p, const std::string& txt, std::string& err) {
  const auto J = nlohmann::json::parse(txt, nullptr, false); if (!J.is_object() || !J.contains("ia") || !J["ia"].is_object()) { err = "section « ia » absente"; return false; }
  Poids r = p; const std::pair<const char*, float*> champs[] = {{"portee_utile", &r.porteeUtile}, {"distance_contact", &r.distanceContact}, {"abri_max", &r.abriMax}, {"allie_max", &r.allieMax}, {"fragilite", &r.fragilite}, {"flanc_seul", &r.flancSeul},
    {"tir_sans_besoin", &r.tirSansBesoin}, {"avance_seul", &r.avanceSeul}, {"inertie", &r.inertie}, {"engagement", &r.engagement}, {"urgence", &r.urgence}, {"flanqueurs_max", &r.flanqueursMax}};
  for (const auto& [k, v] : J["ia"].items()) { if (k[0] == '_') continue; float* d = nullptr; for (const auto& c : champs) if (k == c.first) d = c.second;
    if (!d) { err = "champ inconnu : " + k; return false; }
    if (!v.is_number() || !(v.get<float>() >= 0) || !std::isfinite(v.get<float>())) { err = k + " : nombre positif attendu"; return false; }
    *d = v.get<float>(); }
  for (float* f : {&r.fragilite, &r.flancSeul, &r.tirSansBesoin, &r.avanceSeul, &r.flanqueursMax}) if (*f > 1) { err = "une part dépasse 1"; return false; }
  p = r; return true;
}
}  // namespace wr::ai
