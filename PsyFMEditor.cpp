#include "PsyFMEditor.h"

namespace
{
    juce::Rectangle<int> cellOf (juce::Rectangle<int> area, int cols, int rows, int c, int r)
    {
        const int w = area.getWidth() / cols, h = area.getHeight() / rows;
        return { area.getX() + c * w, area.getY() + r * h, w, h };
    }
    constexpr int W = 1280, H = 800;
    constexpr int mainX = 144, mainW = W - mainX - 12;
}

PsyFMEditor::PsyFMEditor (PsyFMProcessor& p)
    : AudioProcessorEditor (&p), proc (p), matrix (p), algoBox (p, "algo", FMAlgorithms::names()),
      envCard (p), lfoCard (p), scope (p), stepEditor (p)
{
    setLookAndFeel (&lnf);

    const char* tabNames[4] { "FM", "MOD", "SEQ", "FX" };
    for (int t = 0; t < 4; ++t)
    {
        tabs[t].setButtonText (tabNames[t]);
        tabs[t].setClickingTogglesState (true);
        tabs[t].setRadioGroupId (4711);
        tabs[t].onClick = [this, t] { setPage (t); };
        own (-1, tabs[t]);
    }
    presetBox.setJustificationType (juce::Justification::centredLeft);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0 && idx != proc.currentPreset) proc.loadPreset (idx);
    };
    own (-1, presetBox);
    prevPreset.onClick = [this] { proc.loadPreset (juce::jmax (0, proc.currentPreset - 1)); };
    nextPreset.onClick = [this] { proc.loadPreset (juce::jmin (proc.getPresetNames().size() - 1, proc.currentPreset + 1)); };
    savePreset.onClick = [this]
    {
        auto* w = new juce::AlertWindow ("Salva preset", "Nome del preset:", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", proc.currentPreset < 0 ? proc.generatedName.upToFirstOccurrenceOf (" *", false, false).fromLastOccurrenceOf ("/ ", false, false) : "My Preset");
        w->addButton ("Salva", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
        {
            if (r == 1) proc.saveUserPreset (w->getTextEditorContents ("name"));
            refreshPresetBox();
        }), true);
    };
    familyBox.addItemList (SmartGen::families(), 1);
    familyBox.setSelectedId (1, juce::dontSendNotification);
    familyBox.setTooltip ("Famiglia timbrica per il generatore intelligente");
    generateBtn.setTooltip ("Genera un nuovo patch casuale ma musicale della famiglia scelta");
    mutateBtn.setTooltip ("Variazione del patch corrente (rapporti, livelli, inviluppi, matrice)");
    generateBtn.onClick = [this] { proc.generateSmart (familyBox.getSelectedId() - 1); };
    mutateBtn.onClick = [this] { proc.mutatePatch (0.5f); };
    for (auto* c : std::initializer_list<juce::Component*> { &prevPreset, &nextPreset, &savePreset, &familyBox, &generateBtn, &mutateBtn }) own (-1, *c);

    for (int s = 1; s < Mod::NumSrc; ++s) { chips.push_back (std::make_unique<ModChip> (p, s)); own (-1, *chips.back()); }

    // FM
    for (int k = 0; k < 6; ++k) { opCards[k] = std::make_unique<OpCard> (p, k); own (0, *opCards[k]); }
    own (0, matrix);
    own (0, algoBox);
    algoBox.onChange = [this] { const int a = algoBox.getSelectedId() - 1; if (a >= 0) proc.applyAlgorithm (a); };
    for (auto d : { std::pair<const char*, const char*> { "fm_index", "FM INDEX" }, { "penv_amt", "PITCH ENV" }, { "penv_dec", "P.DECAY" },
                    { "uni", "UNISON" }, { "uni_det", "DETUNE" }, { "uni_spread", "SPREAD" } })
        knob (0, d.first, d.second);

    // MOD
    own (1, envCard);
    own (1, lfoCard);
    for (auto d : { std::pair<const char*, const char*> { "flt_type", "TYPE" }, { "cutoff", "CUTOFF" }, { "reso", "RESO" },
                    { "contour", "ENV AMT" }, { "kbd", "KEY TRK" }, { "drive", "DRIVE" } })
        knob (1, d.first, d.second);
    for (int s = 0; s < Mod::numSlots; ++s)
    {
        const juce::String pre = "mm" + juce::String (s + 1);
        mmSrc.push_back (std::make_unique<ComboUnit> (p, pre + "_src", Mod::srcNames()));
        mmDst.push_back (std::make_unique<ComboUnit> (p, pre + "_dst", Mod::dstNames()));
        auto sl = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        sl->setDoubleClickReturnValue (true, 0.0);
        mmAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, pre + "_amt", *sl));
        mmAmt.push_back (std::move (sl));
        auto del = std::make_unique<juce::TextButton> ("X");
        del->onClick = [this, s] { proc.removeModulation (s); };
        mmDel.push_back (std::move (del));
        own (1, *mmSrc.back()); own (1, *mmDst.back()); own (1, *mmAmt.back()); own (1, *mmDel.back());
    }

    // SEQ
    for (auto d : { std::pair<const char*, const char*> { "seq_mode", "MODE" }, { "seq_rate", "RATE" }, { "seq_len", "LENGTH" },
                    { "seq_gate", "GATE" }, { "seq_swing", "SWING" }, { "arp_dir", "DIRECTION" }, { "arp_oct", "OCTAVES" },
                    { "scale_root", "ROOT" }, { "gen_density", "DENSITY" }, { "gen_range", "RANGE" }, { "gen_mutate", "MUTATION" } })
        knob (2, d.first, d.second);
    toggle (2, "seq_latch", "LATCH");
    toggle (2, "scale_lock", "KEY LOCK");
    {
        auto c = std::make_unique<ComboUnit> (p, "scale_type", Scales::names());
        c->setComponentID ("scale_type");
        own (2, *c);
        owned.push_back (std::move (c));
    }
    own (2, stepEditor);
    rndAll.onClick    = [this] { proc.randomizePattern (false); };
    rndNotes.onClick  = [this] { proc.randomizePattern (true); };
    seqMutate.onClick = [this] { proc.mutatePattern (0.3f); };
    shiftL.onClick    = [this] { proc.shiftPattern (-1); };
    shiftR.onClick    = [this] { proc.shiftPattern (1); };
    clearBtn.onClick  = [this] { proc.clearPattern(); };
    for (auto* b : { &rndAll, &rndNotes, &seqMutate, &shiftL, &shiftR, &clearBtn }) own (2, *b);

    // FX
    auto fxk = [&] (std::initializer_list<std::pair<const char*, const char*>> l) { for (auto& d : l) knob (3, d.first, d.second); };
    toggle (3, "fx_hyp_on", "ON");  fxk ({ { "fx_hyp_rate", "RATE" }, { "fx_hyp_det", "DETUNE" }, { "fx_hyp_voices", "VOICES" }, { "fx_hyp_dim", "DIMENSION" }, { "fx_hyp_mix", "MIX" } });
    toggle (3, "fx_dist_on", "ON"); fxk ({ { "fx_dist_mode", "MODE" }, { "fx_dist_drive", "DRIVE" }, { "fx_dist_mix", "MIX" } });
    toggle (3, "fx_flg_on", "ON");  fxk ({ { "fx_flg_rate", "RATE" }, { "fx_flg_depth", "DEPTH" }, { "fx_flg_fb", "FEEDBACK" }, { "fx_flg_mix", "MIX" } });
    toggle (3, "fx_pha_on", "ON");  fxk ({ { "fx_pha_rate", "RATE" }, { "fx_pha_depth", "DEPTH" }, { "fx_pha_fb", "FEEDBACK" }, { "fx_pha_mix", "MIX" } });
    toggle (3, "fx_cho_on", "ON");  fxk ({ { "fx_cho_rate", "RATE" }, { "fx_cho_depth", "DEPTH" }, { "fx_cho_mix", "MIX" } });
    toggle (3, "fx_dly_on", "ON");  toggle (3, "fx_dly_ping", "PING");
    fxk ({ { "fx_dly_div", "TIME" }, { "fx_dly_fb", "FEEDBACK" }, { "fx_dly_tone", "TONE" }, { "fx_dly_mix", "MIX" } });
    toggle (3, "fx_ott_on", "ON");
    fxk ({ { "fx_ott_depth", "DEPTH" }, { "fx_ott_time", "TIME" }, { "fx_ott_up", "UPWARD" }, { "fx_ott_down", "DOWNWARD" },
           { "fx_ott_low", "LOW" }, { "fx_ott_mid", "MID" }, { "fx_ott_high", "HIGH" }, { "fx_ott_out", "OUTPUT" } });
    toggle (3, "fx_flt_on", "ON");  fxk ({ { "fx_flt_type", "TYPE" }, { "fx_flt_freq", "FREQ" }, { "fx_flt_res", "RESO" }, { "fx_flt_mix", "MIX" } });
    toggle (3, "fx_eq_on", "ON");   fxk ({ { "fx_eq_low", "LOW" }, { "fx_eq_midf", "MID FREQ" }, { "fx_eq_mid", "MID" }, { "fx_eq_high", "HIGH" } });
    toggle (3, "fx_rev_on", "ON");  fxk ({ { "fx_rev_size", "SIZE" }, { "fx_rev_damp", "DAMP" }, { "fx_rev_width", "WIDTH" }, { "fx_rev_mix", "MIX" } });

    // striscia inferiore
    for (int m = 1; m <= 4; ++m) knob (-1, "macro" + juce::String (m), "MACRO " + juce::String (m));
    for (auto d : { std::pair<const char*, const char*> { "mode", "VOICE" }, { "glide", "GLIDE" }, { "bend", "BEND" },
                    { "vel", "VELOCITY" }, { "tune", "TUNE" }, { "master", "VOLUME" } })
        knob (-1, d.first, d.second);
    own (-1, scope);

    updateModCache (true);
    refreshPresetBox();
    setSize (W, H);
    setPage (0);
    startTimerHz (30);
}

