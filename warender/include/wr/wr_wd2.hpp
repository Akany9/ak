// wr_wd2 : lecture des archives .fat / .dat de Watch Dogs 2 (« 5TAF », version 11). Outil HORS LIGNE.
// Le contenu des animations (.mab) n'est PAS décodé : voir LISEZMOI.md.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace wr::wd2 {
struct Entree { uint64_t nom = 0, position = 0; uint32_t stocke = 0, taille = 0; bool compresse = false; };   // octets dans le .dat, octets décompressés
uint64_t hacher(std::string chemin);                                       // FNV-1 64 bits du chemin en minuscules avec « \ », trois bits hauts fixés
bool lireFat(std::span<const uint8_t> fat, std::vector<Entree>& e, std::string& err);   // triées par nom, comme dans le fichier
const Entree* trouver(const std::vector<Entree>& e, uint64_t nom);
bool decompresser(std::span<const uint8_t> src, size_t taille, std::vector<uint8_t>& dst);   // LZ4LW ; faux si la taille finale n'est pas exacte

// .mab : en-tête seul. Le bas de l'en-tête et les pistes ne sont pas interprétés.
struct EnteteMab { float duree = 0, fps = 0; int images = 0; };            // s ; images = duree × fps + 1 (entier à 0,01 près sur les 51 fichiers lus)
bool lireEnteteMab(std::span<const uint8_t> mab, EnteteMab& e, std::string& err);

// Ce que dit le nom d'un franchissement (« vaultover » ) ; faux pour tout autre nom. 0 cm : non précisé. Allures : idle, jog, sprint.
struct NomFranchissement { std::string nom, entree, sortie, variante, posture, arme; int obstacleCm = 0, descenteCm = 0; };
bool lireNomFranchissement(const std::string& chemin, NomFranchissement& n);
}  // namespace wr::wd2
