#pragma once
struct KnobDef { int param, x, y, r; bool rel; const char* label; };
static const KnobDef kKnobs[] = {
    { kAttack, 482, 128, 21, true, "ATTACK" },
    { kDecay, 546, 128, 21, true, "DECAY" },
    { kSustain, 610, 128, 21, true, "SUSTAIN" },
    { kRelease, 674, 128, 21, true, "RELEASE" },
    { kVelocity, 486, 300, 21, true, "VEL SENS" },
    { kCutoff, 772, 126, 27, true, "FREQ" },
    { kResonance, 848, 130, 19, false, "RESONANCE" },
    { kReverbAmt, 768, 300, 21, false, "AMOUNT" },
    { kReverbSize, 846, 300, 21, false, "SIZE" },
    { kDelayAmt, 948, 128, 21, false, "AMOUNT" },
    { kDelayTime, 1024, 128, 21, false, "TIME" },
    { kDelayFb, 1100, 128, 21, false, "FEEDBACK" },
    { kVolume, 960, 298, 28, false, "VOLUME" },
};
static const int kNumKnobs = 13;