PsyFMEditor::~PsyFMEditor() { stopTimer(); setLookAndFeel (nullptr); }

void PsyFMEditor::own (int pg, juce::Component& c) { addAndMakeVisible (c); pageComps.push_back ({ pg, &c }); }

KnobUnit& PsyFMEditor::knob (int pg, const juce::String& id, const juce::String& label)
{
    auto k = std::make_unique<KnobUnit> (proc, id, label);
    own (pg, *k);
    auto& ref = *k;
    knobs[id] = std::move (k);
    return ref;
}

ToggleUnit& PsyFMEditor::toggle (int pg, const juce::String& id, const juce::String& label)
{
    auto t = std::make_unique<ToggleUnit> (proc, id, label);
    own (pg, *t);
    auto& ref = *t;
    toggles[id] = std::move (t);
    return ref;
}

void PsyFMEditor::setPage (int pg)
{
    page = pg;
    for (int t = 0; t < 4; ++t) tabs[t].setToggleState (t == pg, juce::dontSendNotification);
    for (auto& pc : pageComps) pc.second->setVisible (pc.first == -1 || pc.first == page);
    if (page == 1) lfoCard.refresh();
    repaint();
}

void PsyFMEditor::refreshPresetBox()
{
    proc.refreshUserPresets();
    presetBox.clear (juce::dontSendNotification);
    const auto names = proc.getPresetNames();
    for (int i = 0; i < names.size(); ++i) presetBox.addItem (names[i], i + 1);
    if (proc.currentPreset >= 0) presetBox.setSelectedId (proc.currentPreset + 1, juce::dontSendNotification);
    else presetBox.setText (proc.generatedName, juce::dontSendNotification);
    lastPresetCounter = proc.presetChanged.load();
}

