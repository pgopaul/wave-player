#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Poushal"
#define DISTRHO_PLUGIN_NAME    "Wave Player"
#define DISTRHO_PLUGIN_URI     "urn:poushal:waveplayer"
#define DISTRHO_PLUGIN_CLAP_ID "poushal.waveplayer"
#define DISTRHO_PLUGIN_BRAND_ID Poul
#define DISTRHO_PLUGIN_UNIQUE_ID WvPl

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_SYNTH        1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      0
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_PLUGIN_WANT_STATE      1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1
#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_FILE_BROWSER        1
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_UI_DEFAULT_WIDTH       1180
#define DISTRHO_UI_DEFAULT_HEIGHT      400
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Sampler"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "sampler", "stereo"

enum Parameters {
    kProgram = 0,   // selected program 0..989 (bank*128 + n)
    kVolume,
    kAttack,        // relative -1..1 (0 = as programmed)
    kDecay,
    kSustain,
    kRelease,
    kCutoff,
    kResonance,
    kVelocity,
    kDelayAmt,
    kDelayTime,
    kDelayFb,
    kReverbAmt,
    kReverbSize,
    kOctave,        // -2..+2
    kOutProgram,    // output: program actually playing (MIDI program change aware)
    kOutStatus,     // output: 0 ok, 1 loading, 2 library not found, 3 read error
    kOutLevelL,     // output: peak level (linear)
    kOutLevelR,
    kOutNotes0,     // output: sounding keys, 22 bits per parameter (hidden)
    kOutNotes1, kOutNotes2, kOutNotes3, kOutNotes4, kOutNotes5,
    kParameterCount
};

enum States {
    kStateLibPath = 0,
    kStateCount
};

#endif
