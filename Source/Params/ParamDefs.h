#pragma once

// Every COLOSSUS parameter, declared once.  The X-macro generates the enum, the
// spec table and (in ParamLayout.cpp) the APVTS layout, so IDs can never drift.
//
// X(id, key, name, kind, min, max, default, curve, aux, unit, choices, group, section)
//   kind  : Float | Bool | Choice | Int
//   curve : Lin | Log (exponential, min > 0) | Skew (aux = centre value)
//   unit  : display unit ("dB", "%", "Hz", "ms", "s", "x", "ct", "st", "note", "")
//   group : Global, Macro, Weight, Thick, Loud, Width, Space, Time, Motion, Mod, Impact, Safety
//
// Keys are frozen: they are the automation / state identifiers.

#define COLOSSUS_DIVS "1/64|1/32|1/16T|1/16|1/16D|1/8T|1/8|1/8D|1/4T|1/4|1/4D|1/2|1/1"
#define COLOSSUS_LFO_DIVS "16 Bars|8 Bars|4 Bars|2 Bars|1 Bar|1/2|1/4|1/8|1/16|1/4T|1/8T"
#define COLOSSUS_MOD_SRCS "None|LFO 1|LFO 2|Envelope"
#define COLOSSUS_MOD_DSTS "None|Reverb Size|Reverb Decay|Reverb Mix|Pre-delay|Shimmer|Reverb Mod|Width|Haas|Decorrelation|Filter Cutoff|Filter Res|Pan Depth|Grain Density|Grain Size|Blur|Resonator|Delay Feedback|Delay Level|Drive|Ensemble|Psycho Bass|OTT Depth|Tilt"

