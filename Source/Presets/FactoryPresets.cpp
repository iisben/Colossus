#include "FactoryPresets.h"

// Factory presets.  Values are plain parameter values (choices = index);
// everything not listed stays at its default.  SIZE is bipolar around 40, so a
// preset's Advanced values are its "room" and SIZE scales it from untouched (0)
// to colossal (100): decay is multiplied by about 3.75^((SIZE-40)/60).
//
// Choice indices used below:
//   s_algo 0 FDN 1 Plate | s_shim_mode 0 Single 1 Dual 2 Reverse
//   d_mode 0 Stereo 1 Ping-Pong 2 Multitap
//   d_div, s_pd_div 3 1/16 4 1/16D 5 1/8T 6 1/8 7 1/8D 9 1/4 10 1/4D 11 1/2
//   c_ir 0 Cathedral 1 Silo 2 Tunnel 3 Canyon 4 Void 6 Covered Slip 7 Yarn Store 8 Submarine 9 Shelter
//   tm_mode 0 PaulStretch 1 MultiRes | tm_window 2 Large 3 Huge 4 Colossal
//   tm_res_chord 1 Octaves 2 Fifths 3 Minor 7 Dark Cluster 8 Phrygian | t_ens_mode 0..3 = I..IV
//   tm_res_root is a MIDI note (60 = middle C, shown as C3)
//   t_sat_*_type 0 Tape 1 Tube 2 Hard | w_pb_type 0 Full-wave
//   mo_filt_type 1 LP 2 BP 3 HP | LFO shape 0 Sine 2 Saw Up 3 Saw Down 5 S&H 6 Drift
//   LFO note (mo_l*_div) 2 4 Bars 6 1/4 7 1/8 | mod src 1 LFO 1 2 LFO 2
//   mod dst 1 Reverb Size 3 Reverb Mix 5 Shimmer 7 Width 9 Decorrelation 10 Filter Cutoff 23 Tilt
//
// The second half of each category (the entries with a comment) was added after
// the 1.0 audit; each comment says what the preset is for.

namespace colossus
{
const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        // ------------------------------------------------------------ Pads
        { "Cathedral of Ash", "Pads",
          { { "m_size", 75 }, { "m_air", 15 }, { "s_decay", 3.8f }, { "s_mix", 32 }, { "s_predelay", 40 }, { "s_lo_mult", 1.0f },
            { "s_hi_mult", 0.45f }, { "s_damp", 45 }, { "s_shim_amt", 6 }, { "s_er_level", 25 }, { "wd_decor", 35 },
            { "c_on", 1 }, { "c_ir", 0 }, { "c_level", 30 } } },
        { "Leviathan Bloom", "Pads",
          { { "m_size", 70 }, { "m_width", 25 }, { "s_decay", 5 }, { "s_mix", 30 }, { "s_swell", 55 }, { "s_mod_depth", 50 },
            { "t_on", 1 }, { "t_ens_amt", 35 }, { "t_ens_mode", 2 } } },
        { "Frozen Choir", "Pads",
          { { "m_size", 72 }, { "s_decay", 2.5f }, { "s_shim_amt", 15 }, { "s_shim_mode", 1 }, { "tm_on", 1 }, { "tm_mix", 35 },
            { "tm_blur", 25 }, { "tm_grain_amt", 45 }, { "tm_grain_size", 220 }, { "tm_grain_dens", 28 }, { "tm_grain_spray", 65 },
            { "tm_grain_pan", 85 }, { "tm_grain_rev", 30 } } },
        { "Velvet Abyss", "Pads",
          { { "m_size", 62 }, { "m_weight", 25 }, { "s_algo", 1 }, { "s_decay", 4 }, { "s_mix", 30 }, { "s_hi_mult", 0.35f },
            { "s_hicut", 7000 }, { "s_mod_depth", 45 }, { "w_contour", 15 } } },
        { "Glass Horizon", "Pads",
          { { "m_size", 68 }, { "m_air", 45 }, { "m_width", 35 }, { "s_decay", 3.3f }, { "s_mix", 28 }, { "s_shim_amt", 10 },
            { "s_shim_pitch", 12 }, { "s_hi_mult", 0.7f } } },
        // Slow, wide, endlessly moving wash for synth pads.
        { "Nebula Drift", "Pads",
          { { "m_size", 72 }, { "m_width", 30 }, { "m_motion", 35 }, { "s_decay", 5.5f }, { "s_mix", 34 }, { "s_predelay", 35 },
            { "s_diff", 85 }, { "s_mod_depth", 50 }, { "s_mod_rate", 0.3f }, { "s_lo_mult", 1.1f }, { "s_hi_mult", 0.5f },
            { "s_hicut", 11000 }, { "s_locut", 90 }, { "wd_decor", 40 }, { "mo_on", 1 }, { "mo_pan_rate", 0.05f },
            { "mo_breathe_rate", 0.07f }, { "mo_l1_rate", 0.11f }, { "mo_s1_src", 2 }, { "mo_s1_dst", 7 }, { "mo_s1_amt", 25 },
            { "mo_s2_src", 1 }, { "mo_s2_dst", 9 }, { "mo_s2_amt", 30 } } },
        // String-machine ensemble in a warm, distant hall: synth strings, string pads.
        { "Ossuary Strings", "Pads",
          { { "m_size", 60 }, { "m_depth", 25 }, { "t_on", 1 }, { "t_ens_amt", 45 }, { "t_ens_mode", 0 }, { "t_ens_depth", 65 },
            { "s_decay", 3.8f }, { "s_mix", 30 }, { "s_predelay", 28 }, { "s_lo_mult", 1.25f }, { "s_hi_mult", 0.5f },
            { "s_er_level", 30 }, { "s_hicut", 10000 }, { "w_contour", 15 }, { "sf_tilt", -0.5f } } },
        // Celestial octave + fifth shimmer over a bright hall.
        { "Aurora Veil", "Pads",
          { { "m_size", 68 }, { "m_air", 30 }, { "m_width", 20 }, { "s_shim_mode", 1 }, { "s_shim_pitch", 12 },
            { "s_shim_pitch2", 7 }, { "s_shim_amt", 16 }, { "s_decay", 2.5f }, { "s_mix", 30 }, { "s_hi_mult", 0.75f },
            { "s_hicut", 15000 }, { "s_locut", 120 }, { "s_mod_depth", 45 }, { "t_on", 1 }, { "t_air_freq", 6000 } } },
        // Subterranean pad: octave-down shadow, heavy lows, the Void impulse under a dark hall.
        { "Underworld", "Pads",
          { { "m_size", 70 }, { "m_weight", 20 }, { "m_depth", 20 }, { "s_decay", 6 }, { "s_mix", 35 }, { "s_lo_mult", 1.6f },
            { "s_hi_mult", 0.3f }, { "s_hicut", 6500 }, { "s_damp", 60 }, { "s_predelay", 45 }, { "s_mod_depth", 40 },
            { "t_on", 1 }, { "t_oct_m1", 12 }, { "c_on", 1 }, { "c_ir", 4 }, { "c_level", 30 }, { "sf_tilt", -1.5f } } },
        // Quarter-note filter and width pulse locked to the host tempo.
        { "Tidal Pulse", "Pads",
          { { "m_size", 58 }, { "m_width", 20 }, { "s_decay", 3.5f }, { "s_mix", 28 }, { "s_pd_sync", 1 }, { "s_pd_div", 3 },
            { "mo_on", 1 }, { "mo_depth", 70 }, { "mo_filt_type", 1 }, { "mo_filt_cut", 2500 }, { "mo_filt_res", 25 },
            { "mo_l1_shape", 0 }, { "mo_l1_sync", 1 }, { "mo_l1_div", 6 }, { "mo_s1_src", 1 }, { "mo_s1_dst", 10 },
            { "mo_s1_amt", 30 }, { "mo_s2_src", 1 }, { "mo_s2_dst", 7 }, { "mo_s2_amt", 20 } } },

