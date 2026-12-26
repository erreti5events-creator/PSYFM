#pragma once
#include <juce_dsp/juce_dsp.h>
#include "PsyDSP.h"

// Rack effetti in stile Serum (ordine fisso):
// Hyper/Dimension -> Distortion -> Flanger -> Phaser -> Chorus -> Delay -> Compressor (OTT multibanda) -> Filter -> EQ -> Reverb
struct FxParams
{
    bool hypOn = false;  float hypRate = 0.4f, hypDetune = 0.3f, hypMix = 0.5f, hypDim = 0.0f; int hypVoices = 4;
    bool distOn = false; int distMode = 0; float distDrive = 0.3f, distMix = 1.0f;
    bool flgOn = false;  float flgRate = 0.2f, flgDepth = 0.5f, flgFb = 0.5f, flgMix = 0.5f;
    bool phaOn = false;  float phaRate = 0.3f, phaDepth = 0.6f, phaFb = 0.4f, phaMix = 0.5f;
    bool choOn = false;  float choRate = 0.6f, choDepth = 0.4f, choMix = 0.4f;
    bool dlyOn = false;  double dlySeconds = 0.25; float dlyFb = 0.35f, dlyMix = 0.25f, dlyTone = 0.6f; bool dlyPing = true;
    bool ottOn = false;  float ottDepth = 0.6f, ottTime = 0.5f, ottUp = 0.6f, ottDown = 0.7f, ottOut = 0.0f, ottLow = 0.0f, ottMid = 0.0f, ottHigh = 0.0f;
    bool fltOn = false;  int fltType = 0; float fltFreq = 2000.0f, fltRes = 0.3f, fltMix = 1.0f;
    bool eqOn = false;   float eqLow = 0.0f, eqMidF = 1000.0f, eqMid = 0.0f, eqHigh = 0.0f;
    bool revOn = false;  float revSize = 0.6f, revDamp = 0.4f, revWidth = 1.0f, revMix = 0.2f;
};

class FxRack
{
public:
    static juce::StringArray distModes()
    {
        return { "Tube", "Soft Clip", "Hard Clip", "Diode", "Lin Fold", "Sine Fold", "Zero-Square", "Downsample", "Asym", "Rectify" };
    }

    void prepare (double sampleRate, int blockSize)
    {
        sr = sampleRate;
        maxBlock = juce::jmax (1, blockSize);
        const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 2 };
        chorus.prepare (spec); phaser.prepare (spec); reverb.prepare (spec);
        fxFilter.prepare (spec);
        for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap1 }) { f->prepare (spec); }
        lp1.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  hp1.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lp2.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  hp2.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        ap1.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        lp1.setCutoffFrequency (120.0f); hp1.setCutoffFrequency (120.0f); ap1.setCutoffFrequency (2500.0f);
        lp2.setCutoffFrequency (2500.0f); hp2.setCutoffFrequency (2500.0f);
        for (auto& e : eq) { e[0].reset(); e[1].reset(); }

        const int maxDelay = (int) (sampleRate * 2.1) + 4;
        for (auto& d : dly) d.assign ((size_t) maxDelay, 0.0f);
        const int hsz = (int) (sampleRate * 0.08) + 4;
        for (auto& d : hyp) d.assign ((size_t) hsz, 0.0f);
        for (auto& d : flg) d.assign ((size_t) ((int) (sampleRate * 0.03) + 4), 0.0f);
        dry.setSize (2, maxBlock);
        bands.setSize (6, maxBlock);
        smoothDelay.reset (sampleRate, 0.25);
        smoothDelay.setCurrentAndTargetValue (0.25 * sampleRate);
        reset();
    }

    void reset()
    {
        chorus.reset(); phaser.reset(); reverb.reset(); fxFilter.reset();
        lp1.reset(); hp1.reset(); lp2.reset(); hp2.reset(); ap1.reset();
        for (auto& d : dly) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& d : hyp) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& d : flg) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& e : env) e = 0.0f;
    }

    void process (juce::AudioBuffer<float>& buf, int n, const FxParams& p)
    {
        if (buf.getNumChannels() < 2 || n <= 0) return;
        if (n > maxBlock) { dry.setSize (2, n, false, false, true); bands.setSize (6, n, false, false, true); maxBlock = n; }
        float* L = buf.getWritePointer (0);
        float* R = buf.getWritePointer (1);

        if (p.hypOn)  hyper (L, R, n, p);
        if (p.distOn) distortion (L, R, n, p);
        if (p.flgOn)  flanger (L, R, n, p);
        auto block = [&] { return juce::dsp::AudioBlock<float> (buf.getArrayOfWritePointers(), 2, (size_t) n); };
        auto mixed = [&] (auto& proc, float mix)
        {
            for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, buf, c, 0, n);
            auto b = block();
            proc.process (juce::dsp::ProcessContextReplacing<float> (b));
            for (int c = 0; c < 2; ++c) { buf.applyGain (c, 0, n, mix); buf.addFrom (c, 0, dry, c, 0, n, 1.0f - mix); }
        };
        if (p.phaOn)
        {
            phaser.setRate (p.phaRate); phaser.setDepth (p.phaDepth); phaser.setFeedback (juce::jlimit (-0.95f, 0.95f, p.phaFb));
            phaser.setCentreFrequency (900.0f); phaser.setMix (1.0f);
            mixed (phaser, p.phaMix);
        }
        if (p.choOn)
        {
            chorus.setRate (p.choRate); chorus.setDepth (p.choDepth); chorus.setCentreDelay (7.0f); chorus.setFeedback (0.1f); chorus.setMix (1.0f);
            mixed (chorus, p.choMix);
        }
        if (p.dlyOn) delay (L, R, n, p);
        if (p.ottOn) ott (buf, n, p);
        if (p.fltOn)
        {
            using T = juce::dsp::StateVariableTPTFilterType;
            const T types[3] { T::lowpass, T::highpass, T::bandpass };
            fxFilter.setType (types[juce::jlimit (0, 2, p.fltType)]);
            fxFilter.setCutoffFrequency (juce::jlimit (20.0f, (float) sr * 0.45f, p.fltFreq));
            fxFilter.setResonance (0.5f + p.fltRes * 8.0f);
            mixed (fxFilter, p.fltMix);
        }
        if (p.eqOn) equalizer (L, R, n, p);
        if (p.revOn)
        {
            juce::dsp::Reverb::Parameters rp;
            rp.roomSize = p.revSize; rp.damping = p.revDamp; rp.width = p.revWidth;
            rp.wetLevel = p.revMix; rp.dryLevel = 1.0f - p.revMix * 0.5f; rp.freezeMode = 0.0f;
            reverb.setParameters (rp);
            auto b = block();
            reverb.process (juce::dsp::ProcessContextReplacing<float> (b));
        }
    }