#define COLOSSUS_MOD_SLOT(n) \
    X(modSrc##n, "mo_s" #n "_src", "Slot " #n " Source", Choice, 0, 3, 0, Lin, 0, "", COLOSSUS_MOD_SRCS, Mod, "Matrix") \
    X(modDst##n, "mo_s" #n "_dst", "Slot " #n " Dest", Choice, 0, 23, 0, Lin, 0, "", COLOSSUS_MOD_DSTS, Mod, "Matrix") \
    X(modAmt##n, "mo_s" #n "_amt", "Slot " #n " Amount", Float, -100, 100, 0, Lin, 0, "%", "", Mod, "Matrix")

#define COLOSSUS_PARAMS \
    /* ---------------- GLOBAL ---------------- */ \
    X(inTrim,      "in_trim",      "Input",            Float, -24, 24, 0, Lin, 0, "dB", "", Global, "Main") \
    X(outGain,     "out_gain",     "Output",           Float, -24, 12, 0, Lin, 0, "dB", "", Global, "Main") \
    X(bypass,      "bypass",       "Bypass",           Bool, 0, 1, 0, Lin, 0, "", "", Global, "Main") \
    X(osMode,      "os_mode",      "Oversampling",     Choice, 0, 1, 0, Lin, 0, "", "2x|4x", Global, "Main") \
    /* ---------------- MACROS ---------------- */ \
    X(mSize,       "m_size",       "Size",             Float, 0, 100, 40, Lin, 0, "%", "", Macro, "Macros") \
    X(mWidth,      "m_width",      "Width",            Float, 0, 100, 0, Lin, 0, "%", "", Macro, "Macros") \
    X(mDepth,      "m_depth",      "Depth",            Float, 0, 100, 0, Lin, 0, "%", "", Macro, "Macros") \
    X(mWeight,     "m_weight",     "Weight",           Float, 0, 100, 0, Lin, 0, "%", "", Macro, "Macros") \
    X(mDensity,    "m_density",    "Density",          Float, 0, 100, 0, Lin, 0, "%", "", Macro, "Macros") \
    X(mAir,        "m_air",        "Air",              Float, 0, 100, 0, Lin, 0, "%", "", Macro, "Macros") \
    X(mMotion,     "m_motion",     "Motion",           Float, 0, 100, 0, Lin, 0, "%", "", Macro, "Macros") \
    X(mix,         "mix",          "Mix",              Float, 0, 100, 100, Lin, 0, "%", "", Macro, "Macros") \
    /* ---------------- WEIGHT ---------------- */ \
    X(wOn,         "w_on",         "Weight On",        Bool, 0, 1, 1, Lin, 0, "", "", Weight, "Module") \
    X(wMix,        "w_mix",        "Weight Mix",       Float, 0, 100, 100, Lin, 0, "%", "", Weight, "Module") \
    X(wPbAmt,      "w_pb_amt",     "Harmonics",        Float, 0, 100, 30, Lin, 0, "%", "", Weight, "Psycho Bass") \
    X(wPbFreq,     "w_pb_freq",    "Bass Freq",        Float, 40, 250, 100, Log, 0, "Hz", "", Weight, "Psycho Bass") \
    X(wPbType,     "w_pb_type",    "Generator",        Choice, 0, 3, 2, Lin, 0, "", "Full-wave|Half-wave|Polynomial|Feedback", Weight, "Psycho Bass") \
    X(wPbChar,     "w_pb_char",    "Character",        Float, 0, 100, 40, Lin, 0, "%", "", Weight, "Psycho Bass") \
    X(wSubAmt,     "w_sub_amt",    "Sub Synth",        Float, 0, 100, 0, Lin, 0, "%", "", Weight, "Sub") \
    X(wSubRange,   "w_sub_range",  "Sub Range",        Float, 50, 200, 110, Log, 0, "Hz", "", Weight, "Sub") \
    X(wSineAmt,    "w_sine_amt",   "Sub Sine",         Float, 0, 100, 0, Lin, 0, "%", "", Weight, "Sub") \
    X(wSineOct,    "w_sine_oct",   "Sine Octave",      Choice, 0, 1, 0, Lin, 0, "", "Fundamental|-1 Oct", Weight, "Sub") \
    X(wContour,    "w_contour",    "Loudness Contour", Float, 0, 100, 0, Lin, 0, "%", "", Weight, "Tone") \
    X(wShelf,      "w_shelf",      "Low Shelf",        Float, -6, 12, 0, Lin, 0, "dB", "", Weight, "Tone") \
    X(wShelfFreq,  "w_shelf_freq", "Shelf Freq",       Float, 30, 300, 90, Log, 0, "Hz", "", Weight, "Tone") \
    /* ---------------- THICKNESS ---------------- */ \
    X(tOn,         "t_on",         "Thickness On",     Bool, 0, 1, 0, Lin, 0, "", "", Thick, "Module") \
    X(tMix,        "t_mix",        "Thickness Mix",    Float, 0, 100, 100, Lin, 0, "%", "", Thick, "Module") \
    X(tDblAmt,     "t_dbl_amt",    "Doubler",          Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Doubler") \
    X(tDblCents,   "t_dbl_cents",  "Detune",           Float, 0, 25, 9, Lin, 0, "ct", "", Thick, "Doubler") \
    X(tDblDelay,   "t_dbl_delay",  "Doubler Delay",    Float, 5, 30, 14, Lin, 0, "ms", "", Thick, "Doubler") \
    X(tEnsAmt,     "t_ens_amt",    "Ensemble",         Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Ensemble") \
    X(tEnsMode,    "t_ens_mode",   "Ensemble Mode",    Choice, 0, 3, 1, Lin, 0, "", "I|II|III|IV", Thick, "Ensemble") \
    X(tEnsDepth,   "t_ens_depth",  "Ensemble Depth",   Float, 0, 100, 50, Lin, 0, "%", "", Thick, "Ensemble") \
    X(tUniAmt,     "t_uni_amt",    "Unison",           Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Unison") \
    X(tUniVoices,  "t_uni_voices", "Voices",           Int, 2, 8, 4, Lin, 0, "", "", Thick, "Unison") \
    X(tUniDetune,  "t_uni_detune", "Unison Detune",    Float, 0, 50, 12, Lin, 0, "ct", "", Thick, "Unison") \
    X(tUniSpread,  "t_uni_spread", "Unison Spread",    Float, 0, 100, 80, Lin, 0, "%", "", Thick, "Unison") \
    X(tOctM2,      "t_oct_m2",     "-2 Oct",           Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Harmonizer") \
    X(tOctM1,      "t_oct_m1",     "-1 Oct",           Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Harmonizer") \
    X(tOctP1,      "t_oct_p1",     "+1 Oct",           Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Harmonizer") \
    X(tFifth,      "t_fifth",      "+7 Semis",         Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Harmonizer") \
    X(tFormant,    "t_formant",    "Keep Formants",    Float, 0, 100, 70, Lin, 0, "%", "", Thick, "Harmonizer") \
    X(tSatDrive,   "t_sat_drive",  "Saturation",       Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Saturation") \
    X(tSatX1,      "t_sat_x1",     "Sat Low X",        Float, 60, 1000, 220, Log, 0, "Hz", "", Thick, "Saturation") \
    X(tSatX2,      "t_sat_x2",     "Sat High X",       Float, 1000, 10000, 3200, Log, 0, "Hz", "", Thick, "Saturation") \
    X(tSatLo,      "t_sat_lo",     "Low Drive",        Float, 0, 100, 60, Lin, 0, "%", "", Thick, "Saturation") \
    X(tSatMid,     "t_sat_mid",    "Mid Drive",        Float, 0, 100, 50, Lin, 0, "%", "", Thick, "Saturation") \
    X(tSatHi,      "t_sat_hi",     "High Drive",       Float, 0, 100, 35, Lin, 0, "%", "", Thick, "Saturation") \
    X(tSatLoType,  "t_sat_lo_type","Low Curve",        Choice, 0, 3, 0, Lin, 0, "", "Tape|Tube|Hard|Iron", Thick, "Saturation") \
    X(tSatMidType, "t_sat_mid_type","Mid Curve",       Choice, 0, 3, 1, Lin, 0, "", "Tape|Tube|Hard|Iron", Thick, "Saturation") \
    X(tSatHiType,  "t_sat_hi_type","High Curve",       Choice, 0, 3, 0, Lin, 0, "", "Tape|Tube|Hard|Iron", Thick, "Saturation") \
    X(tAir,        "t_air",        "Exciter",          Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Air") \
    X(tAirFreq,    "t_air_freq",   "Exciter Freq",     Float, 1500, 12000, 4500, Log, 0, "Hz", "", Thick, "Air") \
    X(tAirShelf,   "t_air_shelf",  "Air Shelf",        Float, 0, 9, 0, Lin, 0, "dB", "", Thick, "Air") \
    X(tDistAmt,    "t_dist_amt",   "Distortion",       Float, 0, 100, 0, Lin, 0, "%", "", Thick, "Distortion") \
    X(tDistDrive,  "t_dist_drive", "Dist Drive",       Float, 0, 100, 50, Lin, 0, "%", "", Thick, "Distortion") \
    X(tDistTone,   "t_dist_tone",  "Dist Tone",        Float, 200, 12000, 2500, Log, 0, "Hz", "", Thick, "Distortion") \
    /* ---------------- LOUDNESS ---------------- */ \
    X(lOn,         "l_on",         "Loudness On",      Bool, 0, 1, 0, Lin, 0, "", "", Loud, "Module") \
    X(lMix,        "l_mix",        "Loudness Mix",     Float, 0, 100, 100, Lin, 0, "%", "", Loud, "Module") \
    X(lOttDepth,   "l_ott_depth",  "OTT Depth",        Float, 0, 100, 0, Lin, 0, "%", "", Loud, "OTT") \
    X(lOttTime,    "l_ott_time",   "OTT Time",         Float, 0, 100, 50, Lin, 0, "%", "", Loud, "OTT") \
    X(lOttUp,      "l_ott_up",     "Upward",           Float, 0, 100, 100, Lin, 0, "%", "", Loud, "OTT") \
    X(lOttDown,    "l_ott_down",   "Downward",         Float, 0, 100, 100, Lin, 0, "%", "", Loud, "OTT") \
    X(lOttX1,      "l_ott_x1",     "OTT Low X",        Float, 60, 1000, 150, Log, 0, "Hz", "", Loud, "OTT") \
    X(lOttX2,      "l_ott_x2",     "OTT High X",       Float, 1000, 10000, 2500, Log, 0, "Hz", "", Loud, "OTT") \
    X(lOttLo,      "l_ott_lo",     "OTT Low Out",      Float, -12, 12, 0, Lin, 0, "dB", "", Loud, "OTT") \
    X(lOttMid,     "l_ott_mid",    "OTT Mid Out",      Float, -12, 12, 0, Lin, 0, "dB", "", Loud, "OTT") \
    X(lOttHi,      "l_ott_hi",     "OTT High Out",     Float, -12, 12, 0, Lin, 0, "dB", "", Loud, "OTT") \
    X(lNyAmt,      "l_ny_amt",     "NY Comp",          Float, 0, 100, 0, Lin, 0, "%", "", Loud, "Parallel") \
    X(lNySquash,   "l_ny_squash",  "Squash",           Float, 0, 100, 60, Lin, 0, "%", "", Loud, "Parallel") \
    X(lTsAttack,   "l_ts_attack",  "Attack",           Float, -100, 100, 0, Lin, 0, "%", "", Loud, "Transient") \
    X(lTsSustain,  "l_ts_sustain", "Sustain",          Float, -100, 100, 0, Lin, 0, "%", "", Loud, "Transient") \
    X(lSmile,      "l_smile",      "Smile",            Float, 0, 100, 0, Lin, 0, "%", "", Loud, "Tone") \
    /* ---------------- WIDTH ---------------- */ \
    X(wdOn,        "wd_on",        "Width On",         Bool, 0, 1, 1, Lin, 0, "", "", Width, "Module") \
    X(wdMix,       "wd_mix",       "Width Mix",        Float, 0, 100, 100, Lin, 0, "%", "", Width, "Module") \
    X(wdWidth,     "wd_width",     "Stereo Width",     Float, 0, 200, 110, Lin, 0, "%", "", Width, "Stereo") \
    X(wdMid,       "wd_mid",       "Mid Gain",         Float, -12, 6, 0, Lin, 0, "dB", "", Width, "Stereo") \
    X(wdSide,      "wd_side",      "Side Gain",        Float, -12, 12, 0, Lin, 0, "dB", "", Width, "Stereo") \
    X(wdLoWidth,   "wd_lo_width",  "Low Width",        Float, 0, 200, 100, Lin, 0, "%", "", Width, "Stereo") \
    X(wdHiWidth,   "wd_hi_width",  "High Width",       Float, 0, 200, 115, Lin, 0, "%", "", Width, "Stereo") \
    X(wdXover,     "wd_xover",     "Width Crossover",  Float, 80, 2000, 300, Log, 0, "Hz", "", Width, "Stereo") \
    X(wdMonoIn,    "wd_mono_in",   "Mono to Stereo",   Bool, 0, 1, 0, Lin, 0, "", "", Width, "Stereo") \
    X(wdHaas,      "wd_haas",      "Haas Time",        Float, 0, 40, 12, Lin, 0, "ms", "", Width, "Haas") \
    X(wdHaasAmt,   "wd_haas_amt",  "Haas",             Float, 0, 100, 0, Lin, 0, "%", "", Width, "Haas") \
    X(wdHaasDetune,"wd_haas_detune","Haas Detune",     Float, 0, 100, 0, Lin, 0, "%", "", Width, "Haas") \
    X(wdHaasMode,  "wd_haas_mode", "Haas Mode",        Choice, 0, 1, 0, Lin, 0, "", "Mono-safe|Classic", Width, "Haas") \
    X(wdDecor,     "wd_decor",     "Decorrelation",    Float, 0, 100, 25, Lin, 0, "%", "", Width, "Decorrelation") \
    X(wdDecorType, "wd_decor_type","Decorrelator",     Choice, 0, 1, 0, Lin, 0, "", "Velvet|Allpass", Width, "Decorrelation") \
    X(wdDecorSeed, "wd_decor_seed","Seed",             Int, 1, 64, 7, Lin, 0, "", "", Width, "Decorrelation") \
    X(wdDecorLen,  "wd_decor_len", "Velvet Length",    Float, 10, 40, 30, Lin, 0, "ms", "", Width, "Decorrelation") \
    X(wdProtect,   "wd_protect",   "Transient Guard",  Float, 0, 100, 70, Lin, 0, "%", "", Width, "Decorrelation") \
    /* ---------------- SPACE ---------------- */ \
    X(sOn,         "s_on",         "Space On",         Bool, 0, 1, 1, Lin, 0, "", "", Space, "Module") \
    X(sMix,        "s_mix",        "Space Mix",        Float, 0, 100, 25, Lin, 0, "%", "", Space, "Module") \
    X(sAlgo,       "s_algo",       "Algorithm",        Choice, 0, 1, 0, Lin, 0, "", "FDN|Plate", Space, "Reverb") \
    X(sLines,      "s_lines",      "FDN Lines",        Choice, 0, 1, 1, Lin, 0, "", "8|16", Space, "Reverb") \
    X(sMatrix,     "s_matrix",     "FDN Matrix",       Choice, 0, 1, 1, Lin, 0, "", "Householder|Hadamard", Space, "Reverb") \
    X(sSize,       "s_size",       "Room Size",        Float, 0, 100, 50, Lin, 0, "%", "", Space, "Reverb") \
    X(sDecay,      "s_decay",      "Decay",            Float, 0.1f, 60, 2.8f, Log, 0, "s", "", Space, "Reverb") \
    X(sDiff,       "s_diff",       "Diffusion",        Float, 0, 100, 75, Lin, 0, "%", "", Space, "Reverb") \
    X(sLoMult,     "s_lo_mult",    "Low Decay",        Float, 0.25f, 4, 1.3f, Log, 0, "x", "", Space, "Character") \
    X(sHiMult,     "s_hi_mult",    "High Decay",       Float, 0.1f, 2, 0.55f, Log, 0, "x", "", Space, "Character") \
    X(sLoX,        "s_lo_x",       "Low Cross",        Float, 80, 1000, 250, Log, 0, "Hz", "", Space, "Character") \
    X(sHiX,        "s_hi_x",       "High Cross",       Float, 1000, 12000, 4000, Log, 0, "Hz", "", Space, "Character") \
    X(sDamp,       "s_damp",       "Air Absorption",   Float, 0, 100, 35, Lin, 0, "%", "", Space, "Character") \
    X(sModDepth,   "s_mod_depth",  "Reverb Mod",       Float, 0, 100, 35, Lin, 0, "%", "", Space, "Character") \
    X(sModRate,    "s_mod_rate",   "Mod Rate",         Float, 0.05f, 5, 0.5f, Log, 0, "Hz", "", Space, "Character") \
    X(sLoCut,      "s_locut",      "Wet Low Cut",      Float, 20, 1000, 60, Log, 0, "Hz", "", Space, "Character") \
    X(sHiCut,      "s_hicut",      "Wet High Cut",     Float, 1000, 20000, 14000, Log, 0, "Hz", "", Space, "Character") \
    X(sWidth,      "s_width",      "Wet Width",        Float, 0, 200, 100, Lin, 0, "%", "", Space, "Character") \
    X(sPredelay,   "s_predelay",   "Pre-delay",        Float, 0, 500, 20, Skew, 80, "ms", "", Space, "Early & Pre") \
    X(sPdSync,     "s_pd_sync",    "Pre-delay Sync",   Bool, 0, 1, 0, Lin, 0, "", "", Space, "Early & Pre") \
    X(sPdDiv,      "s_pd_div",     "Pre-delay Note",   Choice, 0, 12, 3, Lin, 0, "", COLOSSUS_DIVS, Space, "Early & Pre") \
    X(sErLevel,    "s_er_level",   "Early Level",      Float, 0, 100, 35, Lin, 0, "%", "", Space, "Early & Pre") \
    X(sDistance,   "s_distance",   "Distance",         Float, 0, 100, 20, Lin, 0, "%", "", Space, "Early & Pre") \
    X(sShimAmt,    "s_shim_amt",   "Shimmer",          Float, 0, 100, 0, Lin, 0, "%", "", Space, "Shimmer & Freeze") \
    X(sShimMode,   "s_shim_mode",  "Shimmer Mode",     Choice, 0, 2, 0, Lin, 0, "", "Single|Dual|Reverse", Space, "Shimmer & Freeze") \
    X(sShimPitch,  "s_shim_pitch", "Shimmer Pitch",    Int, -24, 24, 12, Lin, 0, "st", "", Space, "Shimmer & Freeze") \
    X(sShimPitch2, "s_shim_pitch2","Shimmer Pitch 2",  Int, -24, 24, -12, Lin, 0, "st", "", Space, "Shimmer & Freeze") \
    X(sFreeze,     "s_freeze",     "Freeze",           Bool, 0, 1, 0, Lin, 0, "", "", Space, "Shimmer & Freeze") \
    X(sDuck,       "s_duck",       "Ducking",          Float, 0, 100, 0, Lin, 0, "%", "", Space, "Dynamics") \
    X(sDuckRel,    "s_duck_rel",   "Duck Release",     Float, 20, 2000, 250, Log, 0, "ms", "", Space, "Dynamics") \
    X(sGate,       "s_gate",       "Gate",             Bool, 0, 1, 0, Lin, 0, "", "", Space, "Dynamics") \
    X(sGateThr,    "s_gate_thr",   "Gate Threshold",   Float, -60, 0, -30, Lin, 0, "dB", "", Space, "Dynamics") \
    X(sGateHold,   "s_gate_hold",  "Gate Hold",        Float, 10, 1000, 250, Log, 0, "ms", "", Space, "Dynamics") \
    X(sSwell,      "s_swell",      "Swell",            Float, 0, 100, 0, Lin, 0, "%", "", Space, "Dynamics") \
    X(dOn,         "d_on",         "Delay On",         Bool, 0, 1, 0, Lin, 0, "", "", Space, "Delay") \
    X(dMode,       "d_mode",       "Delay Mode",       Choice, 0, 2, 1, Lin, 0, "", "Stereo|Ping-Pong|Multitap", Space, "Delay") \
    X(dTime,       "d_time",       "Delay Time",       Float, 1, 2000, 375, Log, 0, "ms", "", Space, "Delay") \
    X(dSync,       "d_sync",       "Delay Sync",       Bool, 0, 1, 1, Lin, 0, "", "", Space, "Delay") \
    X(dDiv,        "d_div",        "Delay Note",       Choice, 0, 12, 7, Lin, 0, "", COLOSSUS_DIVS, Space, "Delay") \
    X(dFb,         "d_fb",         "Feedback",         Float, 0, 95, 35, Lin, 0, "%", "", Space, "Delay") \
    X(dLevel,      "d_level",      "Delay Level",      Float, 0, 100, 25, Lin, 0, "%", "", Space, "Delay") \
    X(dToVerb,     "d_to_verb",    "Delay > Reverb",   Float, 0, 100, 30, Lin, 0, "%", "", Space, "Delay") \
    X(dLoCut,      "d_locut",      "Delay Low Cut",    Float, 20, 2000, 150, Log, 0, "Hz", "", Space, "Delay") \
    X(dHiCut,      "d_hicut",      "Delay High Cut",   Float, 1000, 20000, 6000, Log, 0, "Hz", "", Space, "Delay") \
    X(dMod,        "d_mod",        "Delay Mod",        Float, 0, 100, 15, Lin, 0, "%", "", Space, "Delay") \
    X(cOn,         "c_on",         "Convolution On",   Bool, 0, 1, 0, Lin, 0, "", "", Space, "Convolution") \
    X(cIr,         "c_ir",         "Impulse",          Choice, 0, 9, 0, Lin, 0, "", "Cathedral|Silo|Tunnel|Canyon|Void|User|Covered Slip|Yarn Store|Submarine|Shelter", Space, "Convolution") \
    X(cLevel,      "c_level",      "Conv Level",       Float, 0, 100, 50, Lin, 0, "%", "", Space, "Convolution") \
    /* ---------------- TIME ---------------- */ \
    X(tmOn,        "tm_on",        "Time On",          Bool, 0, 1, 0, Lin, 0, "", "", Time, "Module") \
    X(tmMix,       "tm_mix",       "Time Mix",         Float, 0, 100, 50, Lin, 0, "%", "", Time, "Module") \
    X(tmBlur,      "tm_blur",      "Blur",             Float, 0, 100, 60, Lin, 0, "%", "", Time, "Spectral") \
    X(tmMode,      "tm_mode",      "Blur Mode",        Choice, 0, 1, 0, Lin, 0, "", "PaulStretch|MultiRes", Time, "Spectral") \
    X(tmWindow,    "tm_window",    "Window",           Choice, 0, 4, 2, Lin, 0, "", "Small|Medium|Large|Huge|Colossal", Time, "Spectral") \
    X(tmSmear,     "tm_smear",     "Smear",            Float, 0, 100, 50, Lin, 0, "%", "", Time, "Spectral") \
    X(tmFreeze,    "tm_freeze",    "Spectral Freeze",  Bool, 0, 1, 0, Lin, 0, "", "", Time, "Spectral") \
    X(tmGrainAmt,  "tm_grain_amt", "Granular",         Float, 0, 100, 0, Lin, 0, "%", "", Time, "Granular") \
    X(tmGrainSize, "tm_grain_size","Grain Size",       Float, 10, 500, 120, Log, 0, "ms", "", Time, "Granular") \
    X(tmGrainDens, "tm_grain_dens","Grain Density",    Float, 1, 100, 18, Log, 0, "/s", "", Time, "Granular") \
    X(tmGrainSpray,"tm_grain_spray","Spray",           Float, 0, 100, 40, Lin, 0, "%", "", Time, "Granular") \
    X(tmGrainPitch,"tm_grain_pitch","Grain Pitch",     Int, -24, 24, 0, Lin, 0, "st", "", Time, "Granular") \
    X(tmGrainPRand,"tm_grain_prand","Pitch Random",    Float, 0, 12, 0, Lin, 0, "st", "", Time, "Granular") \
    X(tmGrainRev,  "tm_grain_rev", "Reverse",          Float, 0, 100, 20, Lin, 0, "%", "", Time, "Granular") \
    X(tmGrainPan,  "tm_grain_pan", "Grain Pan",        Float, 0, 100, 70, Lin, 0, "%", "", Time, "Granular") \
    X(tmResAmt,    "tm_res_amt",   "Resonator",        Float, 0, 100, 0, Lin, 0, "%", "", Time, "Resonator") \
    X(tmResRoot,   "tm_res_root",  "Root Note",        Int, 24, 72, 36, Lin, 0, "note", "", Time, "Resonator") \
    X(tmResChord,  "tm_res_chord", "Chord",            Choice, 0, 8, 3, Lin, 0, "", "Unison|Octaves|Fifths|Minor|Major|Sus4|Minor 7|Dark Cluster|Phrygian", Time, "Resonator") \
    X(tmResDecay,  "tm_res_decay", "Res Decay",        Float, 0.1f, 10, 2.5f, Log, 0, "s", "", Time, "Resonator") \
    X(tmResBright, "tm_res_bright","Res Brightness",   Float, 0, 100, 40, Lin, 0, "%", "", Time, "Resonator") \
    /* ---------------- MOTION ---------------- */ \
    X(moOn,        "mo_on",        "Motion On",        Bool, 0, 1, 0, Lin, 0, "", "", Motion, "Module") \
    X(moMix,       "mo_mix",       "Motion Mix",       Float, 0, 100, 100, Lin, 0, "%", "", Motion, "Module") \
    X(moDepth,     "mo_depth",     "Mod Depth",        Float, 0, 100, 50, Lin, 0, "%", "", Motion, "Module") \
    X(moPanMode,   "mo_pan_mode",  "Pan Mode",         Choice, 0, 1, 0, Lin, 0, "", "Auto-pan|Rotary", Motion, "Pan & Rotate") \
    X(moPanRate,   "mo_pan_rate",  "Pan Rate",         Float, 0.01f, 10, 0.15f, Log, 0, "Hz", "", Motion, "Pan & Rotate") \
    X(moPanDepth,  "mo_pan_depth", "Pan Depth",        Float, 0, 100, 0, Lin, 0, "%", "", Motion, "Pan & Rotate") \
    X(moDoppler,   "mo_doppler",   "Doppler",          Float, 0, 100, 0, Lin, 0, "%", "", Motion, "Pan & Rotate") \
    X(moBreathe,   "mo_breathe",   "Width Breath",     Float, 0, 100, 0, Lin, 0, "%", "", Motion, "Breath & Filter") \
    X(moBreatheRate,"mo_breathe_rate","Breath Rate",   Float, 0.01f, 5, 0.1f, Log, 0, "Hz", "", Motion, "Breath & Filter") \
    X(moFiltType,  "mo_filt_type", "Filter",           Choice, 0, 3, 0, Lin, 0, "", "Off|Low-pass|Band-pass|High-pass", Motion, "Breath & Filter") \
    X(moFiltCut,   "mo_filt_cut",  "Cutoff",           Float, 20, 20000, 8000, Log, 0, "Hz", "", Motion, "Breath & Filter") \
    X(moFiltRes,   "mo_filt_res",  "Resonance",        Float, 0, 100, 20, Lin, 0, "%", "", Motion, "Breath & Filter") \
    X(moL1Rate,    "mo_l1_rate",   "LFO 1 Rate",       Float, 0.01f, 20, 0.2f, Log, 0, "Hz", "", Motion, "LFO 1") \
    X(moL1Shape,   "mo_l1_shape",  "LFO 1 Shape",      Choice, 0, 6, 0, Lin, 0, "", "Sine|Triangle|Saw Up|Saw Down|Square|S&H|Drift", Motion, "LFO 1") \
    X(moL1Sync,    "mo_l1_sync",   "LFO 1 Sync",       Bool, 0, 1, 0, Lin, 0, "", "", Motion, "LFO 1") \
    X(moL1Div,     "mo_l1_div",    "LFO 1 Note",       Choice, 0, 10, 4, Lin, 0, "", COLOSSUS_LFO_DIVS, Motion, "LFO 1") \
    X(moL2Rate,    "mo_l2_rate",   "LFO 2 Rate",       Float, 0.01f, 20, 0.07f, Log, 0, "Hz", "", Motion, "LFO 2") \
    X(moL2Shape,   "mo_l2_shape",  "LFO 2 Shape",      Choice, 0, 6, 6, Lin, 0, "", "Sine|Triangle|Saw Up|Saw Down|Square|S&H|Drift", Motion, "LFO 2") \
    X(moL2Sync,    "mo_l2_sync",   "LFO 2 Sync",       Bool, 0, 1, 0, Lin, 0, "", "", Motion, "LFO 2") \
    X(moL2Div,     "mo_l2_div",    "LFO 2 Note",       Choice, 0, 10, 2, Lin, 0, "", COLOSSUS_LFO_DIVS, Motion, "LFO 2") \
    X(moEnvAtt,    "mo_env_att",   "Env Attack",       Float, 1, 200, 10, Log, 0, "ms", "", Motion, "Envelope") \
    X(moEnvRel,    "mo_env_rel",   "Env Release",      Float, 20, 2000, 300, Log, 0, "ms", "", Motion, "Envelope") \
    X(moEnvSens,   "mo_env_sens",  "Env Sensitivity",  Float, 0, 100, 50, Lin, 0, "%", "", Motion, "Envelope") \
    COLOSSUS_MOD_SLOT(1) COLOSSUS_MOD_SLOT(2) COLOSSUS_MOD_SLOT(3) COLOSSUS_MOD_SLOT(4) \
    COLOSSUS_MOD_SLOT(5) COLOSSUS_MOD_SLOT(6) COLOSSUS_MOD_SLOT(7) COLOSSUS_MOD_SLOT(8) \
    /* ---------------- IMPACT ---------------- */ \
    X(imOn,        "im_on",        "Impact On",        Bool, 0, 1, 0, Lin, 0, "", "", Impact, "Module") \
    X(imSens,      "im_sens",      "Sensitivity",      Float, 0, 100, 50, Lin, 0, "%", "", Impact, "Detector") \
    X(imBraam,     "im_braam",     "Braam",            Bool, 0, 1, 0, Lin, 0, "", "", Impact, "Detector") \
    X(imDrop,      "im_drop",      "Sub Drop",         Float, 0, 100, 50, Lin, 0, "%", "", Impact, "Sub Drop") \
    X(imDropLen,   "im_drop_len",  "Drop Length",      Float, 50, 2000, 600, Log, 0, "ms", "", Impact, "Sub Drop") \
    X(imDropStart, "im_drop_start","Drop Start",       Float, 40, 400, 120, Log, 0, "Hz", "", Impact, "Sub Drop") \
    X(imDropEnd,   "im_drop_end",  "Drop End",         Float, 20, 100, 32, Log, 0, "Hz", "", Impact, "Sub Drop") \
    X(imTail,      "im_tail",      "Tail Boost",       Float, 0, 100, 40, Lin, 0, "%", "", Impact, "Tail & Contrast") \
    X(imContrast,  "im_contrast",  "Contrast",         Float, 0, 100, 30, Lin, 0, "%", "", Impact, "Tail & Contrast") \
    X(imContrastTime,"im_contrast_time","Contrast Time",Float, 5, 200, 40, Log, 0, "ms", "", Impact, "Tail & Contrast") \
    /* ---------------- SAFETY ---------------- */ \
    X(sfOn,        "sf_on",        "Safety On",        Bool, 0, 1, 1, Lin, 0, "", "", Safety, "Module") \
    X(sfBassMono,  "sf_bass_mono", "Bass Mono",        Bool, 0, 1, 1, Lin, 0, "", "", Safety, "Stereo") \
    X(sfBassFreq,  "sf_bass_freq", "Mono Below",       Float, 20, 500, 120, Log, 0, "Hz", "", Safety, "Stereo") \
    X(sfMonoSafe,  "sf_mono_safe", "Mono Safe",        Bool, 0, 1, 1, Lin, 0, "", "", Safety, "Stereo") \
    X(sfTilt,      "sf_tilt",      "Tilt",             Float, -6, 6, 0, Lin, 0, "dB", "", Safety, "Tone") \
    X(sfAutoGain,  "sf_autogain",  "Auto Gain",        Bool, 0, 1, 1, Lin, 0, "", "", Safety, "Level") \
    X(sfLComp,     "sf_lcomp",     "Loudness Comp",    Float, 0, 100, 50, Lin, 0, "%", "", Safety, "Level") \
    X(sfClip,      "sf_clip",      "Soft Clip",        Bool, 0, 1, 1, Lin, 0, "", "", Safety, "Output") \
    X(sfCeiling,   "sf_ceiling",   "Ceiling",          Float, -12, 0, -0.3f, Lin, 0, "dB", "", Safety, "Output")

namespace colossus
{
enum class Kind { Float, Bool, Choice, Int };
enum class Curve { Lin, Log, Skew };
enum class Group { Global, Macro, Weight, Thick, Loud, Width, Space, Time, Motion, Mod, Impact, Safety };

enum class P : int
{
#define X(id, ...) id,
    COLOSSUS_PARAMS
#undef X
    count
};

constexpr int kNumParams = static_cast<int> (P::count);
constexpr int idx (P p) noexcept { return static_cast<int> (p); }

struct ParamSpec
{
    const char* key;
    const char* name;
    Kind kind;
    float minValue, maxValue, defaultValue;
    Curve curve;
    float aux;
    const char* unit;
    const char* choices;
    Group group;
    const char* section;
};

inline constexpr ParamSpec kParamSpecs[kNumParams] = {
#define X(id, key, name, kind, mn, mx, df, curve, aux, unit, choices, group, section) \
    { key, name, Kind::kind, (float) (mn), (float) (mx), (float) (df), Curve::curve, (float) (aux), unit, choices, Group::group, section },
    COLOSSUS_PARAMS
#undef X
};

inline const ParamSpec& spec (P p) noexcept { return kParamSpecs[idx (p)]; }

// Normalised <-> plain conversions matching the APVTS ranges exactly.
float toNormalised (const ParamSpec& s, float plain) noexcept;
float fromNormalised (const ParamSpec& s, float norm) noexcept;

// Musical note divisions (in quarter-note beats) for the tempo-sync choices.
float noteDivisionBeats (int choiceIndex) noexcept;    // COLOSSUS_DIVS
double lfoDivisionBeats (int choiceIndex) noexcept;    // COLOSSUS_LFO_DIVS

} // namespace colossus
