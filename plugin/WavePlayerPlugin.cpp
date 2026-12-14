// Wave Player — plays the Nord Wave Kontakt-monolith library directly from the .nki files.
#include "DistrhoPlugin.hpp"
#include "DistrhoPluginUtils.hpp"
#include "WaveIndex.hpp"

#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>

#ifdef _WIN32
# define WIN32_LEAN_AND_MEAN
# include <windows.h>
#else
# include <sys/stat.h>
#endif

START_NAMESPACE_DISTRHO

// ------------------------------------------------------------------ file helpers (UTF-8 paths)
static FILE* openUtf8(const std::string& path)
{
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    return _wfopen(w.c_str(), L"rb");
#else
    return std::fopen(path.c_str(), "rb");
#endif
}

static bool seekTo(FILE* f, unsigned long long off)
{
#ifdef _WIN32
    return _fseeki64(f, (long long)off, SEEK_SET) == 0;
#else
    return fseeko(f, (off_t)off, SEEK_SET) == 0;
#endif
}

static std::string joinPath(const std::string& a, const std::string& b)
{
    if (a.empty()) return b;
    char last = a.back();
    if (last == '/' || last == '\\') return a + b;
#ifdef _WIN32
    return a + "\\" + b;
#else
    return a + "/" + b;
#endif
}

static bool fileExists(const std::string& p)
{
    if (FILE* f = openUtf8(p)) { std::fclose(f); return true; }
    return false;
}

// A folder is the library if it holds Bank-01/<first patch file>
static bool isLibraryRoot(const std::string& root)
{
    const WaveIndex& idx = WaveIndex::get();
    if (root.empty() || idx.patches.empty()) return false;
    return fileExists(joinPath(joinPath(root, idx.bankFolders[0]), idx.patches[0].file));
}

static std::string configFilePath()
{
#ifdef _WIN32
    const char* app = std::getenv("APPDATA");
    if (!app) return std::string();
    std::string dir = joinPath(app, "WavePlayer");
    CreateDirectoryA(dir.c_str(), nullptr);
    return joinPath(dir, "library.txt");
#else
    const char* home = std::getenv("HOME");
    if (!home) return std::string();
    std::string dir = joinPath(home, ".config/WavePlayer");
    mkdir(joinPath(home, ".config").c_str(), 0755);
    mkdir(dir.c_str(), 0755);
    return joinPath(dir, "library.txt");
#endif
}

static std::string readConfig()
{
    std::string p = configFilePath();
    if (p.empty()) return std::string();
    FILE* f = openUtf8(p);
    if (!f) return std::string();
    char buf[2048] = {}; size_t n = std::fread(buf, 1, sizeof(buf) - 1, f); std::fclose(f);
    std::string s(buf, n);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

static void writeConfig(const std::string& root)
{
    std::string p = configFilePath();
    if (p.empty()) return;
#ifdef _WIN32
    int n = MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, nullptr, 0);
    std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, &w[0], n);
    FILE* f = _wfopen(w.c_str(), L"wb");
#else
    FILE* f = std::fopen(p.c_str(), "wb");
#endif
    if (!f) return;
    std::fwrite(root.data(), 1, root.size(), f); std::fclose(f);
}

static std::string findLibrary(const std::string& preferred)
{
    if (isLibraryRoot(preferred)) return preferred;
    std::string c = readConfig();
    if (isLibraryRoot(c)) return c;
    const char* defaults[] = {
        "E:\\Music Production\\Plugins & Installers\\norCTrack - Clavia Nord Wave Complete",
        "E:/Music Production/Plugins & Installers/norCTrack - Clavia Nord Wave Complete",
    };
    for (const char* d : defaults) if (isLibraryRoot(d)) return d;
    // walk up from the plugin binary (works if the plugin sits inside the library folder)
    std::string bin = getBinaryFilename() ? getBinaryFilename() : "";
    for (int i = 0; i < 8 && !bin.empty(); ++i) {
        size_t s = bin.find_last_of("/\\");
        if (s == std::string::npos) break;
        bin = bin.substr(0, s);
        if (isLibraryRoot(bin)) return bin;
    }
    return std::string();
}