void PsyFMEditor::repaintKnobs()
{
    std::function<void (juce::Component&)> rec = [&] (juce::Component& c)
    {
        for (auto* ch : c.getChildren())
        {
            if (auto* mk = dynamic_cast<ModKnob*> (ch)) mk->repaint();
            else rec (*ch);
        }
    };
    rec (*this);
}

void PsyFMEditor::updateModCache (bool force)
{
    juce::int64 h = 1469598103934665603LL;
    for (int s = 1; s <= Mod::numSlots; ++s)
        for (auto suf : { "_src", "_dst", "_amt" })
            h = (h ^ (juce::int64) juce::roundToInt (proc.apvts.getRawParameterValue ("mm" + juce::String (s) + suf)->load() * 1000.0f)) * 1099511628211LL;
    if (! force && h == lastModHash) return;
    lastModHash = h;
    ModKnob::modCache = proc.getModulations();
    for (int s = 0; s < Mod::numSlots; ++s)
    {
        const int src = (int) proc.apvts.getRawParameterValue ("mm" + juce::String (s + 1) + "_src")->load();
        mmAmt[(size_t) s]->getProperties().set ("colour", (juce::int64) Ui::sourceColour (src).getARGB());
        mmAmt[(size_t) s]->repaint();
    }
    repaintKnobs();
}

