#include "PsyFMProcessor.h"
#include "PsyFMEditor.h"
#include "SmartPresets.h"

namespace
{
    const double divisionBeats[] { 16.0, 8.0, 4.0, 2.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25, 0.375, 1.0 / 6.0, 0.125 };
    const double seqRateBeats[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 0.75, 0.375 };

    juce::String timeText (float v, int) { return v < 1.0f ? juce::String (v * 1000.0f, v < 0.01f ? 1 : 0) + " ms" : juce::String (v, 2) + " s"; }
    juce::String pctText (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
    juce::String bipText (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
    juce::String dbText (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String hzText (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (v, v < 100 ? 1 : 0) + " Hz"; }
    inline float panL (float pan) { return std::cos ((pan + 1.0f) * 0.25f * psy::pi); }
    inline float panR (float pan) { return std::sin ((pan + 1.0f) * 0.25f * psy::pi); }
}

//==============================================================================
juce::StringArray PsyFMProcessor::divisionNames()
{
    return { "4/1", "2/1", "1/1", "1/2", "1/4", "1/4D", "1/4T", "1/8", "1/8D", "1/8T", "1/16", "1/16D", "1/16T", "1/32" };
}
juce::StringArray PsyFMProcessor::seqRateNames() { return { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/8D", "1/16D" }; }
juce::StringArray PsyFMProcessor::waveNames()
{
    return { "Sine", "Half Sine", "Abs Sine", "Quarter", "Alt Sine", "Camel", "Soft Square", "Triangle", "Saw", "Square",
             "Pulse", "Sine+Oct", "Sine+3rd", "Metal", "Formant", "Noise" };
}
const std::vector<float>& PsyFMProcessor::coarseRatios()
{
    static const std::vector<float> r { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2, 2.5f, 3, 3.5f, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 24, 32 };
    return r;
}

juce::StringArray FMAlgorithms::names()
{
    return { "01 Stack 6", "02 Two Stacks", "03 Three Pairs", "04 HiTech Bass", "05 Branch", "06 FB Stack",
             "07 Additive", "08 Star", "09 Pairs FB", "10 Cross FM", "11 Metal", "12 Growl" };
}

void FMAlgorithms::get (int algo, float m[6][6], float out[6])
{
    for (int t = 0; t < 6; ++t) { out[t] = 0.0f; for (int s = 0; s < 6; ++s) m[t][s] = 0.0f; }
    enum { A, B, C, D, E, F };
    auto L = [&] (int src, int dst, float a = 0.45f) { m[dst][src] = a; };
    switch (algo)
    {
        case 0:  L (F, E); L (E, D); L (D, C); L (C, B); L (B, A); m[F][F] = 0.2f; out[A] = 1; break;
        case 1:  L (C, B); L (B, A); L (F, E); L (E, D); m[F][F] = 0.25f; out[A] = 1; out[D] = 0.8f; break;
        case 2:  L (B, A); L (D, C); L (F, E); out[A] = 1; out[C] = 0.7f; out[E] = 0.5f; break;
        case 3:  L (C, B); L (B, A, 0.55f); L (D, A, 0.3f); L (F, E); L (E, A, 0.25f); m[F][F] = 0.3f; out[A] = 1; break;
        case 4:  L (B, A); L (C, A); L (D, A); L (F, E); out[A] = 1; out[E] = 0.6f; break;
        case 5:  m[F][F] = 0.5f; L (F, E); L (E, D); L (D, A); L (C, B); L (B, A); out[A] = 1; break;
        case 6:  for (int i = 0; i < 6; ++i) out[i] = 1.0f / (1 + i); m[A][A] = 0.1f; break;
        case 7:  L (B, A); L (C, A); L (D, A); L (E, A); L (F, A); out[A] = 1; break;
        case 8:  L (B, A); L (D, C); L (F, E); m[B][B] = 0.3f; m[D][D] = 0.3f; m[F][F] = 0.4f; out[A] = 1; out[C] = 0.7f; out[E] = 0.6f; break;
        case 9:  L (A, B, 0.3f); L (B, A); L (C, D, 0.3f); L (D, C); L (E, F); L (F, E); out[A] = 1; out[C] = 0.7f; break;
        case 10: L (F, E); L (E, D); L (E, C); L (D, B); L (C, B); L (B, A); m[F][F] = 0.35f; out[A] = 1; break;
        default: m[F][F] = 0.7f; L (F, A, 0.5f); L (E, A, 0.35f); L (D, A, 0.25f); L (C, B); L (B, A); out[A] = 1; break;
    }
}

std::vector<juce::Point<float>> PsyFMProcessor::shapePreset (int which)
{
    std::vector<juce::Point<float>> p;
    switch (which)
    {
        case 0: for (int i = 0; i <= 16; ++i) p.push_back ({ i / 16.0f, 0.5f + 0.5f * std::sin (6.2831853f * i / 16.0f) }); break;
        case 1: p = { { 0.0f, 0.0f }, { 0.5f, 1.0f }, { 1.0f, 0.0f } }; break;
        case 2: p = { { 0.0f, 1.0f }, { 1.0f, 0.0f } }; break;
        case 3: p = { { 0.0f, 1.0f }, { 0.499f, 1.0f }, { 0.5f, 0.0f }, { 1.0f, 0.0f } }; break;
        case 4:
        {
            const int pat[16] { 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 1 };
            for (int i = 0; i < 16; ++i)
            {
                p.push_back ({ i / 16.0f, pat[i] ? 1.0f : 0.0f });
                p.push_back ({ i / 16.0f + 0.7f / 16.0f, pat[i] ? 1.0f : 0.0f });
                p.push_back ({ i / 16.0f + 0.75f / 16.0f, 0.0f });
            }
            p.push_back ({ 1.0f, 1.0f });
            break;
        }
        case 6: for (auto& pt : shapePreset (4)) p.push_back ({ pt.x, 1.0f - pt.y }); break;
        case 7: p = { { 0.0f, 0.0f }, { 1.0f, 1.0f } }; break;
        case 8: p = { { 0.0f, 1.0f }, { 0.15f, 0.25f }, { 0.4f, 0.05f }, { 1.0f, 0.0f } }; break;   // decadimento esponenziale
        default:
        {
            psy::Rng r ((uint32_t) juce::Time::getMillisecondCounter() | 1u);
            for (int i = 0; i < 16; ++i) { const float y = r.uni(); p.push_back ({ i / 16.0f, y }); p.push_back ({ (i + 0.98f) / 16.0f, y }); }
            p.push_back ({ 1.0f, p.front().y });
            break;
        }
    }
    return p;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout PsyFMProcessor::createLayout()
{
    using APF = juce::AudioParameterFloat;
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    using Attr = juce::AudioParameterFloatAttributes;
    using NR = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    auto fl = [&] (const juce::String& id, const juce::String& name, NR r, float def, std::function<juce::String (float, int)> txt)
    { l.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, name, r, def, Attr().withStringFromValueFunction (txt))); };
    auto time = [&] (const juce::String& id, const juce::String& name, float def) { fl (id, name, NR (0.001f, 10.0f, 0.0f, 0.3f), def, timeText); };
    auto pct  = [&] (const juce::String& id, const juce::String& name, float def) { fl (id, name, NR (0.0f, 1.0f), def, pctText); };
    auto bip  = [&] (const juce::String& id, const juce::String& name, float def) { fl (id, name, NR (-1.0f, 1.0f), def, bipText); };
    auto db   = [&] (const juce::String& id, const juce::String& name, float lo, float hi) { fl (id, name, NR (lo, hi), 0.0f, dbText); };
    auto intp = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def, const juce::String& suf)
    { fl (id, name, NR (lo, hi, 1.0f), def, [suf] (float v, int) { return juce::String (juce::roundToInt (v)) + suf; }); };
    auto choice = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& c, int def)
    { l.add (std::make_unique<APC> (juce::ParameterID { id, 1 }, name, c, def)); };
    auto toggle = [&] (const juce::String& id, const juce::String& name, bool def)
    { l.add (std::make_unique<APB> (juce::ParameterID { id, 1 }, name, def)); };

    // --- Globali
    fl ("tune", "Tune", NR (-100.0f, 100.0f), 0.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ct"; });
    fl ("glide", "Glide", NR (0.0f, 2.0f, 0.0f, 0.4f), 0.0f, [] (float v, int) { return v <= 0.0005f ? juce::String ("Off") : timeText (v, 0); });
    intp ("bend", "Bend Range", 1, 24, 2, " st");
    choice ("mode", "Voice Mode", { "Mono", "Legato", "Poly" }, 0);
    pct ("vel", "Velocity", 0.3f);
    fl ("master", "Master", NR (-36.0f, 6.0f), -6.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; });
    for (int m = 1; m <= 4; ++m) pct ("macro" + juce::String (m), "Macro " + juce::String (m), 0.0f);
    fl ("fm_index", "FM Index", NR (0.0f, 2.0f), 1.0f, [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; });
    fl ("penv_amt", "Pitch Env Amount", NR (-48.0f, 48.0f), 0.0f, [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; });
    fl ("penv_dec", "Pitch Env Decay", NR (0.002f, 2.0f, 0.0f, 0.35f), 0.05f, timeText);
    intp ("uni", "Unison", 1, 4, 1, " v");
    pct ("uni_det", "Unison Detune", 0.2f);
    pct ("uni_spread", "Unison Spread", 0.7f);
    choice ("algo", "Algorithm", FMAlgorithms::names(), 0);

    // --- 6 operatori
    juce::StringArray coarseNames;
    for (auto r : coarseRatios()) coarseNames.add ((r < 1.0f ? juce::String (r, 2) : juce::String (r, r == std::floor (r) ? 0 : 1)) + "x");
    for (int k = 1; k <= 6; ++k)
    {
        const juce::String pre = "op" + juce::String (k), n = "Op " + juce::String::charToString ("ABCDEF"[k - 1]) + " ";
        choice (pre + "_wave", n + "Wave", waveNames(), 0);
        choice (pre + "_coarse", n + "Ratio", coarseNames, 3);
        fl (pre + "_fine", n + "Fine", NR (-0.5f, 0.5f), 0.0f, [] (float v, int) { return (v >= 0 ? "+" : "") + juce::String (v, 3); });
        toggle (pre + "_fixed", n + "Fixed", false);
        fl (pre + "_hz", n + "Fixed Freq", NR (1.0f, 10000.0f, 0.0f, 0.25f), 440.0f, hzText);
        pct (pre + "_level", n + "Level", k <= 2 ? (k == 1 ? 1.0f : 0.5f) : 0.0f);
        pct (pre + "_vel", n + "Velocity", 0.3f);
        bip (pre + "_key", n + "Key Scaling", 0.0f);
        time (pre + "_a", n + "Attack", 0.001f);
        time (pre + "_d", n + "Decay", k == 1 ? 0.5f : 0.3f);
        pct (pre + "_s", n + "Sustain", k == 1 ? 1.0f : 0.5f);
        time (pre + "_r", n + "Release", 0.2f);
        pct (pre + "_out", n + "Output", k == 1 ? 1.0f : 0.0f);
    }
    // --- matrice FM (target x sorgente; diagonale = feedback)
    for (int t = 1; t <= 6; ++t)
        for (int s = 1; s <= 6; ++s)
        {
            const juce::String id = "m" + juce::String (t) + juce::String (s);
            const juce::String name = t == s ? "Op " + juce::String::charToString ("ABCDEF"[t - 1]) + " Feedback"
                                             : "FM " + juce::String::charToString ("ABCDEF"[s - 1]) + " > " + juce::String::charToString ("ABCDEF"[t - 1]);
            pct (id, name, (t == 1 && s == 2) ? 0.35f : 0.0f);
        }

    // --- filtro + inviluppi
    choice ("flt_type", "Filter Type", { "Ladder 24", "Ladder 12", "SVF LP", "SVF BP", "SVF HP", "Notch", "Comb" }, 0);
    fl ("cutoff", "Cutoff", NR (20.0f, 20000.0f, 0.0f, 0.23f), 18000.0f, hzText);
    pct ("reso", "Resonance", 0.1f);
    bip ("contour", "Filter Env Amount", 0.0f);
    pct ("kbd", "Keyboard Track", 0.0f);
    pct ("drive", "Drive", 0.1f);
    const float envDef[3][4] { { 0.002f, 0.3f, 1.0f, 0.2f }, { 0.005f, 0.35f, 0.2f, 0.3f }, { 0.001f, 0.25f, 0.0f, 0.2f } };
    const char* envName[3] { "Amp", "Filter", "Mod" };
    for (int e = 0; e < 3; ++e)
    {
        const juce::String pre = "e" + juce::String (e + 1), n = juce::String (envName[e]) + " ";
        time (pre + "a", n + "Attack", envDef[e][0]); time (pre + "d", n + "Decay", envDef[e][1]);
        pct (pre + "s", n + "Sustain", envDef[e][2]);  time (pre + "r", n + "Release", envDef[e][3]);
    }

    // --- LFO
    for (int k = 1; k <= 3; ++k)
    {
        const juce::String pre = "l" + juce::String (k), n = "LFO " + juce::String (k) + " ";
        choice (pre + "_type", n + "Type", { "Drawn", "S&H", "Smooth Rnd" }, 0);
        fl (pre + "_rate", n + "Rate", NR (0.02f, 40.0f, 0.0f, 0.3f), 2.0f, [] (float v, int) { return juce::String (v, 2) + " Hz"; });
        toggle (pre + "_sync", n + "Sync", true);
        choice (pre + "_div", n + "Division", divisionNames(), k == 1 ? 4 : (k == 2 ? 2 : 13));
        choice (pre + "_mode", n + "Mode", { "Free", "Retrig", "One Shot" }, 0);
        toggle (pre + "_step", n + "Step", false);
    }

    // --- matrice di modulazione
    for (int s = 1; s <= Mod::numSlots; ++s)
    {
        const juce::String pre = "mm" + juce::String (s);
        choice (pre + "_src", "Mod " + juce::String (s) + " Source", Mod::srcNames(), 0);
        choice (pre + "_dst", "Mod " + juce::String (s) + " Dest", Mod::dstNames(), 0);
        bip (pre + "_amt", "Mod " + juce::String (s) + " Amount", 0.0f);
    }

    // --- Sequencer
    choice ("seq_mode", "Seq Mode", { "Off", "Arpeggiator", "Step Seq", "Generative" }, 0);
    choice ("seq_rate", "Seq Rate", seqRateNames(), 3);
    intp ("seq_len", "Seq Length", 1, 16, 16, "");
    fl ("seq_gate", "Seq Gate", NR (0.05f, 1.0f), 0.5f, pctText);
    fl ("seq_swing", "Swing", NR (0.0f, 0.7f), 0.0f, pctText);
    choice ("arp_dir", "Arp Direction", { "Up", "Down", "Up/Down", "Random", "As Played" }, 0);
    intp ("arp_oct", "Arp Octaves", 1, 4, 1, "");
    toggle ("seq_latch", "Latch", false);
    choice ("scale_root", "Scale Root", Scales::rootNames(), 4);
    choice ("scale_type", "Scale", Scales::names(), 4);
    toggle ("scale_lock", "Scale Lock", false);
    pct ("gen_density", "Gen Density", 0.75f);
    intp ("gen_range", "Gen Range", 1, 14, 7, "");
    pct ("gen_mutate", "Gen Mutation", 0.15f);

    // --- FX rack
    auto rate = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def)
    { fl (id, name, NR (lo, hi, 0.0f, 0.5f), def, [] (float v, int) { return juce::String (v, 2) + " Hz"; }); };
    toggle ("fx_hyp_on", "Hyper On", false); rate ("fx_hyp_rate", "Hyper Rate", 0.05f, 5.0f, 0.4f);
    pct ("fx_hyp_det", "Hyper Detune", 0.3f); intp ("fx_hyp_voices", "Hyper Voices", 2, 7, 4, ""); pct ("fx_hyp_mix", "Hyper Mix", 0.5f);
    pct ("fx_hyp_dim", "Dimension", 0.0f);
    toggle ("fx_dist_on", "Dist On", false); choice ("fx_dist_mode", "Dist Mode", FxRack::distModes(), 0);
    pct ("fx_dist_drive", "Dist Drive", 0.3f); pct ("fx_dist_mix", "Dist Mix", 1.0f);
    toggle ("fx_flg_on", "Flanger On", false); rate ("fx_flg_rate", "Flanger Rate", 0.02f, 5.0f, 0.2f);
    pct ("fx_flg_depth", "Flanger Depth", 0.5f); pct ("fx_flg_fb", "Flanger Feedback", 0.5f); pct ("fx_flg_mix", "Flanger Mix", 0.5f);
    toggle ("fx_pha_on", "Phaser On", false); rate ("fx_pha_rate", "Phaser Rate", 0.02f, 5.0f, 0.3f);
    pct ("fx_pha_depth", "Phaser Depth", 0.6f); bip ("fx_pha_fb", "Phaser Feedback", 0.4f); pct ("fx_pha_mix", "Phaser Mix", 0.5f);
    toggle ("fx_cho_on", "Chorus On", false); rate ("fx_cho_rate", "Chorus Rate", 0.05f, 5.0f, 0.6f);
    pct ("fx_cho_depth", "Chorus Depth", 0.4f); pct ("fx_cho_mix", "Chorus Mix", 0.4f);
    toggle ("fx_dly_on", "Delay On", false); choice ("fx_dly_div", "Delay Time", divisionNames(), 8);
    pct ("fx_dly_fb", "Delay Feedback", 0.35f); pct ("fx_dly_tone", "Delay Tone", 0.6f); pct ("fx_dly_mix", "Delay Mix", 0.25f);
    toggle ("fx_dly_ping", "Ping Pong", true);
    toggle ("fx_ott_on", "OTT On", false); pct ("fx_ott_depth", "OTT Depth", 0.6f); pct ("fx_ott_time", "OTT Time", 0.4f);
    pct ("fx_ott_up", "OTT Upward", 0.6f); pct ("fx_ott_down", "OTT Downward", 0.7f); db ("fx_ott_out", "OTT Output", -12.0f, 12.0f);
    db ("fx_ott_low", "OTT Low Gain", -12.0f, 12.0f); db ("fx_ott_mid", "OTT Mid Gain", -12.0f, 12.0f); db ("fx_ott_high", "OTT High Gain", -12.0f, 12.0f);
    toggle ("fx_flt_on", "FX Filter On", false); choice ("fx_flt_type", "FX Filter Type", { "Low Pass", "High Pass", "Band Pass" }, 0);
    fl ("fx_flt_freq", "FX Filter Freq", NR (20.0f, 20000.0f, 0.0f, 0.23f), 2000.0f, hzText);
    pct ("fx_flt_res", "FX Filter Reso", 0.3f); pct ("fx_flt_mix", "FX Filter Mix", 1.0f);
    toggle ("fx_eq_on", "EQ On", false); db ("fx_eq_low", "EQ Low", -15.0f, 15.0f);
    fl ("fx_eq_midf", "EQ Mid Freq", NR (100.0f, 10000.0f, 0.0f, 0.3f), 1000.0f, hzText);
    db ("fx_eq_mid", "EQ Mid", -15.0f, 15.0f); db ("fx_eq_high", "EQ High", -15.0f, 15.0f);
    toggle ("fx_rev_on", "Reverb On", false); pct ("fx_rev_size", "Reverb Size", 0.6f); pct ("fx_rev_damp", "Reverb Damping", 0.4f);
    pct ("fx_rev_width", "Reverb Width", 1.0f); pct ("fx_rev_mix", "Reverb Mix", 0.2f);
    return l;
}

//==============================================================================
PsyFMProcessor::PsyFMProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PsyFM", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            params[rp->getParameterID()] = apvts.getRawParameterValue (rp->getParameterID());
    for (auto& id : Mod::dstIds())
        dstParams.push_back (id.isEmpty() || id == "pitch" ? nullptr : apvts.getParameter (id));
    for (int i = 0; i < 16; ++i) { steps[(size_t) i].gate = 1; steps[(size_t) i].degree = 0; }
    for (int k = 0; k < 3; ++k) lfoShapes[(size_t) k].setPoints (shapePreset (k));
    (void) psy::FMWaves::tables();
    refreshUserPresets();
}