// ------------------------------------------------------------------ loaded patch
struct ZoneData {
    const WaveZone* z;
    std::vector<float> data;   // stereo interleaved, padded
    long frames = 0, start = 0, end = 0, loopS = 0, loopE = 0;
    bool loop = false;
    float sr = 48000.f;
};

struct PatchData {
    int program = -1;
    const WavePatch* p = nullptr;
    std::vector<ZoneData> zones;
};

static bool loadPatch(const std::string& root, int program, PatchData& out)
{
    const WaveIndex& idx = WaveIndex::get();
    if (program < 0 || program >= idx.count()) return false;
    const WavePatch& P = idx.patches[program];
    std::string path = joinPath(joinPath(root, idx.bankFolders[P.bank]), P.file);
    FILE* f = openUtf8(path);
    if (!f) return false;
    out.program = program; out.p = &P;
    out.zones.resize(P.zones.size());
    std::vector<unsigned char> raw;
    bool ok = true;
    for (size_t i = 0; i < P.zones.size() && ok; ++i) {
        const WaveZone& z = P.zones[i];
        ZoneData& d = out.zones[i];
        d.z = &z; d.sr = (float)z.sr;
        const int bps = z.bits / 8;
        if ((bps != 2 && bps != 3 && bps != 4) || z.ch < 1 || z.ch > 2) { ok = false; break; }
        const long frames = (long)(z.bytes / (unsigned long long)(bps * z.ch));
        raw.resize((size_t)z.bytes);
        if (!seekTo(f, z.off) || std::fread(raw.data(), 1, raw.size(), f) != raw.size()) { ok = false; break; }
        d.data.assign((size_t)(frames + 4) * 2, 0.f);
        const unsigned char* s = raw.data();
        for (long fr = 0; fr < frames; ++fr) {
            float v[2];
            for (int c = 0; c < z.ch; ++c) {
                if (bps == 2) v[c] = (int16_t)(s[0] | (s[1] << 8)) / 32768.f;
                else if (bps == 3) v[c] = (int32_t)((uint32_t)s[0] << 8 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 24) / 2147483648.f;
                else v[c] = (int32_t)((uint32_t)s[0] | (uint32_t)s[1] << 8 | (uint32_t)s[2] << 16 | (uint32_t)s[3] << 24) / 2147483648.f;
                s += bps;
            }
            d.data[fr * 2] = v[0];
            d.data[fr * 2 + 1] = z.ch == 2 ? v[1] : v[0];
        }
        d.frames = frames;
        d.start = wp::clampf((float)z.ss, 0.f, (float)(frames - 1));
        d.end = (z.se > 0 && z.se < frames) ? z.se : frames;
        if (z.loopLen > 16 && z.loopStart >= 0 && z.loopStart + z.loopLen <= frames + 1) {
            d.loop = true; d.loopS = z.loopStart; d.loopE = std::min<long>(z.loopStart + z.loopLen, frames);
        }
    }
    std::fclose(f);
    return ok;
}

