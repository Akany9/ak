// body_masks : parties du corps, mains séparées, et pose de chaque main selon la situation. Cadre 1987 : combiné radio, carte, cigarette ; pas de téléphone portable.
#pragma once
#include <array>
#include <cstdint>
#include <wr/wr_pose.hpp>

namespace wr::anim {
enum BodyMaskFlags : uint16_t {
  None = 0, Pelvis = 1 << 0, Legs = 1 << 1, Spine = 1 << 2, LeftArm = 1 << 3, RightArm = 1 << 4, LeftHand = 1 << 5, RightHand = 1 << 6, Head = 1 << 7, Face = 1 << 8,
  Arms = LeftArm | RightArm, Hands = LeftHand | RightHand, LowerBody = Pelvis | Legs, UpperBody = Spine | Arms | Hands | Head, FullBody = LowerBody | UpperBody, All = FullBody | Face
};
enum class AnimLayer : uint8_t { BaseLower, UpperPose, Contextual, Additive, LookAt, Facial };   // ordre d'évaluation
enum class HandPose : uint8_t { Relaxed, Fist, PistolGrip, RifleTrigger, RifleForegrip, RadioHandset, MapOrFolder, CigaretteHold, Pointing, OpenBrace, Pinch, ThumbPress, BoltGrasp, FlatPalm };
inline constexpr float HAND_BLEND_S = 0.08f;

[[nodiscard]] constexpr uint16_t body_part(int os) noexcept {                  // os du squelette commun (20) → partie
  switch (os) { case BASSIN_: case HANCHE: return Pelvis; case CUISSE_G: case TIBIA_G: case PIED_G: case CUISSE_D: case TIBIA_D: case PIED_D: return Legs; case VENTRE: case POITRINE: return Spine;
    case COU: case CRANE: return Head; case EPAULE_G: case BRAS_G_: case AVANT_BRAS_G: return LeftArm; case EPAULE_D: case BRAS_D_: case AVANT_BRAS_D: return RightArm; case MAIN_G: return LeftHand; case MAIN_D: return RightHand; default: return None; }
}
[[nodiscard]] constexpr float bone_weight(uint16_t masque, int os) noexcept { return body_part(os) & masque ? 1.f : 0.f; }
[[nodiscard]] inline PoseOs blend_masked(const PoseOs& a, const PoseOs& b, uint16_t masque, float w) {   // b remplace a sur les parties du masque
  const PoseOs m = melanger(a, b, w); PoseOs r = a; for (int i = 0; i < NB_OS; ++i) if (bone_weight(masque, i) > 0) r.q[size_t(i)] = m.q[size_t(i)]; if (masque & Pelvis) r.bassin = m.bassin; return r;
}

// Doigts : deux phalanges chacun, comme les corps du Studio. Angles DÉCLARÉS, en degrés, par rapport à la main au repos : pouce, index, majeur, annulaire, auriculaire (base puis bout), puis opposition du pouce.
using FingerAngles = std::array<float, 11>;
[[nodiscard]] constexpr FingerAngles finger_angles(HandPose p) noexcept {
  switch (p) {
    case HandPose::Fist: return {22, 62, 74, 92, 76, 94, 76, 94, 74, 92, 30}; case HandPose::PistolGrip: return {8, 20, 18, 28, 52, 62, 55, 64, 58, 66, 30}; case HandPose::RifleTrigger: return {10, 22, 17, 25, 38, 55, 42, 58, 46, 60, 28};
    case HandPose::RifleForegrip: return {25, 38, 45, 55, 48, 58, 50, 60, 52, 60, 25}; case HandPose::RadioHandset: return {10, 25, 35, 50, 38, 52, 42, 55, 45, 58, 35}; case HandPose::MapOrFolder: return {15, 20, 30, 12, 30, 12, 32, 14, 34, 16, 45};
    case HandPose::CigaretteHold: return {5, 15, 10, 12, 14, 14, 42, 50, 50, 55, 10}; case HandPose::Pointing: return {22, 55, 0, 0, 74, 88, 76, 90, 74, 90, 12}; case HandPose::Pinch: return {12, 26, 40, 34, 44, 36, 52, 48, 58, 54, 42}; case HandPose::ThumbPress: return {6, 4, 58, 68, 62, 74, 64, 76, 64, 76, 24}; case HandPose::BoltGrasp: return {14, 30, 46, 50, 50, 54, 56, 60, 60, 62, 36};
    case HandPose::FlatPalm: return {2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0};           // main à plat sous une charge
    case HandPose::OpenBrace: return {-8, 0, -6, 2, -6, 2, -6, 2, -6, 2, -5}; default: return {4, 8, 14, 18, 17, 21, 20, 24, 23, 26, 6}; }
}

struct HandContext { bool armed = true, reloading = false, throwing = false, radio = false, vaulting = false, running = false, sidearm = false, tending = false, grappling = false, magazine = false, carrying = false; };   // carrying : une caisse dans les bras ; sidearm : arme de poing ; tending : se soigne ou mange ; magazine : un chargeur dans la main gauche
struct HandPair { HandPose left = HandPose::Relaxed, right = HandPose::Relaxed; };
[[nodiscard]] constexpr HandPair resolve_hands(const HandContext& c) noexcept {
  if (c.grappling) return {HandPose::Fist, HandPose::Fist};                                                       // corps à corps : poings fermés, l'arme est dans le dos
  if (c.carrying) return {HandPose::FlatPalm, HandPose::FlatPalm};                                                  // mains à plat contre la charge, puis dessous
  if (c.tending) return {c.vaulting ? HandPose::OpenBrace : HandPose::MapOrFolder, c.armed ? HandPose::RifleTrigger : HandPose::Relaxed};
  if (!c.armed) return c.running ? HandPair{HandPose::Fist, HandPose::Fist} : HandPair{};
  HandPair h{HandPose::RifleForegrip, c.sidearm ? HandPose::PistolGrip : HandPose::RifleTrigger};                 // la main droite ne lâche l'arme que pour lancer
  if (c.vaulting) h.left = HandPose::OpenBrace; else if (c.throwing) h = {HandPose::RifleForegrip, HandPose::Relaxed}; else if (c.reloading) h.left = c.magazine ? HandPose::RadioHandset : HandPose::Relaxed; else if (c.radio) h.left = HandPose::RadioHandset;
  return h;
}
}  // namespace wr::anim
