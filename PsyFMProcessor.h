#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <set>
#include "PsyDSP.h"
#include "Scales.h"
#include "FXRack.h"

struct ScopeBuffer
{
    static constexpr int size = 8192, peakSize = 512, peakChunk = 256;
    std::array<float, size> data {};
    std::atomic<int> writePos { 0 };
    std::array<float, peakSize> peaks {};
    std::atomic<int> peakPos { 0 };
    float peakAcc = 0.0f;
    int peakCount = 0;

    void push (const float* l, const float* r, int n) noexcept
    {
        int w = writePos.load (std::memory_order_relaxed), pp = peakPos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (l[i] + r[i]);
            data[(size_t) w] = x;
            w = (w + 1) & (size - 1);
            peakAcc = juce::jmax (peakAcc, std::abs (x));
            if (++peakCount >= peakChunk) { peaks[(size_t) pp] = peakAcc; pp = (pp + 1) & (peakSize - 1); peakAcc = 0.0f; peakCount = 0; }
        }
        writePos.store (w, std::memory_order_release);
        peakPos.store (pp, std::memory_order_release);
    }
    void copyLatest (float* dest, int n) const noexcept
    {
        const int w = writePos.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) dest[i] = data[(size_t) ((w - n + i) & (size - 1))];
    }
    void copyPeaks (float* dest) const noexcept
    {
        const int p = peakPos.load (std::memory_order_acquire);
        for (int i = 0; i < peakSize; ++i) dest[i] = peaks[(size_t) ((p + i) & (peakSize - 1))];
    }
};

struct StepData
{
    std::atomic<int> degree { 0 }, gate { 1 }, accent { 0 }, tie { 0 };
    std::atomic<float> prob { 1.0f }, lane { 0.5f };
};

struct LfoShape
{
    std::vector<juce::Point<float>> points;
    std::array<std::array<float, 256>, 2> lin {}, stp {};
    std::atomic<int> active { 0 };

    void setPoints (std::vector<juce::Point<float>> pts)
    {
        std::sort (pts.begin(), pts.end(), [] (auto& a, auto& b) { return a.x < b.x; });
        if (pts.empty()) pts = { { 0.0f, 0.5f }, { 1.0f, 0.5f } };
        pts.front().x = 0.0f;
        if (pts.size() < 2 || pts.back().x < 1.0f) pts.push_back ({ 1.0f, pts.back().y });
        pts.back().x = 1.0f;
        points = pts;
        const int w = 1 - active.load();
        for (int i = 0; i < 256; ++i)
        {
            const float x = (float) i / 255.0f;
            size_t j = 0;
            while (j + 1 < points.size() - 1 && points[j + 1].x <= x) ++j;
            const auto& a = points[j];
            const auto& b = points[juce::jmin (j + 1, points.size() - 1)];
            const float t = b.x > a.x ? juce::jlimit (0.0f, 1.0f, (x - a.x) / (b.x - a.x)) : 0.0f;
            lin[(size_t) w][(size_t) i] = a.y + (b.y - a.y) * t;
            stp[(size_t) w][(size_t) i] = (x >= b.x && j + 1 == points.size() - 1) ? b.y : a.y;
        }
        active.store (w, std::memory_order_release);
    }
    const float* table (bool step) const noexcept
    {
        const int a = active.load (std::memory_order_acquire);
        return step ? stp[(size_t) a].data() : lin[(size_t) a].data();
    }
};

namespace Mod
{
    enum Src { None = 0, Env1, Env2, Env3, Lfo1, Lfo2, Lfo3, Velocity, Note, ModWheel, Aftertouch, Random, SeqLane,
               Macro1, Macro2, Macro3, Macro4, NumSrc };
    inline juce::StringArray srcNames()
    {
        return { "-", "Env Amp", "Env Filter", "Env Mod", "LFO 1", "LFO 2", "LFO 3", "Velocity", "Note", "Mod Wheel",
                 "Aftertouch", "Random", "Seq Lane", "Macro 1", "Macro 2", "Macro 3", "Macro 4" };
    }
    inline bool isGlobal (int s) { return (s >= Lfo1 && s <= Lfo3) || s == ModWheel || s == Aftertouch || s >= SeqLane; }
    constexpr int numSlots = 16;

