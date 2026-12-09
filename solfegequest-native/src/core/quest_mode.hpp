// Mode pédagogique « Wait-for-Note » (déchiffrage pas à pas) :
//   buildStepGroups — au chargement (fil de l'interface) : regroupe les NoteOn des pistes à travailler en
//                     « attaques » (notes commencées à moins de 35 ms de la première, tolérance d'un accord plaqué) ;
//   WaitForNote     — dans le fil audio, sans allocation : le séquenceur s'arrête au groupe suivant
//                     (waitingForInput), l'élève joue ; dès que toutes les notes attendues sont tenues ensemble
//                     (et aucune fausse note du pas), le pas est validé et la lecture repart. Statistiques : notes
//                     justes, fausses notes, temps de réaction moyen.
// Testé par tests/midi_theory.cpp.
#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <vector>

#include "smf_sequencer.hpp"

namespace audio::quest {

struct NoteMask {
    std::array<uint64_t, 2> w{};
    void set(uint8_t n) noexcept { w[n >> 6] |= 1ull << (n & 63); }
    void clear(uint8_t n) noexcept { w[n >> 6] &= ~(1ull << (n & 63)); }
    bool has(uint8_t n) const noexcept { return (w[n >> 6] >> (n & 63)) & 1ull; }
    bool empty() const noexcept { return !w[0] && !w[1]; }
    int count() const noexcept { return std::popcount(w[0]) + std::popcount(w[1]); }
    bool containsAll(const NoteMask& o) const noexcept { return (o.w[0] & ~w[0]) == 0 && (o.w[1] & ~w[1]) == 0; }
    bool intersects(const NoteMask& o) const noexcept { return (o.w[0] & w[0]) || (o.w[1] & w[1]); }
    NoteMask operator&(const NoteMask& o) const noexcept { return {{w[0] & o.w[0], w[1] & o.w[1]}}; }
    bool operator==(const NoteMask&) const = default;
};

struct StepGroup {
    uint64_t samplePos = 0;   // position de la première attaque du groupe
    uint64_t tick = 0;
    NoteMask notes;           // notes à jouer
};

// trackMask : bit i = piste i travaillée (0 = toutes) ; windowMs : tolérance d'accord plaqué.
inline std::vector<StepGroup> buildStepGroups(const midi::SmfSequence& seq, uint64_t trackMask = 0, double windowMs = 35.0) {
    std::vector<StepGroup> g;
    const uint64_t win = uint64_t(windowMs * 1e-3 * seq.sampleRate + 0.5);
    for (const auto& e : seq.events) {
        if (!e.isNoteOn()) continue;
        if (trackMask && !((trackMask >> std::min<int>(e.track, 63)) & 1ull)) continue;
        if (g.empty() || e.samplePos > g.back().samplePos + win) g.push_back({e.samplePos, e.tick, {}});
        g.back().notes.set(e.data1);
    }
    return g;
}

struct QuestStats {
    uint32_t correctNotes = 0, wrongNotes = 0, stepsDone = 0;
    double reactionSumMs = 0;
    double meanReactionMs() const noexcept { return stepsDone ? reactionSumMs / stepsDone : 0; }
    double accuracy() const noexcept { uint32_t t = correctNotes + wrongNotes; return t ? double(correctNotes) / t : 1.0; }
};

class WaitForNote {
public:
    void setGroups(std::span<const StepGroup> g) noexcept { groups_ = g; reset(); }
    void reset() noexcept {
        idx_ = 0;
        waiting_ = false;
        held_ = {};
        wrong_ = {};
        got_ = {};
        stats_ = {};
    }
    // Repositionnement (boucle A–B, saut) : premier groupe à partir de cette position.
    void seek(uint64_t samplePos) noexcept {
        size_t i = 0;
        while (i < groups_.size() && groups_[i].samplePos < samplePos) ++i;
        idx_ = i;
        waiting_ = false;
        got_ = {};
        wrong_ = {};
    }
    // Le séquenceur veut avancer jusqu'à `to` : renvoie la position où il doit s'arrêter (to s'il n'y a pas de
    // groupe à jouer avant), et passe en attente au besoin (startFrame : horloge du moteur, pour le temps de réaction).
    uint64_t limit(uint64_t to, uint64_t startFrame) noexcept {
        if (idx_ >= groups_.size()) return to;
        if (waiting_) return groups_[idx_].samplePos;
        if (groups_[idx_].samplePos <= to) {
            waiting_ = true;
            waitFrame_ = startFrame;
            got_ = held_ & groups_[idx_].notes;   // notes déjà tenues (accord lié au précédent)
            counted_ = {};
            wrong_ = {};
            return groups_[idx_].samplePos;
        }
        return to;
    }
    // Entrées de l'élève (MIDI In, clavier, souris). Renvoie true quand le pas vient d'être validé.
    bool noteOn(uint8_t n, uint64_t frame, double rate) noexcept {
        held_.set(n);
        if (!waiting_ || idx_ >= groups_.size()) return false;
        const NoteMask& exp = groups_[idx_].notes;
        if (exp.has(n)) {
            if (!counted_.has(n)) ++stats_.correctNotes;   // une note juste compte une fois par pas
            counted_.set(n);
            got_.set(n);
        } else {
            ++stats_.wrongNotes;
            wrong_.set(n);
        }
        return check(frame, rate);
    }
    void noteOff(uint8_t n) noexcept {
        held_.clear(n);
        wrong_.clear(n);
        got_.clear(n);   // la note attendue doit être tenue au moment où l'accord est complet
    }

    bool waitingForInput() const noexcept { return waiting_; }
    size_t stepIndex() const noexcept { return idx_; }
    size_t stepCount() const noexcept { return groups_.size(); }
    const NoteMask* expected() const noexcept { return waiting_ && idx_ < groups_.size() ? &groups_[idx_].notes : nullptr; }
    const NoteMask& held() const noexcept { return held_; }
    const NoteMask& wrongHeld() const noexcept { return wrong_; }
    const QuestStats& stats() const noexcept { return stats_; }

private:
    bool check(uint64_t frame, double rate) noexcept {
        const NoteMask& exp = groups_[idx_].notes;
        if (!held_.containsAll(exp) || wrong_.intersects(held_)) return false;
        stats_.reactionSumMs += double(frame - waitFrame_) * 1000.0 / rate;
        ++stats_.stepsDone;
        ++idx_;
        waiting_ = false;
        got_ = {};
        wrong_ = {};
        return true;
    }
    std::span<const StepGroup> groups_{};
    size_t idx_ = 0;
    bool waiting_ = false;
    uint64_t waitFrame_ = 0;
    NoteMask held_, wrong_, got_, counted_;
    QuestStats stats_;
};

}  // namespace audio::quest
