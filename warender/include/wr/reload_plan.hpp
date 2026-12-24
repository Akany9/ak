// reload_plan : recharger une arme sans chargeur amovible, geste par geste. Lame-chargeur, clip du Garand, cartouches à l'unité, magasin tubulaire, canons basculants, barillet.
// Ordre des gestes : manuels de l'US Army. Lame : FM 23-10 (M1903), § 13 ; Garand : FM 23-5 (1943), § 28. Les autres sont DÉDUITS de la mécanique de l'arme. Durées relatives DÉCLARÉES : le cœur donne la durée du tout.
// Repère : celui de l'arme (canon +z, haut +y, +x : gauche du tireur). Fonctions pures, sans allocation.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <wr/body_masks.hpp>
#include <wr/lift_blend.hpp>

namespace wr::anim {
enum class Magasin : uint8_t { Amovible, Lame, EnBloc, Unite, Tube, Bascule, Barillet };
[[nodiscard]] constexpr Magasin magasin_de(std::string_view id) noexcept {
  const auto est = [&](std::string_view s) { return id.find(s) != std::string_view::npos; };
  if (est("mosin") || est("kar98k") || est("gewehr") || est("lee_enfield") || est("smle") || est("sks")) return Magasin::Lame;
  if (est("garand")) return Magasin::EnBloc; if (est("hunting_bolt")) return Magasin::Unite; if (est("remington_870")) return Magasin::Tube;
  if (est("double_barrel") || est("sawed_off") || est("m79")) return Magasin::Bascule; return est("webley") ? Magasin::Barillet : Magasin::Amovible;
}
[[nodiscard]] constexpr float ouverture(Magasin m) noexcept { return m == Magasin::Bascule ? 0.72f : m == Magasin::Barillet ? 1.15f : 0.f; }   // rad, DÉCLARÉ

struct Chargement {                                                           // ce que l'affichage sait de cette arme-ci
  Magasin type = Magasin::Amovible; int lame = 5, reste = 0, apres = 0; bool verrou = false, vide = false;   // cartouches par lame ; dans l'arme avant et après ; verrou : à répétition, culasse à ouvrir
  int nPlaces = 0; std::array<Point, 10> place{}; Point munition, lameC, lameDemi;                           // MESURÉ : centre des cartouches dans l'arme ; demi-côtés d'une cartouche ; boîte de la lame garnie. Les doigts se ferment dessus
  Point levier, puits, charniere; float course = 0, dessus = 0.06f, demi = 0.036f, fond = 0;                 // dessus : haut de la boîte de culasse ; demi : demi-longueur d'une cartouche ; fond : hauteur du bas de la lame rangée dans le magasin
};
// Du modèle au plan. lame : place de la lame rangée ; demiLame : sa demi-hauteur.
[[nodiscard]] inline Chargement chargement(Magasin type, Point levier, Point puits, float dessus, float course, bool verrou, Point lame, float demiLame, float demi) noexcept {
  Chargement c; c.type = type; c.levier = levier; c.puits = puits; c.dessus = dessus; c.course = course; c.verrou = verrou; c.fond = lame.y - demiLame; c.demi = demi; if (type == Magasin::Lame) c.puits.z = lame.z + demi; c.lame = demiLame > 0.05f ? 10 : 5;
  c.charniere = type == Magasin::Bascule ? puits + Point{0, -0.034f, 0} : type == Magasin::Barillet ? Point{0, puits.y - 0.022f, puits.z + 0.036f} : Point{}; return c;   // axe des canons, DÉDUIT de leurs maillages
}
// Où va la cartouche i dans l'arme, quand ce n'est pas la place du présentoir (place) : chambres des canons (nb : leur nombre), barillet.
[[nodiscard]] inline Point logement(Magasin type, Point puits, Point place, float demi, int i, int nb) noexcept { return type == Magasin::Bascule ? puits + Point{nb > 1 ? (i ? -0.0115f : 0.0115f) : 0.f, 0, demi} : type == Magasin::Barillet ? place + Point{0, puits.y, 0} : place; }
enum class Lieu : uint8_t { Poignee, Poche, Arme, Canon };                    // Canon : repère de l'arme, mais qui bascule avec les canons
enum class Objet : uint8_t { Rien, Lame, Cartouches, Etuis };
struct PasCharge { float s = 0; Lieu ou = Lieu::Poignee; Point p, paume{1, 0, 0}, doigts{0, 0, 1}; HandPose pose = HandPose::Relaxed; float culasse = 0, bascule = 0; Objet objet = Objet::Rien; bool tenu = false; uint8_t n = 0, siege = 0, rang = 0; Point ecart; float pousse = 0; };
// s : durée ; p, paume, doigts, culasse, bascule, ecart, pousse : à la fin du geste. objet, tenu, n : pendant le geste. siege : le geste où l'objet est posé, qui dit comment la main le tient. ecart : de l'objet à sa place dans l'arme ; pousse : cartouches chassées de leur lame. rang : première chambre ou première place.
struct EtatCharge { float va = 0, k = 1, culasse = 0, bascule = 0; const PasCharge *de = nullptr, *vers = nullptr, *siege = nullptr; Point ecart; float pousse = 0; };

struct PlanCharge {
  static constexpr int MAX = 80; std::array<PasCharge, MAX> pas{}; int n = 0; float total = 0; int main = 1; Point armeP; Point canon{0, 0, 1}, haut{0, 1, 0};   // main : celle qui travaille ; arme pendant ce temps, repère de la poitrine
  bool fait() const { return n > 1; }
  void construire(const Chargement& c) {
    *this = {}; const int manque = std::max(0, c.apres - c.reste); if (c.type == Magasin::Amovible || manque <= 0) return; PasCharge e; pas[n++] = e;
    const auto va = [&](float s, Lieu ou, Point p, Point paume, Point doigts, HandPose pose) { e.s = s; e.ou = ou; e.p = p; e.paume = paume; e.doigts = doigts; e.pose = pose; if (n < MAX) pas[size_t(n++)] = e; };
    const auto suite = [&](float s, Point d) { e.s = s; e.p = e.p + d; if (n < MAX) pas[size_t(n++)] = e; };
    const auto lache = [&] { e.objet = Objet::Rien; e.tenu = false; e.n = 0; e.pousse = 0; e.ecart = {}; }; const auto poche = [&](float s) { va(s, Lieu::Poche, {}, {main ? 0.35f : -0.35f, -0.35f, -0.85f}, {main ? 0.3f : -0.3f, -0.9f, 0.2f}, HandPose::Pinch); suite(0.10f, {0, -0.015f, 0}); };
    const auto porte = [&](Objet o, int k, int rang) { e.objet = o; e.tenu = true; e.n = uint8_t(k); e.rang = uint8_t(rang); e.siege = uint8_t(n); };
    if (c.type == Magasin::Lame || c.type == Magasin::EnBloc || c.type == Magasin::Unite) {   // arme tenue à l'équilibre par la gauche, crosse sous le bras ; la droite fait tout
      main = 1; armeP = {-0.085f, -0.075f, 0.245f}; canon = {0.30f, 0.22f, 0.93f}; haut = {-0.22f, 0.97f, -0.05f};
      const Point lv = c.levier + Point{-0.022f, 0.002f, -0.012f}, pl{0.72f, 0.45f, -0.3f}, dl{0.3f, 0.1f, 0.95f}; const float leve = c.verrou ? 0.03f : 0.f;
      if (c.verrou || !c.vide) { va(0.30f, Lieu::Arme, lv, pl, dl, HandPose::BoltGrasp); if (c.verrou) suite(0.11f, {0.012f, leve, 0}); e.culasse = 1; suite(0.17f, {0, 0, -c.course}); } else e.culasse = 1;   // semi-automatique vide : la culasse est déjà en arrière
      const float x = -0.046f, z = c.puits.z - 0.018f, dy = c.dessus - c.fond;   // dy : de la lame rangée à la lame dans son guide
      if (c.type == Magasin::EnBloc) { poche(0.42f); porte(Objet::Lame, 8, 0); e.ecart = {0, dy, 0}; va(0.45f, Lieu::Arme, {x, c.dessus + 0.045f, z}, {0.72f, -0.66f, 0.1f}, {0.3f, -0.25f, 0.92f}, HandPose::Pinch);
        e.tenu = false; va(0.12f, Lieu::Arme, {x + 0.012f, c.dessus + 0.072f, z - 0.025f}, {0.72f, -0.66f, 0.1f}, {0.35f, -0.2f, 0.9f}, HandPose::ThumbPress); e.ecart = {}; suite(0.26f, {0, -dy, 0});   // poing fermé, pouce tendu : il enfonce le clip jusqu'au verrou
        lache(); suite(0.09f, {-0.045f, 0.035f, 0}); e.culasse = 0; suite(0.06f, {-0.01f, 0, 0}); va(0.16f, Lieu::Arme, lv + Point{-0.012f, 0.004f, -0.035f}, {0.35f, 0.1f, 0.93f}, {0.55f, 0.6f, -0.3f}, HandPose::OpenBrace); suite(0.06f, {0, 0, 0.022f}); }   // le pouce s'efface à droite, la culasse part ; le talon de la main frappe le levier
      else { int fait = 0; const Point pp{0.90f, -0.42f, 0}, dp{0.12f, -0.42f, 0.9f}; const bool lames = c.type == Magasin::Lame;
        while (fait < manque && n < MAX - 14) { const int k = lames ? std::min(c.lame, manque - fait) : 1; poche(0.38f); const float h = lames ? dy : c.dessus - c.puits.y + 0.012f; porte(lames ? Objet::Lame : Objet::Cartouches, lames ? c.lame : 1, 0); e.ecart = {0, h, 0}; const float y = lames ? c.dessus + 0.048f : c.dessus + 0.012f;
          va(0.42f, Lieu::Arme, {x, y, z}, pp, dp, HandPose::Pinch); e.tenu = false; suite(0.07f, {0.004f, 0.012f, 0}); e.pose = HandPose::ThumbPress; const uint8_t siege = e.siege; const float bas = lames ? dy * float(k) / float(c.lame) : h;
          if (lames) e.pousse = bas; else e.ecart = {}; suite(lames ? 0.32f : 0.16f, {0.004f, -std::min(bas, 0.066f), 0}); fait += k;   // doigts sous l'arme, base du pouce sur la cartouche du dessus
          if (lames) { va(0.14f, Lieu::Arme, {x, y, z}, pp, dp, HandPose::Pinch); e.tenu = true; e.siege = siege; e.n = uint8_t(c.lame - k); e.rang = uint8_t(k); va(0.16f, Lieu::Arme, {x - 0.10f, y + 0.09f, z - 0.02f}, pp, dp, HandPose::Pinch); } lache(); }   // la lame vide s'enlève à la main
        if (c.verrou) { va(0.24f, Lieu::Arme, lv + Point{0.012f, leve, -c.course}, pl, dl, HandPose::BoltGrasp); e.culasse = 0; suite(0.16f, {0, 0, c.course}); suite(0.09f, {-0.012f, -leve, 0}); }
        else { va(0.22f, Lieu::Arme, lv + Point{0, 0, -c.course}, pl, dl, HandPose::BoltGrasp); suite(0.05f, {0, 0, -0.008f}); e.culasse = 0; suite(0.08f, {-0.035f, 0, 0}); } }
      va(0.30f, Lieu::Poignee, {}, pl, dl, HandPose::RifleTrigger); }
    else if (c.type == Magasin::Tube) {   // la droite garde la poignée ; la gauche glisse les cartouches une à une par-dessous
      main = 0; armeP = {-0.10f, -0.05f, 0.23f}; canon = {0.28f, 0.10f, 0.95f}; haut = {-0.35f, 0.93f, 0}; const Point pp{-0.25f, 0.95f, 0.1f}, dp{-0.35f, 0.05f, 0.93f}, o{0.026f, c.puits.y - 0.082f, c.puits.z - 0.075f};
      for (int i = 0; i < manque && n < MAX - 8; ++i) { poche(i ? 0.24f : 0.32f); porte(Objet::Cartouches, 1, 0); e.ecart = {0, -0.032f, -0.03f}; va(0.27f, Lieu::Arme, o, pp, dp, HandPose::Pinch); e.pose = HandPose::ThumbPress; e.ecart = {0, 0, 0.02f}; suite(0.10f, {-0.004f, 0.026f, 0.05f}); e.ecart = {0, 0, 0.085f}; suite(0.09f, {0, 0, 0.03f}); lache(); }
      va(0.28f, Lieu::Poignee, {}, pp, dp, HandPose::RifleForegrip); if (c.vide) { e.culasse = 1; suite(0.15f, {}); e.culasse = 0; suite(0.13f, {}); } }   // vide : un coup de pompe
    else { const bool canons = c.type == Magasin::Bascule; main = canons ? 1 : 0; const float g = canons ? 1.f : -1.f, th = ouverture(c.type), zc = c.puits.z - (canons ? 0.f : 0.021f);   // canons : la gauche les tient et les fait basculer ; revolver : la droite garde la crosse
      if (canons) { armeP = {-0.085f, -0.08f, 0.23f}; canon = {0.26f, 0.12f, 0.96f}; haut = {-0.12f, 0.99f, 0}; } else { armeP = {-0.03f, -0.05f, 0.34f}; canon = {0.30f, 0.20f, 0.93f}; haut = {0.10f, 0.95f, -0.2f}; }
      const Point pc{0.62f * g, -0.77f, 0.1f}, dc{0.25f * g, -0.15f, 0.95f}, prise{-0.034f * g, c.puits.y + 0.022f, zc - 0.085f};
      const int tirees = canons ? (c.apres > 0 ? std::max(1, c.apres - c.reste) : 0) : 6 - c.reste;
      if (canons) { va(0.26f, Lieu::Arme, c.levier + Point{-0.03f, 0.018f, -0.05f}, {0.45f, -0.88f, 0.1f}, dc, HandPose::ThumbPress); suite(0.10f, {-0.006f, 0, 0}); e.bascule = th; e.objet = Objet::Etuis; e.n = uint8_t(tirees); e.rang = uint8_t(c.reste); suite(0.28f, {-0.05f, 0.05f, -0.03f}); }   // le pouce pousse la clé
      else { va(0.30f, Lieu::Canon, {0.03f, c.puits.y + 0.012f, c.puits.z + 0.09f}, {-0.9f, -0.4f, 0}, {-0.2f, -0.3f, 0.93f}, HandPose::RadioHandset); e.bascule = th; suite(0.26f, {}); }
      if (canons) { e.ecart = {0, 0, -0.018f}; va(0.18f, Lieu::Canon, prise + Point{0, 0.004f, 0.042f}, pc, dc, HandPose::Pinch); e.tenu = true; e.siege = uint8_t(n - 1); suite(0.16f, {0, 0.01f, -0.10f}); suite(0.16f, {-0.10f, -0.05f, -0.04f}); lache(); }   // ouverte, l'extracteur sort les étuis de 18 mm, DÉCLARÉ
      else { e.objet = Objet::Etuis; e.n = uint8_t(std::max(0, tirees)); e.rang = uint8_t(c.reste); e.ecart = {0, 0, -0.026f}; suite(0.10f, {}); e.ecart = {0, 0.02f, -0.06f}; suite(0.09f, {}); e.ecart = {0, -0.10f, -0.42f}; suite(0.18f, {}); lache(); }   // l'étoile chasse les étuis
      for (int i = 0; i < manque && n < MAX - 8;) { const int k = canons ? manque : std::min(2, manque - i); poche(0.30f); porte(Objet::Cartouches, k, c.reste + i); e.ecart = {0, 0, -c.demi * 2.f}; const Point q = prise + Point{0, 0, canons ? 0.015f : 0.02f}; va(0.32f, Lieu::Canon, q, pc, dc, HandPose::Pinch); e.ecart = {}; suite(0.15f, {0, 0, c.demi * 1.6f}); i += k; lache(); suite(0.07f, {-0.02f * g, 0.03f, -0.04f}); }
      if (canons) { e.ou = Lieu::Arme; e.p = {-0.09f, c.puits.y + 0.07f, zc - 0.11f}; suite(0.10f, {}); e.bascule = 0; suite(0.24f, {0, -0.02f, 0}); va(0.24f, Lieu::Poignee, {}, pc, dc, HandPose::RifleTrigger); }
      else { va(0.22f, Lieu::Canon, {0.03f, c.puits.y + 0.012f, c.puits.z + 0.09f}, {-0.9f, -0.4f, 0}, {-0.2f, -0.3f, 0.93f}, HandPose::RadioHandset); e.bascule = 0; suite(0.22f, {}); va(0.25f, Lieu::Poignee, {}, pc, dc, HandPose::PistolGrip); } }
    for (int i = 0; i < n; ++i) total += pas[size_t(i)].s;
  }
  EtatCharge lire(float u) const {
    EtatCharge r; if (!fait()) return r; float t = std::clamp(u, 0.f, 1.f) * total; int i = 1; while (i < n - 1 && t > pas[size_t(i)].s) t -= pas[size_t(i++)].s; const PasCharge &a = pas[size_t(i - 1)], &b = pas[size_t(i)]; const float k = minimum_jerk(b.s > 0 ? t / b.s : 1.f);
    r.de = &a; r.vers = &b; r.siege = &pas[b.siege]; r.k = k; const float pa = a.ou == Lieu::Poignee ? 0.f : 1.f, pb = b.ou == Lieu::Poignee ? 0.f : 1.f; r.va = pa + (pb - pa) * k; r.culasse = a.culasse + (b.culasse - a.culasse) * k; r.bascule = a.bascule + (b.bascule - a.bascule) * k;
    const bool meme = a.objet == b.objet; const PasCharge& o = meme ? a : b; r.ecart = o.ecart + (b.ecart - o.ecart) * k; r.pousse = (meme ? a.pousse : 0) + (b.pousse - (meme ? a.pousse : 0)) * k; return r;
  }
};
}  // namespace wr::anim
