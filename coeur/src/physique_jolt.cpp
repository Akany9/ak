// Adaptateur Jolt Physics (MIT) : voir jolt_monde.hpp. La triangulation du heightfield de Jolt (diagonale (x, y) → (x+1, y+1)) est celle de Monde::hauteur : sol simulé, sol affiché et sol physique coïncident.
#include "jolt_monde.hpp"
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/RegisterTypes.h>
#include <cmath>
#include <cstdio>

namespace g1 {
void JoltWorld::init() {
  static bool global = false; if (!global) { JPH::RegisterDefaultAllocator(); JPH::Factory::sInstance = new JPH::Factory(); JPH::RegisterTypes(); global = true; }
  temp_ = std::make_unique<JPH::TempAllocatorImpl>(16 * 1024 * 1024); fil_ = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs); sys_.Init(131072, 0, 8192, 4096, bp_, obp_, oo_); JPH::PhysicsSettings r = sys_.GetPhysicsSettings(); r.mPointVelocitySleepThreshold = 0.012f; r.mTimeBeforeSleep = 0.8f; sys_.SetPhysicsSettings(r); sys_.SetGravity(JPH::Vec3(0, -9.81f, 0));
}
void JoltWorld::step(float dt) { sys_.Update(dt, 1, temp_.get(), fil_.get()); }
void JoltWorld::set_heightfield(const float* h, uint32_t w, uint32_t hg, float scale) {
  JPH::BodyInterface& bi = sys_.GetBodyInterfaceNoLock(); if (!terrain_.IsInvalid()) { bi.RemoveBody(terrain_); bi.DestroyBody(terrain_); }
  // Jolt veut un heightfield carré dont le nombre d'échantillons est multiple de la taille de bloc : on complète en répétant le bord (la zone ajoutée est hors du monde)
  uint32_t n = std::max(w, hg), bloc = 2, c = ((n + bloc - 1) / bloc) * bloc; std::vector<float> s(size_t(c) * c); for (uint32_t j = 0; j < c; ++j) for (uint32_t i = 0; i < c; ++i) s[size_t(j) * c + i] = h[size_t(std::min(j, hg - 1)) * w + std::min(i, w - 1)];
  JPH::HeightFieldShapeSettings hs(s.data(), JPH::Vec3(-0.5f * scale * float(w - 1), 0, -0.5f * scale * float(hg - 1)), JPH::Vec3(scale, 1, scale), c); hs.mBlockSize = bloc; hs.mBitsPerSample = 8; auto r = hs.Create(); if (r.HasError()) { std::fprintf(stderr, "terrain refusé par Jolt : %s\n", r.GetError().c_str()); return; }   // 8 bits, le maximum, entre le plus bas et le plus haut de chaque bloc : petits blocs, donc fidèles
  JPH::BodyCreationSettings bc(r.Get(), JPH::RVec3::sZero(), JPH::Quat::sIdentity(), JPH::EMotionType::Static, Couche::DECOR); bc.mFriction = 0.6f; terrain_ = bi.CreateAndAddBody(bc, JPH::EActivation::DontActivate); sys_.OptimizeBroadPhase();
}
void JoltWorld::set_boites(const std::vector<Boite>& b) { while (!boites_.empty()) retirer(boites_.begin()->first); ids_.clear(); for (size_t i = 0; i < b.size(); ++i) ajouter(int(i), b[i]); sys_.OptimizeBroadPhase(); }
void JoltWorld::maj_boite(int id, const Boite& b) {   // même taille (battant de porte) : elle tourne sur place ; la recréer à chaque pas abîmerait l'arbre de recherche, donc tous les rayons
  if (const auto it = boites_.find(id); it != boites_.end() && b.active && !b.pont && it->second.size() == 1) { JPH::BodyInterface& bi = sys_.GetBodyInterfaceNoLock(); const JPH::RefConst<JPH::Shape> f = bi.GetShape(it->second[0]);
    if (f && f->GetSubType() == JPH::EShapeSubType::Box && static_cast<const JPH::BoxShape*>(f.GetPtr())->GetHalfExtent().IsClose(JPH::Vec3(b.hx, b.hy, b.hz), 1e-8f)) { bi.SetPositionAndRotation(it->second[0], JPH::RVec3(b.cx, b.cy, b.cz), JPH::Quat::sRotation(JPH::Vec3::sAxisY(), b.lacet), JPH::EActivation::DontActivate); return; } }
  retirer(id); ajouter(id, b); }
