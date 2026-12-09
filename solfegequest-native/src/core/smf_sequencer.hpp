// Lecteur de fichiers MIDI standard (SMF format 0 et 1) pour le séquenceur à l'échantillon près.
//   - chunks MThd (format, nombre de pistes, division en ticks par noire) et MTrk (quantités de longueur variable,
//     statut courant « running status », méta-événements, SysEx ignorés) ;
//   - événements de canal conservés avec leur piste d'origine : 0x80 NoteOff, 0x90 NoteOn (vélocité 0 = NoteOff),
//     0xB0 Control Change, 0xC0 Program Change, 0xE0 Pitch Bend ; tri stable par tick, NoteOff avant le reste sur
//     un même tick (une note répétée ne se coupe pas elle-même) ;
//   - carte des tempos (méta 0x51, µs par noire), chiffrages (0x58), armures (0x59, −7…+7, majeur / mineur) ;
//   - chaque tick converti en position d'échantillon exacte (uint64_t) à la fréquence du moteur, en intégrant
//     tous les changements de tempo intermédiaires.
// Aucune dépendance ; l'analyse alloue (chargement, fil de l'interface), la lecture côté audio n'alloue pas.
// Testé par tests/midi_theory.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace audio::midi {

struct MidiEvent {
    uint64_t tick = 0;
    uint64_t samplePos = 0;
    uint8_t status = 0, data1 = 0, data2 = 0;
    uint8_t track = 0;
    uint8_t type() const noexcept { return status & 0xF0u; }
    uint8_t channel() const noexcept { return status & 0x0Fu; }
    bool isNoteOn() const noexcept { return type() == 0x90u && data2 > 0; }
    bool isNoteOff() const noexcept { return type() == 0x80u || (type() == 0x90u && data2 == 0); }
};
struct TempoEvent { uint64_t tick = 0; uint32_t usPerQuarter = 500000; uint64_t samplePos = 0; };
struct TimeSignatureEvent { uint64_t tick = 0; uint8_t numerator = 4, denominator = 4; };
struct KeySignatureEvent { uint64_t tick = 0; int8_t sharpsFlats = 0; bool minor = false; };

class SmfSequence {
public:
    uint16_t format = 0, tpq = 480;
    uint16_t trackCount = 0;
    double sampleRate = 48000;
    std::vector<MidiEvent> events;
    std::vector<TempoEvent> tempos;              // toujours au moins une entrée (tick 0)
    std::vector<TimeSignatureEvent> timeSigs;    // idem
    std::vector<KeySignatureEvent> keySigs;      // idem
    std::vector<std::string> trackNames;
    uint64_t lengthTicks = 0, lengthSamples = 0;
    std::string error;

    bool ok() const noexcept { return error.empty(); }

    // Position d'échantillon d'un tick (carte des tempos intégrée). Sans allocation.
    uint64_t tickToSample(uint64_t tick) const noexcept {
        const TempoEvent* t = &tempos.front();
        for (const auto& x : tempos) {
            if (x.tick > tick) break;
            t = &x;
        }
        // samples = base + (tick − t.tick) · µs/noire / tpq · rate / 1e6, calcul exact en entier 128 bits simulé
        long double s = (long double)(tick - t->tick) * (long double)t->usPerQuarter * (long double)sampleRate / ((long double)tpq * 1e6L);
        return t->samplePos + (uint64_t)(s + 0.5L);
    }
    // Tick (fractionnaire) d'une position d'échantillon. Sans allocation.
    double sampleToTick(double sample) const noexcept {
        const TempoEvent* t = &tempos.front();
        for (const auto& x : tempos) {
            if (double(x.samplePos) > sample) break;
            t = &x;
        }
        return double(t->tick) + (sample - double(t->samplePos)) * double(tpq) * 1e6 / (double(t->usPerQuarter) * sampleRate);
    }
    // Premier événement dont la position est ≥ sample (pour repositionner la lecture : boucle, saut).
    size_t indexAtSample(uint64_t sample) const noexcept {
        auto it = std::lower_bound(events.begin(), events.end(), sample, [](const MidiEvent& e, uint64_t s) { return e.samplePos < s; });
        return size_t(it - events.begin());
    }
    int8_t keyAtTick(uint64_t tick) const noexcept {
        int8_t k = keySigs.front().sharpsFlats;
        for (const auto& x : keySigs) {
            if (x.tick > tick) break;
            k = x.sharpsFlats;
        }
        return k;
    }
    // Programme General MIDI de départ de chaque canal (−1 : aucun avant la première note).
    std::array<int, 16> initialPrograms() const {
        std::array<int, 16> p;
        p.fill(-1);
        std::array<bool, 16> played{};
        for (const auto& e : events) {
            uint8_t c = e.channel();
            if (e.type() == 0xC0u && !played[c] && p[c] < 0) p[c] = e.data1;
            if (e.isNoteOn()) played[c] = true;
        }
        return p;
    }