// ------------------------------------------------------------------ DSP blocks
struct SVF {
    float ic1 = 0, ic2 = 0;
    inline void lp(float& x, float a1, float a2, float a3) {
        float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; x = v2;
    }
    inline void hp(float& x, float a1, float a2, float a3, float k) {
        float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; x = x - k * v1 - v2;
    }
    void reset() { ic1 = ic2 = 0; }
};
struct SVFCoef { float a1 = 1, a2 = 0, a3 = 0, k = 1.414f;
    void set(float fc, float q, float sr) {
        fc = wp::clampf(fc, 10.f, sr * 0.45f);
        float g = std::tan(3.14159265f * fc / sr); k = 1.f / q;
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
};

struct Comb { std::vector<float> b; int i = 0; float store = 0;
    inline float tick(float in, float fb, float damp) { float o = b[i]; store = o * (1 - damp) + store * damp; b[i] = in + store * fb; if (++i >= (int)b.size()) i = 0; return o; } };
struct Allpass { std::vector<float> b; int i = 0;
    inline float tick(float in) { float bo = b[i]; float o = -in + bo; b[i] = in + bo * 0.5f; if (++i >= (int)b.size()) i = 0; return o; } };

struct Reverb {
    Comb c[2][8]; Allpass a[2][4];
    void init(double sr) {
        static const int ct[8] = {1116,1188,1277,1356,1422,1491,1557,1617};
        static const int at[4] = {556,441,341,225};
        const double s = sr / 44100.0;
        for (int ch = 0; ch < 2; ++ch) {
            for (int k = 0; k < 8; ++k) { c[ch][k].b.assign((size_t)((ct[k] + ch * 23) * s) + 1, 0.f); c[ch][k].i = 0; c[ch][k].store = 0; }
            for (int k = 0; k < 4; ++k) { a[ch][k].b.assign((size_t)((at[k] + ch * 23) * s) + 1, 0.f); a[ch][k].i = 0; }
        }
    }
    inline void process(float inL, float inR, float size, float& oL, float& oR) {
        float in = (inL + inR) * 0.015f, fb = 0.72f + 0.26f * size, damp = 0.32f;
        float l = 0, r = 0;
        for (int k = 0; k < 8; ++k) { l += c[0][k].tick(in, fb, damp); r += c[1][k].tick(in, fb, damp); }
        for (int k = 0; k < 4; ++k) { l = a[0][k].tick(l); r = a[1][k].tick(r); }
        oL = l; oR = r;
    }
};

// ------------------------------------------------------------------ voice
enum { kStageAttack, kStageHold, kStageDecay, kStageSustain, kStageRelease, kStageOff };

struct Voice {
    bool on = false;
    int note = 0, key = 0;
    const ZoneData* zd = nullptr;
    double pos = 0;
    float gainL = 0, gainR = 0;
    int stage = kStageOff;
    float env = 0, attInc = 0, decCoef = 0, sus = 1, relCoef = 0;
    long holdLeft = 0;
    bool noteHeld = false, pedalHeld = false;
    float kill = 1.f; bool killing = false;
    unsigned long long age = 0;
    SVF fl, fr;
};

static constexpr int kMaxVoices = 64;

// ------------------------------------------------------------------ plugin
class WavePlayerPlugin : public Plugin
{
public:
    WavePlayerPlugin()
        : Plugin(kParameterCount, 0, kStateCount)
    {
        for (int i = 0; i < kParameterCount; ++i) fParams[i] = 0.f;
        fParams[kVolume] = 0.62f; fParams[kDelayTime] = 0.45f; fParams[kDelayFb] = 0.35f;
        fParams[kReverbSize] = 0.55f;
        WaveIndex::get();
        fRoot = findLibrary(std::string());
        fLoader = std::thread([this] { loaderLoop(); });
        requestProgram(0);
    }

    ~WavePlayerPlugin() override
    {
        { std::lock_guard<std::mutex> l(fMutex); fQuit = true; }
        fCv.notify_all();
        if (fLoader.joinable()) fLoader.join();
        delete fPending.exchange(nullptr);
        delete fRetired.exchange(nullptr);
        delete fCurrent;
    }

protected:
    const char* getLabel() const override { return "WavePlayer"; }
    const char* getDescription() const override { return "Player for the Nord Wave sample library (.nki monoliths)"; }
    const char* getMaker() const override { return "Poushal"; }
    const char* getLicense() const override { return "Personal"; }
    uint32_t getVersion() const override { return d_version(1, 0, 0); }

