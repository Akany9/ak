#include "ragdoll.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include "reflexes.hpp"
using namespace wr::anim; using JPH::Vec3; using JPH::RVec3; using JPH::BodyID;

namespace {
constexpr float PI_ = 3.14159265f, PAS = 1 / 120.f, DEG = PI_ / 180;
enum Seg { PELVIS_, VENTRE_, BUSTE, TETE_, CUI_G, TIB_G, PIE_G, CUI_D, TIB_D, PIE_D, BRA_G, AVB_G, MAI_G, BRA_D, AVB_D, MAI_D, NB };
enum class Art : uint8_t { Rotule, Genou, Coude };
// os : celui qui porte le segment ; bout : où il finit ; part : de la masse du corps (Winter) ; r : demi-épaisseur, m
struct Segment { int os, bout, parent; float part, r; Art art; };
constexpr Segment S[NB] = {{BASSIN_, VENTRE, -1, 0.142f, 0.11f, Art::Rotule}, {VENTRE, POITRINE, PELVIS_, 0.139f, 0.11f, Art::Rotule}, {POITRINE, COU, VENTRE_, 0.216f, 0.13f, Art::Rotule}, {COU, CRANE, BUSTE, 0.081f, 0.09f, Art::Rotule},
  {CUISSE_G, TIBIA_G, PELVIS_, 0.100f, 0.075f, Art::Rotule}, {TIBIA_G, PIED_G, CUI_G, 0.0465f, 0.055f, Art::Genou}, {PIED_G, -1, TIB_G, 0.0145f, 0.04f, Art::Rotule}, {CUISSE_D, TIBIA_D, PELVIS_, 0.100f, 0.075f, Art::Rotule}, {TIBIA_D, PIED_D, CUI_D, 0.0465f, 0.055f, Art::Genou}, {PIED_D, -1, TIB_D, 0.0145f, 0.04f, Art::Rotule},
  {BRAS_G_, AVANT_BRAS_G, BUSTE, 0.028f, 0.05f, Art::Rotule}, {AVANT_BRAS_G, MAIN_G, BRA_G, 0.016f, 0.04f, Art::Coude}, {MAIN_G, -1, AVB_G, 0.006f, 0.03f, Art::Rotule}, {BRAS_D_, AVANT_BRAS_D, BUSTE, 0.028f, 0.05f, Art::Rotule}, {AVANT_BRAS_D, MAIN_D, BRA_D, 0.016f, 0.04f, Art::Coude}, {MAIN_D, -1, AVB_D, 0.006f, 0.03f, Art::Rotule}};
constexpr float ENFONCE = 0.015f;   // une arme qui part déjà dans un vêtement n'en est pas chassée : ce contact-là ne pousse pas (DÉCLARÉ)
constexpr float LOURDE = 0.15f;     // coincée entre un corps et le sol, c'est le corps, mou, qui s'écarte : sinon ses 85 kg l'enfoncent dans la terre (DÉCLARÉ)
// Amplitudes passives d'un adulte, degrés. centre : où pointe le milieu du cône (corps droit, +x sa gauche, +z devant) ; cote, avant : demi-angles ; tord : vrille ; tonus : couple d'un muscle qui résiste encore, N·m ; mou : une fois inerte. Ordres de grandeur des tables d'anatomie, DÉCLARÉ
struct Limite { float cx, cy, cz, cote, avant, tord, tonus, mou; };
Limite limite(int s) {
  const float g = s == CUI_D || s == BRA_D || s == MAI_D || s == PIE_D ? -1.f : 1.f;
  switch (s) { case VENTRE_: return {0, 1, 0.10f, 18, 26, 14, 60, 9}; case BUSTE: return {0, 1, 0.14f, 18, 26, 20, 60, 9}; case TETE_: return {0, 1, 0.12f, 34, 48, 60, 14, 2.5f};
    case CUI_G: case CUI_D: return {g * 0.12f, -0.72f, 0.62f, 34, 66, 38, 60, 5}; case PIE_G: case PIE_D: return {0, 0, 0, 18, 32, 18, 14, 2.5f};
    case BRA_G: case BRA_D: return {g * 0.62f, -0.45f, 0.55f, 82, 88, 75, 22, 2.2f}; default: return {0, 0, 0, 30, 68, 85, 6, 1.f}; }
}
namespace Cou { constexpr JPH::ObjectLayer FIXE = 0, CORPS = 1, VEHICULE = 2, ARME = 3; }
struct BP final : JPH::BroadPhaseLayerInterface { JPH::uint GetNumBroadPhaseLayers() const override { return 2; } JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer c) const override { return JPH::BroadPhaseLayer(c ? 1 : 0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return ""; }
#endif
};
struct OB final : JPH::ObjectVsBroadPhaseLayerFilter { bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override { return a == Cou::CORPS || a == Cou::ARME || b == JPH::BroadPhaseLayer(1); } };
struct OO final : JPH::ObjectLayerPairFilter { bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { if (a > b) std::swap(a, b); return b == Cou::ARME ? a != Cou::ARME : b == Cou::VEHICULE ? a == Cou::CORPS : b == Cou::CORPS; } };
// une arme bute sur les corps et roule dessus, chacun avec son poids ; tant qu'une main la tient, elle ne les touche pas
struct Touche final : JPH::ContactListener {
  static void regler(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) { const bool A = a.GetObjectLayer() == Cou::ARME; if (A == (b.GetObjectLayer() == Cou::ARME)) return; const JPH::Body &arme = A ? a : b, &autre = A ? b : a; if (autre.GetObjectLayer() != Cou::CORPS) return;
    s.mIsSensor |= arme.GetUserData() || m.mPenetrationDepth > ENFONCE; (A ? s.mInvMassScale1 : s.mInvMassScale2) = LOURDE; (A ? s.mInvInertiaScale1 : s.mInvInertiaScale2) = LOURDE; }
  void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) override { regler(a, b, m, s); }
  void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) override { regler(a, b, m, s); }
};
using M34 = std::array<float, 12>;
M34 id() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; }
M34 fois(const M34& a, const M34& b) { M34 r; for (int l = 0; l < 3; ++l) for (int c = 0; c < 4; ++c) r[size_t(l * 4 + c)] = a[size_t(l * 4)] * b[size_t(c)] + a[size_t(l * 4 + 1)] * b[size_t(4 + c)] + a[size_t(l * 4 + 2)] * b[size_t(8 + c)] + (c == 3 ? a[size_t(l * 4 + 3)] : 0); return r; }
M34 inv(const M34& a) { M34 r; for (int l = 0; l < 3; ++l) { for (int c = 0; c < 3; ++c) r[size_t(l * 4 + c)] = a[size_t(c * 4 + l)]; r[size_t(l * 4 + 3)] = -(a[size_t(l)] * a[3] + a[size_t(4 + l)] * a[7] + a[size_t(8 + l)] * a[11]); } return r; }   // rotation et translation
Point pt(const M34& m, Point p) { return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]}; }
Point sensDe(const M34& m, Point p) { return {m[0] * p.x + m[1] * p.y + m[2] * p.z, m[4] * p.x + m[5] * p.y + m[6] * p.z, m[8] * p.x + m[9] * p.y + m[10] * p.z}; }
JPH::Quat quat(const M34& m) { return JPH::Mat44(JPH::Vec4(m[0], m[4], m[8], 0), JPH::Vec4(m[1], m[5], m[9], 0), JPH::Vec4(m[2], m[6], m[10], 0), JPH::Vec4(0, 0, 0, 1)).GetQuaternion().Normalized(); }
M34 mat(JPH::RVec3 p, JPH::Quat q) { const JPH::Mat44 m = JPH::Mat44::sRotation(q); M34 r; for (int l = 0; l < 3; ++l) { for (int c = 0; c < 3; ++c) r[size_t(l * 4 + c)] = m(JPH::uint(l), JPH::uint(c)); r[size_t(l * 4 + 3)] = float(p[l]); } return r; }
Vec3 v3(Point p) { return {p.x, p.y, p.z}; } Point uni(Point p) { const float n = norme(p); return n > 1e-6f ? p * (1 / n) : Point{0, 1, 0}; }
Point vect(Point a, Point b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
int segment(int b, const Modele& m) {   // le segment qui porte cette matrice
  static constexpr int OS[NB_OS] = {PELVIS_, PELVIS_, CUI_G, TIB_G, PIE_G, CUI_D, TIB_D, PIE_D, VENTRE_, BUSTE, TETE_, TETE_, BUSTE, BRA_G, AVB_G, MAI_G, BUSTE, BRA_D, AVB_D, MAI_D};
  if (b < NB_OS) return OS[b]; if (b == OS_ARME) return MAI_D; if (b < OS_TORSION) return (b - OS_DOIGTS) * 2 < NB_PHALANGES ? MAI_G : MAI_D; (void)m; const int t = b - OS_TORSION; return t < 2 ? AVB_G : AVB_D; }
}  // namespace