bool PsyFMProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void PsyFMProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    osr = sampleRate * 2.0;
    preparedBlock = juce::jmax (16, samplesPerBlock);
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) preparedBlock);
    setLatencySamples (juce::roundToInt (oversampler->getLatencyInSamples()));
    gainSmooth.reset (osr, 0.02);
    gainSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (p ("master")));
    fx.prepare (sr, preparedBlock);
    allNotesOff();
    for (auto& v : voices) v.hardReset();
}

void PsyFMProcessor::setParam (const juce::String& id, float v)
{
    if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}

void PsyFMProcessor::applyAlgorithm (int algo)
{
    float m[6][6], out[6];
    FMAlgorithms::get (algo, m, out);
    for (int t = 0; t < 6; ++t)
    {
        for (int s = 0; s < 6; ++s) setParam ("m" + juce::String (t + 1) + juce::String (s + 1), m[t][s]);
        setParam ("op" + juce::String (t + 1) + "_out", out[t]);
        // gli operatori usati prendono un livello sensato
        bool used = out[t] > 0.0f;
        for (int x = 0; x < 6; ++x) used = used || (x != t && m[x][t] > 0.0f);
        if (used && p ("op" + juce::String (t + 1) + "_level") < 0.01f) setParam ("op" + juce::String (t + 1) + "_level", 0.6f);
    }
    setParam ("algo", (float) algo);
}