    void initParameter(uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        p.ranges.min = -1.f; p.ranges.max = 1.f; p.ranges.def = 0.f;
        switch (index) {
        case kProgram: p.name = "Program"; p.symbol = "program"; p.hints |= kParameterIsInteger;
            p.ranges.min = 0; p.ranges.max = (float)(WaveIndex::get().count() - 1); p.ranges.def = 0; break;
        case kVolume: p.name = "Volume"; p.symbol = "volume"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0.62f; break;
        case kAttack: p.name = "Attack"; p.symbol = "attack"; break;
        case kDecay: p.name = "Decay"; p.symbol = "decay"; break;
        case kSustain: p.name = "Sustain"; p.symbol = "sustain"; break;
        case kRelease: p.name = "Release"; p.symbol = "release"; break;
        case kCutoff: p.name = "Filter Freq"; p.symbol = "cutoff"; break;
        case kResonance: p.name = "Resonance"; p.symbol = "resonance"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0; break;
        case kVelocity: p.name = "Velocity Sens"; p.symbol = "velocity"; break;
        case kDelayAmt: p.name = "Delay Amount"; p.symbol = "delay_amt"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0; break;
        case kDelayTime: p.name = "Delay Time"; p.symbol = "delay_time"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0.45f; break;
        case kDelayFb: p.name = "Delay Feedback"; p.symbol = "delay_fb"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0.35f; break;
        case kReverbAmt: p.name = "Reverb Amount"; p.symbol = "reverb_amt"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0; break;
        case kReverbSize: p.name = "Reverb Size"; p.symbol = "reverb_size"; p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0.55f; break;
        case kOctave: p.name = "Octave"; p.symbol = "octave"; p.hints |= kParameterIsInteger; p.ranges.min = -2; p.ranges.max = 2; p.ranges.def = 0; break;
        case kOutProgram: p.name = "Playing Program"; p.symbol = "out_program"; p.hints = kParameterIsOutput | kParameterIsInteger;
            p.ranges.min = 0; p.ranges.max = (float)(WaveIndex::get().count() - 1); p.ranges.def = 0; break;
        case kOutStatus: p.name = "Status"; p.symbol = "out_status"; p.hints = kParameterIsOutput | kParameterIsInteger;
            p.ranges.min = 0; p.ranges.max = 3; p.ranges.def = 0; break;
        case kOutLevelL: p.name = "Level L"; p.symbol = "level_l"; p.hints = kParameterIsOutput; p.ranges.min = 0; p.ranges.max = 2; p.ranges.def = 0; break;
        case kOutLevelR: p.name = "Level R"; p.symbol = "level_r"; p.hints = kParameterIsOutput; p.ranges.min = 0; p.ranges.max = 2; p.ranges.def = 0; break;
        default:
            if (index >= kOutNotes0 && index <= kOutNotes5) {
                static const char* names[] = {"Keys 0","Keys 1","Keys 2","Keys 3","Keys 4","Keys 5"};
                static const char* syms[] = {"keys0","keys1","keys2","keys3","keys4","keys5"};
                p.name = names[index - kOutNotes0]; p.symbol = syms[index - kOutNotes0];
                p.hints = kParameterIsOutput | kParameterIsInteger | kParameterIsHidden;
                p.ranges.min = 0; p.ranges.max = 4194303; p.ranges.def = 0;
            }
            break;
        }
    }

    void initState(uint32_t index, State& s) override
    {
        if (index == kStateLibPath) { s.key = "libpath"; s.defaultValue = ""; s.label = "Library folder"; s.hints = kStateIsHostReadable; }
    }

    float getParameterValue(uint32_t index) const override
    {
        if (index == kOutProgram) return (float)fShownProgram.load();
        if (index == kOutStatus) return (float)fStatus.load();
        if (index == kOutLevelL) return fLevelL;
        if (index == kOutLevelR) return fLevelR;
        if (index >= kOutNotes0 && index <= kOutNotes5) return fKeyBits[index - kOutNotes0];
        return fParams[index];
    }

    void setParameterValue(uint32_t index, float value) override
    {
        if (index >= kOutProgram) return;  // outputs are read-only
        fParams[index] = value;
        if (index == kProgram) {
            int p = (int)std::lround(value);
            if (p != fParamProgram) { fParamProgram = p; requestProgram(p); }
        }
    }

