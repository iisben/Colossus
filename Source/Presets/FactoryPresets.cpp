#include "FactoryPresets.h"

// Factory presets.  Values are plain parameter values (choices = index);
// everything not listed stays at its default.  SIZE is bipolar around 40, so a
// preset's Advanced values are its "room" and SIZE scales it from untouched (0)
// to colossal (100): decay is multiplied by about 3.75^((SIZE-40)/60).
//
// Choice indices used below:
//   s_algo 0 FDN 1 Plate | s_shim_mode 0 Single 1 Dual 2 Reverse
//   d_mode 0 Stereo 1 Ping-Pong 2 Multitap | d_div 6 1/8 7 1/8D 9 1/4 10 1/4D 11 1/2
//   c_ir 0 Cathedral 1 Silo 2 Tunnel 3 Canyon 4 Void
//   tm_mode 0 PaulStretch 1 MultiRes | tm_window 2 Large 3 Huge
//   tm_res_chord 3 Minor 7 Dark Cluster 8 Phrygian | t_ens_mode 0..3 = I..IV
//   mo_filt_type 1 LP 2 BP 3 HP | LFO shape 0 Sine 5 S&H 6 Drift | mod dst 10 Filter Cutoff

namespace colossus
{
const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        // ------------------------------------------------------------ Pads
        { "Cathedral of Ash", "Pads",
          { { "m_size", 75 }, { "m_air", 15 }, { "s_decay", 4.5f }, { "s_mix", 32 }, { "s_predelay", 40 }, { "s_lo_mult", 1.0f },
            { "s_hi_mult", 0.45f }, { "s_damp", 45 }, { "s_shim_amt", 8 }, { "s_er_level", 25 }, { "wd_decor", 35 },
            { "c_on", 1 }, { "c_ir", 0 }, { "c_level", 30 } } },
        { "Leviathan Bloom", "Pads",
          { { "m_size", 70 }, { "m_width", 25 }, { "s_decay", 5 }, { "s_mix", 30 }, { "s_swell", 55 }, { "s_mod_depth", 50 },
            { "t_on", 1 }, { "t_ens_amt", 35 }, { "t_ens_mode", 2 } } },
        { "Frozen Choir", "Pads",
          { { "m_size", 72 }, { "s_decay", 4.5f }, { "s_shim_amt", 15 }, { "s_shim_mode", 1 }, { "tm_on", 1 }, { "tm_mix", 35 },
            { "tm_blur", 25 }, { "tm_grain_amt", 45 }, { "tm_grain_size", 220 }, { "tm_grain_dens", 28 }, { "tm_grain_spray", 65 },
            { "tm_grain_pan", 85 }, { "tm_grain_rev", 30 } } },
        { "Velvet Abyss", "Pads",
          { { "m_size", 62 }, { "m_weight", 25 }, { "s_algo", 1 }, { "s_decay", 4 }, { "s_mix", 30 }, { "s_hi_mult", 0.35f },
            { "s_hicut", 7000 }, { "s_mod_depth", 45 }, { "w_contour", 15 } } },
        { "Glass Horizon", "Pads",
          { { "m_size", 68 }, { "m_air", 45 }, { "m_width", 35 }, { "s_decay", 4 }, { "s_mix", 28 }, { "s_shim_amt", 10 },
            { "s_shim_pitch", 12 }, { "s_hi_mult", 0.7f } } },

        // ---------------------------------------------------------- Vocals
        { "Void Choir", "Vocals",
          { { "m_size", 70 }, { "s_decay", 3.5f }, { "s_predelay", 70 }, { "s_mix", 30 }, { "s_duck", 45 }, { "s_duck_rel", 400 },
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
          { { "m_size", 66 }, { "m_air", 45 }, { "s_decay", 3.5f }, { "s_predelay", 50 }, { "s_mix", 27 }, { "s_duck", 30 },
            { "s_shim_mode", 2 }, { "s_shim_amt", 15 }, { "t_on", 1 }, { "t_air", 25 } } },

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
          { { "m_size", 48 }, { "s_decay", 2 }, { "s_mix", 24 }, { "s_er_level", 45 }, { "c_on", 1 }, { "c_ir", 1 }, { "c_level", 65 },
            { "l_on", 1 }, { "l_ott_depth", 18 } } },
        { "Colossus Drums", "Drums",
          { { "m_size", 82 }, { "m_density", 30 }, { "m_weight", 30 }, { "s_decay", 2.6f }, { "s_mix", 22 }, { "s_duck", 25 },
            { "l_ts_attack", 20 }, { "im_on", 1 }, { "im_tail", 40 }, { "im_drop", 25 } } },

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

