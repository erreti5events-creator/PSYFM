#include "SmartPresets.h"
#include "PsyFMProcessor.h"

namespace
{
    using W = psy::FMWaves::Tables;   // solo per includere le enum
    enum Wv { Sine = 0, HalfSine, AbsSine, Quarter, AltSine, Camel, SoftSquare, Tri, Saw, Square, Pulse, SineOct, SineFifth, Metal, Formant, Noise };
    enum Src { EnvAmp = 1, EnvFilt, EnvMod, L1, L2, L3, Vel, NoteS, MW, AT, Rnd, Lane, M1, M2, M3, M4 };

    struct Builder
    {
        SmartGen::Patch p;
        psy::Rng r;
        int slot = 1;

        explicit Builder (juce::uint32 seed) : r (seed)
        {
            // patch "pulito": nessun operatore attivo
            set ("op1_out", 0); set ("op1_level", 0); set ("op2_level", 0); set ("m12", 0);
            set ("cutoff", 18000); set ("contour", 0); set ("reso", 0.1f);
        }
        void set (const juce::String& id, float v) { p.values.push_back ({ id, v }); }
        float rf (float lo, float hi) { return lo + (hi - lo) * r.uni(); }
        int ri (int lo, int hi) { return lo + (int) (r.uni() * (float) (hi - lo + 1)) % (hi - lo + 1); }
        bool chance (float c) { return r.uni() < c; }
        template <typename T> T pick (std::initializer_list<T> l) { return *(l.begin() + ri (0, (int) l.size() - 1)); }