//==============================================================================
//==============================================================================
int PsyFMProcessor::addModulation (int src, int dst, float amount)
{
    if (src <= 0 || dst <= 0) return -1;
    int slot = -1;
    for (int s = 0; s < Mod::numSlots && slot < 0; ++s)
        if ((int) p ("mm" + juce::String (s + 1) + "_src") == src && (int) p ("mm" + juce::String (s + 1) + "_dst") == dst) slot = s;
    for (int s = 0; s < Mod::numSlots && slot < 0; ++s)
        if ((int) p ("mm" + juce::String (s + 1) + "_src") == 0 || (int) p ("mm" + juce::String (s + 1) + "_dst") == 0) slot = s;
    if (slot < 0) return -1;
    const juce::String pre = "mm" + juce::String (slot + 1);
    auto set = [&] (const juce::String& id, float v) { if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (v)); };
    set (pre + "_src", (float) src);
    set (pre + "_dst", (float) dst);
    set (pre + "_amt", amount);
    modChanged++;
    return slot;
}

void PsyFMProcessor::setModAmount (int slot, float amount)
{
    if (auto* rp = apvts.getParameter ("mm" + juce::String (slot + 1) + "_amt")) rp->setValueNotifyingHost (rp->convertTo0to1 (amount));
    modChanged++;
}

void PsyFMProcessor::removeModulation (int slot)
{
    const juce::String pre = "mm" + juce::String (slot + 1);
    for (auto suf : { "_src", "_dst", "_amt" })
        if (auto* rp = apvts.getParameter (pre + suf)) rp->setValueNotifyingHost (rp->convertTo0to1 (0.0f));
    modChanged++;
}

std::vector<PsyFMProcessor::ModInfo> PsyFMProcessor::getModulations() const
{
    std::vector<ModInfo> out;
    for (int s = 0; s < Mod::numSlots; ++s)
    {
        const juce::String pre = "mm" + juce::String (s + 1);
        const int src = (int) p (pre + "_src"), dst = (int) p (pre + "_dst");
        if (src > 0 && dst > 0) out.push_back ({ s, src, dst, p (pre + "_amt") });
    }
    return out;
}

//==============================================================================
void PsyFMProcessor::allNotesOff()
{
    noteStack.clear();
    sustainedNotes.clear();
    heldKeys.clear();
    physicalKeys.clear();
    latchArmed = false;
    seqNote = -1; seqNoteTie = false;
    currentStep = -1;
    for (auto& v : voices) { v.gate = false; for (auto& e : v.env) e.noteOff(); for (auto& e : v.opEnv) e.noteOff(); }
}

