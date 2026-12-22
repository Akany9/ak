// body_masks : parties du corps, mains séparées, et pose de chaque main selon la situation. Cadre 1987 : combiné radio, carte, cigarette ; pas de téléphone portable.
#pragma once
#include <cstdint>
#include <wr/wr_pose.hpp>

namespace wr::anim {
enum BodyMaskFlags : uint16_t {
  None = 0, Pelvis = 1 << 0, Legs = 1 << 1, Spine = 1 << 2, LeftArm = 1 << 3, RightArm = 1 << 4, LeftHand = 1 << 5, RightHand = 1 << 6, Head = 1 << 7, Face = 1 << 8,
  Arms = LeftArm | RightArm, Hands = LeftHand | RightHand, LowerBody = Pelvis | Legs, UpperBody = Spine | Arms | Hands | Head, FullBody = LowerBody | UpperBody, All = FullBody | Face
};
enum class AnimLayer : uint8_t { BaseLower, UpperPose, Contextual, Additive, LookAt, Facial };   // ordre d'évaluation
enum class HandPose : uint8_t { Relaxed, Fist, PistolGrip, RifleTrigger, RifleForegrip, RadioHandset, MapOrFolder, CigaretteHold, Pointing, OpenBrace };
inline constexpr float HAND_BLEND_S = 0.08f;

[[nodiscard]] constexpr uint16_t body_part(int os) noexcept {                  // os du squelette commun (20) → partie
  switch (os) { case BASSIN_: case HANCHE: return Pelvis; case CUISSE_G: case TIBIA_G: case PIED_G: case CUISSE_D: case TIBIA_D: case PIED_D: return Legs; case VENTRE: case POITRINE: return Spine;
    case COU: case CRANE: return Head; case EPAULE_G: case BRAS_G_: case AVANT_BRAS_G: return LeftArm; case EPAULE_D: case BRAS_D_: case AVANT_BRAS_D: return RightArm; case MAIN_G: return LeftHand; case MAIN_D: return RightHand; default: return None; }
}
[[nodiscard]] constexpr float bone_weight(uint16_t masque, int os) noexcept { return body_part(os) & masque ? 1.f : 0.f; }
[[nodiscard]] inline PoseOs blend_masked(const PoseOs& a, const PoseOs& b, uint16_t masque, float w) {   // b remplace a sur les parties du masque
  const PoseOs m = melanger(a, b, w); PoseOs r = a; for (int i = 0; i < NB_OS; ++i) if (bone_weight(masque, i) > 0) r.q[size_t(i)] = m.q[size_t(i)]; if (masque & Pelvis) r.bassin = m.bassin; return r;
}

struct HandContext { bool armed = true, reloading = false, throwing = false, radio = false, vaulting = false, running = false; };
struct HandPair { HandPose left = HandPose::Relaxed, right = HandPose::Relaxed; };
[[nodiscard]] constexpr HandPair resolve_hands(const HandContext& c) noexcept {
  if (!c.armed) return c.running ? HandPair{HandPose::Fist, HandPose::Fist} : HandPair{};
  HandPair h{HandPose::RifleForegrip, HandPose::RifleTrigger};                 // la main droite ne lâche l'arme que pour lancer
  if (c.vaulting) h.left = HandPose::OpenBrace; else if (c.throwing) h = {HandPose::RifleForegrip, HandPose::Relaxed}; else if (c.reloading) h.left = HandPose::Relaxed; else if (c.radio) h.left = HandPose::RadioHandset;
  return h;
}
}  // namespace wr::anim