private:
    // --- Hyper (unison di linee di ritardo modulate) + Dimension (allargamento stereo)
    void hyper (float* L, float* R, int n, const FxParams& p)
    {
        const int size = (int) hyp[0].size();
        const int nv = juce::jlimit (2, 7, p.hypVoices);
        const float base = (float) sr * 0.012f, depth = (float) sr * 0.004f * p.hypDetune;
        for (int i = 0; i < n; ++i)
        {
            hyp[0][(size_t) hw] = L[i]; hyp[1][(size_t) hw] = R[i];
            float wl = 0.0f, wr = 0.0f;
            for (int v = 0; v < nv; ++v)
            {
                hypPh[v] += p.hypRate * (0.7 + 0.13 * v) / sr;
                if (hypPh[v] >= 1.0) hypPh[v] -= 1.0;
                const float d = base * (0.6f + 0.15f * v) + depth * (float) std::sin (6.283185307179586 * hypPh[v]);
                const float s = readFrac (hyp[(size_t) (v & 1)], (float) hw - d);
                const float pan = nv > 1 ? (float) v / (nv - 1) * 2.0f - 1.0f : 0.0f;
                wl += s * (0.5f - 0.5f * pan); wr += s * (0.5f + 0.5f * pan);
            }
            wl *= 2.0f / nv; wr *= 2.0f / nv;
            if (p.hypDim > 0.0f)
            {
                const float dl = readFrac (hyp[1], (float) hw - (float) sr * (0.008f + 0.012f * p.hypDim));
                const float dr = readFrac (hyp[0], (float) hw - (float) sr * (0.011f + 0.016f * p.hypDim));
                wl += dl * p.hypDim * 0.6f; wr += dr * p.hypDim * 0.6f;
            }
            hw = (hw + 1) % size;
            L[i] = L[i] * (1.0f - p.hypMix * 0.5f) + wl * p.hypMix;
            R[i] = R[i] * (1.0f - p.hypMix * 0.5f) + wr * p.hypMix;
        }
    }

    float shape (float x, int mode, float drive)
    {
        switch (mode)
        {
            case 0:  return (x > 0 ? psy::fastTanh (x) : psy::fastTanh (x * 0.6f) * 1.3f) * 0.8f;          // Tube
            case 1:  return psy::fastTanh (x) * 0.85f;                                                   // Soft clip
            case 2:  return juce::jlimit (-0.8f, 0.8f, x);                                               // Hard clip
            case 3:  return (x > 0 ? 1.0f - std::exp (-x) : -0.3f * (1.0f - std::exp (x))) * 0.9f;      // Diode
            case 4:  { float v = x * 0.5f + 0.5f; v = std::abs (v - 2.0f * std::floor (v * 0.5f + 0.5f)); return (v * 2.0f - 1.0f) * 0.8f; } // fold lineare
            case 5:  return std::sin (x * 0.9f) * 0.8f;                                                  // sine fold
            case 6:  return (x >= 0 ? 1.0f : -1.0f) * std::sqrt (std::abs (psy::fastTanh (x))) * 0.75f; // zero-square
            case 7:  return psy::fastTanh (x) * 0.8f;                                                    // downsample (vedi sotto)
            case 8:  return psy::fastTanh (x + 0.3f * x * x) * 0.8f;                                     // asimmetrica
            default: return (std::abs (psy::fastTanh (x)) * 2.0f - 0.6f) * 0.7f;                          // rectify
        }
        juce::ignoreUnused (drive);
    }

    void distortion (float* L, float* R, int n, const FxParams& p)
    {
        const float g = 1.0f + p.distDrive * p.distDrive * 40.0f;
        const int hold = p.distMode == 7 ? 1 + (int) (p.distDrive * 40.0f) : 1;
        for (int i = 0; i < n; ++i)
        {
            if (++dsCount >= hold) { dsCount = 0; dsL = L[i]; dsR = R[i]; }
            const float inL = p.distMode == 7 ? dsL : L[i], inR = p.distMode == 7 ? dsR : R[i];
            L[i] += (shape (inL * g, p.distMode, p.distDrive) - L[i]) * p.distMix;
            R[i] += (shape (inR * g, p.distMode, p.distDrive) - R[i]) * p.distMix;
        }
    }

    void flanger (float* L, float* R, int n, const FxParams& p)
    {
        const int size = (int) flg[0].size();
        for (int i = 0; i < n; ++i)
        {
            flgPh += p.flgRate / sr;
            if (flgPh >= 1.0) flgPh -= 1.0;
            const float m = 0.5f + 0.5f * (float) std::sin (6.283185307179586 * flgPh);
            const float dL = (float) sr * (0.0005f + 0.006f * p.flgDepth * m);
            const float dR = (float) sr * (0.0005f + 0.006f * p.flgDepth * (1.0f - m));
            const float wl = readFrac (flg[0], (float) fw - dL), wr = readFrac (flg[1], (float) fw - dR);
            flg[0][(size_t) fw] = psy::fastTanh (L[i] + wl * p.flgFb * 0.95f);
            flg[1][(size_t) fw] = psy::fastTanh (R[i] + wr * p.flgFb * 0.95f);
            fw = (fw + 1) % size;
            L[i] = L[i] * (1.0f - p.flgMix * 0.5f) + wl * p.flgMix;
            R[i] = R[i] * (1.0f - p.flgMix * 0.5f) + wr * p.flgMix;
        }
    }

    void delay (float* L, float* R, int n, const FxParams& p)
    {
        smoothDelay.setTargetValue (juce::jlimit (1.0, sr * 2.0, p.dlySeconds * sr));
        const int size = (int) dly[0].size();
        const float toneCoef = 0.05f + p.dlyTone * 0.9f;
        for (int i = 0; i < n; ++i)
        {
            const float ds = (float) smoothDelay.getNextValue();
            float dL = readFrac (dly[0], (float) dw - ds), dR = readFrac (dly[1], (float) dw - ds);
            dlyLp[0] += (dL - dlyLp[0]) * toneCoef; dL = dlyLp[0];
            dlyLp[1] += (dR - dlyLp[1]) * toneCoef; dR = dlyLp[1];
            if (p.dlyPing)
            {
                dly[0][(size_t) dw] = psy::fastTanh ((L[i] + R[i]) * 0.5f + dR * p.dlyFb);
                dly[1][(size_t) dw] = psy::fastTanh (dL * p.dlyFb);
            }
            else
            {
                dly[0][(size_t) dw] = psy::fastTanh (L[i] + dL * p.dlyFb);
                dly[1][(size_t) dw] = psy::fastTanh (R[i] + dR * p.dlyFb);
            }
            dw = (dw + 1) % size;
            L[i] += dL * p.dlyMix; R[i] += dR * p.dlyMix;
        }
    }

    // --- Compressore multibanda stile OTT (upward + downward, 3 bande)
    void ott (juce::AudioBuffer<float>& buf, int n, const FxParams& p)
    {
        const float att = (float) std::exp (-1.0 / (sr * (0.0005 + 0.01 * p.ottTime)));
        const float rel = (float) std::exp (-1.0 / (sr * (0.02 + 0.3 * p.ottTime)));
        const float bandGain[3] { juce::Decibels::decibelsToGain (p.ottLow), juce::Decibels::decibelsToGain (p.ottMid), juce::Decibels::decibelsToGain (p.ottHigh) };
        const float outGain = juce::Decibels::decibelsToGain (p.ottOut);
        for (int c = 0; c < 2; ++c)
        {
            const float* x = buf.getReadPointer (c);
            float* lo = bands.getWritePointer (c * 3 + 0);
            float* mi = bands.getWritePointer (c * 3 + 1);
            float* hi = bands.getWritePointer (c * 3 + 2);
            for (int i = 0; i < n; ++i)
            {
                const float l = ap1.processSample (c, lp1.processSample (c, x[i]));
                const float rest = hp1.processSample (c, x[i]);
                lo[i] = l;
                mi[i] = lp2.processSample (c, rest);
                hi[i] = hp2.processSample (c, rest);
            }
        }
        for (int b = 0; b < 3; ++b)
        {
            float* bl = bands.getWritePointer (b);
            float* br = bands.getWritePointer (3 + b);
            for (int i = 0; i < n; ++i)
            {
                const float lev = juce::jmax (std::abs (bl[i]), std::abs (br[i]));
                env[b] = lev > env[b] ? att * env[b] + (1.0f - att) * lev : rel * env[b] + (1.0f - rel) * lev;
                const float db = juce::Decibels::gainToDecibels (env[b] + 1.0e-9f, -100.0f);
                float g = 0.0f;
                if (db > -18.0f) g -= (db + 18.0f) * (1.0f - 1.0f / 8.0f) * p.ottDown;
                if (db < -40.0f && db > -75.0f) g += juce::jmin (18.0f, (-40.0f - db) * (1.0f - 1.0f / 4.0f)) * p.ottUp;
                const float gain = juce::Decibels::decibelsToGain (g * p.ottDepth) * bandGain[b];
                bl[i] *= gain; br[i] *= gain;
            }
        }
        for (int c = 0; c < 2; ++c)
        {
            float* x = buf.getWritePointer (c);
            const float* lo = bands.getReadPointer (c * 3 + 0);
            const float* mi = bands.getReadPointer (c * 3 + 1);
            const float* hi = bands.getReadPointer (c * 3 + 2);
            for (int i = 0; i < n; ++i) x[i] = (lo[i] + mi[i] + hi[i]) * outGain;
        }
    }

    void equalizer (float* L, float* R, int n, const FxParams& p)
    {
        if (p.eqLow != lastEq[0] || p.eqMid != lastEq[1] || p.eqHigh != lastEq[2] || p.eqMidF != lastEq[3])
        {
            lastEq[0] = p.eqLow; lastEq[1] = p.eqMid; lastEq[2] = p.eqHigh; lastEq[3] = p.eqMidF;
            auto lo = juce::dsp::IIR::Coefficients<float>::makeLowShelf (sr, 120.0, 0.7f, juce::Decibels::decibelsToGain (p.eqLow));
            auto mi = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, juce::jlimit (60.0f, 12000.0f, p.eqMidF), 0.9f, juce::Decibels::decibelsToGain (p.eqMid));
            auto hi = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, 6000.0, 0.7f, juce::Decibels::decibelsToGain (p.eqHigh));
            for (int c = 0; c < 2; ++c) { *eq[0][c].coefficients = *lo; *eq[1][c].coefficients = *mi; *eq[2][c].coefficients = *hi; }
        }
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            for (int b = 0; b < 3; ++b) { l = eq[b][0].processSample (l); r = eq[b][1].processSample (r); }
            L[i] = l; R[i] = r;
        }
    }

    static float readFrac (const std::vector<float>& d, float pos)
    {
        const int size = (int) d.size();
        while (pos < 0.0f) pos += (float) size;
        const int i0 = (int) pos % size, i1 = (i0 + 1) % size;
        const float fr = pos - std::floor (pos);
        return d[(size_t) i0] + (d[(size_t) i1] - d[(size_t) i0]) * fr;
    }

    double sr = 44100.0;
    int maxBlock = 512;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Phaser<float> phaser;
    juce::dsp::Reverb reverb;
    juce::dsp::StateVariableTPTFilter<float> fxFilter;
    juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap1;
    std::array<std::array<juce::dsp::IIR::Filter<float>, 2>, 3> eq;
    float lastEq[4] { -999.0f, -999.0f, -999.0f, -999.0f };
    std::array<std::vector<float>, 2> dly, hyp, flg;
    int dw = 0, hw = 0, fw = 0, dsCount = 0;
    float dsL = 0.0f, dsR = 0.0f;
    double hypPh[7] { 0.0, 0.14, 0.29, 0.43, 0.57, 0.71, 0.86 }, flgPh = 0.0;
    float dlyLp[2] {}, env[3] {};
    juce::AudioBuffer<float> dry, bands;
    juce::SmoothedValue<double> smoothDelay;
};