        static int coarseIdx (float ratio)
        {
            const auto& c = PsyFMProcessor::coarseRatios();
            int best = 0;
            for (int i = 0; i < (int) c.size(); ++i) if (std::abs (c[(size_t) i] - ratio) < std::abs (c[(size_t) best] - ratio)) best = i;
            return best;
        }
        juce::String op (int k) const { return "op" + juce::String (k); }
        // operatore: k = 1..6 (A..F)
        void oper (int k, int wave, float ratio, float level, float a, float d, float s, float rl, float out = 0.0f, float fine = 0.0f, float vel = 0.3f)
        {
            set (op (k) + "_wave", (float) wave);
            set (op (k) + "_coarse", (float) coarseIdx (ratio));
            set (op (k) + "_fine", fine);
            set (op (k) + "_level", level);
            set (op (k) + "_a", a); set (op (k) + "_d", d); set (op (k) + "_s", s); set (op (k) + "_r", rl);
            set (op (k) + "_out", out);
            set (op (k) + "_vel", vel);
        }
        void fixedHz (int k, float hz) { set (op (k) + "_fixed", 1); set (op (k) + "_hz", hz); }
        void link (int src, int dst, float amt) { set ("m" + juce::String (dst) + juce::String (src), amt); }
        void fb (int k, float amt) { set ("m" + juce::String (k) + juce::String (k), amt); }
        void mod (int src, const char* dst, float amt)
        {
            if (slot > 12) return;   // 13-16 riservati alle macro
            const juce::String pre = "mm" + juce::String (slot++);
            set (pre + "_src", (float) src); set (pre + "_dst", (float) Mod::dstOf (dst)); set (pre + "_amt", amt);
        }
        void macros (const char* m1 = "fm_index", const char* m2 = "cutoff")
        {
            auto mm = [&] (int s, int src, const char* dst, float amt)
            {
                const juce::String pre = "mm" + juce::String (s);
                set (pre + "_src", (float) src); set (pre + "_dst", (float) Mod::dstOf (dst)); set (pre + "_amt", amt);
            };
            mm (13, M1, m1, 0.45f); mm (14, M2, m2, 0.35f); mm (15, M3, "fx_rev_mix", 0.45f); mm (16, M4, "fx_dly_mix", 0.45f);
            set ("fx_rev_on", 1); set ("fx_dly_on", 1);
            set ("fx_rev_mix", 0.0f); set ("fx_dly_mix", 0.0f);
        }
        void amp (float a, float d, float s, float rl) { set ("e1a", a); set ("e1d", d); set ("e1s", s); set ("e1r", rl); }
        void filt (int type, float cutoff, float reso, float contour, float fd = 0.2f, float fs = 0.0f)
        {
            set ("flt_type", (float) type); set ("cutoff", cutoff); set ("reso", reso); set ("contour", contour);
            set ("e2a", 0.001f); set ("e2d", fd); set ("e2s", fs); set ("e2r", 0.1f);
        }
        void scale (int root, int sc, bool lock = false) { set ("scale_root", (float) root); set ("scale_type", (float) sc); set ("scale_lock", lock ? 1.0f : 0.0f); }
        void rolling (int rate = 3, float gate = 0.5f)
        {
            set ("seq_mode", 2); set ("seq_rate", (float) rate); set ("seq_gate", gate);
            p.gate = { 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1 };
            p.deg.assign (16, 0);
            if (chance (0.5f)) p.deg[14] = 7;
            if (chance (0.3f)) p.deg[(size_t) pick ({ 6, 10 })] = pick ({ 1, -1, 3 });
            p.acc = { 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, chance (0.5f) ? 1 : 0 };
            randomLane();
        }
        void randomPattern (float density, int range, float accent, float tie)
        {
            p.deg.clear(); p.gate.clear(); p.acc.clear(); p.tie.clear();
            for (int i = 0; i < 16; ++i)
            {
                p.deg.push_back (chance (0.4f) ? 0 : ri (-range / 2, range));
                p.gate.push_back (i == 0 || chance (density) ? 1 : 0);
                p.acc.push_back (chance (accent) ? 1 : 0);
                p.tie.push_back (chance (tie) ? 1 : 0);
            }
            randomLane();
        }
        void randomLane() { p.lane.clear(); for (int i = 0; i < 16; ++i) p.lane.push_back (r.uni()); }
        void ott (float depth) { set ("fx_ott_on", 1); set ("fx_ott_depth", depth); }
        void dist (int mode, float drive, float mix = 1.0f) { set ("fx_dist_on", 1); set ("fx_dist_mode", (float) mode); set ("fx_dist_drive", drive); set ("fx_dist_mix", mix); }
        void delay (int div, float fbk, float mix) { set ("fx_dly_on", 1); set ("fx_dly_div", (float) div); set ("fx_dly_fb", fbk); set ("fx_dly_mix", mix); }
        void reverb (float size, float mix) { set ("fx_rev_on", 1); set ("fx_rev_size", size); set ("fx_rev_mix", mix); }
        void hyper (float mix, float det, float dim = 0.0f) { set ("fx_hyp_on", 1); set ("fx_hyp_mix", mix); set ("fx_hyp_det", det); set ("fx_hyp_dim", dim); }
        void lfo (int k, int type, int div, int mode = 0, bool sync = true, float rate = 2.0f)
        {
            const juce::String pre = "l" + juce::String (k);
            set (pre + "_type", (float) type); set (pre + "_div", (float) div); set (pre + "_mode", (float) mode);
            set (pre + "_sync", sync ? 1.0f : 0.0f); set (pre + "_rate", rate);
        }
    };

    // divisioni: 0 4/1 1 2/1 2 1/1 3 1/2 4 1/4 5 1/4D 6 1/4T 7 1/8 8 1/8D 9 1/8T 10 1/16 11 1/16D 12 1/16T 13 1/32
    // scale: 1 Minor 3 Phrygian 4 PhrygDom 5 HarmMin 6 Hungarian 7 DoubleHarm 8 Persian
    const char* names[14][8] {
        { "Rubber", "Laserbite", "Spark", "Snapper", "Neon", "Ricochet", "Pulsar", "Taser" },
        { "Driver", "Engine", "Roller", "Tarmac", "Turbine", "Motor", "Gallop", "Piston" },
        { "Bubbles", "Liquid", "Swamp", "Gargle", "Plasma", "Goo", "Slime", "Mercury" },
        { "Chrome", "Anvil", "Robot", "Titanium", "Forge", "Rivet", "Cyborg", "Alloy" },
        { "Abyss", "Crypt", "Shadow", "Wraith", "Goblin", "Swampbeast", "Nocturne", "Hexer" },
        { "Squelch", "Acidburn", "Rubberband", "Tweaker", "Lysergic", "Sour", "Corrosive", "Fizz" },
        { "Starlight", "Hyperion", "Solar Wind", "Saturn", "Arcturus", "Crystal", "Nebula", "Orion" },
        { "Screamer", "Banshee", "Siren", "Howler", "Fury", "Shrieker", "Rager", "Wailer" },
        { "Glass", "Temple Bell", "Ice Drop", "Kalimba", "Chime", "Prism", "Gamelan", "Crystal Pluck" },
        { "Laser Gun", "Rise Up", "Dive", "Photon", "Blaster", "Warp Drive", "Ion Beam", "Sweep" },
        { "Nebula Pad", "Dream", "Ocean", "Aurora", "Mist", "Cathedral", "Floating", "Void" },
        { "Tom Zap", "Glitch Kit", "Metal Hit", "Click", "Snap", "Thud", "Chop", "Tick" },
        { "Static", "Wind", "Radio", "Hiss", "Storm", "Dust", "Interference", "Rain" },
        { "Goa Arp", "Spiral", "Cascade", "Ladder", "Helix", "Fractal", "Mandala", "Loop" } };
    const char* cats[14] { "Bass", "Bass", "Bass", "Bass", "Dark", "Bass", "Lead", "Lead", "Pluck", "FX", "Pad", "Perc", "FX", "Arp" };
}