void PsyFMEditor::dragOperationStarted (const juce::DragAndDropTarget::SourceDetails&) { ModKnob::dragActive = true; repaintKnobs(); }
void PsyFMEditor::dragOperationEnded (const juce::DragAndDropTarget::SourceDetails&) { ModKnob::dragActive = false; repaintKnobs(); }

//==============================================================================
void PsyFMEditor::resized()
{
    cards.clear();
    captions.clear();
    auto card = [&] (int pg, const juce::String& t, juce::Rectangle<int> r) { cards.push_back ({ pg, t, r }); return r.reduced (10, 6).withTrimmedTop (22); };
    auto place = [&] (const juce::String& id, juce::Rectangle<int> r) { knobs.at (id)->setBounds (r.reduced (2, 0)); };

    // header
    {
        int x = 150;
        prevPreset.setBounds (x, 12, 28, 28); x += 32;
        presetBox.setBounds (x, 12, 300, 28); x += 304;
        nextPreset.setBounds (x, 12, 28, 28); x += 34;
        savePreset.setBounds (x, 12, 58, 28); x += 70;
        familyBox.setBounds (x, 12, 150, 28); x += 154;
        generateBtn.setBounds (x, 12, 90, 28); x += 94;
        mutateBtn.setBounds (x, 12, 76, 28);
        for (int t = 0; t < 4; ++t) tabs[t].setBounds (W - 12 - (4 - t) * 76, 12, 72, 28);
    }
    {
        auto a = card (-1, "MODULATORS", { 12, 60, 124, H - 72 });
        captions.push_back ({ -1, "trascina sui knob", a.removeFromTop (14) });
        a.removeFromTop (4);
        for (auto& c : chips) { c->setBounds (a.removeFromTop (30).withTrimmedBottom (2)); a.removeFromTop (8); }
    }

    // ===== FM
    {
        auto m = card (0, "FM MATRIX", { mainX, 60, 360, 604 });
        matrix.setBounds (m.removeFromTop (300));
        m.removeFromTop (8);
        auto ar = m.removeFromTop (28);
        captions.push_back ({ 0, "ALGORITHM", ar.removeFromLeft (80) });
        algoBox.setBounds (ar.reduced (0, 1));
        m.removeFromTop (6);
        int i = 0;
        for (auto id : { "fm_index", "penv_amt", "penv_dec", "uni", "uni_det", "uni_spread" }) place (id, cellOf (m, 3, 2, i % 3, i / 3)), ++i;
        const int ox = mainX + 368, cw = (mainW - 368 - 16) / 3, ch = 298;
        for (int k = 0; k < 6; ++k) opCards[k]->setBounds (ox + (k % 3) * (cw + 8), 60 + (k / 3) * (ch + 8), cw, ch);
    }

    // ===== MOD
    {
        auto f = card (1, "FILTER", { mainX, 60, 270, 300 });
        place ("flt_type", cellOf (f, 3, 2, 0, 0)); place ("cutoff", cellOf (f, 3, 2, 1, 0)); place ("reso", cellOf (f, 3, 2, 2, 0));
        place ("contour", cellOf (f, 3, 2, 0, 1)); place ("kbd", cellOf (f, 3, 2, 1, 1)); place ("drive", cellOf (f, 3, 2, 2, 1));
        envCard.setBounds (mainX + 278, 60, 330, 300);
        lfoCard.setBounds (mainX + 616, 60, mainW - 616, 300);
        auto a = card (1, "MODULATION MATRIX  (anche via drag & drop)", { mainX, 368, mainW, 296 });
        for (int s = 0; s < Mod::numSlots; ++s)
        {
            auto r = cellOf (a, 2, 8, s / 8, s % 8).reduced (6, 2);
            captions.push_back ({ 1, juce::String (s + 1), r.removeFromLeft (22) });
            mmSrc[(size_t) s]->setBounds (r.removeFromLeft (130).reduced (0, 2));
            captions.push_back ({ 1, ">", r.removeFromLeft (16).withTrimmedLeft (4) });
            mmDst[(size_t) s]->setBounds (r.removeFromLeft (160).reduced (0, 2));
            mmDel[(size_t) s]->setBounds (r.removeFromRight (26).reduced (0, 2));
            r.removeFromLeft (8); r.removeFromRight (6);
            mmAmt[(size_t) s]->setBounds (r);
        }
    }

    // ===== SEQ
    {
        auto a = card (2, "SEQUENCER", { mainX, 60, 440, 140 });
        int i = 0;
        for (auto id : { "seq_mode", "seq_rate", "seq_len", "seq_gate", "seq_swing" }) place (id, cellOf (a, 5, 1, i++, 0));
        auto b = card (2, "ARPEGGIATOR", { mainX + 448, 60, 240, 140 });
        toggles.at ("seq_latch")->setBounds (b.removeFromRight (76).withSizeKeepingCentre (76, 24));
        place ("arp_dir", cellOf (b, 2, 1, 0, 0)); place ("arp_oct", cellOf (b, 2, 1, 1, 0));
        auto c = card (2, "SCALE", { mainX + 696, 60, 210, 140 });
        place ("scale_root", c.removeFromLeft (64));
        auto rr = c.reduced (4, 0);
        if (auto* sc = findChildWithID ("scale_type")) sc->setBounds (rr.removeFromTop (rr.getHeight() / 2).withSizeKeepingCentre (rr.getWidth(), 26));
        toggles.at ("scale_lock")->setBounds (rr.withSizeKeepingCentre (rr.getWidth(), 24));
        auto d = card (2, "GENERATIVE", { mainX + 914, 60, mainW - 914, 140 });
        i = 0;
        for (auto id : { "gen_density", "gen_range", "gen_mutate" }) place (id, cellOf (d, 3, 1, i++, 0));
        auto e = card (2, "STEP EDITOR", { mainX, 208, mainW, 456 });
        auto bar = e.removeFromTop (30);
        captions.push_back ({ 2, "click/trascina per editare  -  destro su NOTE = 0  -  le note seguono la scala", bar.removeFromLeft (bar.getWidth() - 6 * 92) });
        for (auto* bt : { &rndAll, &rndNotes, &seqMutate, &shiftL, &shiftR, &clearBtn }) bt->setBounds (bar.removeFromLeft (92).reduced (3, 2));
        e.removeFromTop (4);
        stepEditor.setBounds (e);
    }

    // ===== FX
    {
        auto fxCard = [&] (const juce::String& t, juce::Rectangle<int> r, const char* onId, std::initializer_list<const char*> ids, int cols, const char* extra = nullptr)
        {
            auto a = card (3, t, r);
            auto top = a.removeFromTop (26);
            toggles.at (onId)->setBounds (top.removeFromLeft (70));
            if (extra != nullptr) toggles.at (extra)->setBounds (top.removeFromLeft (90));
            const int n = (int) ids.size(), rows = (n + cols - 1) / cols;
            int i = 0;
            for (auto id : ids) { place (id, cellOf (a, cols, rows, i % cols, i / cols)); ++i; }
        };
        const int gw = 8, y1 = 60, y2 = 364, h1 = 296, h2 = 300;
        const int w5 = (mainW - 4 * gw) / 5;
        int x = mainX;
        fxCard ("HYPER / DIMENSION", { x, y1, w5, h1 }, "fx_hyp_on", { "fx_hyp_rate", "fx_hyp_det", "fx_hyp_voices", "fx_hyp_dim", "fx_hyp_mix" }, 3); x += w5 + gw;
        fxCard ("DISTORTION", { x, y1, w5, h1 }, "fx_dist_on", { "fx_dist_mode", "fx_dist_drive", "fx_dist_mix" }, 2); x += w5 + gw;
        fxCard ("FLANGER", { x, y1, w5, h1 }, "fx_flg_on", { "fx_flg_rate", "fx_flg_depth", "fx_flg_fb", "fx_flg_mix" }, 2); x += w5 + gw;
        fxCard ("PHASER", { x, y1, w5, h1 }, "fx_pha_on", { "fx_pha_rate", "fx_pha_depth", "fx_pha_fb", "fx_pha_mix" }, 2); x += w5 + gw;
        fxCard ("CHORUS", { x, y1, mainX + mainW - x, h1 }, "fx_cho_on", { "fx_cho_rate", "fx_cho_depth", "fx_cho_mix" }, 2);
        x = mainX;
        const int wd = 210, wo = 330, wf = 190, we = 200;
        fxCard ("DELAY", { x, y2, wd, h2 }, "fx_dly_on", { "fx_dly_div", "fx_dly_fb", "fx_dly_tone", "fx_dly_mix" }, 2, "fx_dly_ping"); x += wd + gw;
        fxCard ("COMPRESSOR  (OTT MULTIBAND)", { x, y2, wo, h2 }, "fx_ott_on", { "fx_ott_depth", "fx_ott_time", "fx_ott_up", "fx_ott_down",
                 "fx_ott_low", "fx_ott_mid", "fx_ott_high", "fx_ott_out" }, 4); x += wo + gw;
        fxCard ("FILTER", { x, y2, wf, h2 }, "fx_flt_on", { "fx_flt_type", "fx_flt_freq", "fx_flt_res", "fx_flt_mix" }, 2); x += wf + gw;
        fxCard ("EQ", { x, y2, we, h2 }, "fx_eq_on", { "fx_eq_low", "fx_eq_midf", "fx_eq_mid", "fx_eq_high" }, 2); x += we + gw;
        fxCard ("REVERB", { x, y2, mainX + mainW - x, h2 }, "fx_rev_on", { "fx_rev_size", "fx_rev_damp", "fx_rev_width", "fx_rev_mix" }, 2);
    }

    // ===== striscia inferiore
    {
        const int y = 672, h = H - y - 12;
        cards.push_back ({ -1, "", { mainX, y, 300, h } });
        auto m = juce::Rectangle<int> (mainX + 6, y + 6, 288, h - 12);
        for (int i = 0; i < 4; ++i) place ("macro" + juce::String (i + 1), cellOf (m, 4, 1, i, 0));
        auto v = juce::Rectangle<int> (mainX + 308, y, 380, h);
        cards.push_back ({ -1, "", v });
        v = v.reduced (6);
        int i = 0;
        for (auto id : { "mode", "glide", "bend", "vel", "tune" }) place (id, cellOf (v, 5, 1, i++, 0));
        scope.setBounds (mainX + 696, y, mainW - 696 - 96, h);
        auto o = juce::Rectangle<int> (W - 12 - 88, y, 88, h);
        cards.push_back ({ -1, "", o });
        place ("master", o.reduced (6));
    }
}

