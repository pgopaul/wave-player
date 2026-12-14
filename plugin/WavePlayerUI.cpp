// Wave Player UI — red panel, LED program display, name display, knobs, bank buttons, patch browser
#include "DistrhoUI.hpp"
#include "WaveIndex.hpp"
#include "Layout.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>

extern const unsigned char kPanelPng[];
extern const unsigned int  kPanelPngSize;
extern const unsigned char kFontTtf[];
extern const unsigned int  kFontTtfSize;

START_NAMESPACE_DISTRHO

static constexpr float kW = DISTRHO_UI_DEFAULT_WIDTH, kH = DISTRHO_UI_DEFAULT_HEIGHT;

struct Rect { float x, y, w, h; bool in(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

// fixed widget positions (match art/layout.py)
static const Rect kLedWin   { 54, 78, 126, 64 };
static const Rect kLcdWin   { 192, 78, 214, 64 };
static const Rect kInfoWin  { 54, 282, 352, 92 };
static const Rect kMeterWin { 1046, 256, 72, 100 };
static const Rect kProgDec  { 54, 168, 58, 26 };
static const Rect kProgInc  { 122, 168, 58, 26 };
static const Rect kBrowseBt { 54, 206, 126, 24 };
static const Rect kLibBt    { 54, 240, 126, 24 };
static const Rect kOctDn    { 548, 292, 44, 22 };
static const Rect kOctUp    { 654, 292, 44, 22 };
static Rect bankRect(int b) { return Rect{ 192.f + (b % 4) * 55.f, b < 4 ? 176.f : 218.f, 49.f, 22.f }; }
static const Rect kKeys     { 62, 318, 336, 46 };   // mini keyboard inside the info window
static const Rect kBrowser  { 34, 50, 1112, 338 };

static double nowSec()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static const char* noteName(int n, char* buf)
{
    static const char* nm[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    std::snprintf(buf, 8, "%s%d", nm[n % 12], n / 12 - 2);
    return buf;
}

class WavePlayerUI : public UI
{
public:
    WavePlayerUI()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT)
    {
        for (int i = 0; i < kParameterCount; ++i) fP[i] = 0.f;
        fP[kVolume] = 0.62f; fP[kDelayTime] = 0.45f; fP[kDelayFb] = 0.35f; fP[kReverbSize] = 0.55f;
        fP[kOutStatus] = 1;

        fFont = createFontFromMemory("cond", kFontTtf, kFontTtfSize, false);
        loadSharedResources();
        fImg = createImageFromMemory(kPanelPng, kPanelPngSize, IMAGE_GENERATE_MIPMAPS);

        const double sf = getScaleFactor();
        const uint w = (uint)(kW * sf), h = (uint)(kH * sf);
        setGeometryConstraints((uint)(w * 0.6), (uint)(h * 0.6), true);
        if (sf != 1.0) setSize(w, h);
    }

protected:
    // ------------------------------------------------------------- host callbacks
    void parameterChanged(uint32_t index, float value) override
    {
        if (index >= kParameterCount) return;
        if (fP[index] == value) return;
        if (index >= kOutNotes0 && index <= kOutNotes5 && value != 0 && fP[index] == 0) fMidiFlash = nowSec();
        fP[index] = value;
        repaint();
    }

    void stateChanged(const char*, const char*) override { repaint(); }

    void uiFileBrowserSelected(const char* filename) override
    {
        if (filename == nullptr) return;
        setState("libpath", filename);
        showMessage("LIBRARY SET", "Reloading program…");
    }

    void uiIdle() override
    {
        if (fMsgUntil > 0 && nowSec() > fMsgUntil) { fMsgUntil = 0; repaint(); }
        if (nowSec() - fMidiFlash < 0.2) repaint();
    }

    // ------------------------------------------------------------- drawing
    void onNanoDisplay() override
    {
        const float s = getWidth() / kW;
        scale(s, s);

        // background
        {
            Paint p = imagePattern(0, 0, kW, kH, 0, fImg, 1.f);
            beginPath(); rect(0, 0, kW, kH); fillPaint(p); fill();
        }
        const WaveIndex& idx = WaveIndex::get();
        const int prog = curProgram();
        const WavePatch* P = (prog >= 0 && prog < idx.count()) ? &idx.patches[prog] : nullptr;

        drawLed(P ? P->num + 1 : 0);
        drawLcd(P);
        drawButton(kProgDec, "\xE2\x97\x80", fPressed == 1);
        drawButton(kProgInc, "\xE2\x96\xB6", fPressed == 2);
        drawButton(kBrowseBt, fBrowserOpen ? "CLOSE LIST" : "BROWSE", fPressed == 3 || fBrowserOpen);
        drawButton(kLibBt, "LIBRARY\xE2\x80\xA6", fPressed == 4);
        for (int b = 0; b < 8; ++b) {
            Rect r = bankRect(b);
            char t[4]; std::snprintf(t, sizeof t, "%d", b + 1);
            drawButton(r, t, fPressed == 10 + b);
            drawLedDot(r.x + r.w / 2, r.y - 7, P && P->bank == b);
        }
        drawButton(kOctDn, "\xE2\x96\xBC", fPressed == 5);
        drawButton(kOctUp, "\xE2\x96\xB2", fPressed == 6);
        const int oct = (int)std::lround(fP[kOctave]);
        for (int i = 0; i < 5; ++i) drawLedDot(603 + i * 10, 303, oct == i - 2);

        drawInfo(P);
        for (int k = 0; k < kNumKnobs; ++k) drawKnob(kKnobs[k], fP[kKnobs[k].param], fDragKnob == k);
        drawMeter();
        // MIDI activity LED
        drawLedDot(394, 288, nowSec() - fMidiFlash < 0.15, 2.8f);

        if (fBrowserOpen) drawBrowser(prog);
    }

    void drawLed(int number)
    {
        const Rect& w = kLedWin;
        char d[4]; std::snprintf(d, sizeof d, "%03d", number % 1000);
        const float dw = 28, dh = 44, gap = 10;
        float x0 = w.x + (w.w - (3 * dw + 2 * gap)) / 2, y0 = w.y + (w.h - dh) / 2;
        const bool loading = fP[kOutStatus] >= 1;
        for (int i = 0; i < 3; ++i) {
            int digit = d[i] - '0';
            if (fP[kOutStatus] >= 2) digit = -1; // dashes
            drawDigit(x0 + i * (dw + gap), y0, dw, dh, digit, loading && fP[kOutStatus] == 1 ? 0.55f : 1.f);
        }
    }

    void drawDigit(float x, float y, float w, float h, int digit, float bright)
    {
        // segments a b c d e f g
        static const unsigned char map[10] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
        const unsigned char m = digit < 0 ? 0x40 : map[digit];
        const float t = 5.5f, sk = 3.f; // thickness, slant
        auto seg = [&](int i, float x1, float y1, float x2, float y2) {
            const bool on = (m >> i) & 1;
            const bool horiz = std::fabs(y1 - y2) < 0.5f;
            beginPath();
            if (horiz) {
                moveTo(x1 + t * 0.5f, y1); lineTo(x1 + t, y1 - t / 2); lineTo(x2 - t, y2 - t / 2); lineTo(x2 - t * 0.5f, y2);
                lineTo(x2 - t, y2 + t / 2); lineTo(x1 + t, y1 + t / 2);
            } else {
                moveTo(x1, y1 + t * 0.5f); lineTo(x1 + t / 2, y1 + t); lineTo(x2 + t / 2, y2 - t); lineTo(x2, y2 - t * 0.5f);
                lineTo(x2 - t / 2, y2 - t); lineTo(x1 - t / 2, y1 + t);
            }
            closePath();
            if (on) {
                fillColor(Color(255, (int)(40 * bright), (int)(25 * bright), (int)(255 * bright))); fill();
            } else { fillColor(Color(60, 10, 8, 255)); fill(); }
        };
        const float hm = h / 2;
        auto X = [&](float fx, float fy) { return x + fx + sk * (1 - fy / h); };
        seg(0, X(0, 0), y, X(w, 0), y);
        seg(1, X(w, 0), y, X(w, hm), y + hm);
        seg(2, X(w, hm), y + hm, X(w, h), y + h);
        seg(3, X(0, h), y + h, X(w, h), y + h);
        seg(4, X(0, hm), y + hm, X(0, h), y + h);
        seg(5, X(0, 0), y, X(0, hm), y + hm);
        seg(6, X(0, hm), y + hm, X(w, hm), y + hm);
        // glow
        if (bright > 0.9f && digit != -2) {
            Paint g = boxGradient(x - 4, y - 4, w + 8 + sk, h + 8, 8, 18, Color(255, 30, 20, 28), Color(255, 30, 20, 0));
            beginPath(); rect(x - 20, y - 20, w + 40, h + 40); fillPaint(g); fill();
        }
    }

    void text(float x, float y, const char* s, float size, int align, Color c, bool cond = true)
    {
        fontFaceId(cond ? fFont : 0); fontSize(size); fillColor(c); textAlign(align);
        NanoVG::text(x, y, s, nullptr);
    }

    float textWidth(const char* s, float size)
    {
        fontFaceId(fFont); fontSize(size);
        Rectangle<float> b; return textBounds(0, 0, s, nullptr, b);
    }

    void drawLcd(const WavePatch* P)
    {
        const Rect& w = kLcdWin;
        const Color dim(150, 140, 130), bright(255, 238, 222);
        char l1[96], l2[96];
        const int status = (int)fP[kOutStatus];
        if (fMsgUntil > 0) { std::snprintf(l1, sizeof l1, "%s", fMsg1); std::snprintf(l2, sizeof l2, "%s", fMsg2); }
        else if (status == 2) { std::snprintf(l1, sizeof l1, "LIBRARY NOT FOUND"); std::snprintf(l2, sizeof l2, "Click LIBRARY\xE2\x80\xA6"); }
        else if (status == 3) { std::snprintf(l1, sizeof l1, "COULD NOT READ FILE"); std::snprintf(l2, sizeof l2, "%s", P ? P->file.c_str() : ""); }
        else if (P) {
            std::snprintf(l1, sizeof l1, "BANK %d   \xC2\xB7   %03d%s", P->bank + 1, P->num + 1, status == 1 ? "   \xC2\xB7   LOADING\xE2\x80\xA6" : "");
            std::snprintf(l2, sizeof l2, "%s", P->name.c_str());
        } else { l1[0] = 0; l2[0] = 0; }
        text(w.x + 12, w.y + 20, l1, 13, ALIGN_LEFT | ALIGN_BASELINE, dim);
        float size = 24;
        while (size > 12 && textWidth(l2, size) > w.w - 24) size -= 1;
        text(w.x + 12, w.y + 50, l2, size, ALIGN_LEFT | ALIGN_BASELINE, bright);
    }

    void drawButton(const Rect& r, const char* label, bool down)
    {
        beginPath(); roundedRect(r.x, r.y + 1.5f, r.w, r.h, 3); fillColor(Color(0, 0, 0, 90)); fill();
        Paint p = linearGradient(r.x, r.y, r.x, r.y + r.h, down ? Color(28, 28, 30) : Color(62, 62, 66), down ? Color(18, 18, 20) : Color(30, 30, 33));
        beginPath(); roundedRect(r.x, r.y + (down ? 1.f : 0.f), r.w, r.h, 3); fillPaint(p); fill();
        strokeColor(Color(0, 0, 0, 200)); strokeWidth(1); stroke();
        beginPath(); moveTo(r.x + 3, r.y + 1.5f + (down ? 1 : 0)); lineTo(r.x + r.w - 3, r.y + 1.5f + (down ? 1 : 0));
        strokeColor(Color(255, 255, 255, down ? 15 : 40)); stroke();
        text(r.x + r.w / 2, r.y + r.h / 2 + (down ? 1.f : 0.f) + 0.5f, label, 12, ALIGN_CENTER | ALIGN_MIDDLE, Color(235, 235, 235));
    }

    void drawLedDot(float x, float y, bool on, float r = 3.2f)
    {
        if (on) {
            Paint g = radialGradient(x, y, r * 0.5f, r * 4.f, Color(255, 40, 20, 110), Color(255, 40, 20, 0));
            beginPath(); circle(x, y, r * 4.f); fillPaint(g); fill();
        }
        beginPath(); circle(x, y, r + 1); fillColor(Color(40, 0, 0, 160)); fill();
        Paint p = radialGradient(x - r * 0.3f, y - r * 0.3f, 0.5f, r, on ? Color(255, 160, 140) : Color(110, 20, 16), on ? Color(255, 30, 15) : Color(60, 8, 6));
        beginPath(); circle(x, y, r); fillPaint(p); fill();
    }

    void drawKnob(const KnobDef& k, float value, bool active)
    {
        float norm = k.rel ? (value + 1.f) * 0.5f : value;
        const float a = (-135.f + 270.f * wp::clampf(norm, 0.f, 1.f)) * 3.14159265f / 180.f - 1.5707963f;
        const float x = k.x, y = k.y, r = k.r;
        // skirt
        Paint body = linearGradient(x, y - r, x, y + r, Color(52, 52, 55), Color(10, 10, 11));
        beginPath(); circle(x, y, r); fillPaint(body); fill();
        beginPath(); circle(x, y, r); strokeColor(Color(0, 0, 0, 220)); strokeWidth(1.2f); stroke();
        // knurl
        for (int i = 0; i < 36; ++i) {
            const float t = i * 6.2831853f / 36;
            beginPath(); moveTo(x + std::cos(t) * (r - 3.5f), y + std::sin(t) * (r - 3.5f)); lineTo(x + std::cos(t) * (r - 0.8f), y + std::sin(t) * (r - 0.8f));
            strokeColor(Color(0, 0, 0, 140)); strokeWidth(1.1f); stroke();
        }
        // cap
        const float cr = r * 0.74f;
        Paint cap = radialGradient(x - cr * 0.35f, y - cr * 0.45f, cr * 0.1f, cr * 1.3f, Color(78, 78, 82), Color(22, 22, 24));
        beginPath(); circle(x, y, cr); fillPaint(cap); fill();
        beginPath(); circle(x, y, cr); strokeColor(Color(0, 0, 0, 180)); strokeWidth(1); stroke();
        // pointer
        beginPath(); moveTo(x + std::cos(a) * r * 0.22f, y + std::sin(a) * r * 0.22f); lineTo(x + std::cos(a) * (r - 1.5f), y + std::sin(a) * (r - 1.5f));
        lineCap(ROUND); strokeColor(active ? Color(255, 210, 200) : Color(245, 245, 245)); strokeWidth(r > 24 ? 3.2f : 2.6f); stroke();
    }

    void drawInfo(const WavePatch* P)
    {
        const Rect& w = kInfoWin;
        int lo = 127, hi = 0, layers = 1; bool loops = false; int sr = 0;
        if (P) {
            for (auto& z : P->zones) {
                lo = std::min(lo, z.lk); hi = std::max(hi, z.hk); if (z.loopLen > 16) loops = true; sr = z.sr;
                int n = 0; for (auto& z2 : P->zones) if (z2.lk <= z.root && z2.hk >= z.root) ++n;
                layers = std::max(layers, n);
            }
        }
        char a[16], b[16], line[160];
        if (P) std::snprintf(line, sizeof line, "%d SAMPLES   \xC2\xB7   %d VEL LAYER%s   \xC2\xB7   %s \xE2\x80\x93 %s   \xC2\xB7   %s   \xC2\xB7   %.1f kHz",
                             (int)P->zones.size(), layers, layers > 1 ? "S" : "", noteName(lo, a), noteName(hi, b), loops ? "LOOPED" : "ONE-SHOT", sr / 1000.0);
        else line[0] = 0;
        text(w.x + 10, w.y + 21, line, 11.5f, ALIGN_LEFT | ALIGN_BASELINE, Color(170, 160, 150));

        // mini keyboard (MIDI 0..127), zone map strip above it, sounding keys lit
        const Rect& K = kKeys;
        int whites = 0; for (int n = 0; n < 128; ++n) if (!isBlack(n)) ++whites;
        const float ww = K.w / whites;
        // zone strip
        if (P) {
            int i = 0;
            for (auto& z : P->zones) {
                const float x1 = keyX(z.lk, ww, K.x), x2 = keyX(z.hk, ww, K.x) + ww;
                beginPath(); rect(x1, K.y - 9, std::max(1.f, x2 - x1 - 1), 5);
                fillColor((i++ & 1) ? Color(200, 40, 30) : Color(240, 90, 60)); fill();
            }
        }
        const unsigned bits[6] = {(unsigned)fP[kOutNotes0], (unsigned)fP[kOutNotes1], (unsigned)fP[kOutNotes2], (unsigned)fP[kOutNotes3], (unsigned)fP[kOutNotes4], (unsigned)fP[kOutNotes5]};
        auto lit = [&](int n) { return (bits[n / 22] >> (n % 22)) & 1u; };
        int wi = 0;
        for (int n = 0; n < 128; ++n) {
            if (isBlack(n)) continue;
            const float x = K.x + wi * ww; ++wi;
            const bool inRange = P && n >= lo && n <= hi;
            beginPath(); rect(x + 0.25f, K.y, ww - 0.5f, K.h);
            fillColor(lit(n) ? Color(255, 60, 40) : (inRange ? Color(232, 228, 220) : Color(120, 116, 110))); fill();
        }
        for (int n = 0; n < 128; ++n) {
            if (!isBlack(n)) continue;
            const float x = keyX(n, ww, K.x);
            beginPath(); rect(x, K.y, ww * 0.62f, K.h * 0.6f);
            fillColor(lit(n) ? Color(255, 60, 40) : Color(16, 16, 16)); fill();
        }
        // C markers
        for (int n = 24; n < 128; n += 24) { char t[8]; text(keyX(n, ww, K.x) + 1, K.y + K.h - 3, noteName(n, t), 7.5f, ALIGN_LEFT | ALIGN_BASELINE, Color(60, 60, 60)); }
    }

    static bool isBlack(int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
    static float keyX(int n, float ww, float x0)
    {
        int wi = 0; for (int i = 0; i < n; ++i) if (!isBlack(i)) ++wi;
        if (isBlack(n)) return x0 + wi * ww - ww * 0.31f;
        return x0 + wi * ww;
    }
    int keyAt(float px, float py)
    {
        const Rect& K = kKeys;
        int whites = 0; for (int n = 0; n < 128; ++n) if (!isBlack(n)) ++whites;
        const float ww = K.w / whites;
        if (py < K.y + K.h * 0.6f)
            for (int n = 0; n < 128; ++n) if (isBlack(n)) { float x = keyX(n, ww, K.x); if (px >= x && px < x + ww * 0.62f) return n; }
        int wi = (int)((px - K.x) / ww), c = 0;
        for (int n = 0; n < 128; ++n) if (!isBlack(n)) { if (c == wi) return n; ++c; }
        return -1;
    }

    void drawMeter()
    {
        const Rect& w = kMeterWin;
        const int segs = 22;
        const float top = w.y + 8, bot = w.y + w.h - 8, sh = (bot - top) / segs;
        for (int ch = 0; ch < 2; ++ch) {
            const float lvl = fP[kOutLevelL + ch];
            const float db = lvl > 1e-6f ? 20.f * std::log10(lvl) : -100.f;
            const int on = (int)std::floor((db + 48.f) / 50.f * segs);
            const float x = w.x + 14 + ch * 28;
            for (int i = 0; i < segs; ++i) {
                const float y = bot - (i + 1) * sh;
                Color c = i >= segs - 2 ? Color(255, 40, 30) : (i >= segs - 6 ? Color(255, 170, 40) : Color(90, 230, 90));
                if (i >= on) c = Color(c.red * 0.22f, c.green * 0.22f, c.blue * 0.22f);
                beginPath(); rect(x, y + 0.8f, 16, sh - 1.6f); fillColor(c); fill();
            }
        }
    }

    void drawBrowser(int cur)
    {
        const WaveIndex& idx = WaveIndex::get();
        const Rect& B = kBrowser;
        beginPath(); roundedRect(B.x, B.y, B.w, B.h, 6); fillColor(Color(12, 12, 13, 245)); fill();
        strokeColor(Color(255, 255, 255, 60)); strokeWidth(1); stroke();
        // bank tabs
        for (int b = 0; b < 8; ++b) {
            Rect t{ B.x + 12 + b * 92.f, B.y + 10, 86, 22 };
            const bool sel = b == fBrowserBank;
            beginPath(); roundedRect(t.x, t.y, t.w, t.h, 3); fillColor(sel ? Color(200, 22, 28) : Color(40, 40, 44)); fill();
            char s[24]; std::snprintf(s, sizeof s, "BANK %d", b + 1);
            text(t.x + t.w / 2, t.y + t.h / 2 + 1, s, 13, ALIGN_CENTER | ALIGN_MIDDLE, Color(240, 240, 240));
        }
        text(B.x + B.w - 14, B.y + 26, "Click a program  \xC2\xB7  Esc to close", 12, ALIGN_RIGHT | ALIGN_BASELINE, Color(150, 150, 150));
        const int first = idx.firstOfBank(fBrowserBank), n = idx.bankSize(fBrowserBank);
        for (int i = 0; i < n; ++i) {
            Rect c = browserCell(i);
            const int p = first + i;
            if (p == cur) { beginPath(); roundedRect(c.x, c.y, c.w - 4, c.h, 2); fillColor(Color(200, 22, 28)); fill(); }
            else if (p == fBrowserHover) { beginPath(); roundedRect(c.x, c.y, c.w - 4, c.h, 2); fillColor(Color(60, 60, 66)); fill(); }
            char s[96]; std::snprintf(s, sizeof s, "%03d %s", i + 1, idx.patches[p].name.c_str());
            fontFaceId(fFont); fontSize(12.5f);
            scissor(c.x, c.y, c.w - 6, c.h);
            text(c.x + 4, c.y + c.h / 2 + 1, s, 12.5f, ALIGN_LEFT | ALIGN_MIDDLE, p == cur ? Color(255, 255, 255) : Color(215, 210, 205));
            resetScissor();
        }
    }

    Rect browserCell(int i) const
    {
        const Rect& B = kBrowser;
        const int col = i / 16, row = i % 16;
        return Rect{ B.x + 12 + col * 136.5f, B.y + 40 + row * 18.f, 136.5f, 17.f };
    }

    // ------------------------------------------------------------- input
    bool onMouse(const MouseEvent& ev) override
    {
        const float s = getWidth() / kW;
        const float x = ev.pos.getX() / s, y = ev.pos.getY() / s;
        if (ev.button != 1) return false;

        if (!ev.press) {
            if (fDragKnob >= 0) { editParameter(kKnobs[fDragKnob].param, false); fDragKnob = -1; }
            if (fPlayingKey >= 0) { sendNote(0, (uint8_t)fPlayingKey, 0); fPlayingKey = -1; }
            if (fPressed) { fPressed = 0; repaint(); }
            return true;
        }

        if (fBrowserOpen) {
            const Rect& B = kBrowser;
            if (!B.in(x, y)) { fBrowserOpen = false; repaint(); return true; }
            for (int b = 0; b < 8; ++b) { Rect t{ B.x + 12 + b * 92.f, B.y + 10, 86, 22 }; if (t.in(x, y)) { fBrowserBank = b; repaint(); return true; } }
            const WaveIndex& idx = WaveIndex::get();
            const int n = idx.bankSize(fBrowserBank);
            for (int i = 0; i < n; ++i) if (browserCell(i).in(x, y)) { selectProgram(idx.firstOfBank(fBrowserBank) + i); fBrowserOpen = false; repaint(); return true; }
            return true;
        }

        const double t = nowSec();
        for (int k = 0; k < kNumKnobs; ++k) {
            const KnobDef& kd = kKnobs[k];
            const float dx = x - kd.x, dy = y - kd.y;
            if (dx * dx + dy * dy <= (kd.r + 4) * (kd.r + 4)) {
                if (t - fLastClick < 0.3 && fLastKnob == k) {   // double click: reset
                    setParam(kd.param, defaultOf(kd.param)); showKnobValue(k); fLastClick = 0; return true;
                }
                fLastClick = t; fLastKnob = k;
                fDragKnob = k; fDragY = y; fDragStart = fP[kd.param]; fFine = ev.mod & kModifierShift;
                editParameter(kd.param, true);
                showKnobValue(k); repaint();
                return true;
            }
        }
        const WaveIndex& idx = WaveIndex::get();
        const int prog = curProgram();
        if (kProgDec.in(x, y)) { fPressed = 1; selectProgram((prog - 1 + idx.count()) % idx.count()); return true; }
        if (kProgInc.in(x, y)) { fPressed = 2; selectProgram((prog + 1) % idx.count()); return true; }
        if (kBrowseBt.in(x, y)) { fPressed = 3; fBrowserOpen = true; fBrowserBank = idx.bankOf(prog); repaint(); return true; }
        if (kLibBt.in(x, y)) {
            fPressed = 4; repaint();
            FileBrowserOptions opts; opts.title = "Pick any .nki file inside your Nord Wave library folder";
            openFileBrowser(opts);
            return true;
        }
        for (int b = 0; b < 8; ++b) if (bankRect(b).in(x, y)) {
            fPressed = 10 + b;
            const int num = idx.patches[prog].num;
            selectProgram(idx.firstOfBank(b) + std::min(num, idx.bankSize(b) - 1));
            return true;
        }
        if (kOctDn.in(x, y)) { fPressed = 5; setParam(kOctave, std::max(-2.f, fP[kOctave] - 1)); return true; }
        if (kOctUp.in(x, y)) { fPressed = 6; setParam(kOctave, std::min(2.f, fP[kOctave] + 1)); return true; }
        if (kLcdWin.in(x, y) || kLedWin.in(x, y)) { fBrowserOpen = true; fBrowserBank = idx.bankOf(prog); repaint(); return true; }
        if (kKeys.in(x, y)) {
            const int n = keyAt(x, y);
            if (n >= 0) { fPlayingKey = n; sendNote(0, (uint8_t)n, 100); }
            return true;
        }
        return false;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float s = getWidth() / kW;
        const float x = ev.pos.getX() / s, y = ev.pos.getY() / s;
        if (fDragKnob >= 0) {
            const KnobDef& kd = kKnobs[fDragKnob];
            const float range = kd.rel ? 2.f : 1.f;
            float v = fDragStart + (fDragY - y) / (fFine ? 900.f : 180.f) * range;
            v = wp::clampf(v, kd.rel ? -1.f : 0.f, 1.f);
            if (kd.rel && std::fabs(v) < 0.02f) v = 0.f;   // detent at "as programmed"
            setParam(kd.param, v);
            showKnobValue(fDragKnob);
            return true;
        }
        if (fBrowserOpen) {
            int h = -1; const WaveIndex& idx = WaveIndex::get();
            for (int i = 0; i < idx.bankSize(fBrowserBank); ++i) if (browserCell(i).in(x, y)) h = idx.firstOfBank(fBrowserBank) + i;
            if (h != fBrowserHover) { fBrowserHover = h; repaint(); }
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = getWidth() / kW;
        const float x = ev.pos.getX() / s, y = ev.pos.getY() / s;
        const float d = ev.delta.getY();
        if (fBrowserOpen) return true;
        for (int k = 0; k < kNumKnobs; ++k) {
            const KnobDef& kd = kKnobs[k];
            const float dx = x - kd.x, dy = y - kd.y;
            if (dx * dx + dy * dy <= (kd.r + 4) * (kd.r + 4)) {
                float v = wp::clampf(fP[kd.param] + d * (kd.rel ? 0.04f : 0.02f), kd.rel ? -1.f : 0.f, 1.f);
                editParameter(kd.param, true); setParam(kd.param, v); editParameter(kd.param, false);
                showKnobValue(k);
                return true;
            }
        }
        if (kLcdWin.in(x, y) || kLedWin.in(x, y)) {
            const int n = WaveIndex::get().count();
            selectProgram((curProgram() + (d < 0 ? 1 : -1) + n) % n);
            return true;
        }
        return false;
    }

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (ev.press && ev.key == kKeyEscape && fBrowserOpen) { fBrowserOpen = false; repaint(); return true; }
        return false;
    }

    // ------------------------------------------------------------- helpers
    int curProgram() const { return (int)std::lround(fP[kOutProgram] >= 0 ? fP[kOutProgram] : fP[kProgram]); }

    void selectProgram(int p)
    {
        editParameter(kProgram, true);
        setParam(kProgram, (float)p);
        editParameter(kProgram, false);
        fP[kOutProgram] = (float)p;
        fP[kOutStatus] = 1;
        repaint();
    }

    void setParam(uint32_t i, float v) { fP[i] = v; setParameterValue(i, v); repaint(); }

    static float defaultOf(int param)
    {
        switch (param) {
        case kVolume: return 0.62f; case kDelayTime: return 0.45f; case kDelayFb: return 0.35f; case kReverbSize: return 0.55f;
        default: return 0.f;
        }
    }

    void showMessage(const char* a, const char* b)
    {
        std::snprintf(fMsg1, sizeof fMsg1, "%s", a); std::snprintf(fMsg2, sizeof fMsg2, "%s", b);
        fMsgUntil = nowSec() + 1.4; repaint();
    }

    void showKnobValue(int k)
    {
        const KnobDef& kd = kKnobs[k];
        const WaveIndex& idx = WaveIndex::get();
        const int prog = curProgram();
        const WavePatch* P = (prog >= 0 && prog < idx.count()) ? &idx.patches[prog] : nullptr;
        const float v = fP[kd.param];
        char val[64];
        auto ms = [&](float t) { if (t >= 1000) std::snprintf(val, sizeof val, "%.2f s", t / 1000); else std::snprintf(val, sizeof val, "%.0f ms", t); };
        switch (kd.param) {
        case kAttack: ms(P ? wp::effTime(P->att, v) : 0); break;
        case kDecay: ms(P ? wp::effTime(P->dec, v) : 0); break;
        case kRelease: ms(P ? wp::effTime(P->rel, v) : 0); break;
        case kSustain: std::snprintf(val, sizeof val, "%.0f %%", (P ? wp::effSus(P->sus, v) : 0) * 100); break;
        case kVelocity: std::snprintf(val, sizeof val, "%.0f %%", (P ? wp::effVel(P->velInt, v) : 0) * 100); break;
        case kCutoff: {
            const float hz = WaveIndex::lpHz(wp::effCut(P && P->lpOn ? P->lpCut : 1.f, v));
            if (hz >= 1000) std::snprintf(val, sizeof val, "%.1f kHz", hz / 1000); else std::snprintf(val, sizeof val, "%.0f Hz", hz);
            break; }
        case kDelayTime: std::snprintf(val, sizeof val, "%.0f ms", wp::delayMs(v)); break;
        case kVolume: { const float g = wp::volGain(v); if (g < 1e-4f) std::snprintf(val, sizeof val, "-inf dB"); else std::snprintf(val, sizeof val, "%+.1f dB", 20 * std::log10(g)); break; }
        default: std::snprintf(val, sizeof val, "%.0f %%", v * 100); break;
        }
        char name[64];
        const char* sec = kd.param == kReverbAmt || kd.param == kReverbSize ? "REVERB " : (kd.param == kDelayAmt || kd.param == kDelayFb ? "DELAY " : "");
        std::snprintf(name, sizeof name, "%s%s%s", sec, kd.label, kd.rel ? (v == 0.f ? "  (AS PROGRAMMED)" : "") : "");
        showMessage(name, val);
    }

private:
    float fP[kParameterCount];
    FontId fFont = -1;
    NanoImage fImg;
    int fDragKnob = -1, fLastKnob = -1, fPressed = 0, fPlayingKey = -1;
    float fDragY = 0, fDragStart = 0; bool fFine = false;
    double fLastClick = 0, fMidiFlash = 0, fMsgUntil = 0;
    char fMsg1[96] = {}, fMsg2[96] = {};
    bool fBrowserOpen = false; int fBrowserBank = 0, fBrowserHover = -1;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavePlayerUI)
};

UI* createUI() { return new WavePlayerUI(); }

END_NAMESPACE_DISTRHO