struct Ragdolls::Monde {
  struct Vu { std::array<M34, NB_MATRICES> m, avant; float dt = 0; uint32_t image = 0; int n = 0; };
  using Arme = Ragdolls::Arme; struct Autour { std::vector<BodyID> fixes; float haut = -1e9f; float cx = 0, cz = 0, pieds = -1e9f; };
  struct Libre { BodyID b; int modele = -1; Autour la; M34 fin{}; JPH::Ref<JPH::TwoBodyConstraint> main; bool gele = false; float calme = 0, age = 0, tenue = 0; uint32_t image = 0; };
  struct Corps { std::array<JPH::Quat, NB_OS> mx, my; std::array<Point, NB_OS> plat{}; bool melange = false; std::array<BodyID, NB> b; std::array<M34, NB> t0; std::array<M34, NB_MATRICES> m0; std::array<uint8_t, NB_MATRICES> seg; std::vector<JPH::Ref<JPH::TwoBodyConstraint>> art; std::vector<int> deQui; Autour la; bool gele = false, vivant = false; float guide = 0, age = 0, tonus = 0, lent = 0, gx = 0, gz = 0; bool retient = false; float px = 1e9f, pz = 0, ux = 0, uz = 0, calme = 0; double ox = 0, oz = 0; std::array<M34, NB> fin; uint32_t image = 0; const Modele* m = nullptr; std::array<Point, NB> plier{}; reflexe::Etat r; reflexe::Corps q; float kg = 72, r0 = -1e9f; };
  static uint64_t cleArme(uint32_t k, bool libre) { return uint64_t(libre ? 2 : 1) << 32 | k; } std::map<uint64_t, Libre> armes; std::map<int, JPH::RefConst<JPH::Shape>> formesA; std::map<int, std::vector<Vec3>> bordsA; Touche touche;
  BP bp; OB ob; OO oo; std::unique_ptr<JPH::TempAllocatorImpl> temp; std::unique_ptr<JPH::JobSystemSingleThreaded> fil; std::unique_ptr<JPH::PhysicsSystem> sys; std::map<uint32_t, Vu> vus; std::map<uint32_t, Corps> corps; std::map<int, BodyID> veh; std::map<const Modele*, std::array<JPH::RefConst<JPH::Shape>, NB>> formes; float reste = 0; double ox = 0, oz = 0; uint32_t image = 0;
  JPH::BodyInterface& bi() { return sys->GetBodyInterfaceNoLock(); }
  void init() { if (sys) return; if (!JPH::Factory::sInstance) { JPH::RegisterDefaultAllocator(); JPH::Factory::sInstance = new JPH::Factory(); JPH::RegisterTypes(); }
    temp = std::make_unique<JPH::TempAllocatorImpl>(16 * 1024 * 1024); fil = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs); sys = std::make_unique<JPH::PhysicsSystem>(); sys->Init(4096, 0, 8192, 4096, bp, ob, oo); sys->SetGravity(Vec3(0, -9.81f, 0)); sys->SetContactListener(&touche); JPH::PhysicsSettings r = sys->GetPhysicsSettings(); r.mNumVelocitySteps = 12; r.mNumPositionSteps = 4; sys->SetPhysicsSettings(r); }
  // la forme de chaque segment : l'enveloppe des sommets qu'il porte, dans la pose au repos ; à défaut, une capsule
  const std::array<JPH::RefConst<JPH::Shape>, NB>& forme(const Modele& m) {
    auto it = formes.find(&m); if (it != formes.end()) return it->second; std::array<JPH::RefConst<JPH::Shape>, NB>& F = formes[&m]; std::array<JPH::Array<Vec3>, NB> P; const Maillage& L = m.lod[1].s.empty() ? m.lod[0] : m.lod[1];
    for (const SommetPerso& v : L.s) { int k = 0; for (int i = 1; i < 4; ++i) if (v.poids[i] > v.poids[k]) k = i; if (v.os[k] >= NB_MATRICES || v.os[k] == OS_ARME) continue; P[size_t(segment(v.os[k], m))].push_back(Vec3(v.p[0], v.p[1], v.p[2])); }
    for (int s = 0; s < NB; ++s) { const Point a = m.repos.p[size_t(S[s].os)]; Point b = S[s].bout >= 0 ? m.repos.p[size_t(S[s].bout)] : s == PIE_G || s == PIE_D ? a + Point{0, -0.06f, 0.15f} : a + uni(a - m.repos.p[size_t(s == MAI_G ? AVANT_BRAS_G : AVANT_BRAS_D)]) * 0.12f; if (s == TETE_) b = b + Point{0, 0.1f, 0};
      const float r = S[s].r; auto& Q = P[size_t(s)]; const Point u = uni(b - a); const float l = norme(b - a); JPH::Array<Vec3> R; for (const Vec3& q : Q) { const Point d = Point{q.GetX(), q.GetY(), q.GetZ()} - a; const float h = dot(d, u); if (s >= CUI_G && (h < -0.07f || h > l + (S[s].bout >= 0 ? 0.07f : 0.25f))) continue; R.push_back(q); }   // un membre s'arrête à ses articulations : son enveloppe ne mord pas sur le voisin
      if (R.size() >= 12) { JPH::ConvexHullShapeSettings h(R, 0.012f); h.mMaxConvexRadius = 0.012f; if (auto f = h.Create(); !f.HasError()) { F[size_t(s)] = f.Get(); continue; } }
      const Point c = (a + b) * 0.5f; const float d = std::max(0.01f, l * 0.5f - r * 0.5f); F[size_t(s)] = new JPH::RotatedTranslatedShape(v3(c), JPH::Quat::sFromTo(Vec3::sAxisY(), v3(u)), new JPH::CapsuleShape(d, r)); }
    return F; }
  BodyID fixe(const JPH::Shape* s, RVec3 p, JPH::Quat q) { JPH::BodyCreationSettings b(s, p, q, JPH::EMotionType::Static, Cou::FIXE); b.mFriction = 0.8f; return bi().CreateAndAddBody(b, JPH::EActivation::DontActivate); }
  void oter(BodyID& b) { if (b.IsInvalid()) return; bi().RemoveBody(b); bi().DestroyBody(b); b = BodyID(); }
  void figer(Corps& c) { if (c.gele) return; for (int s = 0; s < NB; ++s) c.fin[size_t(s)] = mat(bi().GetPosition(c.b[size_t(s)]), bi().GetRotation(c.b[size_t(s)])); detruire(c); c.gele = true; }
  // un canon est plus fin que ce qu'il parcourt en un pas : il pique à travers la surface, et rien ne l'en ressort. Le sol repousse donc aussi le point le plus bas de l'arme, là où il est
  template <class Sol> void soutenir(Libre& a, const Sol& sol) {
    JPH::Body* b = sys->GetBodyLockInterfaceNoLock().TryGetBody(a.b); if (!b || !b->IsActive()) return; const Vec3 o(b->GetPosition()), g(b->GetCenterOfMassPosition()); const JPH::Quat q = b->GetRotation();
    for (int fois = 0; fois < 3; ++fois) { float pire = 0.01f; Vec3 ou = g; for (const Vec3& r : bordsA[a.modele]) { const Vec3 p = o + q * r; if (p.GetY() > a.la.haut + 0.1f) continue; const float y = p.GetY() + b->GetPointVelocity(RVec3(p)).GetY() * PAS, d = sol(float(p.GetX() - ox), float(p.GetZ() - oz)) - y; if (d > pire && d < 0.3f) { pire = d; ou = p; } } if (pire <= 0.01f) return;   // où il sera au pas suivant
      const Vec3 r = ou - g, rn = r.Cross(Vec3::sAxisY()); const float k = b->GetMotionProperties()->GetInverseMass() + rn.Dot(b->GetInverseInertia().Multiply3x3(rn)); if (k < 1e-6f) return; b->AddImpulse(Vec3(0, std::min((pire - 0.008f) / PAS, std::max(1.f, -b->GetPointVelocity(RVec3(ou)).GetY() + 0.4f)) / k, 0), RVec3(ou)); } }
  void ouvrir(Libre& a) { if (!a.main) return; sys->RemoveConstraint(a.main); a.main = nullptr; }
  void vider(Autour& a) { for (BodyID& b : a.fixes) oter(b); a.fixes.clear(); }
  void figer(Libre& a) { if (a.gele) return; a.fin = poseA(a); ouvrir(a); oter(a.b); vider(a.la); a.gele = true; }
  M34 poseA(const Libre& a) { return a.gele ? a.fin : mat(bi().GetPosition(a.b), bi().GetRotation(a.b)); }
  void perdre(uint64_t k) { if (const auto i = armes.find(k); i != armes.end()) { figer(i->second); armes.erase(i); } }
  // l'arme, posée ou lancée de là ; ses sommets donnent sa forme et son centre de gravité, le jeu son poids
  Libre* naitre(uint64_t k, const Arme& A, const M34& t, Vec3 v, Vec3 w) {
    const auto f = formesA.find(A.modele); if (f == formesA.end() || !f->second) return nullptr; perdre(k); int n = 0; Libre* vieille = nullptr; for (auto& [q, a] : armes) if (!a.gele) { ++n; if (!vieille || a.age > vieille->age) vieille = &a; } if (n >= 40) figer(*vieille);
    Libre& a = armes[k]; a.image = image; a.modele = A.modele; JPH::BodyCreationSettings b(f->second, RVec3(t[3], t[7], t[11]), quat(t), JPH::EMotionType::Dynamic, Cou::ARME); b.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia; b.mMassPropertiesOverride.mMass = std::clamp(A.kg, 0.4f, 25.f); b.mFriction = 0.55f; b.mRestitution = 0.12f; b.mLinearDamping = 0.02f; b.mAngularDamping = 0.25f; b.mMaxLinearVelocity = 14; b.mMaxAngularVelocity = 16; b.mMotionQuality = JPH::EMotionQuality::LinearCast; b.mLinearVelocity = v; b.mAngularVelocity = w; a.b = bi().CreateAndAddBody(b, JPH::EActivation::Activate); return &a; }
  // l'élan de l'arme en main entre les deux dernières images
  static void elanArme(const Vu& U, Vec3& v, Vec3& w) { v = w = Vec3::sZero(); if (U.n < 2 || U.dt < 1e-3f) return; const M34 &t = U.m[size_t(OS_ARME)], &t0 = U.avant[size_t(OS_ARME)]; if (std::fabs(t0[0]) + std::fabs(t0[4]) + std::fabs(t0[8]) < 0.5f) return; const M34 d = fois(t, inv(t0)); v = Vec3(t[3] - t0[3], t[7] - t0[7], t[11] - t0[11]) / U.dt; if (const float n = v.Length(); n > 6) v *= 6 / n; Vec3 ax; float an; quat(d).GetAxisAngle(ax, an); if (an > PI_) an -= 2 * PI_; w = ax * (an / U.dt); if (const float n = w.Length(); n > 6) w *= 6 / n; }
  void detruire(Corps& c) { if (c.gele) return; for (auto& a : armes) if (a.second.main && a.second.main->GetBody1()->GetID() == c.b[MAI_D]) ouvrir(a.second); for (auto& a : c.art) sys->RemoveConstraint(a); c.art.clear(); for (BodyID& b : c.b) oter(b); vider(c.la); }
  M34 pose(const Corps& c, int s) { return c.gele ? c.fin[size_t(s)] : mat(bi().GetPosition(c.b[size_t(s)]), bi().GetRotation(c.b[size_t(s)])); }
};
Ragdolls::Ragdolls() : m_(std::make_unique<Monde>()) {}
Ragdolls::~Ragdolls() { vider(); }
void Ragdolls::vider() { if (m_->sys) { for (auto& a : m_->armes) m_->figer(a.second); for (auto& c : m_->corps) m_->detruire(c.second); } m_->armes.clear(); m_->corps.clear(); m_->vus.clear(); if (m_->sys) for (auto& v : m_->veh) m_->oter(v.second); m_->veh.clear(); }
int Ragdolls::nombre() const { int n = 0; for (const auto& c : m_->corps) n += !c.second.gele; return n; }
bool Ragdolls::actif(uint32_t k) const { return m_->corps.count(k); }
bool Ragdolls::pret(uint32_t k) const { const auto i = m_->vus.find(k); return i != m_->vus.end() && i->second.image + 1 >= m_->image && i->second.n > 0; }
void Ragdolls::rendre(uint32_t k) { const auto i = m_->corps.find(k); if (i == m_->corps.end()) return; m_->perdre(Monde::cleArme(k, false)); m_->detruire(i->second); m_->corps.erase(i); }
void Ragdolls::guider(uint32_t k, float x, float z, float force) { const auto i = m_->corps.find(k); if (i == m_->corps.end()) return; i->second.guide = force; i->second.gx = float(x + m_->ox); i->second.gz = float(z + m_->oz); }

