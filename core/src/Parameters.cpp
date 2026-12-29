#include "p6/Parameters.h"
#include <algorithm>

namespace p6 {

// Numbers and ranges: Prophet-6 Operation Manual 2.1, pages 79-80.
// Offsets: measured with mapParameters on a Prophet-6 Module, OS 1.7.5. That also
// corrected three ranges (bend range, FX 1 and FX 2 type); see docs/protocol.md.
const std::vector<Parameter>& programParameters() {
    static const std::vector<Parameter> table{
        {0, 0, 60, 0, "osc1_freq", "Osc 1 Freq"},
        {1, 0, 1, 11, "osc1_sync", "Osc 1 Sync"},
        {2, 0, 127, 7, "osc1_level", "Osc 1 Level"},
        {3, 0, 254, 3, "osc1_shape", "Osc 1 Shape"},
        {4, 0, 255, 5, "osc1_pw", "Osc 1 Pulse Width"},
        {5, 0, 60, 1, "osc2_freq", "Osc 2 Freq"},
        {6, 0, 254, 2, "osc2_fine", "Osc 2 Fine"},
        {7, 0, 127, 8, "osc2_level", "Osc 2 Level"},
        {8, 0, 254, 4, "osc2_shape", "Osc 2 Shape"},
        {9, 0, 255, 6, "osc2_pw", "Osc 2 Pulse Width"},
        {10, 0, 1, 13, "osc2_lowfreq", "Osc 2 Low Freq"},
        {11, 0, 1, 12, "osc2_key", "Osc 2 Keyboard"},
        {27, 0, 127, 9, "sub_level", "Sub Osc Level"},
        {28, 0, 3, 15, "glide_mode", "Glide Mode"},
        {29, 0, 1, 16, "glide_on", "Glide On"},
        {30, 0, 127, 14, "glide_rate", "Glide Rate"},
        {31, 1, 12, 17, "bend_range", "Pitch Bend Range"},
        {32, 0, 127, 10, "noise_level", "Noise Level"},
        {33, 0, 127, 18, "slop", "Slop"},
        {45, 0, 164, 19, "lpf_freq", "Low-pass Freq"},
        {46, 0, 255, 20, "lpf_res", "Low-pass Resonance"},
        {47, 0, 2, 21, "lpf_key", "Low-pass Key Amount"},
        {48, 0, 1, 22, "lpf_vel", "Low-pass Velocity"},
        {49, 0, 164, 23, "hpf_freq", "High-pass Freq"},
        {50, 0, 255, 24, "hpf_res", "High-pass Resonance"},
        {51, 0, 2, 25, "hpf_key", "High-pass Key Amount"},
        {52, 0, 1, 26, "hpf_vel", "High-pass Velocity"},
        {62, 0, 127, 27, "voice_volume", "Voice Volume"},
        {63, 0, 127, 28, "pan_spread", "Pan Spread"},
        {64, 0, 127, 58, "distortion", "Distortion"},
        {66, 0, 127, 31, "vca_env_amt", "Amp Env Amount"},
        {67, 0, 127, 36, "vca_attack", "Amp Attack"},
        {68, 0, 127, 38, "vca_decay", "Amp Decay"},
        {69, 0, 127, 40, "vca_sustain", "Amp Sustain"},
        {70, 0, 127, 42, "vca_release", "Amp Release"},
        {71, 0, 1, 43, "vca_vel", "Amp Velocity"},
        {77, 0, 254, 29, "lpf_env_amt", "Low-pass Env Amount"},
        {78, 0, 127, 35, "vcf_attack", "Filter Attack"},
        {79, 0, 127, 37, "vcf_decay", "Filter Decay"},
        {80, 0, 127, 39, "vcf_sustain", "Filter Sustain"},
        {81, 0, 127, 41, "vcf_release", "Filter Release"},
        {82, 0, 254, 30, "hpf_env_amt", "High-pass Env Amount"},
        {88, 0, 254, 59, "lfo_freq", "LFO Freq"},
        {89, 0, 255, 63, "lfo_amount", "LFO Initial Amount"},
        {90, 0, 4, 62, "lfo_shape", "LFO Shape"},
        {91, 0, 1, 61, "lfo_sync", "LFO Sync"},
        {93, 0, 1, 64, "lfo_to_freq1", "LFO > Freq 1"},
        {94, 0, 1, 65, "lfo_to_freq2", "LFO > Freq 2"},
        {95, 0, 1, 66, "lfo_to_pw", "LFO > PW 1+2"},
        {96, 0, 1, 69, "lfo_to_amp", "LFO > Amp"},
        {97, 0, 1, 67, "lfo_to_lpf", "LFO > Low-pass"},
        {98, 0, 1, 68, "lfo_to_hpf", "LFO > High-pass"},
        {109, 0, 254, 70, "at_amount", "Aftertouch Amount"},
        {110, 0, 1, 71, "at_to_freq1", "Aftertouch > Freq 1"},
        {111, 0, 1, 72, "at_to_freq2", "Aftertouch > Freq 2"},
        {112, 0, 1, 73, "at_to_lpf", "Aftertouch > Low-pass"},
        {113, 0, 1, 74, "at_to_hpf", "Aftertouch > High-pass"},
        {114, 0, 1, 75, "at_to_vca", "Aftertouch > Amp"},
        {115, 0, 1, 76, "at_to_lfo", "Aftertouch > LFO Amount"},
        {119, 0, 9, 44, "fx1_type", "FX 1 Type"},
        {120, 0, 127, 48, "fx1_mix", "FX 1 Mix"},
        {121, 0, 255, 50, "fx1_param1", "FX 1 Param 1"},
        {122, 0, 127, 52, "fx1_param2", "FX 1 Param 2"},
        {123, 0, 1, 54, "fx1_sync", "FX 1 Sync"},
        {127, 0, 13, 45, "fx2_type", "FX 2 Type"},
        {128, 0, 127, 49, "fx2_mix", "FX 2 Mix"},
        {129, 0, 255, 51, "fx2_param1", "FX 2 Param 1"},
        {130, 0, 127, 53, "fx2_param2", "FX 2 Param 2"},
        {131, 0, 1, 55, "fx2_sync", "FX 2 Sync"},
        {135, 0, 1, 46, "fx_on", "FX On"},
        {143, 0, 254, 77, "pmod_env_amt", "Poly Mod Filter Env"},
        {144, 0, 254, 78, "pmod_osc2_amt", "Poly Mod Osc 2"},
        {145, 0, 1, 79, "pmod_to_freq1", "Poly Mod > Freq 1"},
        {146, 0, 1, 80, "pmod_to_shape1", "Poly Mod > Shape 1"},
        {147, 0, 1, 81, "pmod_to_pw1", "Poly Mod > PW 1"},
        {148, 0, 1, 82, "pmod_to_lpf", "Poly Mod > Low-pass"},
        {149, 0, 1, 83, "pmod_to_hpf", "Poly Mod > High-pass"},
        {156, 0, 1, 84, "unison_on", "Unison On"},
        {157, 0, 6, 85, "unison_mode", "Unison Mode"},
        {158, 0, 5, 86, "key_mode", "Key Mode"},
        {160, 0, 1, 91, "arp_on", "Arp On"},
        {161, 0, 4, 89, "arp_mode", "Arp Mode"},
        {162, 0, 2, 90, "arp_range", "Arp Range"},
        {163, 0, 9, 92, "arp_timesig", "Arp Time Signature"},
        {167, 30, 250, 87, "bpm", "BPM"},
        {168, 0, 1, 93, "seq_on", "Sequencer On"},
        {169, 0, 63, -1, "seq_length", "Sequencer Length"},
        {170, 0, 1, 95, "seq_mode", "Sequencer Mode"},
        {171, 0, 1, 96, "seq_play_mode", "Sequencer Play Mode"},
    };
    return table;
}

const std::vector<const char*>& fx1Types() {
    static const std::vector<const char*> names{"Off", "BBD", "DDL", "CHO", "PH1", "PH2", "PH3", "RIN", "FL1", "FL2"};
    return names;
}

const std::vector<const char*>& fx2Types() {
    static const std::vector<const char*> names = [] {
        auto all = fx1Types();
        all.insert(all.end(), {"HAL", "ROO", "PLA", "SPR"});
        return all;
    }();
    return names;
}

const Parameter* findParameter(int nrpn) {
    const auto& t = programParameters();
    const auto it = std::lower_bound(t.begin(), t.end(), nrpn,
                                     [](const Parameter& p, int n) { return p.nrpn < n; });
    return it != t.end() && it->nrpn == nrpn ? &*it : nullptr;
}

} // namespace p6