    String getState(const char* key) const override
    {
        if (std::strcmp(key, "libpath") == 0) { std::lock_guard<std::mutex> l(fMutex); return String(fRoot.c_str()); }
        return String();
    }

    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "libpath") != 0 || value == nullptr || value[0] == 0) return;
        std::string v(value);
        // the UI may hand us a picked .nki file: derive the library root from it
        if (v.size() > 4 && (v.substr(v.size() - 4) == ".nki" || v.substr(v.size() - 4) == ".NKI")) {
            for (int up = 0; up < 3; ++up) {
                size_t s = v.find_last_of("/\\"); if (s == std::string::npos) break;
                v = v.substr(0, s);
                if (isLibraryRoot(v)) break;
            }
        }
        if (!isLibraryRoot(v)) return;
        {
            std::lock_guard<std::mutex> l(fMutex);
            fRoot = v;
            fReq = fShownProgram.load();
        }
        writeConfig(v);
        fCv.notify_all();
    }

    void activate() override
    {
        const double sr = getSampleRate();
        fDelayLen = (int)(sr * 2.0) + 4;
        fDelayL.assign(fDelayLen, 0.f); fDelayR.assign(fDelayLen, 0.f); fDelayW = 0;
        fDelaySmooth = (float)(wp::delayMs(fParams[kDelayTime]) * sr / 1000.0);
        fReverb.init(sr);
        for (auto& v : fVoices) v.on = false;
        fHp1L.reset(); fHp1R.reset(); fHp2L.reset(); fHp2R.reset();
    }

    void run(const float**, float** outputs, uint32_t frames, const MidiEvent* ev, uint32_t evCount) override
    {
        swapInPatch();
        float* outL = outputs[0]; float* outR = outputs[1];
        uint32_t done = 0, e = 0;
        while (done < frames) {
            while (e < evCount && ev[e].frame <= done) handleMidi(ev[e++]);
            uint32_t next = frames;
            if (e < evCount && ev[e].frame < next) next = ev[e].frame;
            if (next - done > 32) next = done + 32;
            render(outL + done, outR + done, next - done);
            done = next;
        }
        while (e < evCount) handleMidi(ev[e++]);
        unsigned bits[6] = {0,0,0,0,0,0};
        for (auto& v : fVoices) if (v.on && v.stage != kStageRelease) bits[v.key / 22] |= 1u << (v.key % 22);
        for (int i = 0; i < 6; ++i) fKeyBits[i] = (float)bits[i];
        float pl = 0, pr = 0;
        for (uint32_t i = 0; i < frames; ++i) { pl = std::max(pl, std::fabs(outL[i])); pr = std::max(pr, std::fabs(outR[i])); }
        const float fall = std::pow(0.5f, frames / (float)(getSampleRate() * 0.12));
        fLevelL = std::max(pl, fLevelL * fall); fLevelR = std::max(pr, fLevelR * fall);
    }