void Ragdolls::retenir(uint32_t k, bool oui) { const auto i = m_->corps.find(k); if (i != m_->corps.end()) i->second.retient = oui; }
void Ragdolls::mourir(uint32_t k) { const auto i = m_->corps.find(k); if (i != m_->corps.end()) i->second.vivant = false; }
bool Ragdolls::image(uint32_t k, float* o) const { const auto i = m_->vus.find(k); if (i == m_->vus.end() || !i->second.n) return false; std::memcpy(o, i->second.m.data(), sizeof(float) * 12 * NB_MATRICES); for (int b = 0; b < NB_MATRICES; ++b) { o[b * 12 + 3] -= float(m_->ox); o[b * 12 + 11] -= float(m_->oz); } return true; }
// Où est vraiment une articulation. Le repère d'un segment n'est pas à son articulation : c'est l'origine du modèle, entre ses pieds, transportée avec lui ; couché, elle est à un mètre du bassin.
Point Ragdolls::joint(uint32_t k, int s) const { const auto i = m_->corps.find(k); if (i == m_->corps.end()) return {}; const Monde::Corps& c = i->second; const size_t b = size_t(S[s].os); const Point p = pt(fois(m_->pose(c, s), fois(inv(c.t0[size_t(s)]), c.m0[b])), c.m->repos.p[b]); return {p.x - float(m_->ox), p.y, p.z - float(m_->oz)}; }
float Ragdolls::cap(uint32_t k) const { const Point a = joint(k, PELVIS_), b = joint(k, TETE_); return std::atan2(b.x - a.x, b.z - a.z); }

Point Ragdolls::place(uint32_t k) const { return joint(k, PELVIS_); }