    inline const juce::StringArray& dstIds()
    {
        static const juce::StringArray ids = []
        {
            juce::StringArray a { "", "pitch", "fm_index" };
            for (int k = 1; k <= 6; ++k) a.add ("op" + juce::String (k) + "_level");
            for (int k = 1; k <= 6; ++k) a.add ("op" + juce::String (k) + "_fine");
            for (int k = 1; k <= 6; ++k) a.add ("m" + juce::String (k) + juce::String (k));
            for (auto id : { "cutoff", "reso", "drive", "contour", "penv_amt", "uni_det", "master", "fx_hyp_mix", "fx_dist_drive",
                             "fx_flg_mix", "fx_dly_mix", "fx_ott_depth", "fx_flt_freq", "fx_rev_mix", "l1_rate", "l2_rate", "l3_rate" })
                a.add (id);
            return a;
        }();
        return ids;
    }
    inline juce::StringArray dstNames()
    {
        juce::StringArray n { "-", "Pitch", "FM Index" };
        const char* op = "ABCDEF";
        for (int k = 0; k < 6; ++k) n.add ("Op " + juce::String::charToString (op[k]) + " Level");
        for (int k = 0; k < 6; ++k) n.add ("Op " + juce::String::charToString (op[k]) + " Fine");
        for (int k = 0; k < 6; ++k) n.add ("Op " + juce::String::charToString (op[k]) + " Feedback");
        for (auto s : { "Cutoff", "Resonance", "Drive", "Filter Env Amt", "Pitch Env Amt", "Unison Detune", "Amp", "FX Hyper Mix",
                        "FX Dist Drive", "FX Flanger Mix", "FX Delay Mix", "FX OTT Depth", "FX Filter Freq", "FX Reverb Mix",
                        "LFO 1 Rate", "LFO 2 Rate", "LFO 3 Rate" })
            n.add (s);
        return n;
    }
    inline int dstOf (const juce::String& paramId) { return dstIds().indexOf (paramId); }
    inline int numDst() { return dstIds().size(); }
}

namespace FMAlgorithms
{
    juce::StringArray names();
    // matrice target x sorgente (indice 0 = A) + uscite; amount di default
    void get (int algo, float m[6][6], float out[6]);
}

namespace SmartGen
{
    juce::StringArray families();
}

class PsyFMProcessor : public juce::AudioProcessor
{
public:
    PsyFMProcessor();
    ~PsyFMProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PsyFM"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::StringArray divisionNames();
    static juce::StringArray seqRateNames();
    static juce::StringArray waveNames();
    static const std::vector<float>& coarseRatios();

    // modulazione
    int addModulation (int src, int dst, float amount);
    void setModAmount (int slot, float amount);
    void removeModulation (int slot);
    struct ModInfo { int slot, src, dst; float amount; };
    std::vector<ModInfo> getModulations() const;

    std::array<LfoShape, 3> lfoShapes;
    static std::vector<juce::Point<float>> shapePreset (int which);

    // FM
    void applyAlgorithm (int algo);
    void setParam (const juce::String& id, float realValue);

    // sequencer
    void randomizePattern (bool keepRhythm);
    void mutatePattern (float amount);
    void clearPattern();
    void shiftPattern (int dir);

    // preset + generatore intelligente
    void loadPreset (int index);
    void generateSmart (int family);            // nuovo patch casuale ma musicale
    void mutatePatch (float amount);            // variazione del patch corrente
    bool saveUserPreset (const juce::String& name);
    juce::StringArray getPresetNames() const;
    int getNumFactoryPresets() const;
    void refreshUserPresets();
    static juce::File userPresetFolder();
    juce::ValueTree captureState();
    void restoreState (const juce::ValueTree& tree);
    juce::String generatedName;

