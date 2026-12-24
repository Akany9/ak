// Le monde Jolt, unique : terrain, bâtiments, véhicules, débris et lancers de rayon. Interne au cœur ; le reste du jeu passe par IPhysicsWorld et Parc.
// Déterminisme : bibliothèque compilée avec CROSS_PLATFORM_DETERMINISTIC, pas fixe de 1/60 s, un seul fil, corps créés dans un ordre fixe, aucun tirage au sort dans les rappels.
#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <map>
#include <memory>
#include <vector>
#include "g1/physique.hpp"

namespace g1 {
// DECOR : arrête tout ; VOLUME : volume d'un pont, plus haut que sa chaussée, pour les rayons seulement ; TABLIER : la chaussée, pour ce qui roule. DEBRIS : pièce légère, elle n'arrête ni véhicule ni débris ; LOURD : tourelle, aile, queue, elle heurte les véhicules.
namespace Couche { constexpr JPH::ObjectLayer DECOR = 0, VOLUME = 1, TABLIER = 2, VEHICULE = 3, DEBRIS = 4, LOURD = 5, NB = 6; }
struct BPCouches final : JPH::BroadPhaseLayerInterface {
  JPH::uint GetNumBroadPhaseLayers() const override { return 2; } JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer c) const override { return JPH::BroadPhaseLayer(c >= Couche::VEHICULE ? 1 : 0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer c) const override { return c == JPH::BroadPhaseLayer(0) ? "fixe" : "mobile"; }
#endif
};
struct FiltreOO final : JPH::ObjectLayerPairFilter { bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { if (a > b) std::swap(a, b); return b == Couche::VEHICULE ? a != Couche::VOLUME : a == Couche::DECOR || a == Couche::TABLIER ? b >= Couche::DEBRIS : a == Couche::VEHICULE && b == Couche::LOURD; } };
struct FiltreOBP final : JPH::ObjectVsBroadPhaseLayerFilter { bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override { return b == JPH::BroadPhaseLayer(0) || a == Couche::VEHICULE || a == Couche::LOURD; } };

class JoltWorld final : public IPhysicsWorld {
 public:
  const char* nom() const override { return "jolt"; } void init() override; void step(float dt) override;
  void set_heightfield(const float* h, uint32_t w, uint32_t hg, float scale) override; void set_boites(const std::vector<Boite>& b) override; void maj_boite(int id, const Boite& b) override;
  bool raycast(float ox, float oy, float oz, float dx, float dy, float dz, float& d) override { int b; return raycast(ox, oy, oz, dx, dy, dz, 1e5f, d, b); }
  bool raycast(float ox, float oy, float oz, float dx, float dy, float dz, float maxDist, float& dist, int& boite) override;
  JPH::PhysicsSystem& systeme() { return sys_; } int boiteDe(JPH::BodyID b) const { const auto i = ids_.find(b.GetIndexAndSequenceNumber()); return i == ids_.end() ? -1 : i->second; }
 private:
  void ajouter(int id, const Boite& b); void retirer(int id);
  BPCouches bp_; FiltreOBP obp_; FiltreOO oo_; std::unique_ptr<JPH::TempAllocatorImpl> temp_; std::unique_ptr<JPH::JobSystemSingleThreaded> fil_; JPH::PhysicsSystem sys_;
  JPH::BodyID terrain_; std::map<int, std::vector<JPH::BodyID>> boites_; std::map<JPH::uint32, int> ids_;
};
}  // namespace g1