void Ragdolls::poitrine(uint32_t k, Point& avant, Point& gauche) const { const auto i = m_->corps.find(k); if (i == m_->corps.end()) { avant = {0, 1, 0}; gauche = {1, 0, 0}; return; } const Monde::Corps& c = i->second; const M34 t = fois(m_->pose(c, BUSTE), fois(inv(c.t0[BUSTE]), c.m0[size_t(S[BUSTE].os)])); avant = uni(sensDe(t, {0, 0, 1})); gauche = uni(sensDe(t, {1, 0, 0})); }
float Ragdolls::lent(uint32_t k) const { const auto i = m_->corps.find(k); return i == m_->corps.end() ? 0 : i->second.lent; }
// ce qui se balance encore après la chute s'éteint peu à peu : chairs molles, terre meuble
constexpr float RETIENT = 9;   // m/s² : vivant et au sol, il se retient des mains, des coudes et des genoux ; s'ajoute au frottement. DÉCLARÉ
static void amortir(JPH::PhysicsSystem& P, BodyID k, float t) { if (JPH::Body* b = P.GetBodyLockInterfaceNoLock().TryGetBody(k); b && !b->IsStatic()) { auto* m = b->GetMotionProperties(); m->SetAngularDamping(std::max(m->GetAngularDamping(), std::min(5.f, t * 2))); m->SetLinearDamping(std::max(m->GetLinearDamping(), std::min(3.f, t))); } }
void Ragdolls::debut(float dt, double ox, double oz, const std::vector<Vehicule>& V) {
  Monde& M = *m_; ++M.image; M.ox = ox; M.oz = oz; for (auto it = M.vus.begin(); it != M.vus.end();) it = it->second.image + 2 < M.image ? M.vus.erase(it) : std::next(it);
  while (M.corps.size() > 256) { auto v = M.corps.end(); for (auto i = M.corps.begin(); i != M.corps.end(); ++i) if (i->second.gele && (v == M.corps.end() || i->second.image < v->second.image)) v = i; if (v == M.corps.end()) break; M.perdre(Monde::cleArme(v->first, false)); M.corps.erase(v); }   // immobiles, ils ne coûtent que leur place ; on oublie celui qu'on n'a plus vu depuis le plus longtemps
  for (auto it = M.armes.begin(); it != M.armes.end();) if (it->first >> 32 == 2 && it->second.image + 240 < M.image) { M.figer(it->second); it = M.armes.erase(it); } else ++it;   // ramassée, ou plus affichée depuis longtemps
  int bougent = 0; for (const auto& a : M.armes) bougent += !a.second.gele; if (!M.sys || !(nombre() + bougent)) { if (M.sys) for (auto& v : M.veh) M.oter(v.second); M.veh.clear(); M.reste = 0; return; } dt = std::min(dt, 0.1f); JPH::BodyInterface& bi = M.bi();
  std::set<int> la; for (const Vehicule& v : V) { la.insert(v.id); const JPH::Quat q(v.caisse.q.x, v.caisse.q.y, v.caisse.q.z, v.caisse.q.w); const RVec3 p(float(v.caisse.c[0] + ox), v.caisse.c[1], float(v.caisse.c[2] + oz)); auto it = M.veh.find(v.id);
    if (it == M.veh.end()) { const auto B = [](const Boite& b) { return new JPH::BoxShape(Vec3(std::max(0.1f, b.d[0]), std::max(0.1f, b.d[1]), std::max(0.1f, b.d[2])), 0.05f); }; JPH::Ref<JPH::Shape> f = B(v.caisse); if (!v.haut) { JPH::StaticCompoundShapeSettings C; C.AddShape(Vec3::sZero(), JPH::Quat::sIdentity(), B(v.caisse)); const Point d = tourner(inverse(v.caisse.q), Point{v.cabine.c[0] - v.caisse.c[0], v.cabine.c[1] - v.caisse.c[1], v.cabine.c[2] - v.caisse.c[2]}); C.AddShape(v3(d), JPH::Quat::sIdentity(), B(v.cabine)); if (auto r = C.Create(); !r.HasError()) f = r.Get(); }
      JPH::BodyCreationSettings b(f, p, q, JPH::EMotionType::Kinematic, Cou::VEHICULE); b.mFriction = 0.12f; M.veh[v.id] = bi.CreateAndAddBody(b, JPH::EActivation::Activate); }
    else if (dt > 1e-4f) { if ((RVec3(bi.GetPosition(it->second)) - p).Length() > 4) bi.SetPositionAndRotation(it->second, p, q, JPH::EActivation::Activate); else bi.MoveKinematic(it->second, p, q, dt); } }
  for (auto it = M.veh.begin(); it != M.veh.end();) if (!la.count(it->first)) { M.oter(it->second); it = M.veh.erase(it); } else ++it;
  for (auto& [k, c] : M.corps) if (!c.gele) { const RVec3 p = bi.GetPosition(c.b[PELVIS_]); if (std::hypot(float(p.GetX()) - c.la.cx, float(p.GetZ()) - c.la.cz) > 4.5f) entourer(&c.la, {float(p.GetX()), float(p.GetY()), float(p.GetZ())}, 8); }
  for (auto& [k, a] : M.armes) if (!a.gele) { const RVec3 p = bi.GetPosition(a.b); if (std::hypot(float(p.GetX()) - a.la.cx, float(p.GetZ()) - a.la.cz) > 1.2f) entourer(&a.la, {float(p.GetX()), float(p.GetY()), float(p.GetZ())}, 2.5f); }
  if (dt > 1e-4f) for (auto& [k, c] : M.corps) if (c.guide > 0) { if (c.px < 1e8f) { const float x = (c.gx - c.px) / dt, z = (c.gz - c.pz) / dt, n = std::max(1.f, std::hypot(x, z) / 12), q = 1 - std::exp(-dt / 0.05f); c.ux += (x / n - c.ux) * q; c.uz += (z / n - c.uz) * q; } else { const Vec3 v = bi.GetLinearVelocity(c.b[PELVIS_]); c.ux = v.GetX(); c.uz = v.GetZ(); } c.px = c.gx; c.pz = c.gz; }   // le but avance avec lui : on l'accompagne, on ne le freine pas
  M.reste += dt; while (M.reste >= PAS) { M.reste -= PAS;
    for (auto& [k, c] : M.corps) if (!c.gele) { c.age += PAS; if (c.age > 3 && !c.vivant) for (BodyID b : c.b) amortir(*M.sys, b, c.age - 3); const float vif = c.tonus > 0 ? std::exp(-2.5f * (c.age / c.tonus) * (c.age / c.tonus)) : 0; const float fort = std::min(1.3f, c.r.k.strength());   // les muscles cèdent peu à peu
        for (size_t i = 0; i < c.art.size(); ++i) { const Limite L = limite(c.deQui[i]); if (S[c.deQui[i]].art != Art::Rotule) static_cast<JPH::HingeConstraint*>(c.art[i].GetPtr())->SetMaxFrictionTorque((S[c.deQui[i]].art == Art::Genou ? 3.f + (c.r.lutte && !c.r.tombe ? 28 : 75) * vif : 1.2f + (c.r.lutte ? 8 : 20) * vif) * fort); else static_cast<JPH::SwingTwistConstraint*>(c.art[i].GetPtr())->SetMaxFrictionTorque((L.mou + (L.tonus * (c.r.lutte && !c.r.tombe && c.deQui[i] >= CUI_G ? 0.4f : 1.f) - L.mou) * vif) * fort); }
        if (c.vivant || c.r.lutte) { const RVec3 p = bi.GetPosition(c.b[PELVIS_]); float y = sol ? sol(float(p.GetX() - M.ox), float(p.GetZ() - M.oz)) : c.r0; if (c.r0 > y + 0.3f && c.r.pas == 0 && !c.r.tombe) y = c.r0; reflexe::pas(bi, c.q, c.r, vif, c.age, PAS, y, c.vivant); }
        if (c.guide > 0) { const RVec3 p = bi.GetCenterOfMassPosition(c.b[PELVIS_]); const Vec3 v = bi.GetLinearVelocity(c.b[PELVIS_]); Vec3 f((c.gx - float(p.GetX())) * 14 + (c.ux - v.GetX()) * 4, 0, (c.gz - float(p.GetZ())) * 14 + (c.uz - v.GetZ()) * 4); const float n = f.Length(); if (n > 18) f *= 18 / n; for (BodyID b : {c.b[PELVIS_], c.b[VENTRE_], c.b[BUSTE]}) bi.AddForce(b, f * (c.kg * 0.33f * c.guide)); }
        if (c.retient) { const RVec3 P = bi.GetCenterOfMassPosition(c.b[PELVIS_]); const float bas = sol ? sol(float(P.GetX() - M.ox), float(P.GetZ() - M.oz)) : c.r0; if (float(P.GetY()) - bas < 0.55f) for (BodyID b : c.b) { const float h = float(bi.GetCenterOfMassPosition(b).GetY()) - bas, prend = std::clamp((0.32f - h) / 0.12f, 0.f, 1.f); const Vec3 v = bi.GetLinearVelocity(b); const float n = std::hypot(v.GetX(), v.GetZ()); if (n > 1e-3f && prend > 0) { const float k = 1 - std::min(5 * n, RETIENT) * prend * PAS / n; bi.SetLinearVelocity(b, Vec3(v.GetX() * k, v.GetY(), v.GetZ() * k)); } } } }   // seul ce qui touche le sol accroche : le reste finit de basculer
    for (auto& [k, a] : M.armes) if (!a.gele) { a.age += PAS; if (a.main && a.age >= a.tenue) M.ouvrir(a); if (a.age > a.tenue + 0.12f && bi.GetUserData(a.b)) bi.SetUserData(a.b, 0); }   // les doigts s'ouvrent ; un instant encore, elle glisse le long du corps
    for (auto& [k, a] : M.armes) if (!a.gele) { M.soutenir(a, [this](float x, float z) { return sol ? sol(x, z) : 0.f; }); if (a.age > 2.5f) amortir(*M.sys, a.b, a.age - 2.5f); }
    M.sys->Update(PAS, 1, M.temp.get(), M.fil.get()); }
  for (auto& [k, c] : M.corps) if (c.vivant) c.lent = bi.GetLinearVelocity(c.b[PELVIS_]).Length() < wr::getup::SLOW_MPS ? c.lent + dt : 0;
  for (auto& [k, a] : M.armes) if (!a.gele) { a.calme = !a.main && bi.GetLinearVelocity(a.b).Length() < 0.05f && bi.GetAngularVelocity(a.b).Length() < 0.25f ? a.calme + dt : 0; if (a.calme > 0.5f || a.age > 14) M.figer(a); }
  for (auto& [k, c] : M.corps) if (!c.gele && !c.vivant) { if (const auto a = M.armes.find(Monde::cleArme(k, false)); a != M.armes.end() && !a->second.gele && c.age < 14) { c.calme = 0; continue; }   /* son arme repose peut-être sur lui */ float v = 0; for (BodyID b : c.b) v = std::max(v, bi.GetLinearVelocity(b).Length()); c.calme = v < 0.06f + 0.05f * std::clamp(c.age - 4, 0.f, 4.f) ? c.calme + dt : 0; if (c.calme > 0.6f || c.age > 14) M.figer(c); }   // immobile : il ne coûte plus rien
}
void Ragdolls::suivre(uint32_t k, const Modele&, const float* m, float dt) { Monde& M = *m_; Monde::Vu& v = M.vus[k]; const bool suite = v.image + 1 == M.image && v.n > 0; v.avant = v.m; std::memcpy(v.m.data(), m, sizeof(float) * 12 * NB_MATRICES); for (M34& a : v.m) { a[3] += float(M.ox); a[11] += float(M.oz); } v.n = suite ? 2 : 1; v.dt = dt; v.image = M.image; }