private:
    // ---------------- loading
    void requestProgram(int p)
    {
        const int n = WaveIndex::get().count();
        if (n == 0) return;
        p = std::max(0, std::min(n - 1, p));
        fShownProgram = p;
        { std::lock_guard<std::mutex> l(fMutex); fReq = p; }
        fStatus = 1;
        fCv.notify_all();
    }

    void loaderLoop()
    {
        for (;;) {
            int req; std::string root;
            {
                std::unique_lock<std::mutex> l(fMutex);
                fCv.wait_for(l, std::chrono::milliseconds(250), [this] { return fQuit || fReq >= 0; });
                if (fQuit) return;
                delete fRetired.exchange(nullptr);
                if (fReq < 0) continue;
                req = fReq; fReq = -1;
                if (fRoot.empty() || !isLibraryRoot(fRoot)) fRoot = findLibrary(fRoot);
                root = fRoot;
            }
            if (root.empty()) { fStatus = 2; continue; }
            PatchData* pd = new PatchData();
            if (!loadPatch(root, req, *pd)) { delete pd; fStatus = 3; continue; }
            delete fPending.exchange(pd);
            bool newer; { std::lock_guard<std::mutex> l(fMutex); newer = fReq >= 0; }
            if (!newer) fStatus = 0;
        }
    }

    void swapInPatch()
    {
        if (fRetired.load() != nullptr) return;          // loader hasn't freed the last one yet
        PatchData* pd = fPending.exchange(nullptr);
        if (!pd) return;
        for (auto& v : fVoices) if (v.on) { v.on = false; }
        // fade is unnecessary: kill instantly but very rarely audible; keep simple and safe
        fRetired.store(fCurrent);
        fCurrent = pd;
        fHp1L.reset(); fHp1R.reset(); fHp2L.reset(); fHp2R.reset();
    }

    // ---------------- MIDI
    void handleMidi(const MidiEvent& m)
    {
        if (m.size < 1) return;
        const uint8_t st = m.data[0] & 0xF0;
        const uint8_t d1 = m.size > 1 ? m.data[1] : 0, d2 = m.size > 2 ? m.data[2] : 0;
        switch (st) {
        case 0x90: if (d2 > 0) noteOn(d1, d2); else noteOff(d1); break;
        case 0x80: noteOff(d1); break;
        case 0xE0: fBend = ((d2 << 7 | d1) - 8192) / 8192.f; break;
        case 0xB0:
            if (d1 == 1) fModWheel = d2 / 127.f;
            else if (d1 == 64) { fPedal = d2 >= 64; if (!fPedal) for (auto& v : fVoices) if (v.on && v.pedalHeld && !v.noteHeld) { v.pedalHeld = false; release(v); } }
            else if (d1 == 0) fBankSelect = d2 % 8;
            else if (d1 == 120) for (auto& v : fVoices) v.on = false;
            else if (d1 == 123) for (auto& v : fVoices) if (v.on) { v.noteHeld = false; release(v); }
            break;
        case 0xC0: {
            const WaveIndex& idx = WaveIndex::get();
            int bank = fBankSelect >= 0 ? fBankSelect : idx.bankOf(fShownProgram.load());
            int p = idx.firstOfBank(bank) + std::min<int>(d1, idx.bankSize(bank) - 1);
            requestProgram(p);
            break; }
        }
    }

    void noteOn(int note, int vel)
    {
        if (!fCurrent) return;
        const WavePatch& P = *fCurrent->p;
        const int key = std::max(0, std::min(127, note + 12 * (int)std::lround(fParams[kOctave])));
        // matching zones (key + velocity); fall back to nearest velocity layer
        int hits[8]; int nh = 0;
        for (size_t i = 0; i < fCurrent->zones.size() && nh < 8; ++i) {
            const WaveZone& z = *fCurrent->zones[i].z;
            if (key >= z.lk && key <= z.hk && vel >= z.lv && vel <= z.hv) hits[nh++] = (int)i;
        }
        if (nh == 0) {
            int best = -1, bd = 1000;
            for (size_t i = 0; i < fCurrent->zones.size(); ++i) {
                const WaveZone& z = *fCurrent->zones[i].z;
                if (key < z.lk || key > z.hk) continue;
                int d = vel < z.lv ? z.lv - vel : (vel > z.hv ? vel - z.hv : 0);
                if (d < bd) { bd = d; best = (int)i; }
            }
            if (best < 0) return;
            hits[nh++] = best;
        }
        const double sr = getSampleRate();
        const float velI = wp::effVel(P.velInt, fParams[kVelocity]);
        const float velGain = (1.f - velI) + velI * (vel / 127.f) * (vel / 127.f) * 0.6f + velI * (vel / 127.f) * 0.4f;
        const float att = wp::effTime(P.att, fParams[kAttack]);
        const float dec = wp::effTime(P.dec, fParams[kDecay]);
        const float sus = wp::effSus(P.sus, fParams[kSustain]);
        for (int h = 0; h < nh; ++h) {
            Voice& v = allocVoice();
            const ZoneData& zd = fCurrent->zones[hits[h]];
            v.on = true; v.note = note; v.key = key; v.zd = &zd;
            v.pos = (double)zd.start;
            const float g = P.vol * zd.z->vol * velGain;
            const float pan = zd.z->pan;
            v.gainL = g * std::min(1.f, 1.f - pan); v.gainR = g * std::min(1.f, 1.f + pan);
            v.env = 0.f; v.stage = kStageAttack;
            v.attInc = att < 0.5f ? 1.f : (float)(1000.0 / (att * sr));
            v.holdLeft = (long)(P.hold * sr / 1000.0);
            v.decCoef = (float)std::exp(-6.9078 / std::max(1.0, dec * sr / 1000.0));
            v.sus = sus;
            v.noteHeld = true; v.pedalHeld = false; v.killing = false; v.kill = 1.f;
            v.age = ++fAge;
            v.fl.reset(); v.fr.reset();
        }
    }

    void noteOff(int note)
    {
        for (auto& v : fVoices)
            if (v.on && v.noteHeld && v.note == note) {
                v.noteHeld = false;
                if (fPedal) v.pedalHeld = true; else release(v);
            }
    }

    void release(Voice& v)
    {
        if (v.stage == kStageRelease || !fCurrent) return;
        const float rel = wp::effTime(fCurrent->p->rel, fParams[kRelease]);
        v.relCoef = (float)std::exp(-6.9078 / std::max(1.0, rel * getSampleRate() / 1000.0));
        v.stage = kStageRelease;
    }

    Voice& allocVoice()
    {
        for (auto& v : fVoices) if (!v.on) return v;
        Voice* best = nullptr;
        for (auto& v : fVoices) if (v.stage == kStageRelease && (!best || v.age < best->age)) best = &v;
        if (!best) for (auto& v : fVoices) if (!best || v.age < best->age) best = &v;
        return *best;
    }

    // ---------------- audio
    void render(float* outL, float* outR, uint32_t n)
    {
        const double sr = getSampleRate();
        for (uint32_t i = 0; i < n; ++i) outL[i] = outR[i] = 0.f;

        if (fCurrent) {
            const WavePatch& P = *fCurrent->p;
            // shared per-block values
            fLfoPhase += 5.6 * n / sr; if (fLfoPhase > 1.0) fLfoPhase -= 1.0;
            const float vib = std::sin(fLfoPhase * 6.2831853) * fModWheel * 0.35f;
            const float bendSemis = fBend * P.pbRange;
            const float cutNorm = wp::effCut(P.lpOn ? P.lpCut : 1.f, fParams[kCutoff]);
            const float res = wp::clampf(P.lpRes + fParams[kResonance], 0.f, 1.f);
            const bool filt = cutNorm < 0.999f || res > 0.001f;
            SVFCoef fc; if (filt) fc.set(WaveIndex::lpHz(cutNorm), 0.707f + res * res * 14.f, (float)sr);

            for (auto& v : fVoices) {
                if (!v.on) continue;
                const ZoneData& zd = *v.zd;
                const double inc = std::pow(2.0, (v.key - zd.z->root + bendSemis + vib) / 12.0) * zd.z->tune * zd.sr / sr;
                const float* d = zd.data.data();
                for (uint32_t i = 0; i < n; ++i) {
                    // envelope
                    switch (v.stage) {
                    case kStageAttack: v.env += v.attInc; if (v.env >= 1.f) { v.env = 1.f; v.stage = v.holdLeft > 0 ? kStageHold : kStageDecay; } break;
                    case kStageHold: if (--v.holdLeft <= 0) v.stage = kStageDecay; break;
                    case kStageDecay: v.env = v.sus + (v.env - v.sus) * v.decCoef; if (std::fabs(v.env - v.sus) < 1e-5f) { v.env = v.sus; v.stage = kStageSustain; } break;
                    case kStageSustain: break;
                    case kStageRelease: v.env *= v.relCoef; if (v.env < 1e-4f) { v.on = false; } break;
                    }
                    if (!v.on) break;
                    if (v.stage == kStageSustain && v.sus < 1e-4f) { v.on = false; break; }
                    // position / loop
                    if (zd.loop) { while (v.pos >= zd.loopE) v.pos -= (zd.loopE - zd.loopS); }
                    else if (v.pos >= zd.end) { v.on = false; break; }
                    const long ip = (long)v.pos; const float t = (float)(v.pos - ip);
                    long i0 = ip - 1, i1 = ip, i2 = ip + 1, i3 = ip + 2;
                    if (i0 < 0) i0 = 0;
                    if (zd.loop) { const long L = zd.loopE - zd.loopS;
                        if (i2 >= zd.loopE) i2 -= L; if (i3 >= zd.loopE) i3 -= L; }
                    float s[2];
                    for (int c = 0; c < 2; ++c) {
                        const float y0 = d[i0 * 2 + c], y1 = d[i1 * 2 + c], y2 = d[i2 * 2 + c], y3 = d[i3 * 2 + c];
                        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                        s[c] = ((c3 * t + c2) * t + c1) * t + y1;
                    }
                    if (filt) { v.fl.lp(s[0], fc.a1, fc.a2, fc.a3); v.fr.lp(s[1], fc.a1, fc.a2, fc.a3); }
                    const float g = v.env;
                    outL[i] += s[0] * g * v.gainL;
                    outR[i] += s[1] * g * v.gainR;
                    v.pos += inc;
                }
            }

            if (P.hpOn) {
                SVFCoef h1, h2; const float hz = WaveIndex::hpHz(P.hpCut);
                h1.set(hz, 0.5412f, (float)sr); h2.set(hz, 1.3066f, (float)sr);
                for (uint32_t i = 0; i < n; ++i) {
                    fHp1L.hp(outL[i], h1.a1, h1.a2, h1.a3, h1.k); fHp2L.hp(outL[i], h2.a1, h2.a2, h2.a3, h2.k);
                    fHp1R.hp(outR[i], h1.a1, h1.a2, h1.a3, h1.k); fHp2R.hp(outR[i], h2.a1, h2.a2, h2.a3, h2.k);
                }
            }
        }

        // effects + master
        const float vol = wp::volGain(fParams[kVolume]);
        const float dAmt = fParams[kDelayAmt], rAmt = fParams[kReverbAmt];
        const float fb = fParams[kDelayFb] * 0.92f, rSize = fParams[kReverbSize];
        const float targetDelay = (float)(wp::delayMs(fParams[kDelayTime]) * sr / 1000.0);
        for (uint32_t i = 0; i < n; ++i) {
            float l = outL[i], r = outR[i];
            if (dAmt > 0.0005f || fDelayActive > 0) {
                fDelaySmooth += (targetDelay - fDelaySmooth) * 0.0005f;
                float rp = fDelayW - fDelaySmooth; while (rp < 0) rp += fDelayLen;
                const int a = (int)rp; const float fr = rp - a; const int b = (a + 1) % fDelayLen;
                const float dl = fDelayL[a] + (fDelayL[b] - fDelayL[a]) * fr;
                const float dr = fDelayR[a] + (fDelayR[b] - fDelayR[a]) * fr;
                fDampL += (dl - fDampL) * 0.45f; fDampR += (dr - fDampR) * 0.45f;
                fDelayL[fDelayW] = l * dAmt + (fDampL * 0.75f + fDampR * 0.25f) * fb;
                fDelayR[fDelayW] = r * dAmt + (fDampR * 0.75f + fDampL * 0.25f) * fb;
                if (++fDelayW >= fDelayLen) fDelayW = 0;
                l += dl; r += dr;
                fDelayActive = (std::fabs(dl) + std::fabs(dr) > 1e-6f || dAmt > 0.0005f) ? 1 : 0;
            }
            if (rAmt > 0.0005f || fRevActive > 0) {
                float wl, wr; fReverb.process(l, r, rSize, wl, wr);
                l = l * (1.f - 0.3f * rAmt) + wl * rAmt * 1.2f;
                r = r * (1.f - 0.3f * rAmt) + wr * rAmt * 1.2f;
                fRevActive = rAmt > 0.0005f ? 48000 * 8 : fRevActive - 1;
            }
            outL[i] = l * vol; outR[i] = r * vol;
        }
    }

    float fParams[kParameterCount];
    float fKeyBits[6] = {0,0,0,0,0,0};
    float fLevelL = 0, fLevelR = 0;
    int fParamProgram = 0;
    std::atomic<int> fShownProgram { 0 };
    std::atomic<int> fStatus { 1 };

    mutable std::mutex fMutex;
    std::condition_variable fCv;
    std::thread fLoader;
    bool fQuit = false;
    int fReq = -1;
    std::string fRoot;

    std::atomic<PatchData*> fPending { nullptr };
    std::atomic<PatchData*> fRetired { nullptr };
    PatchData* fCurrent = nullptr;

    Voice fVoices[kMaxVoices];
    unsigned long long fAge = 0;
    float fBend = 0, fModWheel = 0; bool fPedal = false; int fBankSelect = -1;
    double fLfoPhase = 0;

    std::vector<float> fDelayL, fDelayR; int fDelayLen = 1, fDelayW = 0; float fDelaySmooth = 1000, fDampL = 0, fDampR = 0; int fDelayActive = 0;
    Reverb fReverb; int fRevActive = 0;
    SVF fHp1L, fHp1R, fHp2L, fHp2R;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavePlayerPlugin)
};

Plugin* createPlugin() { return new WavePlayerPlugin(); }

END_NAMESPACE_DISTRHO