void JoltWorld::retirer(int id) { const auto it = boites_.find(id); if (it == boites_.end()) return; JPH::BodyInterface& bi = sys_.GetBodyInterfaceNoLock(); for (JPH::BodyID c : it->second) { ids_.erase(c.GetIndexAndSequenceNumber()); bi.RemoveBody(c); bi.DestroyBody(c); } boites_.erase(it); }
namespace { struct RayonCouches final : JPH::ObjectLayerFilter { bool ShouldCollide(JPH::ObjectLayer c) const override { return c == Couche::DECOR || c == Couche::VOLUME; } }; }
bool JoltWorld::raycast(float ox, float oy, float oz, float dx, float dy, float dz, float maxDist, float& dist, int& boite) {   // balles, vue, éclats : décor seulement, sans verrou ; véhicules et soldats ont leur propre test
  const float L = std::sqrt(dx * dx + dy * dy + dz * dz); if (L < 1e-9f) return false; const JPH::RRayCast ray{JPH::RVec3(ox, oy, oz), JPH::Vec3(dx, dy, dz) * (maxDist / L)}; JPH::RayCastResult res;
  static const RayonCouches couches; static const JPH::SpecifiedBroadPhaseLayerFilter fixe(JPH::BroadPhaseLayer(0)); if (!sys_.GetNarrowPhaseQueryNoLock().CastRay(ray, res, fixe, couches)) return false; dist = res.mFraction * maxDist; boite = boiteDe(res.mBodyID); return true;
}
void JoltWorld::ajouter(int id, const Boite& b) {
  if (!b.active) return; const JPH::Quat q = JPH::Quat::sRotation(JPH::Vec3::sAxisY(), b.lacet); JPH::BodyInterface& bi = sys_.GetBodyInterfaceNoLock();   // même sens que le lacet du cœur (axe local x → (cos, 0, −sin))
  const auto pose = [&](const JPH::Shape* s, const JPH::RVec3& p, JPH::ObjectLayer c) { JPH::BodyCreationSettings bc(s, p, q, JPH::EMotionType::Static, c); bc.mFriction = 0.6f; const JPH::BodyID k = bi.CreateAndAddBody(bc, JPH::EActivation::DontActivate); boites_[id].push_back(k); ids_[k.GetIndexAndSequenceNumber()] = id; };
  pose(new JPH::BoxShape(JPH::Vec3(b.hx, b.hy, b.hz), 0.f), JPH::RVec3(b.cx, b.cy, b.cz), b.pont ? Couche::VOLUME : Couche::DECOR);
  if (b.pont) {   // chaussée, et à chaque bout une rampe à 1 pour 8 qui s'enfonce dans la berge
    const float e = 0.6f, p = 4, L = p * 8; JPH::Array<JPH::Vec3> P; for (float x : {-b.hx, b.hx}) for (float s : {-1.f, 1.f}) { P.push_back({x, 0, s * b.hz}); P.push_back({x, -p, s * (b.hz + L)}); P.push_back({x, -p - e, s * (b.hz + L)}); P.push_back({x, -e, s * b.hz}); }
    for (int s = 0; s < 2; ++s) { JPH::Array<JPH::Vec3> R; for (size_t i = 0; i < P.size(); ++i) if ((P[i].GetZ() > 0) == (s == 1)) R.push_back(P[i]); if (auto r = JPH::ConvexHullShapeSettings(R, 0.f).Create(); !r.HasError()) pose(r.Get(), JPH::RVec3(b.cx, b.tablier, b.cz), Couche::TABLIER); }
    pose(new JPH::BoxShape(JPH::Vec3(b.hx, e * 0.5f, b.hz), 0.f), JPH::RVec3(b.cx, b.tablier - e * 0.5f, b.cz), Couche::TABLIER);
  }
}
std::unique_ptr<IPhysicsWorld> creerPhysiqueJolt() { return std::make_unique<JoltWorld>(); }
}  // namespace g1