// ce qui entoure un corps : le sol sur 16 m, les boîtes à portée. Refait quand il s'en éloigne
void Ragdolls::entourer(void* autour, Point o, float demi) {
  Monde& M = *m_; Monde::Autour& c = *static_cast<Monde::Autour*>(autour); std::vector<BodyID> anciens; anciens.swap(c.fixes); c.cx = o.x; c.cz = o.z;
  const JPH::uint N = demi > 4 ? 34 : 12; const float x0 = demi > 4 ? std::floor(o.x) - demi : o.x - demi, z0 = demi > 4 ? std::floor(o.z) - demi : o.z - demi, p = 2 * demi / float(N - 1); std::vector<float> h(N * N); for (JPH::uint j = 0; j < N; ++j) for (JPH::uint i = 0; i < N; ++i) h[j * N + i] = sol ? sol(float(x0 + p * float(i) - M.ox), float(z0 + p * float(j) - M.oz)) : 0.f; JPH::HeightFieldShapeSettings H(h.data(), Vec3(x0, 0, z0), Vec3(p, 1, p), N); H.mBlockSize = 2; c.haut = *std::max_element(h.begin(), h.end()); if (auto r = H.Create(); !r.HasError()) c.fixes.push_back(M.fixe(r.Get(), RVec3::sZero(), JPH::Quat::sIdentity()));
    std::vector<Boite> D; if (decor) decor(float(o.x - M.ox), o.y, float(o.z - M.oz), demi, D); for (const Boite& b : D) if (b.d[0] > 0.005f && b.d[1] > 0.005f && b.d[2] > 0.005f) c.fixes.push_back(M.fixe(new JPH::BoxShape(Vec3(b.d[0], b.d[1], b.d[2]), 0.f), RVec3(float(b.c[0] + M.ox), b.c[1], float(b.c[2] + M.oz)), JPH::Quat(b.q.x, b.q.y, b.q.z, b.q.w)));
  // sur un pont, une caisse, un toit que le décor ne dit pas : au moins ce qui était sous ses pieds
  if (c.pieds > -1e8f) { const float x = float(o.x - M.ox), z = float(o.z - M.oz), haut = sol ? sol(x, z) : 0; bool tient = c.pieds - haut < 0.45f; for (const Boite& b : D) { const Point d = tourner(inverse(b.q), Point{x - b.c[0], 0, z - b.c[2]}); tient |= std::fabs(d.x) < b.d[0] && std::fabs(d.z) < b.d[2] && std::fabs(b.c[1] + b.d[1] - c.pieds) < 0.45f; } if (!tient) c.fixes.push_back(M.fixe(new JPH::BoxShape(Vec3(3, 0.05f, 3), 0.f), RVec3(o.x, c.pieds - 0.15f, o.z), JPH::Quat::sIdentity())); c.pieds = -1e9f; }
  for (BodyID& b : anciens) M.oter(b);   // après : il n'y a pas d'instant sans sol
}
bool Ragdolls::lacher(uint32_t k, const Modele& m, const Coup& coup, float tonus, bool vivant, const wr::body::Build& corps, const Arme& arme) {
  Monde& M = *m_; const auto vu = M.vus.find(k); if (vu == M.vus.end() || vu->second.n < 1) return false; M.init(); rendre(k); while (nombre() >= 24) { auto vieux = M.corps.end(); for (auto i = M.corps.begin(); i != M.corps.end(); ++i) if (!i->second.gele && !i->second.vivant && (vieux == M.corps.end() || i->second.age > vieux->second.age)) vieux = i; if (vieux == M.corps.end()) return false; M.figer(vieux->second); }
  JPH::BodyInterface& bi = M.bi(); const Monde::Vu& U = vu->second; Monde::Corps& c = M.corps[k]; c.m = &m; c.vivant = vivant; c.m0 = U.m; c.tonus = tonus; c.image = M.image; c.r.k = corps; c.kg = corps.total(); const auto& F = M.forme(m); static uint32_t groupe = 0; ++groupe;
  // les segments qui se touchent déjà ne se heurtent pas : ils se repousseraient d'un coup
  std::array<Point, NB> A, B; for (int s = 0; s < NB; ++s) { const M34& t = U.m[size_t(S[s].os)]; A[size_t(s)] = pt(t, m.repos.p[size_t(S[s].os)]); B[size_t(s)] = S[s].bout >= 0 ? pt(U.m[size_t(S[s].bout)], m.repos.p[size_t(S[s].bout)]) : A[size_t(s)] + sensDe(t, s == PIE_G || s == PIE_D ? Point{0, -0.04f, 0.14f} : uni(m.repos.p[size_t(S[s].os)] - m.repos.p[size_t(s == MAI_G ? AVANT_BRAS_G : AVANT_BRAS_D)]) * 0.12f); }
  const auto ecart = [&](int a, int b) { float d = 1e9f; for (int i = 0; i <= 6; ++i) for (int j = 0; j <= 6; ++j) d = std::min(d, norme(A[size_t(a)] + (B[size_t(a)] - A[size_t(a)]) * (float(i) / 6) - A[size_t(b)] - (B[size_t(b)] - A[size_t(b)]) * (float(j) / 6))); return d; };
  JPH::Ref<JPH::GroupFilterTable> table = new JPH::GroupFilterTable(NB); for (int a = 0; a < NB; ++a) for (int b = 0; b < a; ++b) { const bool voisin = S[a].parent == b || S[b].parent == a || (S[a].parent >= 0 && S[a].parent == S[b].parent && a != CUI_D) || (S[a].parent >= 0 && S[S[a].parent].parent == b); if (voisin || ecart(a, b) < S[a].r + S[b].r + 0.05f) table->DisableCollision(JPH::CollisionGroup::SubGroupID(a), JPH::CollisionGroup::SubGroupID(b)); }
  float bas = 1e9f; for (int s = 0; s < NB; ++s) bas = std::min(bas, A[size_t(s)].y);
  for (int s = 0; s < NB; ++s) { M34 t = U.m[size_t(S[s].os)]; c.t0[size_t(s)] = t; JPH::BodyCreationSettings b(F[size_t(s)], RVec3(t[3], t[7], t[11]), quat(t), JPH::EMotionType::Dynamic, Cou::CORPS); b.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia; b.mMassPropertiesOverride.mMass = corps.segment(S[s].part, s <= BUSTE, s == BUSTE); b.mInertiaMultiplier = s >= PIE_G && S[s].bout < 0 ? 4.f : 1.6f; b.mFriction = 0.75f; b.mRestitution = 0.02f; b.mLinearDamping = 0.05f; b.mAngularDamping = 0.15f + 0.6f * corps.fat; b.mMaxAngularVelocity = 18; b.mMaxLinearVelocity = 30; b.mCollisionGroup = JPH::CollisionGroup(table, groupe, JPH::CollisionGroup::SubGroupID(s)); b.mMotionQuality = JPH::EMotionQuality::LinearCast; b.mAllowSleeping = true;
    // il garde l'élan qu'il avait
    if (U.n > 1 && U.dt > 1e-3f) { const M34 d = fois(t, inv(U.avant[size_t(S[s].os)])); const Point g = (A[size_t(s)] + B[size_t(s)]) * 0.5f, g0 = pt(inv(d), g); Vec3 v = v3((g - g0) * (1 / U.dt)); if (const float n = v.Length(); n > 8) v *= 8 / n; Vec3 ax; float an; quat(d).GetAxisAngle(ax, an); if (an > PI_) an -= 2 * PI_; Vec3 w = ax * (an / U.dt); if (const float n = w.Length(); n > 8) w *= 8 / n; b.mLinearVelocity = v; b.mAngularVelocity = w; }
    if (const Point v{coup.vitesse[0], coup.vitesse[1], coup.vitesse[2]}; norme(v) > 0.1f) { const float y = (A[size_t(s)].y + B[size_t(s)].y) * 0.5f - bas, p = coup.haut > 0 ? 1 - 0.6f * std::clamp((y - coup.haut) / 0.35f, 0.f, 1.f) : 1; b.mLinearVelocity = b.mLinearVelocity * 0.3f + v3(v) * p; }
    c.b[size_t(s)] = bi.CreateAndAddBody(b, JPH::EActivation::Activate); }
  for (int s = 1; s < NB; ++s) { JPH::Body *P = M.sys->GetBodyLockInterfaceNoLock().TryGetBody(c.b[size_t(S[s].parent)]), *E = M.sys->GetBodyLockInterfaceNoLock().TryGetBody(c.b[size_t(s)]); const M34 &tp = c.t0[size_t(S[s].parent)], &te = c.t0[size_t(s)]; const Vec3 J = v3(A[size_t(s)]);
    const Point r0 = m.repos.p[size_t(S[s].os)], r1 = S[s].bout >= 0 ? m.repos.p[size_t(S[s].bout)] : r0; Point u = s == PIE_G || s == PIE_D ? Point{0, 0, 1} : S[s].bout >= 0 ? uni(r1 - r0) : uni(r0 - m.repos.p[size_t(s == MAI_G ? AVANT_BRAS_G : AVANT_BRAS_D)]);
    if (S[s].art != Art::Rotule) {   // genou, coude : une charnière, qui ne plie que d'un côté. Son axe vient du pli qu'il a déjà ; presque droit, de l'anatomie
      const Point a = uni(A[size_t(s)] - A[size_t(S[s].parent)]), b = uni(B[size_t(s)] - A[size_t(s)]), rp = uni(r0 - m.repos.p[size_t(S[S[s].parent].os)]); Point x = vect(a, b); const Point droit = uni(vect(a, sensDe(tp, S[s].art == Art::Genou ? Point{0, 0, -1} : Point{0, 0, 1}))); (void)rp; const float pli = std::acos(std::clamp(dot(a, b), -1.f, 1.f)); const float w = std::clamp((norme(x) - 0.12f) / 0.2f, 0.f, 1.f); x = uni(uni(norme(x) > 1e-4f ? x : droit) * w + droit * (1 - w)); x = uni(x - a * dot(x, a)); c.plier[size_t(s)] = sensDe(inv(tp), x);
      JPH::HingeConstraintSettings h; h.mPoint1 = h.mPoint2 = RVec3(J); h.mHingeAxis1 = h.mHingeAxis2 = v3(x); h.mNormalAxis1 = h.mNormalAxis2 = v3(x).GetNormalizedPerpendicular(); h.mLimitsMin = std::max(-PI_, -std::max(0.f, pli - 2 * DEG)); h.mLimitsMax = std::max(0.02f, 136 * DEG - pli); c.art.push_back(static_cast<JPH::TwoBodyConstraint*>(h.Create(*P, *E))); }
    else { const Limite L = limite(s); const Point centre = L.cx == 0 && L.cy == 0 && L.cz == 0 ? u : uni({L.cx, L.cy, L.cz}); const Point lat = s >= BRA_G ? uni(vect(u, vect(Point{0, 0, 1}, u))) : Point{0, 0, 1};
      JPH::SwingTwistConstraintSettings w; w.mPosition1 = w.mPosition2 = RVec3(J); w.mTwistAxis1 = v3(uni(sensDe(tp, centre))); w.mTwistAxis2 = v3(uni(sensDe(te, u)));
      // l'axe du plan : l'avant du corps, ramené perpendiculaire à l'os ; le même des deux côtés quand l'os est au milieu de son cône
      Point plan = s == PIE_G || s == PIE_D ? Point{0, 1, 0} : lat; Point p1 = uni(plan - centre * dot(plan, centre)); const JPH::Quat tour = JPH::Quat::sFromTo(v3(centre), v3(u)); const Vec3 q1 = tour * v3(p1); const Point p2 = uni({q1.GetX(), q1.GetY(), q1.GetZ()}); w.mPlaneAxis1 = v3(uni(sensDe(tp, p1))); w.mPlaneAxis2 = v3(uni(sensDe(te, p2)));
      w.mNormalHalfConeAngle = L.avant * DEG; w.mPlaneHalfConeAngle = L.cote * DEG; w.mTwistMinAngle = -L.tord * DEG; w.mTwistMaxAngle = L.tord * DEG; c.art.push_back(static_cast<JPH::TwoBodyConstraint*>(w.Create(*P, *E))); }
    c.deQui.push_back(s); M.sys->AddConstraint(c.art.back()); }
  for (int b = 0; b < NB_MATRICES; ++b) c.seg[size_t(b)] = uint8_t(segment(b, m));
  if (const M34& a = U.m[size_t(OS_ARME)]; !vivant && arme.modele >= 0 && std::fabs(a[0]) + std::fabs(a[4]) + std::fabs(a[8]) > 0.5f) {   // la main la tient encore un instant : elle bascule au bout du bras, puis les doigts s'ouvrent. Tête touchée, ils lâchent aussitôt
    Vec3 v, w; Monde::elanArme(U, v, w); if (Monde::Libre* q = M.naitre(Monde::cleArme(k, false), arme, a, v, w)) { q->tenue = tonus <= 0.01f ? 0.05f : 0.10f + 0.28f * std::min(1.f, tonus); q->la.pieds = bas; bi.SetUserData(q->b, 1); JPH::FixedConstraintSettings F; F.mAutoDetectPoint = true; const auto& L = M.sys->GetBodyLockInterfaceNoLock(); q->main = static_cast<JPH::TwoBodyConstraint*>(F.Create(*L.TryGetBody(c.b[MAI_D]), *L.TryGetBody(q->b))); M.sys->AddConstraint(q->main); entourer(&q->la, {a[3], a[7], a[11]}, 2.5f); } }
  c.la.pieds = bas; entourer(&c.la, A[PELVIS_], 8);
  // le coup : au segment le plus proche du point de contact, à cet endroit. C'est de là que le corps part
  int touche = BUSTE; Point plaie = A[BUSTE];
  if (coup.impulsion > 0) { const Point o = coup.ou + Point{float(M.ox), 0, float(M.oz)}, u = uni(coup.sens); int qui = BUSTE; float best = 1e9f; Point la; for (int s = 0; s < NB; ++s) for (int i = 0; i <= 8; ++i) { const Point q = A[size_t(s)] + (B[size_t(s)] - A[size_t(s)]) * (float(i) / 8), e = q - o; const float along = dot(e, u), d = norme(e - u * along) + 0.05f * std::fabs(along) - S[s].r * 0.5f; if (d < best) { best = d; qui = s; la = o + u * along; const Point r = la - q; if (norme(r) > S[s].r) la = q + uni(r) * S[s].r; } }
    touche = qui; plaie = la; const float frein = std::min(coup.impulsion, corps.segment(S[qui].part, qui <= BUSTE, qui == BUSTE) * 9); bi.AddImpulse(c.b[size_t(qui)], v3(u * frein), RVec3(v3(la))); if (coup.impulsion > frein && S[qui].parent >= 0) bi.AddImpulse(c.b[size_t(S[qui].parent)], v3(u * (coup.impulsion - frein)), RVec3(v3(A[size_t(qui)]))); }   // un avant-bras léger n'encaisse pas tout : le reste passe au bras
  // debout, frappé, et ses muscles répondent encore : il lutte
  c.q = {c.b[PELVIS_], c.b[BUSTE], c.b[TETE_], {c.b[CUI_G], c.b[CUI_D]}, {c.b[TIB_G], c.b[TIB_D]}, {c.b[PIE_G], c.b[PIE_D]}, {c.b[BRA_G], c.b[BRA_D]}, {c.b[MAI_G], c.b[MAI_D]}}; c.r0 = bas - 0.09f; c.r.h0 = float(bi.GetCenterOfMassPosition(c.b[PELVIS_]).GetY()) - c.r0; c.r.blesse = touche == TETE_ ? 1 : touche >= BRA_G ? 3 : touche >= CUI_D ? 5 : touche >= CUI_G ? 4 : 2;
  c.r.lutte = coup.impulsion > 0 && touche != TETE_ && tonus > 0.3f && c.r.h0 > 0.6f && norme(Point{coup.vitesse[0], coup.vitesse[1], coup.vitesse[2]}) < 0.1f;
  if (c.r.lutte && touche <= BUSTE) { const JPH::RMat44 T = bi.GetWorldTransform(c.b[BUSTE]).InversedRotationTranslation(); const Vec3 p = Vec3(T * RVec3(v3(plaie))); c.r.plaie = p; const auto d = [&](int g) { return (Vec3(bi.GetCenterOfMassPosition(c.q.main[g])) - v3(plaie)).Length(); }; c.r.main = d(0) < d(1) ? 0 : 1; }
  return true;
}
bool Ragdolls::tourne(uint32_t k) const { const auto i = m_->corps.find(k); if (i == m_->corps.end() || !i->second.melange) return false; for (const Point& p : i->second.plat) if (norme(p) > 0.5f) return true; return false; }
bool Ragdolls::ecrire(uint32_t k, const Modele& m, float* o, float part) {
  Monde& M = *m_; const auto it = M.corps.find(k); if (it == M.corps.end()) return false; Monde::Corps& c = it->second; c.image = M.image; std::array<M34, NB> D; for (int s = 0; s < NB; ++s) D[size_t(s)] = fois(M.pose(c, s), inv(c.t0[size_t(s)]));
  std::array<M34, NB_MATRICES> R; for (int b = 0; b < NB_MATRICES; ++b) { R[size_t(b)] = fois(D[c.seg[size_t(b)]], c.m0[size_t(b)]); R[size_t(b)][3] -= float(M.ox); R[size_t(b)][11] -= float(M.oz); }
  if (const auto q = M.armes.find(Monde::cleArme(k, false)); q != M.armes.end()) { q->second.image = M.image; M34 a = M.poseA(q->second); a[3] -= float(M.ox); a[11] -= float(M.oz); R[size_t(OS_ARME)] = a; }
  if (part >= 1) { std::memcpy(o, R.data(), sizeof(float) * 12 * NB_MATRICES); return true; }
  // il reprend la main : chaque os tourne vers sa pose, et les articulations se réenchaînent depuis le bassin, sans étirer un membre
  std::array<M34, NB_MATRICES> V; std::memcpy(V.data(), o, sizeof(float) * 12 * NB_MATRICES); std::array<JPH::Quat, NB_OS> X, Y; for (int b = 0; b < NB_OS; ++b) { const size_t i = size_t(b); X[i] = quat(R[i]); Y[i] = quat(V[i]); if (c.melange ? c.mx[i].Dot(X[i]) < 0 : false) X[i] = -X[i]; if (c.melange ? c.my[i].Dot(Y[i]) < 0 : X[i].Dot(Y[i]) < 0) Y[i] = -Y[i]; } c.mx = X; c.my = Y; c.melange = true;   // le sens choisi au départ est gardé : à un demi-tour près, le plus court changerait de côté en route
  const auto mele = [&](int b) { const JPH::Quat &x = X[size_t(b)], &y = Y[size_t(b)]; const float d = std::clamp(x.Dot(y), -0.9999f, 0.9999f), a = std::acos(d), n = std::sin(a); return mat(RVec3::sZero(), ((std::sin(a * part) / n) * x + (std::sin(a * (1 - part)) / n) * y).Normalized()); }; std::array<Point, NB_OS> art; std::array<M34, NB_OS> N;
  // entre deux poses posées au sol, le milieu peut passer dessous : chaque segment pivote à son articulation, du plus petit angle qui garde son bout sur le sol
  std::array<Point, NB_OS> plat{};
  const auto terre = [&](Point p) { return sol ? sol(p.x, p.z) : -1e9f; };
  // la hauteur exigée part de celle du corps mou et arrive à celle du clip : imposée d'un coup, elle faisait sauter un genou au départ et une main à l'arrivée
  const auto exige = [&](float bas, float yR, float yV) { return std::min(bas, std::min(yR, bas) * part + std::min(yV, bas) * (1 - part)); };
  const auto auDessus = [&](int b, Point j, M34& q) { int s = 0; while (s < NB && S[s].os != b) ++s; if (s == NB || b == BASSIN_) return; const bool main = b == MAIN_G || b == MAIN_D, pied = b == PIED_G || b == PIED_D; const Point r = m.repos.p[size_t(b)], l = main ? uni(r - m.repos.p[size_t(b - 1)]) * 0.16f : pied ? Point{0, 0.04f - r.y, 0.15f} : m.repos.p[size_t(S[s].bout)] - r;
    const Point d = sensDe(q, l); const float L = norme(d), sl = terre(j + d), bas = sl + exige(main || pied ? 0.02f : S[s].r * 0.8f, pt(R[size_t(b)], r + l).y - sl, pt(V[size_t(b)], r + l).y - sl), h = std::hypot(d.x, d.z); const bool suite = norme(c.plat[size_t(b)]) > 0.5f; const float doux = 0.6f * part * (1 - part), ec = d.y - (bas - j.y); if ((ec >= doux - 1e-4f && !suite) || L < 1e-3f) return; const float y = std::clamp(std::max(bas - j.y, d.y) + (std::fabs(ec) < doux ? (doux - std::fabs(ec)) * (doux - std::fabs(ec)) / (4 * doux) : 0.f), -0.9999f * L, 0.98f * L), H = std::sqrt(L * L - y * y); float tourne = 0; Point z = h > 0.02f ? Point{d.x / h, 0, d.z / h} : uni(Point{q[2], 0, q[10]}); if (const Point a = c.plat[size_t(b)]; norme(a) > 0.5f) { float w = std::atan2(a.z * z.x - a.x * z.z, dot(a, z)); if (std::fabs(w) > 1.8f && w * a.y < 0) w -= std::copysign(6.2831853f, w); const float tr = 0.12f + 0.15f * (1 - part) * (1 - part), suit = 0.25f + 0.75f * (1 - part) * (1 - part) * (1 - part) * (1 - part), fr = std::min({tr, std::sqrt(0.04f * std::fabs(w)), std::fabs(a.y) + 0.035f}), k = std::clamp(w * suit, -fr, fr);   /* fr : il s'élance, puis ralentit avant d'arriver, il ne bute pas ; s'il n'a pas fini quand le fondu s'éteint, il finit après (tourne) */ if (ec >= doux - 1e-4f && std::fabs(w) <= 0.03f) return; z = {a.x * std::cos(k) + a.z * std::sin(k), 0, a.z * std::cos(k) - a.x * std::sin(k)}; tourne = k; } plat[size_t(b)] = {z.x, tourne, z.z};   // un membre à la verticale n'a pas de côté : il garde le sien et tourne peu à peu, toujours dans le même sens (gardé en y) quand il passe par la verticale
    const JPH::Quat t = JPH::Quat::sFromTo(v3(d), Vec3(z.x * H, y, z.z * H)); q = mat(RVec3::sZero(), (t * quat(q)).Normalized()); };
  float leve = 0; for (int tour = 0; tour < 4; ++tour) { float creux = 0; for (int b = 0; b < NB_OS; ++b) { const Point r = m.repos.p[size_t(b)]; M34 q = mele(b); const int p = b ? m.a.parent[size_t(b)] : -1; Point j; if (p < 0) j = pt(R[size_t(b)], r) * part + pt(V[size_t(b)], r) * (1 - part); else { const Point l = r - m.repos.p[size_t(p)]; j = art[size_t(p)] + sensDe(N[size_t(p)], l); } if (b == BASSIN_) j.y = std::max(j.y, terre(j) + exige(0.10f, pt(R[0], r).y - terre(j), pt(V[0], r).y - terre(j))) + leve; if (b == EPAULE_G || b == EPAULE_D || b == BRAS_G_ || b == BRAS_D_) creux = std::max(creux, terre(j) + exige(0.05f, pt(R[size_t(b)], r).y - terre(j), pt(V[size_t(b)], r).y - terre(j)) - j.y); art[size_t(b)] = j; auDessus(b, j, q); const Point t = j - sensDe(q, r); q[3] = t.x; q[7] = t.y; q[11] = t.z; N[size_t(b)] = q; std::memcpy(o + b * 12, q.data(), 48); } if (creux <= 0.002f) break; leve += creux; } c.plat = plat;   // une épaule dans le sol : tout le corps roule un peu plus haut
  for (int b = NB_OS; b < NB_MATRICES; ++b) { const int s = c.seg[size_t(b)], os = S[s].os; const M34 r = fois(N[size_t(os)], fois(inv(V[size_t(os)]), V[size_t(b)])); std::memcpy(o + b * 12, r.data(), 48); } return true;
}
Ragdolls::Mesure Ragdolls::mesurer(uint32_t k) const {
  Mesure r; Monde& M = *m_; const auto it = M.corps.find(k); if (it == M.corps.end()) return r; Monde::Corps& c = it->second; const Modele& m = *c.m; std::array<M34, NB> T; for (int s = 0; s < NB; ++s) T[size_t(s)] = fois(M.pose(c, s), fois(inv(c.t0[size_t(s)]), c.m0[size_t(S[s].os)])); r.dort = c.gele; r.pas = c.r.pas; r.lutte = c.r.lutte && !c.r.tombe;
  for (int s = 1; s < NB; ++s) { const Point r0 = m.repos.p[size_t(S[s].os)], j = pt(T[size_t(s)], r0), j2 = pt(fois(M.pose(c, S[s].parent), inv(c.t0[size_t(S[s].parent)])), pt(c.m0[size_t(S[s].os)], r0)); r.separe = std::max(r.separe, norme(j - j2)); if (sol) r.sous = std::max(r.sous, sol(float(j.x - M.ox), float(j.z - M.oz)) - j.y);
    if (S[s].art != Art::Rotule) { const Point a = uni(j - pt(T[size_t(S[s].parent)], m.repos.p[size_t(S[S[s].parent].os)])), b = uni(pt(T[size_t(s)], m.repos.p[size_t(S[s].bout)]) - j), x = sensDe(M.pose(c, S[s].parent), c.plier[size_t(s)]); const float an = std::atan2(dot(vect(a, b), x), dot(a, b)) / DEG; (S[s].art == Art::Genou ? r.genou : r.coude) = std::max(S[s].art == Art::Genou ? r.genou : r.coude, an); r.envers = std::max(r.envers, -an); } }
  if (!c.gele) for (BodyID b : c.b) r.vite = std::max(r.vite, M.bi().GetLinearVelocity(b).Length()); return r;
}