        // ---------------------------------------------------------- Vocals
        { "Void Choir", "Vocals",
          { { "m_size", 70 }, { "s_decay", 3.2f }, { "s_predelay", 70 }, { "s_mix", 30 }, { "s_duck", 45 }, { "s_duck_rel", 400 },
            { "s_shim_amt", 6 }, { "s_hi_mult", 0.5f }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 9 }, { "d_fb", 30 },
            { "d_level", 15 }, { "d_to_verb", 50 } } },
        { "Hollow Saint", "Vocals",
          { { "m_size", 58 }, { "m_air", 15 }, { "s_algo", 1 }, { "s_decay", 3 }, { "s_predelay", 60 }, { "s_mix", 25 },
            { "s_duck", 30 }, { "t_on", 1 }, { "t_dbl_amt", 40 } } },
        { "Phantom Doubles", "Vocals",
          { { "m_size", 45 }, { "m_width", 55 }, { "s_decay", 2.2f }, { "s_mix", 18 }, { "t_on", 1 }, { "t_dbl_amt", 30 },
            { "t_dbl_cents", 12 } } },
        { "Cold Sermon", "Vocals",
          { { "m_size", 60 }, { "s_decay", 3 }, { "s_mix", 28 }, { "s_duck", 40 }, { "c_on", 1 }, { "c_ir", 2 }, { "c_level", 55 },
            { "d_on", 1 }, { "d_div", 7 }, { "d_fb", 40 }, { "d_level", 22 }, { "d_hicut", 4500 } } },
        { "Wraith Whisper", "Vocals",
          { { "m_size", 66 }, { "m_air", 45 }, { "s_decay", 2.6f }, { "s_predelay", 50 }, { "s_mix", 27 }, { "s_duck", 30 },
            { "s_shim_mode", 2 }, { "s_shim_amt", 14 }, { "t_on", 1 }, { "t_air", 25 } } },
        // Polished lead vocal: bright plate, quarter-note echoes, ducked so the words stay in front.
        { "Coronation", "Vocals",
          { { "m_size", 55 }, { "m_air", 15 }, { "m_width", 10 }, { "s_algo", 1 }, { "s_decay", 2.4f }, { "s_mix", 24 },
            { "s_predelay", 70 }, { "s_duck", 50 }, { "s_duck_rel", 350 }, { "s_hi_mult", 0.7f }, { "s_locut", 180 },
            { "s_hicut", 12000 }, { "s_er_level", 20 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 9 }, { "d_fb", 28 },
            { "d_level", 14 }, { "d_to_verb", 45 }, { "d_locut", 300 }, { "d_hicut", 5500 }, { "t_on", 1 }, { "t_air", 12 },
            { "t_air_freq", 5000 }, { "t_air_shelf", 1.5f } } },
        // One voice becomes a choir: six-voice unison, ensemble and a wide hall.
        { "Legion", "Vocals",
          { { "m_size", 66 }, { "m_width", 35 }, { "t_on", 1 }, { "t_uni_amt", 45 }, { "t_uni_voices", 6 },
            { "t_uni_detune", 14 }, { "t_uni_spread", 90 }, { "t_ens_amt", 25 }, { "t_ens_mode", 1 }, { "s_decay", 3.6f },
            { "s_mix", 30 }, { "s_predelay", 40 }, { "s_duck", 20 }, { "s_hi_mult", 0.55f }, { "s_locut", 150 },
            { "s_mod_depth", 45 }, { "wd_decor", 35 } } },
        // Long, dark ballad hall with a cathedral behind it; ducked, long pre-delay.
        { "Midnight Requiem", "Vocals",
          { { "m_size", 64 }, { "m_depth", 15 }, { "s_decay", 4.2f }, { "s_mix", 27 }, { "s_predelay", 75 }, { "s_duck", 40 },
            { "s_duck_rel", 500 }, { "s_lo_mult", 1.1f }, { "s_hi_mult", 0.45f }, { "s_hicut", 9000 }, { "s_locut", 160 },
            { "s_er_level", 18 }, { "s_mod_depth", 40 }, { "c_on", 1 }, { "c_ir", 0 }, { "c_level", 35 }, { "sf_tilt", -0.5f } } },
        // Modern rap / trap vocal: tight doubled width, short dark plate, eighth slap, hard ducking.
        { "Smoke & Concrete", "Vocals",
          { { "m_size", 42 }, { "m_width", 18 }, { "s_algo", 1 }, { "s_decay", 1.3f }, { "s_mix", 16 }, { "s_predelay", 20 },
            { "s_duck", 60 }, { "s_duck_rel", 250 }, { "s_hi_mult", 0.6f }, { "s_locut", 250 }, { "s_hicut", 10000 },
            { "s_er_level", 25 }, { "d_on", 1 }, { "d_mode", 0 }, { "d_div", 6 }, { "d_fb", 15 }, { "d_level", 12 },
            { "d_to_verb", 20 }, { "d_locut", 400 }, { "d_hicut", 4500 }, { "t_on", 1 }, { "t_dbl_amt", 25 },
            { "t_dbl_cents", 7 }, { "t_dbl_delay", 11 }, { "t_sat_drive", 8 }, { "t_air", 10 }, { "l_on", 1 },
            { "l_ott_depth", 12 } } },
        // Voice from beyond: band-limited, driven, drifting like a tuning radio, in a metal silo.
        { "Seance Radio", "Vocals",
          { { "m_size", 50 }, { "mo_on", 1 }, { "mo_filt_type", 2 }, { "mo_filt_cut", 1500 }, { "mo_filt_res", 35 },
            { "mo_s1_src", 2 }, { "mo_s1_dst", 10 }, { "mo_s1_amt", 20 }, { "t_on", 1 }, { "t_dist_amt", 30 },
            { "t_dist_drive", 55 }, { "t_dist_tone", 3500 }, { "c_on", 1 }, { "c_ir", 1 }, { "c_level", 30 },
            { "s_decay", 2.5f }, { "s_mix", 26 }, { "s_predelay", 25 }, { "d_on", 1 }, { "d_mode", 0 }, { "d_div", 7 },
            { "d_fb", 30 }, { "d_level", 16 }, { "sf_tilt", -1 } } },

        // ----------------------------------------------------------- Drums
        { "Titan Kit", "Drums",
          { { "m_size", 58 }, { "m_weight", 20 }, { "s_decay", 2.2f }, { "s_mix", 22 }, { "s_size", 70 }, { "s_er_level", 50 },
            { "l_on", 1 }, { "l_ott_depth", 30 }, { "l_ts_attack", 30 }, { "l_ts_sustain", -10 } } },
        { "Monolith Gate", "Drums",
          { { "m_size", 70 }, { "s_decay", 4 }, { "s_mix", 30 }, { "s_diff", 85 }, { "s_er_level", 55 }, { "s_gate", 1 },
            { "s_gate_thr", -32 }, { "s_gate_hold", 280 }, { "l_on", 1 }, { "l_ts_attack", 20 } } },
        { "Siege Engine", "Drums",
          { { "m_size", 55 }, { "s_decay", 2.5f }, { "s_mix", 20 }, { "l_on", 1 }, { "l_ny_amt", 45 }, { "l_ny_squash", 65 },
            { "t_on", 1 }, { "t_sat_drive", 30 }, { "im_on", 1 }, { "im_drop", 30 }, { "im_tail", 35 }, { "im_contrast", 25 } } },
        { "Catacomb Room", "Drums",
          { { "m_size", 48 }, { "s_decay", 2.4f }, { "s_mix", 24 }, { "s_er_level", 45 }, { "c_on", 1 }, { "c_ir", 2 }, { "c_level", 45 },
            { "l_on", 1 }, { "l_ott_depth", 18 } } },
        { "Colossus Drums", "Drums",
          { { "m_size", 82 }, { "m_density", 30 }, { "m_weight", 30 }, { "s_decay", 2.6f }, { "s_mix", 22 }, { "s_duck", 25 },
            { "l_ts_attack", 20 }, { "im_on", 1 }, { "im_tail", 40 }, { "im_drop", 25 } } },
        // Arena-rock drum plate: punchy attack, tight lows, a bright snare tail.
        { "Arena of Kings", "Drums",
          { { "m_size", 60 }, { "s_algo", 1 }, { "s_decay", 2 }, { "s_mix", 18 }, { "s_predelay", 12 }, { "s_locut", 220 },
            { "s_hicut", 14000 }, { "s_hi_mult", 0.85f }, { "s_er_level", 40 }, { "s_diff", 85 }, { "s_mod_depth", 15 },
            { "l_on", 1 }, { "l_ts_attack", 25 }, { "l_ts_sustain", 10 }, { "l_ott_depth", 15 }, { "wd_protect", 90 },
            { "wd_decor", 30 } } },
        // Short, dense concrete room with parallel crush and tube grit for loops and breaks.
        { "Bomb Shelter", "Drums",
          { { "m_size", 45 }, { "s_size", 25 }, { "s_decay", 0.8f }, { "s_mix", 20 }, { "s_er_level", 60 }, { "s_predelay", 4 },
            { "s_locut", 150 }, { "s_hicut", 9000 }, { "s_diff", 70 }, { "s_mod_depth", 10 }, { "s_distance", 10 },
            { "l_on", 1 }, { "l_ny_amt", 40 }, { "l_ny_squash", 70 }, { "l_ts_attack", 15 }, { "l_ott_depth", 20 },
            { "t_on", 1 }, { "t_sat_drive", 25 }, { "t_sat_lo", 40 }, { "t_sat_mid", 60 }, { "t_sat_hi", 30 }, { "sf_tilt", -1 } } },
        // Toms and percussion in a canyon: the echoes roll away, the hits stay dry.
        { "Canyon Ritual", "Drums",
          { { "m_size", 66 }, { "m_weight", 15 }, { "c_on", 1 }, { "c_ir", 3 }, { "c_level", 45 }, { "s_decay", 2.6f },
            { "s_mix", 20 }, { "s_predelay", 20 }, { "s_locut", 180 }, { "s_hi_mult", 0.5f }, { "s_hicut", 9000 },
            { "s_er_level", 30 }, { "s_mod_depth", 15 }, { "l_on", 1 }, { "l_ts_attack", 20 }, { "im_on", 1 }, { "im_drop", 0 },
            { "im_tail", 30 }, { "im_contrast", 25 } } },
        // Dark lo-fi drum room: tape saturation, low-passed, squashed in parallel.
        { "Crypt Tape", "Drums",
          { { "m_size", 48 }, { "s_size", 35 }, { "s_decay", 1.2f }, { "s_mix", 22 }, { "s_er_level", 45 }, { "s_predelay", 6 },
            { "s_hicut", 6500 }, { "s_hi_mult", 0.4f }, { "s_locut", 120 }, { "t_on", 1 }, { "t_sat_drive", 35 },
            { "t_sat_lo", 60 }, { "t_sat_mid", 55 }, { "t_sat_hi", 20 }, { "t_sat_mid_type", 0 }, { "mo_on", 1 },
            { "mo_filt_type", 1 }, { "mo_filt_cut", 5500 }, { "mo_filt_res", 15 }, { "l_on", 1 }, { "l_ny_amt", 30 },
            { "l_ny_squash", 55 }, { "w_pb_amt", 40 }, { "sf_tilt", -1.5f } } },
        // Each hit stays dry and punchy, then a huge room blooms behind it.
        { "Thunderhead", "Drums",
          { { "m_size", 72 }, { "s_decay", 3.2f }, { "s_mix", 22 }, { "s_predelay", 25 }, { "s_locut", 200 },
            { "s_hi_mult", 0.5f }, { "s_hicut", 10000 }, { "s_diff", 85 }, { "s_mod_depth", 20 }, { "s_er_level", 30 },
            { "im_on", 1 }, { "im_drop", 0 }, { "im_contrast", 60 }, { "im_contrast_time", 70 }, { "im_tail", 45 },
            { "l_on", 1 }, { "l_ts_attack", 15 }, { "wd_protect", 85 } } },

        // ------------------------------------------------------------ Bass
        { "Leviathan Sub", "Bass",
          { { "m_size", 30 }, { "m_weight", 65 }, { "s_mix", 10 }, { "w_sub_amt", 20 }, { "w_sine_amt", 15 }, { "wd_width", 100 } } },
        { "Iron Floor", "Bass",
          { { "m_size", 30 }, { "m_weight", 35 }, { "s_mix", 10 }, { "t_on", 1 }, { "t_sat_drive", 40 }, { "t_sat_lo", 70 },
            { "t_sat_lo_type", 1 }, { "l_on", 1 }, { "l_ott_depth", 28 } } },
        { "Abyssal Growl", "Bass",
          { { "m_size", 32 }, { "m_weight", 40 }, { "s_mix", 12 }, { "t_on", 1 }, { "t_dist_amt", 30 }, { "t_dist_drive", 55 },
            { "t_dist_tone", 1800 }, { "t_oct_m1", 30 }, { "sf_bass_freq", 140 } } },
        { "Deep Pressure", "Bass",
          { { "m_size", 35 }, { "m_weight", 25 }, { "s_mix", 12 }, { "w_pb_amt", 55 }, { "w_pb_type", 3 }, { "w_pb_char", 55 },
            { "wd_hi_width", 150 }, { "wd_xover", 250 } } },
        // 808s that read on phones: full-wave harmonics, tube-driven lows, a hair of air above 400 Hz.
        { "Tectonic 808", "Bass",
          { { "m_size", 30 }, { "w_pb_amt", 70 }, { "w_pb_type", 0 }, { "w_pb_freq", 70 }, { "w_pb_char", 55 },
            { "w_sine_amt", 10 }, { "w_contour", 20 }, { "w_shelf", 1.5f }, { "t_on", 1 }, { "t_sat_drive", 30 },
            { "t_sat_lo", 70 }, { "t_sat_mid", 40 }, { "t_sat_hi", 10 }, { "t_sat_lo_type", 1 }, { "t_sat_x1", 180 },
            { "s_mix", 6 }, { "s_locut", 400 }, { "s_decay", 1 }, { "sf_bass_freq", 150 } } },
        // Synthwave / electro bass: mono sub, chorused and widened harmonics above 220 Hz.
        { "Black Undertow", "Bass",
          { { "m_size", 35 }, { "t_on", 1 }, { "t_ens_amt", 35 }, { "t_ens_mode", 1 }, { "t_ens_depth", 55 },
            { "wd_hi_width", 165 }, { "wd_xover", 220 }, { "wd_width", 120 }, { "wd_lo_width", 40 }, { "sf_bass_freq", 140 },
            { "l_on", 1 }, { "l_ott_depth", 18 }, { "s_mix", 8 }, { "s_locut", 350 }, { "s_decay", 1.2f } } },
        // Reese for DnB and dubstep: six detuned voices, grit, wide top, mono bottom.
        { "Kraken Reese", "Bass",
          { { "m_size", 32 }, { "t_on", 1 }, { "t_uni_amt", 45 }, { "t_uni_voices", 6 }, { "t_uni_detune", 20 },
            { "t_uni_spread", 85 }, { "t_dist_amt", 22 }, { "t_dist_drive", 60 }, { "t_dist_tone", 2800 }, { "t_sat_drive", 15 },
            { "l_on", 1 }, { "l_ott_depth", 35 }, { "l_ott_time", 35 }, { "wd_hi_width", 160 }, { "wd_xover", 250 },
            { "sf_bass_freq", 160 }, { "s_mix", 6 }, { "s_locut", 450 }, { "s_decay", 1 } } },
        // Doom and stoner fuzz bass: hard-clipped lows, tube mids, dark fuzz.
        { "Tar Pit", "Bass",
          { { "m_size", 34 }, { "t_on", 1 }, { "t_dist_amt", 45 }, { "t_dist_drive", 70 }, { "t_dist_tone", 1600 },
            { "t_sat_drive", 35 }, { "t_sat_lo", 70 }, { "t_sat_lo_type", 2 }, { "t_sat_mid", 60 }, { "w_pb_amt", 45 },
            { "l_on", 1 }, { "l_ott_depth", 18 }, { "s_mix", 10 }, { "s_locut", 300 }, { "s_decay", 1.6f }, { "s_size", 40 },
            { "sf_bass_freq", 130 }, { "sf_tilt", -1 } } },
        // Eighth-note wobble on any bass: tempo-locked resonant low-pass over driven harmonics.
        { "Behemoth Wobble", "Bass",
          { { "m_size", 32 }, { "mo_on", 1 }, { "mo_depth", 80 }, { "mo_filt_type", 1 }, { "mo_filt_cut", 450 },
            { "mo_filt_res", 45 }, { "mo_l1_shape", 0 }, { "mo_l1_sync", 1 }, { "mo_l1_div", 7 }, { "mo_s1_src", 1 },
            { "mo_s1_dst", 10 }, { "mo_s1_amt", 40 }, { "t_on", 1 }, { "t_dist_amt", 25 }, { "t_dist_drive", 55 },
            { "t_dist_tone", 3000 }, { "l_on", 1 }, { "l_ott_depth", 30 }, { "w_pb_amt", 40 }, { "s_mix", 6 },
            { "s_locut", 400 }, { "s_decay", 1 }, { "sf_bass_freq", 140 } } },
        // Atmospheric bass: the lows stay dry and mono, the harmonics bloom into a dark plate.
        { "Deepwater Halo", "Bass",
          { { "m_size", 46 }, { "s_algo", 1 }, { "s_decay", 3.5f }, { "s_mix", 20 }, { "s_locut", 450 }, { "s_hicut", 7000 },
            { "s_hi_mult", 0.45f }, { "s_predelay", 30 }, { "s_duck", 35 }, { "t_on", 1 }, { "t_ens_amt", 20 },
            { "t_ens_mode", 2 }, { "sf_bass_freq", 150 }, { "w_pb_amt", 35 } } },

        // --------------------------------------------------------- Guitars
        { "Funeral Wall", "Guitars",
          { { "m_size", 60 }, { "m_width", 40 }, { "s_decay", 2.5f }, { "s_mix", 22 }, { "s_er_level", 45 }, { "t_on", 1 },
            { "t_dbl_amt", 45 }, { "t_uni_amt", 25 }, { "t_uni_voices", 6 }, { "t_sat_drive", 20 } } },
        { "Drowned Cathedral", "Guitars",
          { { "m_size", 80 }, { "s_decay", 3.2f }, { "s_mix", 30 }, { "s_mod_depth", 55 }, { "s_hi_mult", 0.5f }, { "s_shim_amt", 17 },
            { "d_on", 1 }, { "d_div", 10 }, { "d_fb", 50 }, { "d_level", 25 }, { "d_to_verb", 60 }, { "d_mod", 30 } } },
        { "Rust Halo", "Guitars",
          { { "m_size", 55 }, { "s_algo", 1 }, { "s_decay", 3 }, { "s_mix", 25 }, { "t_on", 1 }, { "t_ens_amt", 45 },
            { "t_ens_mode", 2 }, { "t_sat_drive", 12 } } },
        { "Black Tide", "Guitars",
          { { "m_size", 62 }, { "s_decay", 3 }, { "s_mix", 26 }, { "c_on", 1 }, { "c_ir", 3 }, { "c_level", 50 }, { "mo_on", 1 },
            { "mo_pan_depth", 35 }, { "mo_pan_rate", 0.35f }, { "d_on", 1 }, { "d_div", 11 }, { "d_fb", 30 }, { "d_level", 18 } } },
        // Ambient swells: the hall fades in behind each note and blurs into a slow cloud.
        { "Glacier Swell", "Guitars",
          { { "m_size", 74 }, { "m_air", 15 }, { "s_swell", 40 }, { "s_decay", 5 }, { "s_mix", 38 }, { "s_predelay", 40 },
            { "s_mod_depth", 50 }, { "s_hi_mult", 0.6f }, { "s_locut", 120 }, { "tm_on", 1 }, { "tm_mix", 30 }, { "tm_mode", 1 },
            { "tm_window", 2 }, { "tm_blur", 35 }, { "tm_smear", 70 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 9 },
            { "d_fb", 35 }, { "d_level", 15 }, { "d_to_verb", 60 } } },
        // Shoegaze wall: deep chorus, fuzz haze, reverse shimmer, a vast modulated hall.
        { "Static Rapture", "Guitars",
          { { "m_size", 76 }, { "m_width", 25 }, { "m_motion", 15 }, { "t_on", 1 }, { "t_ens_amt", 40 }, { "t_ens_mode", 2 },
            { "t_dist_amt", 18 }, { "t_dist_drive", 50 }, { "t_dist_tone", 2200 }, { "t_uni_amt", 15 }, { "s_decay", 3.6f },
            { "s_mix", 36 }, { "s_shim_mode", 2 }, { "s_shim_amt", 12 }, { "s_mod_depth", 60 }, { "s_hi_mult", 0.55f },
            { "s_locut", 110 } } },
        // Desert noir: spring-like plate, 135 ms slapback and a fast stereo tremolo.
        { "Ghost Town", "Guitars",
          { { "m_size", 52 }, { "s_algo", 1 }, { "s_decay", 2.2f }, { "s_mix", 24 }, { "s_predelay", 15 },
            { "s_hi_mult", 0.65f }, { "s_locut", 150 }, { "d_on", 1 }, { "d_mode", 0 }, { "d_sync", 0 }, { "d_time", 135 },
            { "d_fb", 18 }, { "d_level", 22 }, { "d_to_verb", 25 }, { "d_hicut", 4000 }, { "d_locut", 200 }, { "mo_on", 1 },
            { "mo_pan_rate", 5.5f }, { "mo_pan_depth", 35 } } },
        // Tight, wide, heavy rhythm wall for metal: doubled, mono-safe Haas, almost no room.
        { "Iron Curtain", "Guitars",
          { { "m_size", 38 }, { "m_width", 25 }, { "t_on", 1 }, { "t_dbl_amt", 40 }, { "t_dbl_cents", 6 }, { "t_dbl_delay", 11 },
            { "t_sat_drive", 10 }, { "wd_haas_amt", 20 }, { "wd_hi_width", 150 }, { "wd_xover", 350 }, { "wd_lo_width", 60 },
            { "l_on", 1 }, { "l_ott_depth", 18 }, { "s_size", 30 }, { "s_decay", 0.9f }, { "s_mix", 12 }, { "s_er_level", 45 },
            { "s_locut", 250 }, { "sf_bass_freq", 110 }, { "w_pb_amt", 35 } } },
        // Clean arpeggios: dotted-eighth ping-pong into a chorused, modulated hall.
        { "Glass Labyrinth", "Guitars",
          { { "m_size", 64 }, { "m_width", 15 }, { "m_air", 10 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 7 }, { "d_fb", 48 },
            { "d_level", 24 }, { "d_to_verb", 40 }, { "d_mod", 25 }, { "d_hicut", 6500 }, { "d_locut", 250 },
            { "s_decay", 3.4f }, { "s_mix", 26 }, { "s_mod_depth", 50 }, { "s_hi_mult", 0.65f }, { "s_locut", 140 },
            { "s_predelay", 25 }, { "t_on", 1 }, { "t_ens_amt", 18 }, { "t_ens_mode", 1 } } },
        // Doom riffs in a stone tunnel: octave-down weight, dark and resonant.
        { "Basalt Riff", "Guitars",
          { { "m_size", 62 }, { "t_on", 1 }, { "t_oct_m1", 22 }, { "t_sat_drive", 15 }, { "t_sat_lo", 50 }, { "c_on", 1 },
            { "c_ir", 2 }, { "c_level", 40 }, { "s_decay", 3.2f }, { "s_mix", 24 }, { "s_predelay", 30 }, { "s_hi_mult", 0.45f },
            { "s_hicut", 8000 }, { "s_locut", 140 }, { "s_lo_mult", 1.2f }, { "sf_tilt", -1 }, { "w_pb_amt", 40 } } },

        // -------------------------------------------------- Cinematic Hits
        { "Hammer of the Gods", "Cinematic Hits",
          { { "m_size", 75 }, { "m_weight", 30 }, { "s_decay", 3.5f }, { "im_on", 1 }, { "im_braam", 1 }, { "im_drop", 65 },
            { "im_drop_len", 800 }, { "im_tail", 55 }, { "im_contrast", 35 } } },
        { "Titanfall", "Cinematic Hits",
          { { "m_size", 82 }, { "m_weight", 40 }, { "s_decay", 3 }, { "s_mix", 25 }, { "im_on", 1 }, { "im_drop", 80 },
            { "im_drop_len", 1000 }, { "im_drop_start", 150 }, { "im_drop_end", 28 }, { "im_tail", 65 } } },
        { "Shockwave", "Cinematic Hits",
          { { "m_size", 70 }, { "m_width", 35 }, { "s_decay", 3.5f }, { "im_on", 1 }, { "im_contrast", 60 }, { "im_contrast_time", 60 },
            { "im_tail", 45 }, { "d_on", 1 }, { "d_div", 11 }, { "d_fb", 35 }, { "d_level", 20 } } },
        { "Obsidian Impact", "Cinematic Hits",
          { { "m_size", 72 }, { "s_decay", 4 }, { "s_mix", 28 }, { "c_on", 1 }, { "c_ir", 4 }, { "c_level", 55 }, { "im_on", 1 },
            { "im_tail", 50 }, { "im_drop", 40 } } },
        { "Collapse", "Cinematic Hits",
          { { "m_size", 78 }, { "s_decay", 2.4f }, { "s_mix", 28 }, { "s_shim_mode", 2 }, { "s_shim_amt", 18 }, { "s_swell", 40 },
            { "im_on", 1 }, { "im_tail", 45 }, { "im_contrast", 30 } } },
        // A seismic 1.5 s sub drop under every hit while canyon echoes rumble away.
        { "Earthsplitter", "Cinematic Hits",
          { { "m_size", 80 }, { "m_weight", 25 }, { "im_on", 1 }, { "im_drop", 75 }, { "im_drop_len", 1500 },
            { "im_drop_start", 90 }, { "im_drop_end", 26 }, { "im_tail", 55 }, { "im_contrast", 40 }, { "im_contrast_time", 50 },
            { "c_on", 1 }, { "c_ir", 3 }, { "c_level", 40 }, { "s_decay", 3.5f }, { "s_mix", 26 }, { "s_locut", 80 },
            { "s_hi_mult", 0.5f } } },
        // Metallic hits: the silo's resonances and a tuned resonator ringing in octaves on E.
        { "Forged in Steel", "Cinematic Hits",
          { { "m_size", 70 }, { "c_on", 1 }, { "c_ir", 2 }, { "c_level", 40 }, { "tm_on", 1 }, { "tm_mix", 35 },
            { "tm_blur", 0 }, { "tm_res_amt", 35 }, { "tm_res_root", 52 }, { "tm_res_chord", 1 }, { "tm_res_decay", 3.5f },
            { "tm_res_bright", 65 }, { "s_decay", 3 }, { "s_mix", 24 }, { "s_hi_mult", 0.7f }, { "im_on", 1 }, { "im_drop", 25 },
            { "im_tail", 40 }, { "t_on", 1 }, { "t_sat_drive", 20 } } },
        // Far-off booms across a battlefield: pushed back, dark, long pre-delay, echoing.
        { "Distant Artillery", "Cinematic Hits",
          { { "m_size", 74 }, { "m_depth", 60 }, { "s_decay", 3.8f }, { "s_mix", 32 }, { "s_predelay", 90 }, { "s_hicut", 4500 },
            { "s_hi_mult", 0.35f }, { "s_damp", 60 }, { "s_lo_mult", 1.4f }, { "c_on", 1 }, { "c_ir", 3 }, { "c_level", 45 },
            { "im_on", 1 }, { "im_drop", 40 }, { "im_drop_start", 70 }, { "im_drop_end", 30 }, { "im_drop_len", 900 },
            { "im_tail", 40 }, { "im_contrast", 0 }, { "sf_tilt", -1.5f }, { "sf_bass_freq", 160 } } },
        // Glassy, shattering hits: octave and two-octave shimmer and a spray of pitched grains.
        { "Shard Storm", "Cinematic Hits",
          { { "m_size", 68 }, { "m_air", 25 }, { "s_shim_mode", 1 }, { "s_shim_pitch", 12 }, { "s_shim_pitch2", 24 },
            { "s_shim_amt", 18 }, { "s_decay", 2.2f }, { "s_mix", 26 }, { "s_hi_mult", 0.9f }, { "s_hicut", 16000 },
            { "s_locut", 200 }, { "tm_on", 1 }, { "tm_mix", 35 }, { "tm_blur", 0 }, { "tm_grain_amt", 45 },
            { "tm_grain_size", 60 }, { "tm_grain_dens", 45 }, { "tm_grain_spray", 85 }, { "tm_grain_pitch", 12 },
            { "tm_grain_prand", 7 }, { "tm_grain_rev", 30 }, { "tm_grain_pan", 95 }, { "im_on", 1 }, { "im_drop", 0 },
            { "im_tail", 35 }, { "im_contrast", 30 } } },

        // -------------------------------------------------- Ambient/Drones
        { "Eternal Dusk", "Ambient/Drones",
          { { "m_size", 88 }, { "m_air", 20 }, { "s_decay", 3.7f }, { "s_mix", 35 }, { "s_shim_amt", 10 }, { "tm_on", 1 }, { "tm_mix", 50 },
            { "tm_blur", 70 }, { "tm_mode", 1 }, { "tm_window", 3 }, { "tm_smear", 60 } } },
        { "Dead Star Drone", "Ambient/Drones",
          { { "m_size", 85 }, { "s_decay", 5 }, { "s_mix", 33 }, { "tm_on", 1 }, { "tm_mix", 45 }, { "tm_blur", 45 }, { "tm_res_amt", 40 },
            { "tm_res_root", 36 }, { "tm_res_chord", 3 }, { "tm_res_decay", 5 }, { "tm_res_bright", 30 } } },
        { "Infinite Nave", "Ambient/Drones",
          { { "m_size", 70 }, { "m_motion", 30 }, { "s_decay", 14 }, { "s_mix", 40 }, { "s_lo_mult", 0.9f }, { "s_hi_mult", 0.45f },
            { "c_on", 1 }, { "c_ir", 0 }, { "c_level", 25 }, { "mo_on", 1 } } },
        { "Grains of Sand", "Ambient/Drones",
          { { "m_size", 75 }, { "s_decay", 4 }, { "s_mix", 30 }, { "tm_on", 1 }, { "tm_mix", 55 }, { "tm_blur", 20 },
            { "tm_grain_amt", 60 }, { "tm_grain_size", 300 }, { "tm_grain_dens", 40 }, { "tm_grain_spray", 80 },
            { "tm_grain_prand", 5 }, { "tm_grain_rev", 40 }, { "tm_grain_pan", 90 } } },
        { "Silent Monolith", "Ambient/Drones",
          { { "m_size", 80 }, { "s_decay", 4.5f }, { "s_mix", 35 }, { "tm_on", 1 }, { "tm_mix", 40 }, { "tm_blur", 50 },
            { "tm_res_amt", 35 }, { "tm_res_root", 31 }, { "tm_res_chord", 7 }, { "tm_res_decay", 6 }, { "mo_on", 1 },
            { "mo_filt_type", 1 }, { "mo_filt_cut", 2200 }, { "mo_filt_res", 25 }, { "mo_breathe", 35 } } },
        // A black hole: everything is pulled into a 20-second dark void and stretched.
        { "Event Horizon", "Ambient/Drones",
          { { "m_size", 82 }, { "s_decay", 9 }, { "s_mix", 40 }, { "s_lo_mult", 1.2f }, { "s_hi_mult", 0.35f },
            { "s_hicut", 7500 }, { "s_predelay", 60 }, { "s_mod_depth", 45 }, { "c_on", 1 }, { "c_ir", 4 }, { "c_level", 45 },
            { "tm_on", 1 }, { "tm_mix", 40 }, { "tm_mode", 0 }, { "tm_window", 4 }, { "tm_blur", 55 }, { "tm_smear", 75 } } },
        // Slow tides: room size, decorrelation and brightness drift over minutes; sparse grains.
        { "Lunar Tides", "Ambient/Drones",
          { { "m_size", 76 }, { "m_motion", 45 }, { "m_width", 20 }, { "s_decay", 6 }, { "s_mix", 36 }, { "s_mod_rate", 0.2f },
            { "s_hi_mult", 0.5f }, { "mo_on", 1 }, { "mo_pan_rate", 0.03f }, { "mo_breathe_rate", 0.05f },
            { "mo_l1_rate", 0.02f }, { "mo_l2_rate", 0.04f }, { "mo_s1_src", 1 }, { "mo_s1_dst", 1 }, { "mo_s1_amt", 20 },
            { "mo_s2_src", 2 }, { "mo_s2_dst", 9 }, { "mo_s2_amt", 40 }, { "mo_s3_src", 1 }, { "mo_s3_dst", 23 },
            { "mo_s3_amt", 15 }, { "tm_on", 1 }, { "tm_mix", 25 }, { "tm_blur", 0 }, { "tm_grain_amt", 35 },
            { "tm_grain_size", 350 }, { "tm_grain_dens", 12 }, { "tm_grain_spray", 70 }, { "tm_grain_rev", 50 },
            { "tm_grain_pan", 90 } } },
        // Any input rings an open-fifths resonator on D: epic, tonal and vast.
        { "Hymn of Giants", "Ambient/Drones",
          { { "m_size", 78 }, { "tm_on", 1 }, { "tm_mix", 45 }, { "tm_blur", 40 }, { "tm_mode", 1 }, { "tm_window", 3 },
            { "tm_res_amt", 40 }, { "tm_res_root", 38 }, { "tm_res_chord", 2 }, { "tm_res_decay", 7 }, { "tm_res_bright", 45 },
            { "s_decay", 4.7f }, { "s_mix", 34 }, { "s_shim_amt", 6 }, { "s_hi_mult", 0.55f } } },
        // Ice crystals: octave-up grains and multi-resolution blur over a bright, high-passed plate.
        { "Permafrost", "Ambient/Drones",
          { { "m_size", 70 }, { "m_air", 30 }, { "s_algo", 1 }, { "s_decay", 4.2f }, { "s_mix", 32 }, { "s_locut", 220 },
            { "s_hi_mult", 0.9f }, { "s_hicut", 16000 }, { "s_shim_amt", 8 }, { "tm_on", 1 }, { "tm_mix", 40 },
            { "tm_blur", 30 }, { "tm_mode", 1 }, { "tm_window", 2 }, { "tm_smear", 80 }, { "tm_grain_amt", 40 },
            { "tm_grain_size", 180 }, { "tm_grain_dens", 20 }, { "tm_grain_spray", 60 }, { "tm_grain_pitch", 12 },
            { "tm_grain_rev", 25 }, { "tm_grain_pan", 90 } } },
        // Tape memories: half-note echoes that darken, thin and wobble as they fade into a plate.
        { "Fading Archive", "Ambient/Drones",
          { { "m_size", 66 }, { "d_on", 1 }, { "d_mode", 0 }, { "d_div", 11 }, { "d_fb", 72 }, { "d_level", 32 },
            { "d_to_verb", 50 }, { "d_mod", 45 }, { "d_hicut", 3000 }, { "d_locut", 300 }, { "s_algo", 1 }, { "s_decay", 4 },
            { "s_mix", 30 }, { "s_hi_mult", 0.45f }, { "t_on", 1 }, { "t_sat_drive", 25 }, { "mo_on", 1 }, { "mo_filt_type", 1 },
            { "mo_filt_cut", 8000 }, { "mo_filt_res", 10 }, { "sf_tilt", -1 }, { "s_hicut", 9000 } } },

        // ----------------------------------------------------- Witch House
        { "Coven", "Witch House",
          { { "m_size", 70 }, { "s_algo", 1 }, { "s_decay", 4 }, { "s_mix", 35 }, { "s_hi_mult", 0.35f }, { "sf_tilt", -1.5f },
            { "t_on", 1 }, { "t_oct_m1", 35 }, { "t_dist_amt", 15 }, { "t_dist_tone", 1500 }, { "mo_on", 1 }, { "mo_filt_type", 1 },
            { "mo_filt_cut", 2800 }, { "mo_filt_res", 35 }, { "mo_l1_rate", 0.07f }, { "mo_s1_src", 1 }, { "mo_s1_dst", 10 },
            { "mo_s1_amt", 45 }, { "s_hicut", 8000 } } },
        { "Ritual Haze", "Witch House",
          { { "m_size", 74 }, { "s_decay", 4 }, { "s_mix", 30 }, { "s_hi_mult", 0.4f }, { "sf_tilt", -2 }, { "tm_on", 1 }, { "tm_mix", 45 },
            { "tm_blur", 35 }, { "tm_grain_amt", 50 }, { "tm_grain_pitch", -12 }, { "tm_grain_size", 260 }, { "tm_grain_dens", 24 },
            { "tm_grain_spray", 55 } } },
        { "Occult Signal", "Witch House",
          { { "m_size", 60 }, { "s_decay", 3 }, { "s_mix", 28 }, { "mo_on", 1 }, { "mo_l1_shape", 5 }, { "mo_l1_sync", 1 },
            { "mo_l1_div", 7 }, { "mo_s1_src", 1 }, { "mo_s1_dst", 10 }, { "mo_s1_amt", 55 }, { "mo_filt_type", 2 },
            { "mo_filt_cut", 1400 }, { "mo_filt_res", 40 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 7 }, { "d_fb", 45 },
            { "d_level", 25 }, { "t_on", 1 }, { "t_dist_amt", 20 } } },
        { "Black Candle", "Witch House",
          { { "m_size", 66 }, { "s_algo", 1 }, { "s_decay", 3.5f }, { "s_mix", 32 }, { "s_hi_mult", 0.3f }, { "t_on", 1 },
            { "t_ens_amt", 40 }, { "t_ens_mode", 3 }, { "l_on", 1 }, { "l_smile", 35 }, { "l_ott_depth", 15 } } },
        { "Grave Bloom", "Witch House",
          { { "m_size", 78 }, { "s_decay", 3.2f }, { "s_mix", 32 }, { "s_hi_mult", 0.4f }, { "s_shim_mode", 2 }, { "s_shim_pitch", -12 },
            { "s_shim_amt", 30 }, { "s_swell", 50 }, { "sf_tilt", -1 } } },
        // Chopped-and-screwed vocal: a loud octave-down shadow voice, ducked dark plate, tunnel.
        { "Screwed Prayer", "Witch House",
          { { "m_size", 60 }, { "t_on", 1 }, { "t_oct_m1", 50 }, { "t_oct_m2", 8 }, { "t_dbl_amt", 20 }, { "s_algo", 1 },
            { "s_decay", 3.2f }, { "s_mix", 30 }, { "s_duck", 35 }, { "s_hi_mult", 0.35f }, { "s_hicut", 6500 },
            { "s_predelay", 35 }, { "c_on", 1 }, { "c_ir", 2 }, { "c_level", 35 }, { "sf_tilt", -1.5f } } },
        // Warped VHS: deep fast ensemble wow, tape drive, random low-pass dropouts.
        { "VHS Exorcism", "Witch House",
          { { "m_size", 58 }, { "t_on", 1 }, { "t_ens_amt", 55 }, { "t_ens_mode", 3 }, { "t_ens_depth", 85 },
            { "t_sat_drive", 30 }, { "t_sat_mid_type", 0 }, { "mo_on", 1 }, { "mo_filt_type", 1 }, { "mo_filt_cut", 7000 },
            { "mo_filt_res", 10 }, { "mo_l1_shape", 5 }, { "mo_l1_rate", 0.6f }, { "mo_s1_src", 1 }, { "mo_s1_dst", 10 },
            { "mo_s1_amt", 15 }, { "s_decay", 2.8f }, { "s_mix", 30 }, { "s_hi_mult", 0.4f }, { "s_hicut", 6000 },
            { "sf_tilt", -1 } } },
        // Synth arps: triplet ping-pong into a dark plate, the image flickers on every eighth.
        { "Witchlight Arp", "Witch House",
          { { "m_size", 62 }, { "m_width", 20 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 5 }, { "d_fb", 45 },
            { "d_level", 24 }, { "d_to_verb", 45 }, { "d_hicut", 4500 }, { "d_mod", 20 }, { "s_algo", 1 }, { "s_decay", 3.8f },
            { "s_mix", 30 }, { "s_hi_mult", 0.4f }, { "s_hicut", 8000 }, { "mo_on", 1 }, { "mo_l1_shape", 5 },
            { "mo_l1_sync", 1 }, { "mo_l1_div", 7 }, { "mo_s1_src", 1 }, { "mo_s1_dst", 7 }, { "mo_s1_amt", 30 }, { "t_on", 1 },
            { "t_oct_m1", 15 } } },
        // Occult drone machine: a Phrygian resonator on F, fuzz and a dark hall.
        { "Sigil", "Witch House",
          { { "m_size", 74 }, { "tm_on", 1 }, { "tm_mix", 45 }, { "tm_blur", 35 }, { "tm_res_amt", 45 }, { "tm_res_root", 41 },
            { "tm_res_chord", 8 }, { "tm_res_decay", 5 }, { "tm_res_bright", 35 }, { "t_on", 1 }, { "t_dist_amt", 25 },
            { "t_dist_drive", 60 }, { "t_dist_tone", 1800 }, { "s_decay", 4.5f }, { "s_mix", 34 }, { "s_hi_mult", 0.35f },
            { "s_hicut", 7000 }, { "sf_tilt", -1.5f } } },
        // Trap drums for witch house: gated dark plate, short sub drops, OTT punch.
        { "Hex Trap", "Witch House",
          { { "m_size", 60 }, { "m_weight", 20 }, { "s_algo", 1 }, { "s_decay", 2.8f }, { "s_mix", 24 }, { "s_gate", 1 },
            { "s_gate_thr", -30 }, { "s_gate_hold", 200 }, { "s_hi_mult", 0.35f }, { "s_hicut", 7000 }, { "s_locut", 200 },
            { "im_on", 1 }, { "im_drop", 45 }, { "im_drop_start", 70 }, { "im_drop_end", 35 }, { "im_drop_len", 500 },
            { "im_tail", 30 }, { "im_contrast", 30 }, { "l_on", 1 }, { "l_ott_depth", 25 }, { "l_ts_attack", 20 },
            { "sf_tilt", -1.5f } } },

        // --------------------------------------------------------- Trailer
        { "Braam Colossus", "Trailer",
          { { "m_size", 85 }, { "m_weight", 45 }, { "s_decay", 3 }, { "im_on", 1 }, { "im_braam", 1 }, { "im_drop", 60 },
            { "im_tail", 60 }, { "c_on", 1 }, { "c_ir", 4 }, { "c_level", 40 } } },
        { "Epic Rise", "Trailer",
          { { "m_size", 80 }, { "m_width", 35 }, { "s_decay", 2.6f }, { "s_mix", 30 }, { "s_swell", 70 }, { "s_shim_amt", 19 } } },
        { "War Drums of Ur", "Trailer",
          { { "m_size", 70 }, { "m_weight", 30 }, { "s_decay", 2.6f }, { "s_mix", 24 }, { "s_er_level", 50 }, { "l_on", 1 },
            { "l_ott_depth", 38 }, { "l_ny_amt", 40 }, { "l_ts_attack", 25 }, { "im_on", 1 }, { "im_tail", 45 }, { "im_drop", 35 } } },
        { "Fallen Empire", "Trailer",
          { { "m_size", 75 }, { "m_depth", 30 }, { "s_decay", 3.5f }, { "s_mix", 30 }, { "s_er_level", 45 }, { "c_on", 1 },
            { "c_ir", 0 }, { "c_level", 55 } } },
        { "Dread Pulse", "Trailer",
          { { "m_size", 65 }, { "s_decay", 3.5f }, { "s_mix", 26 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 9 }, { "d_fb", 45 },
            { "d_level", 25 }, { "d_to_verb", 40 }, { "mo_on", 1 }, { "mo_breathe", 40 }, { "mo_breathe_rate", 0.25f } } },
        // Ticking-clock tension: eighth-note multitap echoes, the reverb pumps on the beat.
        { "Countdown", "Trailer",
          { { "m_size", 60 }, { "d_on", 1 }, { "d_mode", 2 }, { "d_div", 6 }, { "d_fb", 30 }, { "d_level", 22 },
            { "d_to_verb", 35 }, { "d_hicut", 5000 }, { "s_decay", 3 }, { "s_mix", 26 }, { "s_duck", 30 },
            { "s_hi_mult", 0.45f }, { "mo_on", 1 }, { "mo_l1_shape", 3 }, { "mo_l1_sync", 1 }, { "mo_l1_div", 6 },
            { "mo_s1_src", 1 }, { "mo_s1_dst", 3 }, { "mo_s1_amt", 25 } } },
        // Hybrid-trailer stabs: dotted-quarter echoes, a sub under each stab, contrast.
        { "Pantheon Stabs", "Trailer",
          { { "m_size", 75 }, { "m_weight", 15 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 10 }, { "d_fb", 35 },
            { "d_level", 22 }, { "d_to_verb", 50 }, { "d_hicut", 5000 }, { "s_decay", 3.5f }, { "s_mix", 28 },
            { "s_hi_mult", 0.5f }, { "s_locut", 100 }, { "im_on", 1 }, { "im_drop", 35 }, { "im_tail", 40 },
            { "im_contrast", 35 } } },
        // A riser in a box: over every four bars the high-pass climbs, shimmer and reverb rise.
        { "Four-Bar Ascension", "Trailer",
          { { "m_size", 72 }, { "m_air", 15 }, { "mo_on", 1 }, { "mo_depth", 80 }, { "mo_filt_type", 3 }, { "mo_filt_cut", 150 },
            { "mo_filt_res", 20 }, { "mo_l1_shape", 2 }, { "mo_l1_sync", 1 }, { "mo_l1_div", 2 }, { "mo_s1_src", 1 },
            { "mo_s1_dst", 10 }, { "mo_s1_amt", 45 }, { "mo_s2_src", 1 }, { "mo_s2_dst", 5 }, { "mo_s2_amt", 40 },
            { "mo_s3_src", 1 }, { "mo_s3_dst", 3 }, { "mo_s3_amt", 25 }, { "s_decay", 3.4f }, { "s_mix", 30 }, { "s_shim_amt", 8 },
            { "s_swell", 30 } } },
        // Driving ostinatos: dotted-sixteenth echoes in a tight scoring stage, transient punch.
        { "Ostinato Engine", "Trailer",
          { { "m_size", 56 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 4 }, { "d_fb", 30 }, { "d_level", 16 },
            { "d_to_verb", 30 }, { "d_hicut", 6000 }, { "d_locut", 250 }, { "s_decay", 2.4f }, { "s_mix", 22 },
            { "s_predelay", 10 }, { "s_er_level", 40 }, { "s_locut", 150 }, { "l_on", 1 }, { "l_ts_attack", 20 },
            { "l_ott_depth", 15 } } },

        // ------------------------------------------------- Recorded Spaces
        // Convolution at 100 %: only the recording is heard, so Decay, Room Size and the FDN settings do nothing there,
        // and Early Level is 0 because a recording has its own early reflections.  Below 100 % the FDN joins in.
        // The Covered Slip as it is, with no other processing: strings, piano, pads, a whole mix.
        { "Slipway Hall", "Recorded Spaces",
          { { "c_on", 1 }, { "c_ir", 6 }, { "c_level", 100 }, { "s_mix", 31 }, { "s_predelay", 12 }, { "s_er_level", 0 },
            { "s_distance", 0 }, { "s_damp", 0 }, { "s_locut", 70 }, { "s_hicut", 18000 }, { "w_on", 0 }, { "wd_on", 0 } } },
        // The same hall at full scale for hits and big drums: sub drop, a swelling tail, a longer FDN underneath.
        { "Launch Day", "Recorded Spaces",
          { { "m_size", 64 }, { "m_weight", 15 }, { "c_on", 1 }, { "c_ir", 6 }, { "c_level", 70 }, { "s_decay", 3.2f },
            { "s_mix", 26 }, { "s_predelay", 18 }, { "s_er_level", 10 }, { "s_hi_mult", 0.5f }, { "s_locut", 70 },
            { "im_on", 1 }, { "im_drop", 35 }, { "im_drop_start", 100 }, { "im_drop_end", 32 }, { "im_tail", 50 },
            { "im_contrast", 35 } } },
        // A lead vocal in a brick and timber store; a little ducking keeps the words in front.
        { "Yarn Store Vocal", "Recorded Spaces",
          { { "c_on", 1 }, { "c_ir", 7 }, { "c_level", 100 }, { "s_mix", 22 }, { "s_predelay", 22 }, { "s_er_level", 0 },
            { "s_distance", 0 }, { "s_damp", 0 }, { "s_locut", 180 }, { "s_hicut", 13000 }, { "s_duck", 30 },
            { "s_duck_rel", 220 }, { "w_on", 0 }, { "wd_width", 105 }, { "wd_decor", 10 } } },
        // Drums in the same room: punch in front, parallel compression pulls the room up.
        { "Timber Kit", "Recorded Spaces",
          { { "c_on", 1 }, { "c_ir", 7 }, { "c_level", 100 }, { "s_mix", 27 }, { "s_predelay", 0 }, { "s_er_level", 0 },
            { "s_distance", 0 }, { "s_damp", 0 }, { "s_locut", 90 }, { "s_hicut", 16000 }, { "l_on", 1 }, { "l_ny_amt", 25 },
            { "l_ny_squash", 60 }, { "l_ts_attack", 20 }, { "wd_protect", 90 }, { "t_on", 1 }, { "t_sat_drive", 12 } } },
        // Short, hard, metallic: percussion, breaks and synths inside the submarine, driven through iron.
        { "Pressure Hull", "Recorded Spaces",
          { { "m_size", 46 }, { "c_on", 1 }, { "c_ir", 8 }, { "c_level", 100 }, { "s_mix", 32 }, { "s_predelay", 0 },
            { "s_er_level", 0 }, { "s_distance", 5 }, { "s_damp", 0 }, { "s_locut", 110 }, { "s_hicut", 15000 },
            { "t_on", 1 }, { "t_sat_drive", 28 }, { "t_sat_lo_type", 3 }, { "t_sat_mid_type", 3 }, { "l_on", 1 },
            { "l_ott_depth", 18 }, { "l_ts_attack", 12 } } },
        // Dotted echoes that bounce from side to side and ring in the steel: plucks, keys, single notes.
        { "Sonar", "Recorded Spaces",
          { { "m_size", 52 }, { "c_on", 1 }, { "c_ir", 8 }, { "c_level", 85 }, { "s_decay", 3.0f }, { "s_mix", 28 },
            { "s_predelay", 0 }, { "s_er_level", 0 }, { "s_locut", 160 }, { "s_hi_mult", 0.45f }, { "d_on", 1 },
            { "d_mode", 1 }, { "d_div", 7 }, { "d_fb", 48 }, { "d_level", 26 }, { "d_to_verb", 70 }, { "d_locut", 350 },
            { "d_hicut", 4200 }, { "d_mod", 20 } } },
        // The air raid shelter as it booms: dark and close on top, rolling below.  Voices, guitars, lo-fi beats.
        { "Blackout", "Recorded Spaces",
          { { "c_on", 1 }, { "c_ir", 9 }, { "c_level", 100 }, { "s_mix", 33 }, { "s_predelay", 8 }, { "s_er_level", 0 },
            { "s_distance", 15 }, { "s_damp", 20 }, { "s_locut", 60 }, { "s_hicut", 9000 }, { "t_on", 1 },
            { "t_sat_drive", 14 }, { "sf_tilt", -1.0f }, { "sf_bass_freq", 140 } } },
        // Out of the shelter into the open: a bright hall blooms over the boom.  Pads, strings, slow guitars.
        { "All Clear", "Recorded Spaces",
          { { "m_size", 64 }, { "m_air", 22 }, { "m_width", 15 }, { "c_on", 1 }, { "c_ir", 9 }, { "c_level", 45 },
            { "s_decay", 3.8f }, { "s_mix", 29 }, { "s_predelay", 25 }, { "s_er_level", 10 }, { "s_hi_mult", 0.7f },
            { "s_lo_mult", 0.9f }, { "s_locut", 110 }, { "s_hicut", 15000 }, { "s_swell", 30 }, { "s_mod_depth", 45 } } },

        // --------------------------------------------------------- Utility
        { "Subtle Widen", "Utility",
          { { "s_on", 0 }, { "w_on", 0 }, { "wd_width", 125 }, { "wd_decor", 30 }, { "wd_hi_width", 135 } } },
        { "Mono-Safe Widen", "Utility",
          { { "s_on", 0 }, { "w_on", 0 }, { "wd_width", 115 }, { "wd_haas_amt", 35 }, { "wd_haas_mode", 0 }, { "wd_decor", 40 },
            { "wd_protect", 85 } } },
        { "Sub Anchor", "Utility",
          { { "s_on", 0 }, { "wd_on", 0 }, { "w_pb_amt", 45 }, { "w_contour", 20 }, { "sf_bass_freq", 150 } } },
        { "Room Glue", "Utility",
          { { "s_size", 28 }, { "s_decay", 0.9f }, { "s_mix", 16 }, { "s_er_level", 55 }, { "s_predelay", 8 }, { "s_distance", 10 } } },
        { "Loudness Polish", "Utility",
          { { "s_on", 0 }, { "w_pb_amt", 20 }, { "l_on", 1 }, { "l_ott_depth", 22 }, { "l_smile", 20 }, { "l_ts_attack", 10 } } },
        // 100 % wet dark hall for an aux send (keep SIZE at 40 or above: below 40 it mixes in dry).
        { "Dark Hall Send", "Utility",
          { { "w_on", 0 }, { "s_mix", 100 }, { "s_decay", 3.2f }, { "s_predelay", 25 }, { "s_locut", 180 }, { "s_hicut", 9000 },
            { "s_hi_mult", 0.5f }, { "s_lo_mult", 1.1f }, { "s_er_level", 30 }, { "s_distance", 0 } } },
        // 100 % wet vocal plate for an aux send, ducked by its own input.
        { "Plate Send", "Utility",
          { { "w_on", 0 }, { "s_algo", 1 }, { "s_mix", 100 }, { "s_decay", 1.8f }, { "s_predelay", 40 }, { "s_locut", 250 },
            { "s_hicut", 8000 }, { "s_hi_mult", 0.75f }, { "s_er_level", 15 }, { "s_duck", 25 }, { "s_distance", 0 } } },
        // 100 % wet quarter-note ping-pong echoes for an aux send, filtered, no reverb.
        { "Quarter Echo Send", "Utility",
          { { "w_on", 0 }, { "s_on", 0 }, { "s_mix", 100 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 9 }, { "d_fb", 40 },
            { "d_level", 80 }, { "d_locut", 300 }, { "d_hicut", 5000 }, { "d_mod", 15 }, { "s_distance", 0 } } },
        // Mono synth, guitar DI or vocal to a wide, mono-compatible stereo image; no reverb.
        { "Mono to Stereo", "Utility",
          { { "w_on", 0 }, { "s_on", 0 }, { "wd_mono_in", 1 }, { "wd_width", 130 }, { "wd_decor", 55 }, { "wd_haas_amt", 25 },
            { "wd_protect", 75 }, { "wd_hi_width", 140 }, { "wd_xover", 250 } } },
        // Drum bus smash: parallel compression, transient punch, tape drive; no reverb.
        { "Drum Bus Crush", "Utility",
          { { "s_on", 0 }, { "wd_on", 0 }, { "w_pb_amt", 20 }, { "l_on", 1 }, { "l_ny_amt", 50 }, { "l_ny_squash", 75 },
            { "l_ts_attack", 20 }, { "l_ts_sustain", 10 }, { "l_ott_depth", 10 }, { "l_smile", 15 }, { "t_on", 1 },
            { "t_sat_drive", 18 } } },
    };
    return presets;
}
} // namespace colossus
