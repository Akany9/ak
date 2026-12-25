// contextual_blend : quel fondu, sur quelle partie du corps, avec quelle durée, selon la circonstance. Fonctions pures, sans allocation.
// Durées et courbes : note de conception de l'utilisateur. Une règle par situation ; la première qui convient l'emporte.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace wr::anim {
enum class Stance : uint8_t { Calm, Moving, Aiming, Cover, Vault, Dead, Any };
enum class BlendCurve : uint8_t { EaseIn, EaseOut, Smooth };         // aucune ligne droite : elle n'existe pas dans la table
enum class ClipSource : uint8_t { PES, MGS2, WD2 };
enum class Alertness : uint8_t { Calm, Suspicious, Combat };

struct BlendContext {
  float turn_deg = 0, speed_mps = 0, obstacle_m = 1e9f;      // spatial : écart de cap, vitesse, mur ou muret
  bool armed = true; Alertness alert = Alertness::Calm; float stress = 0;   // tactique
  int support_foot = -1; bool cancellable = true;            // physique : 0 gauche, 1 droit, −1 aucun ; le clip en cours peut-il être coupé
};
struct BlendRule {                                             // lower, upper, upper_only et allow_cancel décrivent le choix ; l’affichage ne les lit pas : il suit déjà ces sources, et tout fondu coupé repart de sa valeur
  Stance from = Stance::Any, to = Stance::Any; float duration_s = 0.24f; BlendCurve curve = BlendCurve::Smooth;
  ClipSource lower = ClipSource::PES, upper = ClipSource::WD2;
  bool upper_only = false, foot_sync = false, warp_to_contact = false, allow_cancel = true;
  float min_turn_deg = 0, min_stress = 0;                    // conditions : la règle ne vaut qu'au-delà
};
// Une courbe en S va 1,5 fois plus vite en son milieu qu'une droite de même durée : les règles qui étaient droites durent 1,5 fois plus, la pointe reste la même.
inline constexpr BlendRule BLEND_RULES[] = {
  {Stance::Any, Stance::Dead, 0.08f, BlendCurve::EaseIn, ClipSource::WD2, ClipSource::WD2, false, false, false, false},              // priorité absolue
  {Stance::Any, Stance::Vault, 0.20f, BlendCurve::EaseOut, ClipSource::WD2, ClipSource::WD2, false, false, true},
  {Stance::Vault, Stance::Any, 0.24f, BlendCurve::Smooth, ClipSource::PES, ClipSource::PES, false, true},
  {Stance::Any, Stance::Cover, 0.14f, BlendCurve::EaseIn, ClipSource::MGS2, ClipSource::MGS2, false, false, true, true, 0, 0.5f},    // sous le feu
  {Stance::Any, Stance::Cover, 0.18f, BlendCurve::EaseIn, ClipSource::MGS2, ClipSource::MGS2, false, false, true},
  {Stance::Any, Stance::Aiming, 0.20f, BlendCurve::Smooth, ClipSource::PES, ClipSource::WD2, true},                                  // la note demande MGS2 en haut : sa visée est une prise de pistolet (mains à 6 cm, MESURÉ), inutilisable au fusil
  {Stance::Moving, Stance::Moving, 0.12f, BlendCurve::EaseOut, ClipSource::PES, ClipSource::WD2, false, true, false, true, 22.5f},   // virage
  {},
};
[[nodiscard]] constexpr BlendRule resolve_blend_rule(Stance from, Stance to, const BlendContext& c) noexcept {
  for (const BlendRule& r : BLEND_RULES) if ((r.from == Stance::Any || r.from == from) && (r.to == Stance::Any || r.to == to) && c.turn_deg >= r.min_turn_deg && c.stress >= r.min_stress && (c.cancellable || to == Stance::Dead)) return r;
  return {};
}
[[nodiscard]] inline float compute_circumstantial_duration(const BlendRule& rule, float speed_mps, float stress_level, bool is_alerted) noexcept {
  float factor = 1.0f;
  if (is_alerted) factor *= 0.85f;
  if (stress_level > 0.5f) factor *= 0.75f;                  // plus nerveux sous le feu
  if (speed_mps > 4.5f) factor *= 0.80f;                     // en course, un fondu long traîne
  const float raw = rule.duration_s * factor;
  return (raw < 0.08f) ? 0.08f : raw;                        // plancher : jamais de saut
}
// Courbes en S : vitesse nulle aux deux bouts, pointe à 1,5 fois la moyenne (le degré 5 monte à 1,9 : en 0,1 s, la main va plus vite qu'une vraie main, MESURÉ). EaseIn part lentement et finit vite, EaseOut l'inverse ; aucune des trois ne part ni ne s'arrête sec.
[[nodiscard]] constexpr float ease(BlendCurve c, float t) noexcept {
  t = std::clamp(t, 0.f, 1.f); const float u = c == BlendCurve::EaseIn ? t * (0.6f + 0.4f * t) : c == BlendCurve::EaseOut ? t * (1.4f - 0.4f * t) : t; return u * u * (3 - 2 * u);
}
// Poids entre deux allures selon la vitesse : une S plus douce (pente 0,8 aux bouts, 1,1 au milieu), pour que passer d'un nœud à l'autre ne donne ni cassure ni coup de pied.
[[nodiscard]] constexpr float entre(float t) noexcept { t = std::clamp(t, 0.f, 1.f); return 0.8f * t + 0.2f * ease(BlendCurve::Smooth, t); }
// Un poids qui va vers son but en un temps donné, d'où qu'il parte : interrompu, il repart de sa valeur et de sa vitesse, sans saut ni à-coup.
struct Fade {
  float value = 0, target = 0, from = 0, t = 1, duration = 0.16f; BlendCurve curve = BlendCurve::Smooth; float speed = 0, elan = 0;
  void to(float goal, float seconds, BlendCurve c) noexcept { if (goal == target) return; from = value; target = goal; t = 0; duration = std::max(1e-3f, seconds); curve = c; elan = speed * duration; }
  void tick(float dt) noexcept { if (t >= 1) { value = target; speed = 0; return; } const float avant = value; t = std::min(1.f, t + dt / duration); const float r = 1 - t; value = std::clamp(from + (target - from) * ease(curve, t) + elan * t * r * r * r, 0.f, 1.f); if (dt > 1e-5f) speed = (value - avant) / dt; }
};
// Une valeur qui rejoint son but à secousse minimale (degré 5). Relancée en route, elle garde sa position, sa vitesse et son accélération : interrompre un geste ne fait ni saut ni à-coup.
struct Reach {
  float value = 0, speed = 0, accel = 0, goal = 0, wait = 0, T = 0, t = 0, x0 = 0, v0 = 0, a0 = 0;
  void to(float but, float seconds, float after) noexcept { goal = but; wait = std::fabs(speed) > 1e-3f ? 0.f : std::max(0.f, after); T = std::max(0.05f, seconds + (wait > 0 ? 0.f : after)); t = 0; x0 = value; v0 = speed; a0 = accel; }
  void tick(float dt) noexcept {
    if (wait > 0) { wait -= dt; if (wait > 0) return; dt = -wait; wait = 0; } if (T <= 0) return; t += dt; if (t >= T) { value = goal; speed = accel = T = 0; return; }
    const float s = t / T, d = goal - x0, v = v0 * T, a = a0 * T * T, c3 = 10 * d - 6 * v - 1.5f * a, c4 = -15 * d + 8 * v + 1.5f * a, c5 = 6 * d - 3 * v - 0.5f * a;
    value = x0 + s * (v + s * (0.5f * a + s * (c3 + s * (c4 + s * c5)))); speed = (v + s * (a + s * (3 * c3 + s * (4 * c4 + s * 5 * c5)))) / T; accel = (a + s * (6 * c3 + s * (12 * c4 + s * 20 * c5))) / (T * T); }
};
// Ouvrir ou refermer un battant : il regarde la poignée, le buste s'y tourne et s'y penche d'autant qu'elle est loin, la main arrive la dernière, juste quand le battant part ;
// elle le lâche la première, le buste se redresse ensuite. DÉCLARÉ.
enum class DoorChannel : uint8_t { Head, Chest, Hand, Count };
struct DoorRow { float delay, length, back; };                                 // en part du temps jusqu'au contact ; s pour revenir
inline constexpr DoorRow DOOR[] = {{0.00f, 0.60f, 0.45f}, {0.10f, 0.90f, 0.50f}, {0.18f, 0.82f, 0.38f}};
static_assert(sizeof DOOR / sizeof *DOOR == size_t(DoorChannel::Count));
// Monter en voiture l'arme à la main : elle descend le long de la cuisse, canon bas, pendant que l'autre main va à la portière ; elle passe le seuil avec les hanches et finit debout entre les
// genoux, ou posée côté passager par le conducteur. Ouvrir : la main libre part la première, le buste ne se penche que s'il le faut. DÉCLARÉ.
enum class BoardingChannel : uint8_t { Lower, Lean, Free, Regain, Count };
inline constexpr DoorRow BOARDING[] = {{0.00f, 0.80f, 0.40f}, {0.15f, 0.85f, 0.45f}, {0.10f, 0.90f, 0.32f}, {0.00f, 1.00f, 0.60f}};   // Regain : descendu, les bras et l'arme reviennent ensemble à la garde
static_assert(sizeof BOARDING / sizeof *BOARDING == size_t(BoardingChannel::Count));
// Refermer une portière de la semelle. Le poids passe d'abord sur la jambe d'appui, puis le genou monte ; le buste recule à mesure que la jambe pousse, les bras équilibrent, la tête ne quitte pas
// la tôle. En revenant, le pied se repose avant que le dos ne se redresse. Parts de l'élan (monter) et du retour (descendre). DÉCLARÉ.
enum class KickChannel : uint8_t { Weight, Legs, Spine, Arms, Head, Count };
struct KickRow { float up0, up1, down0, down1; };
inline constexpr KickRow KICK[] = {{0.00f, 0.45f, 0.35f, 1.00f}, {0.05f, 0.60f, 0.35f, 0.95f}, {0.10f, 0.80f, 0.30f, 1.00f}, {0.15f, 0.90f, 0.10f, 0.80f}, {0.00f, 0.50f, 0.00f, 0.60f}};
static_assert(sizeof KICK / sizeof *KICK == size_t(KickChannel::Count));
[[nodiscard]] inline float kick_weight(KickChannel c, float montee, float retour) noexcept { const KickRow& r = KICK[size_t(c)]; const auto f = [](float x) { x = x < 0 ? 0.f : x > 1 ? 1.f : x; return x * x * x * (x * (6 * x - 15) + 10); }; return f((montee - r.up0) / (r.up1 - r.up0)) * (1 - f((retour - r.down0) / (r.down1 - r.down0))); }
// Se mettre dos au mur et le quitter : quand chaque partie du corps part et arrive, en part de la durée du geste. Il regarde d'abord, la poitrine suit, puis le bassin, que les pieds
// accompagnent pas à pas ; la pose de MGS2 ne prend qu'une fois presque de face, et le dos touche en dernier. Dans l'autre sens, il se décolle avant de tourner. DÉCLARÉ.
enum class CoverChannel : uint8_t { Head, Chest, Hips, Pose, Contact, Count };
struct CoverRow { float start, end; };
inline constexpr CoverRow COVER_IN[] = {{0.00f, 0.60f}, {0.05f, 0.75f}, {0.10f, 0.86f}, {0.40f, 0.95f}, {0.55f, 1.00f}}, COVER_OUT[] = {{0.00f, 0.55f}, {0.06f, 0.75f}, {0.12f, 0.90f}, {0.00f, 0.55f}, {0.00f, 0.35f}};
static_assert(sizeof COVER_IN / sizeof *COVER_IN == size_t(CoverChannel::Count) && sizeof COVER_OUT / sizeof *COVER_OUT == size_t(CoverChannel::Count));
[[nodiscard]] inline float cover_seconds(float turn_deg, float rule_s, float stress) noexcept {   // un demi-tour sur place : 1,1 s au calme, 0,85 s sous le feu
  return std::max(rule_s * 1.6f, 0.28f + std::fabs(turn_deg) / (230 + 100 * std::clamp(stress * 1.25f, 0.f, 1.f))); }