        // --------------------------------------------------------- Guitars
        { "Funeral Wall", "Guitars",
          { { "m_size", 60 }, { "m_width", 40 }, { "s_decay", 2.5f }, { "s_mix", 22 }, { "s_er_level", 45 }, { "t_on", 1 },
            { "t_dbl_amt", 45 }, { "t_uni_amt", 25 }, { "t_uni_voices", 6 }, { "t_sat_drive", 20 } } },
        { "Drowned Cathedral", "Guitars",
          { { "m_size", 80 }, { "s_decay", 4 }, { "s_mix", 30 }, { "s_mod_depth", 55 }, { "s_hi_mult", 0.5f }, { "s_shim_amt", 22 },
            { "d_on", 1 }, { "d_div", 10 }, { "d_fb", 50 }, { "d_level", 25 }, { "d_to_verb", 60 }, { "d_mod", 30 } } },
        { "Rust Halo", "Guitars",
          { { "m_size", 55 }, { "s_algo", 1 }, { "s_decay", 3 }, { "s_mix", 25 }, { "t_on", 1 }, { "t_ens_amt", 45 },
            { "t_ens_mode", 2 }, { "t_sat_drive", 12 } } },
        { "Black Tide", "Guitars",
          { { "m_size", 62 }, { "s_decay", 3 }, { "s_mix", 26 }, { "c_on", 1 }, { "c_ir", 3 }, { "c_level", 50 }, { "mo_on", 1 },
            { "mo_pan_depth", 35 }, { "mo_pan_rate", 0.35f }, { "d_on", 1 }, { "d_div", 11 }, { "d_fb", 30 }, { "d_level", 18 } } },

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
          { { "m_size", 78 }, { "s_decay", 3.5f }, { "s_mix", 28 }, { "s_shim_mode", 2 }, { "s_shim_amt", 28 }, { "s_swell", 40 },
            { "im_on", 1 }, { "im_tail", 45 }, { "im_contrast", 30 } } },

        // -------------------------------------------------- Ambient/Drones
        { "Eternal Dusk", "Ambient/Drones",
          { { "m_size", 88 }, { "m_air", 20 }, { "s_decay", 5 }, { "s_mix", 35 }, { "s_shim_amt", 15 }, { "tm_on", 1 }, { "tm_mix", 50 },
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

        // ----------------------------------------------------- Witch House
        { "Coven", "Witch House",
          { { "m_size", 70 }, { "s_algo", 1 }, { "s_decay", 4 }, { "s_mix", 35 }, { "s_hi_mult", 0.35f }, { "sf_tilt", -1.5f },
            { "t_on", 1 }, { "t_oct_m1", 35 }, { "t_dist_amt", 15 }, { "t_dist_tone", 1500 }, { "mo_on", 1 }, { "mo_filt_type", 1 },
            { "mo_filt_cut", 2800 }, { "mo_filt_res", 35 }, { "mo_l1_rate", 0.07f }, { "mo_s1_src", 1 }, { "mo_s1_dst", 10 },
            { "mo_s1_amt", 45 } } },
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
          { { "m_size", 78 }, { "s_decay", 4 }, { "s_mix", 32 }, { "s_hi_mult", 0.4f }, { "s_shim_mode", 2 }, { "s_shim_pitch", -12 },
            { "s_shim_amt", 30 }, { "s_swell", 50 }, { "sf_tilt", -1 } } },

        // --------------------------------------------------------- Trailer
        { "Braam Colossus", "Trailer",
          { { "m_size", 85 }, { "m_weight", 45 }, { "s_decay", 3 }, { "im_on", 1 }, { "im_braam", 1 }, { "im_drop", 60 },
            { "im_tail", 60 }, { "c_on", 1 }, { "c_ir", 4 }, { "c_level", 40 } } },
        { "Epic Rise", "Trailer",
          { { "m_size", 80 }, { "m_width", 35 }, { "s_decay", 4 }, { "s_mix", 30 }, { "s_swell", 70 }, { "s_shim_amt", 20 } } },
        { "War Drums of Ur", "Trailer",
          { { "m_size", 70 }, { "m_weight", 30 }, { "s_decay", 2.6f }, { "s_mix", 24 }, { "s_er_level", 50 }, { "l_on", 1 },
            { "l_ott_depth", 38 }, { "l_ny_amt", 40 }, { "l_ts_attack", 25 }, { "im_on", 1 }, { "im_tail", 45 }, { "im_drop", 35 } } },
        { "Fallen Empire", "Trailer",
          { { "m_size", 75 }, { "m_depth", 30 }, { "s_decay", 3.5f }, { "s_mix", 30 }, { "s_er_level", 45 }, { "c_on", 1 },
            { "c_ir", 0 }, { "c_level", 55 } } },
        { "Dread Pulse", "Trailer",
          { { "m_size", 65 }, { "s_decay", 3.5f }, { "s_mix", 26 }, { "d_on", 1 }, { "d_mode", 1 }, { "d_div", 9 }, { "d_fb", 45 },
            { "d_level", 25 }, { "d_to_verb", 40 }, { "mo_on", 1 }, { "mo_breathe", 40 }, { "mo_breathe_rate", 0.25f } } },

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
    };
    return presets;
}
} // namespace colossus