juce::StringArray SmartGen::families()
{
    return { "Zap Bass", "Rolling Bass", "Gurgle HiTech", "Metal Bass", "Darkpsy Growl", "Acid FM", "FM Lead",
             "Screamer Lead", "Pluck & Bell", "Laser FX", "Atmos Pad", "Perc & Glitch", "Noise FX", "Arp Seq" };
}

SmartGen::Patch SmartGen::make (int family, juce::uint32 seed, int variant)
{
    Builder b (seed * 2654435761u + (juce::uint32) family * 40503u + 7u);
    b.p.category = cats[family];
    b.p.name = juce::String (names[family][variant % 8]) + (variant >= 8 ? " " + juce::String (variant / 8 + 1) : juce::String());
    const int root = b.pick ({ 4, 4, 6, 2, 9 });   // E, F#, D, A
    const int darkScale = b.pick ({ 3, 4, 6, 7, 8 });
    b.set ("master", -6.0f);

    switch (family)
    {
        case 0: // ---------------- Zap Bass
        {
            b.set ("mode", 0);
            b.oper (1, b.pick ({ Sine, Sine, HalfSine }), b.pick ({ 1.0f, 0.5f }), 1.0f, 0.001f, b.rf (0.12f, 0.25f), 0.0f, 0.05f, 1.0f, 0.0f, 0.2f);
            b.oper (2, b.pick ({ Sine, Saw, Square, SoftSquare }), b.pick ({ 1.0f, 2.0f, 3.0f, 0.5f }), b.rf (0.6f, 1.0f), 0.001f, b.rf (0.02f, 0.08f), 0.0f, 0.05f);
            b.link (2, 1, b.rf (0.5f, 0.9f));
            b.fb (2, b.rf (0.0f, 0.4f));
            if (b.chance (0.5f)) { b.oper (3, Sine, b.pick ({ 2.0f, 3.0f, 5.0f }), 0.5f, 0.001f, 0.03f, 0.0f, 0.05f); b.link (3, 2, 0.4f); }
            b.set ("penv_amt", b.pick ({ 24.0f, 36.0f, 48.0f })); b.set ("penv_dec", b.rf (0.015f, 0.06f));
            b.amp (0.001f, b.rf (0.12f, 0.22f), 0.0f, 0.04f);
            b.set ("cutoff", b.rf (6000.0f, 16000.0f));
            b.rolling();
            b.scale (root, 4);
            b.ott (b.rf (0.4f, 0.7f));
            if (b.chance (0.5f)) b.dist (0, 0.2f, 0.6f);
            b.mod (Vel, "fm_index", 0.2f);
            b.macros ("fm_index", "penv_amt");
            break;
        }
        case 1: // ---------------- Rolling Bass
        {
            b.set ("mode", 0);
            b.oper (1, b.pick ({ Sine, HalfSine, Tri }), b.pick ({ 0.5f, 1.0f }), 1.0f, 0.001f, 0.3f, 0.6f, 0.05f, 1.0f);
            b.oper (2, Sine, 1.0f, b.rf (0.4f, 0.7f), 0.001f, b.rf (0.1f, 0.2f), b.rf (0.0f, 0.2f), 0.05f);
            b.oper (3, b.pick ({ Sine, Saw }), b.pick ({ 2.0f, 1.5f, 3.0f }), 0.4f, 0.001f, 0.08f, 0.0f, 0.05f);
            b.link (2, 1, b.rf (0.4f, 0.65f)); b.link (3, 2, b.rf (0.3f, 0.5f));
            b.set ("penv_amt", 12.0f); b.set ("penv_dec", 0.01f);
            b.filt (0, b.rf (300.0f, 900.0f), b.rf (0.2f, 0.4f), b.rf (0.4f, 0.6f), 0.1f, 0.0f);
            b.set ("kbd", 0.4f); b.set ("drive", 0.4f);
            b.amp (0.001f, 0.14f, 0.0f, 0.04f);
            b.rolling (3, b.rf (0.45f, 0.6f));
            b.scale (root, 4);
            b.ott (0.5f);
            b.mod (Lane, "fm_index", 0.15f);
            b.macros ("fm_index", "cutoff");
            break;
        }
        case 2: // ---------------- Gurgle HiTech
        {
            b.set ("mode", 0);
            b.oper (1, Sine, b.pick ({ 0.5f, 1.0f }), 1.0f, 0.001f, 0.2f, 0.5f, 0.04f, 1.0f);
            b.oper (2, b.pick ({ Formant, AltSine, Camel, Sine }), b.pick ({ 1.5f, 2.5f, 3.5f, 0.75f }), 0.8f, 0.001f, 0.3f, 0.8f, 0.05f);
            b.oper (3, Sine, b.pick ({ 5.0f, 7.0f, 9.0f }), 0.5f, 0.001f, 0.1f, 0.4f, 0.05f);
            b.link (2, 1, b.rf (0.5f, 0.75f)); b.link (3, 2, 0.4f); b.fb (3, 0.3f);
            b.lfo (1, 1, 13); b.lfo (2, 2, 10); b.lfo (3, 1, 12);
            b.mod (L1, "op2_level", 0.5f); b.mod (L2, "fm_index", 0.4f); b.mod (L3, "op2_fine", 0.2f); b.mod (Lane, "cutoff", 0.2f);
            b.filt (0, b.rf (1000.0f, 2500.0f), 0.5f, 0.3f, 0.08f, 0.1f);
            b.amp (0.001f, 0.09f, 0.0f, 0.03f);
            b.set ("seq_mode", 2); b.set ("seq_rate", (float) b.pick ({ 5, 3 })); b.set ("seq_gate", 0.7f);
            b.randomPattern (0.7f, 3, 0.3f, 0.0f);
            b.scale (root, 3);
            b.ott (0.6f);
            b.macros ("op2_level", "cutoff");
            break;
        }
        case 3: // ---------------- Metal Bass
        {
            b.set ("mode", 0);
            b.oper (1, Sine, 1.0f, 1.0f, 0.001f, 0.3f, 0.5f, 0.05f, 1.0f);
            b.oper (2, Sine, b.pick ({ 1.0f, 2.0f }), b.rf (0.4f, 0.6f), 0.001f, 0.2f, 0.4f, 0.05f);
            b.oper (3, b.pick ({ Sine, Metal }), b.pick ({ 3.5f, 7.0f }), b.rf (0.3f, 0.5f), 0.001f, 0.12f, 0.2f, 0.05f, 0.0f, b.rf (-0.05f, 0.05f));
            b.oper (4, Sine, b.pick ({ 1.5f, 2.5f }), 0.4f, 0.001f, 0.15f, 0.3f, 0.05f);
            b.oper (5, b.pick ({ Sine, Square }), b.pick ({ 5.0f, 7.0f, 11.0f }), 0.4f, 0.001f, 0.08f, 0.1f, 0.05f, 0.0f, b.rf (-0.03f, 0.03f));
            b.oper (6, Sine, b.pick ({ 13.0f, 9.0f }), 0.3f, 0.001f, 0.05f, 0.0f, 0.05f);
            b.link (6, 5, 0.45f); b.link (5, 4, 0.4f); b.link (5, 3, 0.4f); b.link (4, 2, 0.4f); b.link (3, 2, 0.35f); b.link (2, 1, 0.5f); b.fb (6, 0.35f);
            b.set ("algo", 10);
            b.dist (b.pick ({ 2, 4, 5 }), b.rf (0.2f, 0.45f), 0.7f);
            b.filt (0, b.rf (2000.0f, 5000.0f), 0.2f, 0.2f);
            b.amp (0.001f, 0.18f, 0.0f, 0.05f);
            b.rolling (3, 0.55f);
            b.scale (root, 4);
            b.ott (0.5f);
            b.mod (EnvMod, "fm_index", 0.4f); b.set ("e3d", 0.08f);
            b.macros ("fm_index", "cutoff");
            break;
        }
        case 4: // ---------------- Darkpsy Growl
        {
            b.set ("mode", 0);
            b.oper (1, b.pick ({ Sine, SoftSquare }), b.pick ({ 0.5f, 1.0f }), 1.0f, 0.001f, 0.4f, 0.6f, 0.08f, 1.0f);
            b.oper (2, b.pick ({ Saw, SoftSquare, Sine }), b.pick ({ 1.0f, 0.5f, 2.0f }), 0.6f, 0.001f, 0.3f, 0.6f, 0.1f);
            b.oper (3, Sine, b.pick ({ 2.0f, 3.0f }), 0.4f, 0.001f, 0.2f, 0.5f, 0.1f);
            b.oper (5, Noise, 1.0f, b.rf (0.1f, 0.25f), 0.001f, 0.3f, 0.5f, 0.1f);
            b.oper (6, Saw, b.pick ({ 1.0f, 1.5f }), 0.6f, 0.001f, 0.5f, 0.7f, 0.1f);
            b.fb (6, b.rf (0.6f, 0.9f)); b.link (6, 1, 0.5f); b.link (5, 1, 0.2f); b.link (3, 2, 0.45f); b.link (2, 1, 0.5f);
            b.set ("algo", 11);
            b.lfo (2, 2, b.pick ({ 3, 4 })); b.lfo (1, 0, 2);
            b.mod (L2, "fm_index", 0.4f); b.mod (L1, "op2_level", 0.3f);
            b.filt (3, b.rf (700.0f, 1500.0f), 0.4f, 0.2f, 0.2f, 0.3f);
            if (b.chance (0.3f)) b.filt (6, b.rf (90.0f, 180.0f), 0.8f, 0.0f);
            b.dist (5, b.rf (0.3f, 0.5f), 0.6f);
            b.reverb (0.7f, 0.25f);
            b.amp (0.001f, 0.2f, 0.3f, 0.08f);
            b.set ("seq_mode", 3); b.set ("seq_rate", 3); b.set ("gen_mutate", 0.2f); b.set ("gen_range", 6); b.set ("seq_gate", 0.6f);
            b.randomPattern (0.75f, 6, 0.25f, 0.1f);
            b.scale (root, darkScale);
            b.macros ("fm_index", "cutoff");
            b.set ("fx_rev_mix", 0.25f);
            break;
        }
        case 5: // ---------------- Acid FM
        {
            b.set ("mode", 0);
            b.oper (1, Sine, 1.0f, 1.0f, 0.001f, 0.4f, 0.6f, 0.05f, 1.0f, 0.0f, 0.5f);
            b.oper (2, b.pick ({ Square, Saw }), 1.0f, 0.7f, 0.001f, 0.2f, 0.1f, 0.05f, 0.0f, 0.0f, 0.6f);
            b.link (2, 1, 0.7f);
            b.filt (0, b.rf (300.0f, 600.0f), b.rf (0.75f, 0.88f), b.rf (0.55f, 0.75f), 0.22f, 0.0f);
            b.set ("drive", 0.5f); b.set ("kbd", 0.3f);
            b.amp (0.001f, 0.4f, 0.6f, 0.05f);
            b.mod (Vel, "fm_index", 0.3f); b.mod (Vel, "contour", 0.2f);
            b.set ("seq_mode", 2); b.set ("seq_rate", 3); b.set ("seq_gate", 0.6f);
            b.randomPattern (0.85f, 7, 0.3f, 0.15f);
            b.scale (root, b.pick ({ 3, 1, 4 }));
            b.dist (0, 0.45f, 0.8f);
            b.delay (8, 0.3f, 0.15f);
            b.macros ("fm_index", "cutoff");
            b.set ("fx_dly_mix", 0.15f);
            break;
        }
        case 6: // ---------------- FM Lead (stile Virtual Noise)
        {
            const bool legato = b.chance (0.5f);
            b.set ("mode", legato ? 1 : 2);
            if (legato) b.set ("glide", b.rf (0.03f, 0.08f));
            b.oper (1, b.pick ({ Sine, Saw, SoftSquare }), 1.0f, 1.0f, 0.005f, 0.5f, 0.85f, 0.3f, 1.0f);
            b.oper (2, b.pick ({ Sine, Saw }), b.pick ({ 1.0f, 2.0f }), b.rf (0.5f, 0.7f), 0.005f, 0.6f, 0.6f, 0.3f);
            b.oper (4, Sine, 1.0f, 0.8f, 0.005f, 0.5f, 0.8f, 0.3f, 0.7f, 0.003f);
            b.oper (5, Sine, b.pick ({ 2.0f, 3.0f, 4.0f }), 0.4f, 0.005f, 0.4f, 0.5f, 0.3f);
            b.link (2, 1, b.rf (0.35f, 0.55f)); b.link (5, 4, b.rf (0.3f, 0.5f)); b.fb (2, b.rf (0.0f, 0.25f));
            b.set ("algo", 1);
            b.set ("uni", (float) b.pick ({ 3, 4 })); b.set ("uni_det", b.rf (0.2f, 0.35f)); b.set ("uni_spread", 0.8f);
            b.amp (0.005f, 0.5f, 0.85f, 0.3f);
            b.lfo (1, 0, 0, 0, false, b.rf (5.0f, 6.0f));
            b.mod (L1, "pitch", 0.004f); b.mod (MW, "fm_index", 0.3f); b.mod (Vel, "fm_index", 0.15f);
            b.hyper (0.35f, 0.3f, 0.3f);
            b.delay (8, 0.45f, 0.3f);
            b.reverb (0.7f, 0.25f);
            b.ott (0.3f);
            b.scale (root, 4, true);
            b.macros ("fm_index", "uni_det");
            b.set ("fx_dly_mix", 0.3f); b.set ("fx_rev_mix", 0.25f);
            b.set ("master", -4.0f);
            break;
        }
        case 7: // ---------------- Screamer Lead
        {
            b.set ("mode", 1); b.set ("glide", 0.06f);
            b.oper (1, Saw, 1.0f, 1.0f, 0.003f, 0.5f, 0.9f, 0.25f, 1.0f);
            b.fb (1, b.rf (0.4f, 0.7f));
            b.oper (2, Sine, b.pick ({ 2.0f, 3.0f }), 0.5f, 0.003f, 0.3f, 0.6f, 0.2f);
            b.link (2, 1, 0.5f);
            b.set ("e3a", 0.001f); b.set ("e3d", 0.25f); b.set ("e3s", 0.0f);
            b.mod (EnvMod, "fm_index", 0.5f);
            b.lfo (1, 0, 7);
            b.mod (L1, "m11", 0.2f);
            b.lfo (2, 0, 0, 0, false, 5.5f);
            b.mod (L2, "pitch", 0.004f);
            b.dist (1, 0.4f, 0.7f);
            b.delay (8, 0.4f, 0.25f);
            b.reverb (0.6f, 0.2f);
            b.amp (0.003f, 0.5f, 0.9f, 0.25f);
            b.scale (root, 4, true);
            b.macros ("m11", "fm_index");
            b.set ("fx_dly_mix", 0.25f); b.set ("fx_rev_mix", 0.2f);
            break;
        }
        case 8: // ---------------- Pluck & Bell
        {
            b.set ("mode", 2);
            b.oper (1, Sine, 1.0f, 1.0f, 0.001f, b.rf (0.4f, 1.5f), 0.0f, 0.5f, 1.0f);
            const float br = b.pick ({ 3.5f, 7.0f, 1.0f, 3.0f });
            b.oper (2, Sine, br, 0.6f, 0.001f, 0.3f, 0.0f, 0.3f, 0.0f, br == 1.0f ? 0.41f : (br == 3.0f ? -0.24f : 0.0f));
            b.oper (3, Sine, b.pick ({ 2.0f, 4.0f }), 0.8f, 0.001f, b.rf (0.3f, 1.0f), 0.0f, 0.4f, 0.5f);
            b.oper (4, Sine, b.pick ({ 7.0f, 11.0f, 13.0f }), 0.5f, 0.001f, 0.15f, 0.0f, 0.2f);
            b.link (2, 1, b.rf (0.35f, 0.6f)); b.link (4, 3, b.rf (0.3f, 0.5f));
            b.set ("algo", 2);
            b.amp (0.001f, b.rf (0.4f, 1.5f), 0.0f, b.rf (0.3f, 1.0f));
            b.mod (Vel, "fm_index", 0.3f);
            b.reverb (0.75f, 0.35f); b.delay (8, 0.35f, 0.25f);
            b.macros ("fm_index", "cutoff");
            b.set ("fx_rev_mix", 0.35f); b.set ("fx_dly_mix", 0.25f);
            break;
        }
        case 9: // ---------------- Laser FX
        {
            b.set ("mode", 0);
            b.oper (1, Sine, 1.0f, 1.0f, 0.001f, 0.5f, 1.0f, 0.5f, 1.0f);
            b.oper (2, b.pick ({ Sine, Saw, Pulse }), b.pick ({ 7.0f, 11.0f, 13.0f }), 0.7f, 0.001f, 0.4f, 0.4f, 0.4f);
            b.link (2, 1, 0.7f);
            if (b.chance (0.5f))
            {
                b.lfo (1, 0, b.pick ({ 1, 2 }), 2);
                b.p.lfo = { 7, 1, 2 };
                b.mod (L1, "pitch", 0.5f); b.mod (L1, "fm_index", 0.4f);
            }
            else { b.set ("penv_amt", b.pick ({ 36.0f, -24.0f, 48.0f })); b.set ("penv_dec", b.rf (0.15f, 0.6f)); }
            b.amp (0.001f, 0.5f, 1.0f, 0.6f);
            b.delay (10, 0.45f, 0.35f); b.reverb (0.8f, 0.4f);
            b.macros ("fm_index", "penv_amt");
            b.set ("fx_dly_mix", 0.35f); b.set ("fx_rev_mix", 0.4f);
            break;
        }
        case 10: // ---------------- Atmos Pad
        {
            b.set ("mode", 2);
            b.oper (1, Sine, 1.0f, 1.0f, b.rf (0.8f, 2.0f), 1.0f, 0.9f, 3.0f, 1.0f);
            b.oper (2, b.pick ({ Formant, Sine, SineOct }), b.pick ({ 2.0f, 3.0f }), 0.4f, 1.0f, 1.0f, 0.8f, 3.0f);
            b.oper (4, Sine, 2.0f, 0.6f, 1.5f, 1.0f, 0.9f, 3.0f, 0.5f, 0.004f);
            b.link (2, 1, 0.35f);
            b.lfo (2, 2, 2); b.lfo (1, 0, 0); b.lfo (3, 2, 3);
            b.mod (L2, "op2_level", 0.4f); b.mod (L1, "fm_index", 0.3f); b.mod (L3, "cutoff", 0.15f);
            b.set ("uni", 4); b.set ("uni_det", 0.3f);
            b.filt (0, 5000.0f, 0.15f, 0.0f);
            b.amp (b.rf (0.8f, 2.0f), 1.0f, 0.9f, 3.0f);
            b.hyper (0.5f, 0.35f, 0.5f); b.reverb (0.9f, 0.55f);
            b.set ("fx_cho_on", 1);
            b.macros ("fm_index", "cutoff");
            b.set ("fx_rev_mix", 0.55f);
            break;
        }
        case 11: // ---------------- Perc & Glitch
        {
            b.set ("mode", 0);
            b.oper (1, Sine, 1.0f, 1.0f, 0.001f, b.rf (0.08f, 0.3f), 0.0f, 0.05f, 1.0f);
            b.fixedHz (1, b.rf (60.0f, 200.0f));
            b.oper (2, Noise, 1.0f, 0.3f, 0.001f, 0.02f, 0.0f, 0.02f);
            b.oper (3, Metal, 1.0f, 0.5f, 0.001f, 0.05f, 0.0f, 0.03f, 0.3f);
            b.fixedHz (3, b.rf (800.0f, 3000.0f));
            b.link (2, 1, 0.3f); b.link (2, 3, 0.4f);
            b.set ("penv_amt", b.rf (24.0f, 48.0f)); b.set ("penv_dec", 0.03f);
            b.amp (0.001f, b.rf (0.1f, 0.3f), 0.0f, 0.05f);
            b.set ("seq_mode", 2); b.set ("seq_rate", (float) b.pick ({ 3, 5 })); b.set ("seq_gate", 0.4f);
            b.randomPattern (0.5f, 2, 0.4f, 0.0f);
            b.mod (Lane, "fm_index", 0.5f); b.mod (Rnd, "penv_amt", 0.2f);
            if (b.chance (0.5f)) b.dist (7, 0.3f, 0.5f);
            b.ott (0.5f);
            b.macros ("fm_index", "penv_amt");
            break;
        }
        case 12: // ---------------- Noise FX
        {
            b.set ("mode", 0);
            b.oper (1, Sine, 0.5f, 1.0f, 0.3f, 1.0f, 1.0f, 1.5f, 1.0f);
            b.oper (5, Noise, 1.0f, 0.6f, 0.3f, 1.0f, 1.0f, 1.5f);
            b.link (5, 1, b.rf (0.4f, 0.8f));
            b.filt (3, 1500.0f, 0.6f, 0.0f);
            b.lfo (1, 0, b.pick ({ 1, 2 }));
            b.p.lfo = { 1, 1, 2 };
            b.mod (L1, "cutoff", 0.5f);
            b.set ("fx_flg_on", 1);
            b.reverb (0.85f, 0.5f);
            b.amp (0.3f, 1.0f, 1.0f, 1.5f);
            b.macros ("cutoff", "fm_index");
            b.set ("fx_rev_mix", 0.5f);
            break;
        }
        default: // ---------------- Arp Seq
        {
            b.set ("mode", 2);
            b.oper (1, Sine, 1.0f, 1.0f, 0.001f, 0.25f, 0.0f, 0.2f, 1.0f);
            b.oper (2, b.pick ({ Sine, Saw, Square }), b.pick ({ 1.0f, 2.0f, 3.0f }), 0.5f, 0.001f, 0.15f, 0.0f, 0.15f);
            b.link (2, 1, b.rf (0.35f, 0.6f));
            b.amp (0.001f, 0.2f, 0.0f, 0.2f);
            b.set ("seq_mode", 1); b.set ("arp_dir", (float) b.ri (0, 3)); b.set ("arp_oct", (float) b.ri (2, 3));
            b.set ("seq_rate", (float) b.pick ({ 3, 4 })); b.set ("seq_gate", 0.45f);
            b.scale (root, darkScale, true);
            b.delay (8, 0.4f, 0.3f); b.reverb (0.6f, 0.2f);
            b.mod (Vel, "fm_index", 0.2f);
            b.macros ("fm_index", "cutoff");
            b.set ("fx_dly_mix", 0.3f); b.set ("fx_rev_mix", 0.2f);
            break;
        }
    }
    // bilanciamento del volume per famiglia (misurato)
    const float masterByFamily[14] { -6.0f, -6.0f, -3.0f, -11.0f, -6.0f, -14.0f, -4.0f, -10.0f, 1.0f, -6.0f, -2.0f, -6.0f, -1.0f, 3.0f };
    b.set ("master", masterByFamily[family]);
    return b.p;
}

const std::vector<SmartGen::Patch>& SmartGen::factory()
{
    static const std::vector<Patch> list = []
    {
        std::vector<Patch> l;
        Patch init;
        init.category = "Init"; init.name = "Init FM";
        l.push_back (init);
        const int nf = families().size();
        for (int f = 0; f < nf; ++f)
            for (int v = 0; v < 6; ++v)
                l.push_back (make (f, (juce::uint32) (1000 * f + v * 7919 + 13), v));
        return l;
    }();
    return list;
}