    juce::AudioProcessorValueTreeState apvts;
    ScopeBuffer scope;
    std::atomic<float> displayFreq { 110.0f };
    std::atomic<float> srcDisplay[Mod::NumSrc] {};
    std::atomic<float> lfoPhase[3] {};
    std::atomic<float> opDisplay[psy::numOps] {};
    std::array<StepData, 16> steps;
    std::atomic<int> currentStep { -1 };
    std::atomic<int> presetChanged { 0 }, modChanged { 0 };
    int currentPreset = 0;

private:
    static constexpr int maxVoices = 8;

    void handleMidi (const juce::MidiMessage& m);
    void keyDown (int note, float vel);
    void keyUp (int note);
    void voiceOn (int note, float vel, bool legato = false);
    void voiceOff (int note);
    void releaseHeld (int note);
    void allNotesOff();
    void render (float* L, float* R, int start, int end);
    void seqTick();
    void seqTrigger (int stepIdx);
    void seqStop();
    void readBlockParams();
    void applyValues (const std::vector<std::pair<juce::String, float>>& values, bool resetFirst);
    float modValue (int dst, const float* d) const noexcept;

    float p (const char* id) const noexcept { return params.at (id)->load (std::memory_order_relaxed); }
    float p (const juce::String& id) const noexcept { return params.at (id)->load (std::memory_order_relaxed); }
    std::map<juce::String, std::atomic<float>*> params;
    std::vector<juce::RangedAudioParameter*> dstParams;
    juce::Array<juce::File> userPresetFiles;

    std::array<psy::FMVoice, maxVoices> voices;
    std::vector<int> noteStack;
    std::set<int> sustainedNotes;
    bool sustainDown = false;
    uint64_t ageCounter = 0;
    int lastMode = -1, lastSeqMode = -1;

    psy::Lfo lfos[3];
    double lfoInc[3] {};
    float modWheel = 0.0f, aftertouch = 0.0f, bendNorm = 0.0f, bendSemis = 0.0f;
    psy::Rng noiseRng { 22222u }, voiceRng { 4242u }, seqRng { 31337u };

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int preparedBlock = 512;
    juce::SmoothedValue<float> gainSmooth;
    double sr = 44100.0, osr = 88200.0;
    FxRack fx;
    FxParams fxp;

    // sequencer
    std::vector<int> heldKeys, physicalKeys, arpNotes;
    bool latchArmed = false;
    double stepPos = 0.0, stepInc = 0.0;
    int64_t lastStep = -1;
    int seqNote = -1, seqNoteStep = -1, arpIndex = 0, arpDirUp = 1;
    bool seqNoteTie = false;
    float seqLaneValue = 0.5f;
    bool hostPlaying = false, wasHostPlaying = false;
    double hostPpq = 0.0, bpm = 120.0;

    struct Block
    {
        int mode = 0, fltType = 0, lfoType[3] {}, lfoMode[3] {}, uni = 1;
        bool lfoStep[3] {};
        const float* lfoTable[3] {};
        float vel = 0.0f, tune = 0.0f, glideCoef = 0.0f, kbd = 0.0f, macro[4] {}, uniSpread = 0.5f;
        // operatori
        int wave[psy::numOps] {};
        bool fixed[psy::numOps] {};
        float coarse[psy::numOps] {}, fixedHz[psy::numOps] {}, opVel[psy::numOps] {}, out[psy::numOps] {}, keyScale[psy::numOps] {};
        float m[psy::numOps][psy::numOps] {};
        // modulazione
        float base[64] {}, baseNorm[64] {};
        bool modded[64] {};
        int mmSrc[Mod::numSlots] {}, mmDst[Mod::numSlots] {};
        float mmAmt[Mod::numSlots] {};
        bool anyMod = false;
        // seq
        int seqMode = 0, seqLen = 16, arpDir = 0, arpOct = 1, root = 0, scale = 0;
        float seqGate = 0.5f, swing = 0.0f, genMutate = 0.1f;
        bool latch = false, scaleLock = false;
    } blk;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyFMProcessor)
};