void PsyFMProcessor::voiceOn (int note, float vel, bool legato)
{
    note = juce::jlimit (0, 127, note);
    sustainedNotes.erase (note);
    const bool snap = blk.glideCoef <= 0.0f && ! legato;

    for (int k = 0; k < 3; ++k)
        if (blk.lfoMode[k] > 0 && ! legato) lfos[k].retrigger();

    auto start = [&] (psy::FMVoice& v, bool retrig)
    {
        if (snap || v.note < 0) v.pitch = (float) note;
        v.target = (float) note;
        v.slide = legato;
        v.note = note; v.velocity = vel; v.gate = true; v.active = true; v.age = ++ageCounter;
        if (retrig)
        {
            v.random = voiceRng.bip();
            const bool silent = v.env[0].value < 0.001f;
            for (auto& e : v.env) e.noteOn();
            for (auto& e : v.opEnv) e.noteOn();
            v.penv.trigger();
            if (silent)
                for (int u = 0; u < psy::maxUnison; ++u)
                    for (int k = 0; k < psy::numOps; ++k) { v.ph[u][k] = u == 0 ? 0.0 : voiceRng.uni(); v.y1[u][k] = v.y2[u][k] = 0.0f; }
        }
    };

    if (blk.mode == 2) // Poly
    {
        psy::FMVoice* v = nullptr;
        for (auto& c : voices) if (c.active && c.note == note) { v = &c; break; }
        if (v == nullptr) for (auto& c : voices) if (! c.active) { v = &c; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& c : voices) if (c.age < v->age) v = &c; }
        start (*v, true);
    }
    else
    {
        noteStack.erase (std::remove (noteStack.begin(), noteStack.end(), note), noteStack.end());
        noteStack.push_back (note);
        auto& v = voices[0];
        const bool wasGated = v.gate;
        start (v, ! (legato && wasGated) && (blk.mode == 0 || ! wasGated));
    }
}

void PsyFMProcessor::voiceOff (int note)
{
    if (blk.mode == 2)
    {
        for (auto& v : voices)
            if (v.gate && v.note == note) { v.gate = false; for (auto& e : v.env) e.noteOff(); for (auto& e : v.opEnv) e.noteOff(); }
        return;
    }
    noteStack.erase (std::remove (noteStack.begin(), noteStack.end(), note), noteStack.end());
    auto& v = voices[0];
    if (v.note != note) return;
    if (! noteStack.empty())
    {
        v.note = noteStack.back();
        v.target = (float) v.note;
        if (blk.glideCoef <= 0.0f) v.pitch = v.target;
    }
    else { v.gate = false; for (auto& e : v.env) e.noteOff(); for (auto& e : v.opEnv) e.noteOff(); }
}

void PsyFMProcessor::keyDown (int note, float vel)
{
    if (blk.scaleLock) note = Scales::snap (note, blk.root, blk.scale);

    if (blk.seqMode == 0) { voiceOn (note, vel); return; }

    const bool wasEmpty = heldKeys.empty();
    if (blk.latch && latchArmed) { heldKeys.clear(); latchArmed = false; }
    heldKeys.erase (std::remove (heldKeys.begin(), heldKeys.end(), note), heldKeys.end());
    heldKeys.push_back (note);
    physicalKeys.push_back (note);
    if (wasEmpty && ! hostPlaying) { stepPos = 0.0; lastStep = -1; arpIndex = 0; arpDirUp = 1; }
}

void PsyFMProcessor::keyUp (int note)
{
    if (blk.scaleLock) note = Scales::snap (note, blk.root, blk.scale);

    if (blk.seqMode == 0)
    {
        if (sustainDown) { sustainedNotes.insert (note); return; }
        voiceOff (note);
        return;
    }
    physicalKeys.erase (std::remove (physicalKeys.begin(), physicalKeys.end(), note), physicalKeys.end());
    const bool anyPhysical = ! physicalKeys.empty();
    if (blk.latch) { if (! anyPhysical) latchArmed = true; return; }
    releaseHeld (note);
}

void PsyFMProcessor::releaseHeld (int note)
{
    heldKeys.erase (std::remove (heldKeys.begin(), heldKeys.end(), note), heldKeys.end());
    if (heldKeys.empty()) seqStop();
}

void PsyFMProcessor::seqStop()
{
    if (seqNote >= 0) voiceOff (seqNote);
    seqNote = -1; seqNoteTie = false;
    currentStep = -1;
}

void PsyFMProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())             keyDown (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())       keyUp (m.getNoteNumber());
    else if (m.isPitchWheel())    bendNorm = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isChannelPressure()) aftertouch = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())    aftertouch = (float) m.getAfterTouchValue() / 127.0f;
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (cc == 1) modWheel = (float) m.getControllerValue() / 127.0f;
        else if (cc == 64)
        {
            const bool down = m.getControllerValue() >= 64;
            if (sustainDown && ! down)
            {
                sustainDown = false;
                auto held = sustainedNotes;
                sustainedNotes.clear();
                for (int n : held) voiceOff (n);
            }
            sustainDown = down;
        }
        else if (cc == 120 || cc == 123) allNotesOff();
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
}

//==============================================================================
// Sequencer
void PsyFMProcessor::seqTrigger (int idx)
{
    auto& st = steps[(size_t) idx];
    const int prevNote = seqNote;
    const bool prevTie = seqNoteTie;
    const bool play = st.gate.load() != 0 && seqRng.uni() <= st.prob.load();

    seqLaneValue = st.lane.load();
    if (! play)
    {
        if (prevNote >= 0) voiceOff (prevNote);
        seqNote = -1; seqNoteTie = false;
        return;
    }

    const int deg = st.degree.load();
    int note = 60;
    if (blk.seqMode == 1) // Arpeggiatore
    {
        std::vector<int> base = heldKeys;
        if (blk.arpDir != 4) std::sort (base.begin(), base.end());
        arpNotes.clear();
        for (int o = 0; o < blk.arpOct; ++o)
            for (int n : base) arpNotes.push_back (n + 12 * o);
        const int count = (int) arpNotes.size();
        if (count == 0) return;
        int pick = 0;
        switch (blk.arpDir)
        {
            case 0: case 4: pick = arpIndex % count; arpIndex = (arpIndex + 1) % count; break;
            case 1: pick = count - 1 - (arpIndex % count); arpIndex = (arpIndex + 1) % count; break;
            case 2:
            {
                if (count == 1) { pick = 0; break; }
                arpIndex = juce::jlimit (0, count - 1, arpIndex);
                pick = arpIndex;
                if (arpIndex + arpDirUp >= count || arpIndex + arpDirUp < 0) arpDirUp = -arpDirUp;
                arpIndex += arpDirUp;
                break;
            }
            default: pick = (int) (seqRng.uni() * count) % count; break;
        }
        note = arpNotes[(size_t) pick];
        if (deg != 0) note = Scales::noteOfDegree (Scales::degreeOf (note, blk.root, blk.scale) + deg, blk.root, blk.scale);
    }
    else
    {
        const int baseNote = heldKeys.empty() ? 48 : heldKeys.back();
        note = Scales::noteOfDegree (Scales::degreeOf (baseNote, blk.root, blk.scale) + deg, blk.root, blk.scale);
    }

    const float vel = st.accent.load() != 0 ? 1.0f : 0.7f;
    if (prevTie && prevNote >= 0)
    {
        voiceOn (note, vel, true);
        if (prevNote != note) voiceOff (prevNote);
    }
    else
    {
        if (prevNote >= 0) voiceOff (prevNote);
        voiceOn (note, vel);
    }
    seqNote = note;
    seqNoteStep = (int) lastStep;
    seqNoteTie = st.tie.load() != 0;
}

void PsyFMProcessor::seqTick()
{
    if (heldKeys.empty()) { stepPos += stepInc; return; }

    const int64_t absStep = (int64_t) std::floor (stepPos);
    const double frac = stepPos - (double) absStep;
    const int len = juce::jmax (1, blk.seqLen);
    const int idx = (int) (((absStep % len) + len) % len);
    const double onOff = (absStep & 1) ? blk.swing * 0.5 : 0.0;

    if (absStep != lastStep && frac >= onOff)
    {
        lastStep = absStep;
        if (idx == 0 && blk.seqMode == 3 && absStep > 0 && blk.genMutate > 0.0f)
            mutatePattern (blk.genMutate);
        seqTrigger (idx);
        currentStep = idx;
    }

    if (seqNote >= 0 && ! seqNoteTie && seqNoteStep == (int) absStep
        && frac >= onOff + (double) blk.seqGate * (1.0 - onOff) * 0.999)
    {
        voiceOff (seqNote);
        seqNote = -1;
    }
    stepPos += stepInc;
}