// Dos au mur, à l'angle : dix clips de MGS2 se suivent. Chaque ligne dit quand chaque partie du corps entre dans le nouveau clip, en s. Pour se pencher, l'œil passe le premier et les jambes suivent ; pour
// se rentrer, la tête quitte d'abord l'angle ; pour sortir, les jambes partent, le tronc les suit et la tête cherche déjà la cible ; en rentrant, il garde l'œil dehors le plus longtemps.
// release : le temps de rendre la main à ce qui suit. Les bras n'y sont pas : ils tiennent l'arme. DÉCLARÉ.
enum class CornerMove : uint8_t { Lean, Hold, Back, SwingOut, SwingIn, Count };
enum class CornerPart : uint8_t { Legs, Spine, Head, Count };
struct CornerRow { CoverRow part[size_t(CornerPart::Count)]; BlendCurve curve; float release; };
inline constexpr CornerRow CORNER[] = {
  {{{0.05f, 0.33f}, {0.02f, 0.28f}, {0.00f, 0.22f}}, BlendCurve::Smooth, 0.22f},
  {{{0.00f, 0.25f}, {0.00f, 0.25f}, {0.00f, 0.30f}}, BlendCurve::Smooth, 0.22f},
  {{{0.04f, 0.32f}, {0.02f, 0.28f}, {0.00f, 0.22f}}, BlendCurve::Smooth, 0.25f},
  {{{0.00f, 0.26f}, {0.02f, 0.30f}, {0.00f, 0.24f}}, BlendCurve::Smooth, 0.36f},
  {{{0.00f, 0.26f}, {0.03f, 0.32f}, {0.08f, 0.42f}}, BlendCurve::Smooth, 0.36f}};
