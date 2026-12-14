// Patch index for the 990 Nord Wave programs (generated from the Kontakt .nki files)
#pragma once
#include <string>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <cmath>

extern const unsigned char kWaveIndexData[];
extern const unsigned int  kWaveIndexSize;

struct WaveZone {
    int lk, hk, lv, hv, root;
    float tune, vol, pan;
    unsigned long long off, bytes;
    int ch, sr, bits;
    long loopStart, loopLen, ss, se;
};

struct WavePatch {
    std::string file, name;
    int bank, num;            // bank 0..7, num 0..127
    float vol, pbRange, velInt;
    float att, hold, dec, sus, rel;   // ms / level
    bool lpOn; float lpCut, lpRes;    // normalized Kontakt values
    bool hpOn; float hpCut;
    std::vector<WaveZone> zones;
};

struct WaveIndex {
    std::vector<std::string> bankFolders;
    std::vector<WavePatch> patches;

    static const WaveIndex& get() {
        static WaveIndex idx;
        return idx;
    }

    int bankOf(int p) const { return p >= 0 && p < (int)patches.size() ? patches[p].bank : 0; }
    int count() const { return (int)patches.size(); }
    int firstOfBank(int b) const {
        for (int i = 0; i < count(); ++i) if (patches[i].bank == b) return i;
        return 0;
    }
    int bankSize(int b) const {
        int n = 0; for (auto& p : patches) if (p.bank == b) ++n; return n;
    }

    // Kontakt filter cutoff (normalized) -> Hz, as displayed by Kontakt
    static float lpHz(float norm) {
        static const double t[11] = {43.6,91.2,179.3,342.2,642.9,1200,2200,4000,7200,12600,21800};
        return interp(t, norm);
    }
    static float hpHz(float norm) {
        static const double t[11] = {36.1,75.5,148.5,283.4,532.5,990.3,1800,3300,5900,10500,18100};
        return interp(t, norm);
    }

private:
    static float interp(const double* t, float norm) {
        if (norm < 0) norm = 0; if (norm > 1) norm = 1;
        double pos = norm * 10.0; int i = (int)pos; if (i > 9) i = 9;
        return (float)(t[i] * std::pow(t[i+1] / t[i], pos - i));
    }

    WaveIndex() {
        std::string text((const char*)kWaveIndexData, kWaveIndexSize);
        size_t pos = 0;
        std::vector<std::string> f;
        int bank = -1, num = 0;
        while (pos < text.size()) {
            size_t e = text.find('\n', pos); if (e == std::string::npos) e = text.size();
            std::string line = text.substr(pos, e - pos); pos = e + 1;
            f.clear(); size_t s = 0;
            for (;;) { size_t t = line.find('\t', s); f.push_back(line.substr(s, t == std::string::npos ? std::string::npos : t - s)); if (t == std::string::npos) break; s = t + 1; }
            if (f.empty()) continue;
            auto F = [&](size_t i) { return i < f.size() ? (float)std::atof(f[i].c_str()) : 0.f; };
            auto L = [&](size_t i) { return i < f.size() ? std::atoll(f[i].c_str()) : 0LL; };
            if (f[0] == "B" && f.size() >= 2) { bankFolders.push_back(f[1]); ++bank; num = 0; }
            else if (f[0] == "P" && f.size() >= 16) {
                WavePatch p;
                p.file = f[1]; p.name = f[2]; p.bank = bank; p.num = num++;
                p.vol = F(3); p.pbRange = F(4); if (p.pbRange <= 0.f) p.pbRange = 2.f;
                p.velInt = F(5);
                p.att = F(6); p.hold = F(7); p.dec = F(8); p.sus = F(9); p.rel = F(10);
                p.lpOn = f[11] == "1"; p.lpCut = F(12); p.lpRes = F(13);
                p.hpOn = f[14] == "1"; p.hpCut = F(15);
                patches.push_back(p);
            }
            else if (f[0] == "Z" && f.size() >= 18 && !patches.empty()) {
                WaveZone z;
                z.lk = (int)L(1); z.hk = (int)L(2); z.lv = (int)L(3); z.hv = (int)L(4); z.root = (int)L(5);
                z.tune = F(6); z.vol = F(7); z.pan = F(8);
                z.off = (unsigned long long)L(9); z.bytes = (unsigned long long)L(10);
                z.ch = (int)L(11); z.sr = (int)L(12); z.bits = (int)L(13);
                z.loopStart = (long)L(14); z.loopLen = (long)L(15); z.ss = (long)L(16); z.se = (long)L(17);
                patches.back().zones.push_back(z);
            }
        }
    }
};

// ---- helpers for relative knobs (shared by DSP and UI so the display matches the sound) ----
namespace wp {
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
// time in ms <-> 0..1 log position (0 ms .. 30 s)
inline float timeToPos(float ms) { return std::log10(1.f + clampf(ms, 0.f, 30000.f)) / std::log10(30001.f); }
inline float posToTime(float p) { return std::pow(10.f, clampf(p, 0.f, 1.f) * std::log10(30001.f)) - 1.f; }
inline float effTime(float progMs, float knob) { return knob == 0.f ? progMs : posToTime(timeToPos(progMs) + knob * 0.6f); }
inline float effSus(float prog, float knob) { return clampf(prog + knob, 0.f, 1.f); }
inline float effCut(float prog, float knob) { return clampf(prog + knob * 0.6f, 0.f, 1.f); }
inline float effVel(float prog, float knob) { return clampf(prog + knob, 0.f, 1.f); }
inline float volGain(float v) { return 2.f * v * v; }               // 0.7071 = 0 dB
inline float delayMs(float v) { return 20.f + 1480.f * v * v; }
}