void PsyFMProcessor::mutatePattern (float amount)
{
    const int range = (int) p ("gen_range");
    const float density = p ("gen_density");
    for (auto& st : steps)
    {
        if (seqRng.uni() > amount) continue;
        const float r = seqRng.uni();
        int deg = 0;
        if (r > 0.4f) deg = (int) std::round (seqRng.bip() * range * 0.5f + range * 0.25f);
        st.degree = juce::jlimit (-14, 14, deg);
        st.gate = seqRng.uni() < density ? 1 : 0;
        st.accent = seqRng.uni() < 0.25f ? 1 : 0;
        st.tie = seqRng.uni() < 0.12f ? 1 : 0;
        st.lane = seqRng.uni();
    }
}

void PsyFMProcessor::randomizePattern (bool keepRhythm)
{
    const int range = (int) p ("gen_range");
    const float density = p ("gen_density");
    psy::Rng r ((uint32_t) juce::Time::getMillisecondCounter() * 2654435761u + 1u);
    for (auto& st : steps)
    {
        const float x = r.uni();
        st.degree = x < 0.35f ? 0 : juce::jlimit (-14, 14, (int) std::round (r.bip() * range * 0.5f + range * 0.25f));
        if (! keepRhythm)
        {
            st.gate = r.uni() < density ? 1 : 0;
            st.accent = r.uni() < 0.25f ? 1 : 0;
            st.tie = r.uni() < 0.12f ? 1 : 0;
        }
        st.lane = r.uni();
    }
}

void PsyFMProcessor::clearPattern()
{
    for (auto& st : steps) { st.degree = 0; st.gate = 1; st.accent = 0; st.tie = 0; st.prob = 1.0f; st.lane = 0.5f; }
}

void PsyFMProcessor::shiftPattern (int dir)
{
    struct S { int d, g, a, t; float p, l; };
    std::array<S, 16> tmp;
    for (int i = 0; i < 16; ++i)
    {
        auto& st = steps[(size_t) i];
        tmp[(size_t) i] = { st.degree.load(), st.gate.load(), st.accent.load(), st.tie.load(), st.prob.load(), st.lane.load() };
    }
    for (int i = 0; i < 16; ++i)
    {
        const auto& s = tmp[(size_t) (((i - dir) % 16 + 16) % 16)];
        auto& st = steps[(size_t) i];
        st.degree = s.d; st.gate = s.g; st.accent = s.a; st.tie = s.t; st.prob = s.p; st.lane = s.l;
    }
}

float PsyFMProcessor::modValue (int dst, const float* d) const noexcept
{
    if (! blk.modded[dst] || d[dst] == 0.0f) return blk.base[dst];
    return dstParams[(size_t) dst]->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, blk.baseNorm[dst] + d[dst]));
}

void PsyFMProcessor::readBlockParams()
{
    blk.mode = (int) p ("mode");
    blk.fltType = (int) p ("flt_type");
    blk.kbd = p ("kbd");
    blk.vel = p ("vel");
    blk.tune = p ("tune") / 100.0f;
    const float glide = p ("glide");
    blk.glideCoef = glide <= 0.0005f ? 0.0f : (float) std::exp (-1.0 / (glide * 0.25 * osr));
    bendSemis = bendNorm * p ("bend");
    for (int m = 0; m < 4; ++m) blk.macro[m] = p ("macro" + juce::String (m + 1));
    blk.uni = juce::jlimit (1, psy::maxUnison, (int) p ("uni"));
    blk.uniSpread = p ("uni_spread");

    const auto& ratios = coarseRatios();
    for (int k = 0; k < psy::numOps; ++k)
    {
        const juce::String pre = "op" + juce::String (k + 1);
        blk.wave[k] = juce::jlimit (0, psy::FMWaves::count - 1, (int) p (pre + "_wave"));
        blk.coarse[k] = ratios[(size_t) juce::jlimit (0, (int) ratios.size() - 1, (int) p (pre + "_coarse"))];
        blk.fixed[k] = p (pre + "_fixed") > 0.5f;
        blk.fixedHz[k] = p (pre + "_hz");
        blk.opVel[k] = p (pre + "_vel");
        blk.keyScale[k] = p (pre + "_key");
        blk.out[k] = p (pre + "_out");
        for (int s = 0; s < psy::numOps; ++s) blk.m[k][s] = p ("m" + juce::String (k + 1) + juce::String (s + 1));
    }

    const int nd = Mod::numDst();
    for (int d = 0; d < nd; ++d)
    {
        blk.modded[d] = false;
        if (auto* rp = dstParams[(size_t) d])
        {
            blk.base[d] = params.at (Mod::dstIds()[d])->load();
            blk.baseNorm[d] = rp->convertTo0to1 (blk.base[d]);
        }
        else { blk.base[d] = 0.0f; blk.baseNorm[d] = 0.0f; }
    }
    blk.anyMod = false;
    for (int s = 0; s < Mod::numSlots; ++s)
    {
        const juce::String pre = "mm" + juce::String (s + 1);
        blk.mmSrc[s] = (int) p (pre + "_src");
        blk.mmDst[s] = juce::jlimit (0, nd - 1, (int) p (pre + "_dst"));
        blk.mmAmt[s] = p (pre + "_amt");
        if (blk.mmSrc[s] != 0 && blk.mmDst[s] != 0 && blk.mmAmt[s] != 0.0f) { blk.anyMod = true; blk.modded[blk.mmDst[s]] = true; }
        else blk.mmSrc[s] = 0;
    }

    float gsrc[Mod::NumSrc] {};
    for (int k = 0; k < 3; ++k) gsrc[Mod::Lfo1 + k] = lfos[k].value;
    gsrc[Mod::ModWheel] = modWheel; gsrc[Mod::Aftertouch] = aftertouch; gsrc[Mod::SeqLane] = seqLaneValue;
    for (int m = 0; m < 4; ++m) gsrc[Mod::Macro1 + m] = blk.macro[m];
    float dg[64] {};
    for (int s = 0; s < Mod::numSlots; ++s)
        if (blk.mmSrc[s] != 0 && Mod::isGlobal (blk.mmSrc[s])) dg[blk.mmDst[s]] += blk.mmAmt[s] * gsrc[blk.mmSrc[s]];

    blk.seqMode = (int) p ("seq_mode");
    blk.seqLen = (int) p ("seq_len");
    blk.seqGate = p ("seq_gate");
    blk.swing = p ("seq_swing");
    blk.arpDir = (int) p ("arp_dir");
    blk.arpOct = (int) p ("arp_oct");
    blk.latch = p ("seq_latch") > 0.5f;
    blk.root = (int) p ("scale_root");
    blk.scale = (int) p ("scale_type");
    blk.scaleLock = p ("scale_lock") > 0.5f;
    blk.genMutate = p ("gen_mutate");

    const float penvDec = p ("penv_dec");
    for (auto& v : voices)
    {
        for (int e = 0; e < 3; ++e)
        {
            const juce::String pre = "e" + juce::String (e + 1);
            v.env[e].set (p (pre + "a"), p (pre + "d"), p (pre + "s"), p (pre + "r"), osr);
        }
        for (int k = 0; k < psy::numOps; ++k)
        {
            const juce::String pre = "op" + juce::String (k + 1);
            v.opEnv[k].set (p (pre + "_a"), p (pre + "_d"), p (pre + "_s"), p (pre + "_r"), osr);
        }
        v.penv.set (penvDec, osr);
    }
    gainSmooth.setTargetValue (juce::Decibels::decibelsToGain (p ("master"), -36.0f));

    for (int k = 0; k < 3; ++k)
    {
        const juce::String pre = "l" + juce::String (k + 1);
        blk.lfoType[k] = (int) p (pre + "_type");
        blk.lfoMode[k] = (int) p (pre + "_mode");
        blk.lfoStep[k] = p (pre + "_step") > 0.5f;
        blk.lfoTable[k] = lfoShapes[(size_t) k].table (blk.lfoStep[k]);
        const int rd = Mod::dstOf (pre + "_rate");
        double hz = modValue (rd, dg);
        if (p (pre + "_sync") > 0.5f)
        {
            hz = bpm / 60.0 / divisionBeats[juce::jlimit (0, 13, (int) p (pre + "_div"))];
            if (blk.modded[rd]) hz *= std::exp2 (dg[rd] * 3.0f);
        }
        lfoInc[k] = hz / osr;
    }

    auto mv = [&] (const char* id) { return modValue (Mod::dstOf (id), dg); };
    fxp.hypOn = p ("fx_hyp_on") > 0.5f; fxp.hypRate = p ("fx_hyp_rate"); fxp.hypDetune = p ("fx_hyp_det");
    fxp.hypVoices = (int) p ("fx_hyp_voices"); fxp.hypMix = mv ("fx_hyp_mix"); fxp.hypDim = p ("fx_hyp_dim");
    fxp.distOn = p ("fx_dist_on") > 0.5f; fxp.distMode = (int) p ("fx_dist_mode"); fxp.distDrive = mv ("fx_dist_drive"); fxp.distMix = p ("fx_dist_mix");
    fxp.flgOn = p ("fx_flg_on") > 0.5f; fxp.flgRate = p ("fx_flg_rate"); fxp.flgDepth = p ("fx_flg_depth"); fxp.flgFb = p ("fx_flg_fb"); fxp.flgMix = mv ("fx_flg_mix");
    fxp.phaOn = p ("fx_pha_on") > 0.5f; fxp.phaRate = p ("fx_pha_rate"); fxp.phaDepth = p ("fx_pha_depth"); fxp.phaFb = p ("fx_pha_fb"); fxp.phaMix = p ("fx_pha_mix");
    fxp.choOn = p ("fx_cho_on") > 0.5f; fxp.choRate = p ("fx_cho_rate"); fxp.choDepth = p ("fx_cho_depth"); fxp.choMix = p ("fx_cho_mix");
    fxp.dlyOn = p ("fx_dly_on") > 0.5f; fxp.dlySeconds = 60.0 / bpm * divisionBeats[juce::jlimit (0, 13, (int) p ("fx_dly_div"))];
    fxp.dlyFb = p ("fx_dly_fb"); fxp.dlyTone = p ("fx_dly_tone"); fxp.dlyMix = mv ("fx_dly_mix"); fxp.dlyPing = p ("fx_dly_ping") > 0.5f;
    fxp.ottOn = p ("fx_ott_on") > 0.5f; fxp.ottDepth = mv ("fx_ott_depth"); fxp.ottTime = p ("fx_ott_time"); fxp.ottUp = p ("fx_ott_up");
    fxp.ottDown = p ("fx_ott_down"); fxp.ottOut = p ("fx_ott_out"); fxp.ottLow = p ("fx_ott_low"); fxp.ottMid = p ("fx_ott_mid"); fxp.ottHigh = p ("fx_ott_high");
    fxp.fltOn = p ("fx_flt_on") > 0.5f; fxp.fltType = (int) p ("fx_flt_type"); fxp.fltFreq = mv ("fx_flt_freq"); fxp.fltRes = p ("fx_flt_res"); fxp.fltMix = p ("fx_flt_mix");
    fxp.eqOn = p ("fx_eq_on") > 0.5f; fxp.eqLow = p ("fx_eq_low"); fxp.eqMidF = p ("fx_eq_midf"); fxp.eqMid = p ("fx_eq_mid"); fxp.eqHigh = p ("fx_eq_high");
    fxp.revOn = p ("fx_rev_on") > 0.5f; fxp.revSize = p ("fx_rev_size"); fxp.revDamp = p ("fx_rev_damp"); fxp.revWidth = p ("fx_rev_width"); fxp.revMix = mv ("fx_rev_mix");
}

void PsyFMProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (oversampler == nullptr) return;

    hostPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
            hostPlaying = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) hostPpq = *q;
        }

    readBlockParams();
    if (blk.mode != lastMode) { if (lastMode >= 0) { allNotesOff(); for (auto& v : voices) v.hardReset(); } lastMode = blk.mode; }
    if (blk.seqMode != lastSeqMode) { if (lastSeqMode >= 0) allNotesOff(); lastSeqMode = blk.seqMode; }

    const double beatsPerStep = seqRateBeats[juce::jlimit (0, 7, (int) p ("seq_rate"))];
    stepInc = bpm / 60.0 / beatsPerStep / osr;
    if (hostPlaying)
    {
        stepPos = hostPpq / beatsPerStep;
        if (! wasHostPlaying) lastStep = (int64_t) std::floor (stepPos) - 1;
        for (int k = 0; k < 3; ++k)
            if (blk.lfoMode[k] == 0 && p ("l" + juce::String (k + 1) + "_sync") > 0.5f && ! blk.modded[Mod::dstOf ("l" + juce::String (k + 1) + "_rate")])
            {
                const double beats = divisionBeats[juce::jlimit (0, 13, (int) p ("l" + juce::String (k + 1) + "_div"))];
                const double ph = hostPpq / beats;
                lfos[k].phase = ph - std::floor (ph);
            }
    }
    wasHostPlaying = hostPlaying;

    // eventi MIDI
    struct Ev { int pos; juce::MidiMessage msg; };
    std::vector<Ev> events;
    for (const auto meta : midi) events.push_back ({ juce::jlimit (0, n, meta.samplePosition), meta.getMessage() });
    size_t ei = 0;

    juce::dsp::AudioBlock<float> whole (buffer);
    for (int start = 0; start < n; start += preparedBlock)
    {
        const int len = juce::jmin (preparedBlock, n - start);
        auto sub = whole.getSubBlock ((size_t) start, (size_t) len);
        auto up = oversampler->processSamplesUp (sub);
        float* L = up.getChannelPointer (0);
        float* R = up.getChannelPointer (1);
        const int un = (int) up.getNumSamples();
        std::fill (L, L + un, 0.0f);
        std::fill (R, R + un, 0.0f);
        int pos = 0;
        while (ei < events.size() && events[ei].pos < start + len)
        {
            const int ev = juce::jlimit (0, un, (events[ei].pos - start) * 2);
            if (ev > pos) { render (L, R, pos, ev); pos = ev; }
            handleMidi (events[ei].msg);
            ++ei;
        }
        if (pos < un) render (L, R, pos, un);
        oversampler->processSamplesDown (sub);
    }
    while (ei < events.size()) handleMidi (events[ei++].msg);

    fx.process (buffer, n, fxp);
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        L[i] = psy::fastTanh (L[i] * 0.9f) / 0.9f * 0.98f;
        R[i] = psy::fastTanh (R[i] * 0.9f) / 0.9f * 0.98f;
    }
    scope.push (L, R, n);

    const psy::FMVoice* shown = nullptr;
    for (auto& v : voices) if (v.active && (shown == nullptr || v.age > shown->age)) shown = &v;
    if (shown != nullptr)
    {
        displayFreq.store (440.0f * std::exp2 ((shown->pitch - 69.0f) / 12.0f));
        srcDisplay[Mod::Env1] = shown->env[0].value; srcDisplay[Mod::Env2] = shown->env[1].value; srcDisplay[Mod::Env3] = shown->env[2].value;
        srcDisplay[Mod::Velocity] = shown->velocity; srcDisplay[Mod::Note] = juce::jlimit (0.0f, 1.0f, (shown->pitch - 24.0f) / 72.0f);
        srcDisplay[Mod::Random] = 0.5f + 0.5f * shown->random;
        for (int k = 0; k < psy::numOps; ++k) opDisplay[k] = shown->opEnv[k].value;
    }
    else
    {
        for (int s : { (int) Mod::Env1, (int) Mod::Env2, (int) Mod::Env3 }) srcDisplay[s] = 0.0f;
        for (auto& o : opDisplay) o = 0.0f;
    }
    for (int k = 0; k < 3; ++k) { srcDisplay[Mod::Lfo1 + k] = lfos[k].value; lfoPhase[k] = (float) lfos[k].phase; }
    srcDisplay[Mod::ModWheel] = modWheel; srcDisplay[Mod::Aftertouch] = aftertouch; srcDisplay[Mod::SeqLane] = seqLaneValue;
    for (int m = 0; m < 4; ++m) srcDisplay[Mod::Macro1 + m] = blk.macro[m];
}

