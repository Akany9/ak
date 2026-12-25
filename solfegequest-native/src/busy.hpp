// Écran de chargement des opérations longues (transcription audio → notes, reconnaissance de partition, import audio,
// conversions) : le calcul tourne sur un fil séparé pendant qu'un écran animé (icône, étape, progression) couvre
// l'interface ; la suite (modification du projet) est appliquée sur le fil principal une fois le calcul fini.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>

namespace sq::busy {

struct Progress {
    std::atomic<float> value{-1.f};   // 0..1 ; < 0 : durée inconnue (animation indéterminée)
    std::atomic<bool> cancel{false};  // demandé par le bouton « Annuler »
    void step(const std::string& s) { std::lock_guard<std::mutex> l(mu_); step_ = s; }
    std::string stepText() { std::lock_guard<std::mutex> l(mu_); return step_; }

private:
    std::mutex mu_;
    std::string step_;
};

// work : fil séparé (ne touche pas au projet ni à l'interface) ; done : fil principal, après work
void run(const std::string& title, std::function<void(Progress&)> work, std::function<void()> done = {}, bool cancellable = false);
bool active();
inline bool syncMode = false;   // tests automatiques : calcul immédiat, sans fil ni écran
void frame();      // à chaque cadre, en dernier : dessine l'écran et termine l'opération
void shutdown();   // attend la fin du fil en cours (fermeture)

}  // namespace sq::busy