void PsyFMEditor::paint (juce::Graphics& g)
{
    g.fillAll (Ui::bg);
    g.setColour (Ui::text);
    g.setFont (Ui::font (28.0f));
    g.drawText ("PsyFM", 16, 8, 100, 36, juce::Justification::centredLeft);
    g.setColour (Ui::accent);
    g.setFont (Ui::font (10.0f));
    g.drawText ("6-OP", 104, 24, 40, 14, juce::Justification::centredLeft);
    for (auto& c : cards) if (c.page == -1 || c.page == page) Ui::drawCard (g, c.r, c.title);
    g.setFont (Ui::font (11.0f));
    for (auto& [pg, txt, r] : captions)
    {
        if (pg != -1 && pg != page) continue;
        g.setColour (txt.length() <= 2 ? Ui::accent : Ui::dim);
        g.drawText (txt, r, juce::Justification::centredLeft, true);
    }
}

void PsyFMEditor::timerCallback()
{
    updateModCache (false);
    if (proc.presetChanged.load() != lastPresetCounter)
    {
        refreshPresetBox();
        for (auto& c : opCards) c->resized();
        lfoCard.refresh();
        repaint();
    }
    for (auto& c : chips) c->repaint();
    scope.repaint();
    if (page == 0) { for (auto& c : opCards) c->refresh(); matrix.repaint(); }
    if (page == 1) { envCard.view.repaint(); lfoCard.refresh(); lfoCard.editor.repaint(); }
    if (page == 2)
    {
        stepEditor.repaint();
        const int sm = (int) proc.apvts.getRawParameterValue ("seq_mode")->load();
        knobs.at ("arp_dir")->setEnabled (sm == 1);
        knobs.at ("arp_oct")->setEnabled (sm == 1);
        for (auto id : { "gen_density", "gen_range", "gen_mutate" }) knobs.at (id)->setEnabled (sm == 3);
    }
}