void PsyFMProcessor::render (float* L, float* R, int start, int end)
{
    const float srf = (float) osr;
    const float nyq = srf * 0.47f;
    const float polyScale = blk.mode == 2 ? 0.4f : 1.0f;
    const float slideCoef = (float) std::exp (-1.0 / (0.012 * osr));
    static const int dIndex = Mod::dstOf ("fm_index"), dLevel0 = Mod::dstOf ("op1_level"), dFine0 = Mod::dstOf ("op1_fine"),
                     dFb0 = Mod::dstOf ("m11"), dCut = Mod::dstOf ("cutoff"), dRes = Mod::dstOf ("reso"), dDrive = Mod::dstOf ("drive"),
                     dCont = Mod::dstOf ("contour"), dPenv = Mod::dstOf ("penv_amt"), dUni = Mod::dstOf ("uni_det"), dAmp = Mod::dstOf ("master");
    const int nd = Mod::numDst();
    const auto& tb = psy::FMWaves::tables();
    const float* wt[psy::numOps];
    for (int k = 0; k < psy::numOps; ++k) wt[k] = tb.t.data() + (size_t) blk.wave[k] * (psy::FMWaves::size + 1);
    constexpr float invTwoPi = 0.15915494f;

    // connessioni attive (precalcolate)
    int ncon[psy::numOps] {};
    int csrc[psy::numOps][psy::numOps] {};
    float camt[psy::numOps][psy::numOps] {};
    for (int t = 0; t < psy::numOps; ++t)
        for (int s = 0; s < psy::numOps; ++s)
            if (t != s && blk.m[t][s] > 0.0001f) { csrc[t][ncon[t]] = s; camt[t][ncon[t]] = blk.m[t][s]; ++ncon[t]; }

    float src[Mod::NumSrc] {};
    float d[64] {};
    const int nu = blk.uni;
    float uniRatio[psy::maxUnison], uniPan[psy::maxUnison];

    for (int i = start; i < end; ++i)
    {
        if (blk.seqMode != 0) seqTick();
        for (int k = 0; k < 3; ++k) src[Mod::Lfo1 + k] = lfos[k].next (lfoInc[k], blk.lfoType[k], blk.lfoMode[k], blk.lfoTable[k]);
        src[Mod::ModWheel] = modWheel; src[Mod::Aftertouch] = aftertouch; src[Mod::SeqLane] = seqLaneValue;
        for (int m = 0; m < 4; ++m) src[Mod::Macro1 + m] = blk.macro[m];
        const float gain = gainSmooth.getNextValue();

        float sumL = 0.0f, sumR = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float coef = blk.glideCoef > 0.0f ? blk.glideCoef : (v.slide ? slideCoef : 0.0f);
            v.pitch = coef > 0.0f ? v.target + (v.pitch - v.target) * coef : v.target;

            const float ae = v.env[0].next(), fe = v.env[1].next(), me = v.env[2].next();
            const float pe = v.penv.next();
            float oe[psy::numOps];
            for (int k = 0; k < psy::numOps; ++k) oe[k] = v.opEnv[k].next();

            if (blk.anyMod)
            {
                std::fill (d, d + nd, 0.0f);
                src[Mod::Env1] = ae; src[Mod::Env2] = fe; src[Mod::Env3] = me;
                src[Mod::Velocity] = v.velocity; src[Mod::Note] = (v.pitch - 60.0f) / 24.0f; src[Mod::Random] = v.random;
                for (int s = 0; s < Mod::numSlots; ++s)
                    if (blk.mmSrc[s] != 0) d[blk.mmDst[s]] += blk.mmAmt[s] * src[blk.mmSrc[s]];
            }

            const float pitch = v.pitch + bendSemis + blk.tune + d[1] * 24.0f + modValue (dPenv, d) * pe;
            const double f0 = 440.0 * std::exp2 ((pitch - 69.0) / 12.0);
            const float index = modValue (dIndex, d) * 5.0f;

            float lev[psy::numOps], fb[psy::numOps];
            double inc[psy::numOps];
            bool fixedAny = false;
            for (int k = 0; k < psy::numOps; ++k)
            {
                const float velS = 1.0f - blk.opVel[k] + blk.opVel[k] * v.velocity;
                const float keyS = blk.keyScale[k] != 0.0f ? juce::jlimit (0.0f, 2.0f, std::exp2 (blk.keyScale[k] * (v.pitch - 60.0f) / 24.0f)) : 1.0f;
                lev[k] = modValue (dLevel0 + k, d) * oe[k] * velS * keyS;
                fb[k] = modValue (dFb0 + k, d) * 3.0f;
                const double ratio = juce::jmax (0.01, (double) blk.coarse[k] + modValue (dFine0 + k, d));
                inc[k] = blk.fixed[k] ? blk.fixedHz[k] / osr : f0 * ratio / osr;
                fixedAny = fixedAny || blk.fixed[k];
            }
            juce::ignoreUnused (fixedAny);

            const float det = modValue (dUni, d);
            for (int u = 0; u < nu; ++u)
            {
                const float off = nu > 1 ? (float) u / (nu - 1) * 2.0f - 1.0f : 0.0f;
                uniRatio[u] = nu > 1 ? std::exp2 (off * det * 0.6f / 12.0f) : 1.0f;
                uniPan[u] = off * blk.uniSpread;
            }

            float oL = 0.0f, oR = 0.0f;
            for (int u = 0; u < nu; ++u)
            {
                float y[psy::numOps] {};
                for (int k = psy::numOps - 1; k >= 0; --k)
                {
                    if (lev[k] <= 1.0e-5f) { y[k] = 0.0f; continue; }
                    float pm = fb[k] * 0.5f * (v.y1[u][k] + v.y2[u][k]);
                    for (int c = 0; c < ncon[k]; ++c)
                    {
                        const int s = csrc[k][c];
                        pm += camt[k][c] * index * (s > k ? y[s] : v.y1[u][s]);
                    }
                    float w;
                    if (blk.wave[k] == psy::FMWaves::Noise) w = noiseRng.bip();
                    else w = psy::FMWaves::lookup (wt[k], v.ph[u][k] + pm * invTwoPi);
                    y[k] = w * lev[k];
                    v.ph[u][k] += inc[k] * (blk.fixed[k] ? 1.0 : (double) uniRatio[u]);
                    if (v.ph[u][k] >= 1.0) v.ph[u][k] -= std::floor (v.ph[u][k]);
                }
                float mono = 0.0f;
                for (int k = 0; k < psy::numOps; ++k)
                {
                    v.y2[u][k] = v.y1[u][k];
                    v.y1[u][k] = y[k];
                    mono += y[k] * blk.out[k];
                }
                if (nu > 1) { oL += mono * panL (uniPan[u]) * 1.414f; oR += mono * panR (uniPan[u]) * 1.414f; }
                else { oL += mono; oR += mono; }
            }
            const float un = 1.0f / std::sqrt ((float) nu);
            oL *= un; oR *= un;

            const float drive = modValue (dDrive, d);
            const float driveGain = (0.6f + drive * 4.5f) * 0.5f;
            const float xL = oL * driveGain, xR = oR * driveGain;
            const float envAmt = modValue (dCont, d);
            const float cutoff = modValue (dCut, d);
            const float fc = juce::jlimit (15.0f, nyq, cutoff * std::exp2 (envAmt * fe * 7.0f + blk.kbd * (v.pitch - 60.0f) / 12.0f));
            const float res = modValue (dRes, d);
            float yL, yR;
            if (blk.fltType <= 1)
            {
                const float g = std::tan (psy::pi * fc / srf);
                yL = v.ladder[0].process (xL, g, res * 4.15f);
                yR = v.ladder[1].process (xR, g, res * 4.15f);
                if (blk.fltType == 1) { yL = v.ladder[0].y2; yR = v.ladder[1].y2; }
            }
            else if (blk.fltType <= 5)
            {
                const float g = std::tan (psy::pi * fc / srf);
                yL = v.svf[0].process (xL, g, res, blk.fltType - 2);
                yR = v.svf[1].process (xR, g, res, blk.fltType - 2);
            }
            else
            {
                const float ds = srf / juce::jmax (20.0f, fc);
                yL = v.comb[0].process (xL * 0.6f, ds, res * 0.97f);
                yR = v.comb[1].process (xR * 0.6f, ds, res * 0.97f);
            }
            const float velGain = 1.0f - blk.vel + blk.vel * v.velocity;
            float amp = ae * velGain;
            if (blk.modded[dAmp]) amp *= juce::Decibels::decibelsToGain (modValue (dAmp, d) - blk.base[dAmp], -60.0f);
            sumL += yL * amp; sumR += yR * amp;
            if (! v.env[0].isActive()) { v.active = false; v.gate = false; }
        }
        L[i] = sumL * polyScale * gain;
        R[i] = sumR * polyScale * gain;
    }
}