// ---- armes
bool Ragdolls::formeArme(int k) const { return m_->formesA.count(k); }
void Ragdolls::formerArme(int k, const std::vector<Point>& T) {   // des tranches le long du canon, chacune enveloppée : la crosse, la poignée et le chargeur dépassent comme les vrais
  m_->init(); auto& forme = m_->formesA[k]; float z0 = 1e9f, z1 = -1e9f; for (const Point& p : T) { z0 = std::min(z0, p.z); z1 = std::max(z1, p.z); } if (z1 - z0 < 0.05f) return; const int N = std::clamp(int((z1 - z0) / 0.11f), 2, 12); const float l = (z1 - z0) / float(N); std::vector<std::set<std::array<int, 3>>> C(static_cast<size_t>(N));
  const auto mettre = [&](int n, Point p) { if (n >= 0 && n < N) C[size_t(n)].insert({int(std::lround(p.x * 250)), int(std::lround(p.y * 250)), int(std::lround(p.z * 250))}); };   // grille de 4 mm
  for (size_t i = 0; i + 2 < T.size(); i += 3) for (int e = 0; e < 3; ++e) { const Point a = T[i + size_t(e)], b = T[i + size_t((e + 1) % 3)]; mettre(std::min(N - 1, int((a.z - z0) / l)), a); const float u0 = (a.z - z0) / l, u1 = (b.z - z0) / l; for (int n = int(std::ceil(std::min(u0, u1))); float(n) <= std::max(u0, u1); ++n) if (std::fabs(u1 - u0) > 1e-4f) { const Point p = a + (b - a) * ((float(n) - u0) / (u1 - u0)); mettre(n - 1, p); mettre(n, p); } }
  auto& bords = m_->bordsA[k]; JPH::StaticCompoundShapeSettings S; int n = 0; for (const auto& c : C) { JPH::Array<Vec3> P; for (const auto& q : c) P.push_back(Vec3(float(q[0]), float(q[1]), float(q[2])) / 250.f); if (P.size() < 4) continue; for (int e = 0; e < 8; ++e) { const Vec3 u(std::cos(float(e) * PI_ / 4), std::sin(float(e) * PI_ / 4), 0); for (const float s : {-0.5f, 0.5f}) { const Vec3 w = u + Vec3(0, 0, s); auto best = P[0]; for (const Vec3& x : P) if (x.Dot(w) > best.Dot(w)) best = x; bords.push_back(best); } } JPH::ConvexHullShapeSettings h(P, 0.003f); h.mMaxConvexRadius = 0.003f; if (auto f = h.Create(); !f.HasError()) { S.AddShape(Vec3::sZero(), JPH::Quat::sIdentity(), f.Get()); ++n; } }
  if (n > 1) if (auto f = S.Create(); !f.HasError()) forme = f.Get(); if (!forme) forme = new JPH::RotatedTranslatedShape(Vec3(0, 0, (z0 + z1) * 0.5f), JPH::Quat::sIdentity(), new JPH::BoxShape(Vec3(0.022f, 0.05f, (z1 - z0) * 0.5f), 0.01f));
}
bool Ragdolls::armeLibre(uint32_t id, const Arme& A, uint32_t homme, const Point& ou, float cap, bool fraiche, float* m) {
  Monde& M = *m_; const uint64_t k = Monde::cleArme(id, true); auto it = M.armes.find(k); if (it == M.armes.end()) { if (!formeArme(A.modele)) return false; M.init();
    Monde::Libre* a = nullptr; if (const auto u = M.vus.find(homme); fraiche && u != M.vus.end() && u->second.image + 2 >= M.image && u->second.n > 0) { const M34& t = u->second.m[size_t(OS_ARME)]; if (std::fabs(t[0]) + std::fabs(t[4]) + std::fabs(t[8]) > 0.5f) { Vec3 v, w; Monde::elanArme(u->second, v, w);
      // les deux mains ne lâchent pas ensemble : la blessée cède d'abord, l'arme pivote sur l'autre, plus ou moins vite selon sa longueur et son centre de gravité. Il l'écarte de sa jambe
      if (const auto f = M.formesA.find(A.modele); f != M.formesA.end() && f->second) { const float h = float((id * 2654435761u) >> 16 & 255) / 255, l = f->second->GetLocalBounds().GetSize().GetZ(), d = f->second->GetCenterOfMass().GetZ() - (id & 1 ? 0.30f : 0.f), ta = 0.10f + 0.08f * h, om = std::clamp(9.81f * d / (l * l / 12 + d * d) * ta, -4.f, 4.f); const auto axe = [&](int c) { return Vec3(t[size_t(c)], t[size_t(4 + c)], t[size_t(8 + c)]).NormalizedOr(Vec3::sAxisY()); }; w += axe(0) * om + axe(2) * (0.8f - 2.4f * h); v += axe(0) * -(0.65f + 0.35f * h) + axe(2) * (0.15f + 0.3f * h) + Vec3(0, -std::fabs(om * d), 0); }
      if ((a = M.naitre(k, A, t, v, w))) M.bi().SetUserData(a->b, 1); } }
    if (!a) { const JPH::Quat q = JPH::Quat::sRotation(Vec3::sAxisY(), cap + 0.9f - 0.45f * float(id * 7 % 5)) * JPH::Quat::sRotation(Vec3::sAxisZ(), PI_ * (id & 1 ? 0.5f : -0.5f)); a = M.naitre(k, A, mat(RVec3(float(ou.x + M.ox), ou.y + 0.07f, float(ou.z + M.oz)), q), Vec3::sZero(), Vec3::sZero()); }   // déjà par terre quand on la découvre : couchée sur le flanc
    if (!a) return false; a->la.pieds = ou.y; const M34 t = M.poseA(*a); entourer(&a->la, {t[3], t[7], t[11]}, 2.5f); it = M.armes.find(k); }
  it->second.image = M.image; M34 t = M.poseA(it->second); t[3] -= float(M.ox); t[11] -= float(M.oz); std::memcpy(m, t.data(), sizeof(float) * 12); return true;
}
bool Ragdolls::armeQuittee(uint32_t k) const { const auto i = m_->armes.find(Monde::cleArme(k, false)); return i != m_->armes.end() && !i->second.main; }
Ragdolls::MesureArme Ragdolls::mesurerArme(uint32_t k, bool libre) const { MesureArme r; const auto i = m_->armes.find(Monde::cleArme(k, libre)); if (i == m_->armes.end()) return r; const Monde::Libre& a = i->second; r.la = true; r.tenue = a.main != nullptr; r.dort = a.gele; if (!a.gele) { r.vite = m_->bi().GetLinearVelocity(a.b).Length(); r.tourne = m_->bi().GetAngularVelocity(a.b).Length(); } return r; }