static_assert(sizeof CORNER / sizeof *CORNER == size_t(CornerMove::Count));
[[nodiscard]] inline float corner_pace(Alertness a, float stress) noexcept { return (a == Alertness::Combat ? 0.85f : 1.f) * (1 - 0.25f * std::clamp(stress, 0.f, 1.f)); }   // en alerte et sous le feu, il enchaîne plus vite
[[nodiscard]] inline float corner_weight(CornerMove m, CornerPart p, float age, float pace) noexcept { const CornerRow& r = CORNER[size_t(m)]; const CoverRow& q = r.part[size_t(p)]; return ease(r.curve, (age / std::max(0.2f, pace) - q.start) / (q.end - q.start)); }
// Glisser le long du mur : demi-vies, s, pour prendre le pas et le quitter. Les jambes d'abord ; la tête regarde où il va et revient la dernière. DÉCLARÉ.
struct SlideRow { float take, leave; };
inline constexpr SlideRow WALL_SLIDE[] = {{0.07f, 0.10f}, {0.12f, 0.14f}, {0.16f, 0.24f}};
static_assert(sizeof WALL_SLIDE / sizeof *WALL_SLIDE == size_t(CornerPart::Count));
// Se baisser derrière un muret et en sortir : les clips de Watch Dogs 2 mènent le corps, chaque membre y entre à son heure. Les jambes plient d'abord, le tronc suit, les bras ramènent
// l'arme contre lui, la tête garde l'œil sur la menace et se cache en dernier. En sortant, la tête passe la première et les jambes finissent. DÉCLARÉ.
enum class LowCover : uint8_t { Legs, Spine, Arms, Head, Count };
inline constexpr CoverRow LOW_IN[] = {{0.00f, 0.60f}, {0.06f, 0.75f}, {0.12f, 0.85f}, {0.30f, 1.00f}}, LOW_OUT[] = {{0.20f, 1.00f}, {0.10f, 0.85f}, {0.05f, 0.70f}, {0.00f, 0.55f}};
static_assert(sizeof LOW_IN / sizeof *LOW_IN == size_t(LowCover::Count) && sizeof LOW_OUT / sizeof *LOW_OUT == size_t(LowCover::Count));
[[nodiscard]] inline float low_cover_seconds(bool in, float speed_mps, float stress) noexcept { return (in ? 0.50f : 0.60f) * (1 - 0.3f * std::clamp(stress, 0.f, 1.f)) * (speed_mps > 2 ? 0.8f : 1.f); }   // le fondu ; le geste, lui, dure ce que dure le clip
[[nodiscard]] inline float low_cover_rate(float stress, bool urgent) noexcept { return 1 + 0.5f * std::clamp(stress, 0.f, 1.f) + (urgent ? 0.6f : 0.f); }                                                    // vitesse de lecture du clip
}  // namespace wr::anim