//==============================================================================
// Preset
void PsyFMProcessor::applyValues (const std::vector<std::pair<juce::String, float>>& values, bool resetFirst)
{
    if (resetFirst)
        for (auto* prm : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& kv : values) setParam (kv.first, kv.second);
}

int PsyFMProcessor::getNumFactoryPresets() const { return (int) SmartGen::factory().size(); }

juce::StringArray PsyFMProcessor::getPresetNames() const
{
    juce::StringArray names;
    for (auto& fp : SmartGen::factory()) names.add (fp.category + " / " + fp.name);
    for (auto& f : userPresetFiles) names.add ("User / " + f.getFileNameWithoutExtension());
    return names;
}

int PsyFMProcessor::getNumPrograms() { return juce::jmax (1, getNumFactoryPresets() + userPresetFiles.size()); }
const juce::String PsyFMProcessor::getProgramName (int i) { return getPresetNames()[i]; }
void PsyFMProcessor::setCurrentProgram (int i) { loadPreset (i); }

static void applyPatchExtras (PsyFMProcessor& pr, const SmartGen::Patch& fp)
{
    pr.clearPattern();
    for (int i = 0; i < 16; ++i)
    {
        auto& st = pr.steps[(size_t) i];
        if (i < (int) fp.deg.size())  st.degree = fp.deg[(size_t) i];
        if (i < (int) fp.gate.size()) st.gate = fp.gate[(size_t) i];
        if (i < (int) fp.acc.size())  st.accent = fp.acc[(size_t) i];
        if (i < (int) fp.tie.size())  st.tie = fp.tie[(size_t) i];
        if (i < (int) fp.lane.size()) st.lane = fp.lane[(size_t) i];
    }
    for (int k = 0; k < 3; ++k)
        pr.lfoShapes[(size_t) k].setPoints (PsyFMProcessor::shapePreset (k < (int) fp.lfo.size() ? fp.lfo[(size_t) k] : k));
}

void PsyFMProcessor::loadPreset (int index)
{
    const auto& fac = SmartGen::factory();
    if (index < 0) return;
    if (index < (int) fac.size())
    {
        applyValues (fac[(size_t) index].values, true);
        applyPatchExtras (*this, fac[(size_t) index]);
    }
    else
    {
        const int u = index - (int) fac.size();
        if (u >= userPresetFiles.size()) return;
        if (auto xml = juce::XmlDocument::parse (userPresetFiles[u]))
            restoreState (juce::ValueTree::fromXml (*xml));
    }
    currentPreset = index;
    presetChanged++;
}

void PsyFMProcessor::generateSmart (int family)
{
    const auto seed = (juce::uint32) juce::Time::getHighResolutionTicks() ^ (juce::uint32) juce::Random::getSystemRandom().nextInt();
    const auto patch = SmartGen::make (juce::jlimit (0, SmartGen::families().size() - 1, family), seed | 1u, (int) (seed % 97));
    applyValues (patch.values, true);
    applyPatchExtras (*this, patch);
    generatedName = patch.category + " / " + patch.name + " *";
    currentPreset = -1;
    presetChanged++;
}

void PsyFMProcessor::mutatePatch (float amount)
{
    psy::Rng r ((juce::uint32) juce::Time::getHighResolutionTicks() | 1u);
    auto nudge = [&] (const juce::String& id, float range)
    {
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, rp->getValue() + r.bip() * range * amount));
    };
    for (int k = 1; k <= 6; ++k)
    {
        const juce::String pre = "op" + juce::String (k);
        nudge (pre + "_fine", 0.08f);
        nudge (pre + "_level", 0.15f);
        nudge (pre + "_d", 0.12f);
        nudge (pre + "_s", 0.12f);
        if (r.uni() < 0.12f * amount && p (pre + "_out") < 0.01f)   // cambia waveform solo ai modulatori
            setParam (pre + "_wave", (float) ((int) (r.uni() * 15.0f)));
        for (int s = 1; s <= 6; ++s)
        {
            const juce::String id = "m" + juce::String (k) + juce::String (s);
            if (p (id) > 0.001f) nudge (id, 0.2f);
        }
    }
    nudge ("fm_index", 0.15f);
    nudge ("cutoff", 0.08f);
    nudge ("penv_dec", 0.1f);
    presetChanged++;
}

juce::AudioProcessorEditor* PsyFMProcessor::createEditor() { return new PsyFMEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PsyFMProcessor(); }

//==============================================================================
juce::ValueTree PsyFMProcessor::captureState()
{
    auto state = apvts.copyState();
    juce::ValueTree lt ("Lfos");
    for (auto& sh : lfoShapes)
    {
        juce::StringArray pts;
        for (auto& pt : sh.points) pts.add (juce::String (pt.x, 4) + "," + juce::String (pt.y, 4));
        juce::ValueTree l ("Lfo");
        l.setProperty ("pts", pts.joinIntoString (";"), nullptr);
        lt.appendChild (l, nullptr);
    }
    state.removeChild (state.getChildWithName ("Lfos"), nullptr);
    state.appendChild (lt, nullptr);
    juce::ValueTree st ("Steps");
    for (int i = 0; i < 16; ++i)
    {
        juce::ValueTree s ("Step");
        auto& d = steps[(size_t) i];
        s.setProperty ("deg", d.degree.load(), nullptr);  s.setProperty ("gate", d.gate.load(), nullptr);
        s.setProperty ("acc", d.accent.load(), nullptr);  s.setProperty ("tie", d.tie.load(), nullptr);
        s.setProperty ("prob", d.prob.load(), nullptr);   s.setProperty ("lane", d.lane.load(), nullptr);
        st.appendChild (s, nullptr);
    }
    state.removeChild (state.getChildWithName ("Steps"), nullptr);
    state.appendChild (st, nullptr);
    return state;
}

void PsyFMProcessor::restoreState (const juce::ValueTree& treeIn)
{
    auto tree = treeIn.createCopy();
    const auto st = tree.getChildWithName ("Steps");
    if (st.isValid())
        for (int i = 0; i < juce::jmin (16, st.getNumChildren()); ++i)
        {
            const auto s = st.getChild (i);
            auto& d = steps[(size_t) i];
            d.degree = (int) s.getProperty ("deg", 0);   d.gate = (int) s.getProperty ("gate", 1);
            d.accent = (int) s.getProperty ("acc", 0);   d.tie = (int) s.getProperty ("tie", 0);
            d.prob = (float) s.getProperty ("prob", 1.0f); d.lane = (float) s.getProperty ("lane", 0.5f);
        }
    const auto lt = tree.getChildWithName ("Lfos");
    if (lt.isValid())
        for (int k = 0; k < juce::jmin (3, lt.getNumChildren()); ++k)
        {
            std::vector<juce::Point<float>> pts;
            for (auto& s : juce::StringArray::fromTokens (lt.getChild (k).getProperty ("pts").toString(), ";", ""))
                pts.push_back ({ s.upToFirstOccurrenceOf (",", false, false).getFloatValue(), s.fromFirstOccurrenceOf (",", false, false).getFloatValue() });
            lfoShapes[(size_t) k].setPoints (pts);
        }
    apvts.replaceState (tree);
}

void PsyFMProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = captureState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void PsyFMProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentPreset = (int) tree.getProperty ("preset", 0);
            restoreState (tree);
            presetChanged++;
        }
}

juce::File PsyFMProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("PsyFM").getChildFile ("Presets");
}

void PsyFMProcessor::refreshUserPresets()
{
    userPresetFiles = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.psyfm");
    userPresetFiles.sort();
}

bool PsyFMProcessor::saveUserPreset (const juce::String& name)
{
    auto folder = userPresetFolder();
    folder.createDirectory();
    const auto safe = juce::File::createLegalFileName (name.trim().isEmpty() ? "My Preset" : name.trim());
    auto file = folder.getChildFile (safe + ".psyfm");
    auto state = captureState();
    if (auto xml = state.createXml())
    {
        if (! xml->writeTo (file)) return false;
        refreshUserPresets();
        const int idx = userPresetFiles.indexOf (file);
        if (idx >= 0) currentPreset = getNumFactoryPresets() + idx;
        presetChanged++;
        return true;
    }
    return false;
}