    static SmfSequence parse(std::span<const uint8_t> d, double sampleRate) {
        SmfSequence S;
        S.sampleRate = sampleRate > 0 ? sampleRate : 48000;
        size_t p = 0;
        auto u32 = [&](size_t at) -> uint32_t { return at + 4 <= d.size() ? (uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 | uint32_t(d[at + 2]) << 8 | d[at + 3]) : 0u; };
        auto u16 = [&](size_t at) -> uint16_t { return at + 2 <= d.size() ? uint16_t(d[at] << 8 | d[at + 1]) : uint16_t(0); };
        auto is = [&](size_t at, const char* tag) { return at + 4 <= d.size() && std::equal(d.begin() + std::ptrdiff_t(at), d.begin() + std::ptrdiff_t(at + 4), tag); };
        if (d.size() > 20 && is(0, "RIFF") && is(8, "RMID")) p = 20;   // enveloppe RIFF « RMID »
        if (!is(p, "MThd")) { S.error = "pas un fichier MIDI (MThd absent)"; S.finish(); return S; }
        uint32_t hl = u32(p + 4);
        S.format = u16(p + 8);
        S.trackCount = u16(p + 10);
        uint16_t div = u16(p + 12);
        if (S.format > 2) { S.error = "format SMF inconnu"; S.finish(); return S; }
        if (div & 0x8000u) { S.error = "division SMPTE non gérée"; S.finish(); return S; }
        S.tpq = div ? div : 480;
        p += 8 + hl;
        S.trackNames.assign(S.trackCount, std::string());
        for (uint16_t t = 0; t < S.trackCount && p + 8 <= d.size();) {
            uint32_t len = u32(p + 4);
            if (!is(p, "MTrk")) { p += 8 + size_t(len); continue; }   // chunk inconnu : ignoré
            size_t q = p + 8, end = std::min(d.size(), q + len);
            S.readTrack(d, q, end, uint8_t(std::min<int>(t, 255)));
            p = end;
            ++t;
        }
        S.finish();
        return S;
    }

private:
    void readTrack(std::span<const uint8_t> d, size_t q, size_t end, uint8_t track) {
        uint64_t tick = 0;
        uint8_t running = 0;
        auto vlq = [&](uint64_t& v) {
            v = 0;
            for (int i = 0; i < 4 && q < end; ++i) {
                uint8_t b = d[q++];
                v = (v << 7) | (b & 0x7Fu);
                if (!(b & 0x80u)) return true;
            }
            return false;
        };
        while (q < end) {
            uint64_t delta;
            if (!vlq(delta)) break;
            tick += delta;
            if (q >= end) break;
            uint8_t b = d[q];
            if (b == 0xFF) {   // méta-événement
                if (q + 2 > end) break;
                uint8_t type = d[q + 1];
                q += 2;
                uint64_t len;
                if (!vlq(len) || q + len > end) break;
                const uint8_t* m = d.data() + q;
                if (type == 0x51 && len >= 3) tempos.push_back({tick, uint32_t(m[0]) << 16 | uint32_t(m[1]) << 8 | m[2], 0});
                else if (type == 0x58 && len >= 2) timeSigs.push_back({tick, std::max<uint8_t>(1, m[0]), uint8_t(1u << std::min<uint8_t>(m[1], 6))});
                else if (type == 0x59 && len >= 2) keySigs.push_back({tick, int8_t(std::clamp<int>(int8_t(m[0]), -7, 7)), m[1] != 0});
                else if (type == 0x03 && track < trackNames.size() && trackNames[track].empty()) trackNames[track].assign(reinterpret_cast<const char*>(m), size_t(len));
                else if (type == 0x2F) { q += size_t(len); break; }
                q += size_t(len);
                running = 0;   // un méta-événement annule le statut courant
                continue;
            }
            if (b == 0xF0 || b == 0xF7) {   // SysEx : ignoré
                ++q;
                uint64_t len;
                if (!vlq(len) || q + len > end) break;
                q += size_t(len);
                running = 0;
                continue;
            }
            uint8_t st;
            if (b & 0x80u) { st = b; ++q; running = st; }
            else if (running) st = running;   // statut courant : les données suivent directement
            else { ++q; continue; }           // octet de données orphelin
            uint8_t ty = st & 0xF0u;
            int nData = (ty == 0xC0u || ty == 0xD0u) ? 1 : 2;
            if (q + size_t(nData) > end) break;
            uint8_t a = d[q] & 0x7Fu, c = nData == 2 ? (d[q + 1] & 0x7Fu) : 0;
            q += size_t(nData);
            if (ty == 0x80u || ty == 0x90u || ty == 0xB0u || ty == 0xC0u || ty == 0xE0u) events.push_back({tick, 0, st, a, c, track});
        }
    }
    static int rank(const MidiEvent& e) { return e.isNoteOff() ? 0 : e.isNoteOn() ? 2 : 1; }
    void finish() {
        auto byTick = [](const auto& a, const auto& b) { return a.tick < b.tick; };
        std::stable_sort(tempos.begin(), tempos.end(), byTick);
        std::stable_sort(timeSigs.begin(), timeSigs.end(), byTick);
        std::stable_sort(keySigs.begin(), keySigs.end(), byTick);
        if (tempos.empty() || tempos.front().tick > 0) tempos.insert(tempos.begin(), TempoEvent{0, 500000, 0});
        if (timeSigs.empty() || timeSigs.front().tick > 0) timeSigs.insert(timeSigs.begin(), TimeSignatureEvent{0, 4, 4});
        if (keySigs.empty() || keySigs.front().tick > 0) keySigs.insert(keySigs.begin(), KeySignatureEvent{0, 0, false});
        // positions d'échantillon des changements de tempo (intégration exacte)
        for (size_t i = 1; i < tempos.size(); ++i) {
            const TempoEvent& a = tempos[i - 1];
            long double s = (long double)(tempos[i].tick - a.tick) * a.usPerQuarter * (long double)sampleRate / ((long double)tpq * 1e6L);
            tempos[i].samplePos = a.samplePos + (uint64_t)(s + 0.5L);
        }
        std::stable_sort(events.begin(), events.end(), [](const MidiEvent& a, const MidiEvent& b) {
            if (a.tick != b.tick) return a.tick < b.tick;
            return rank(a) < rank(b);
        });
        lengthTicks = 0;
        for (auto& e : events) {
            e.samplePos = tickToSample(e.tick);
            lengthTicks = std::max(lengthTicks, e.tick);
        }
        lengthSamples = tickToSample(lengthTicks);
    }
};

}  // namespace audio::midi
