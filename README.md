# PsyFM — synth FM a 6 operatori per psytrance hi-tech / dark (VST3 + AU)

Compatibile con Cubase (VST3) e Ableton Live (VST3 o AU) su Mac.

## Build
Carica TUTTI i file nella radice di un repository nuovo (es. PsyFM), inclusa la cartella nascosta `.github`
(Finder: Cmd+Shift+. per vederla). GitHub Actions produce l'artifact `PsyFM-mac` con due zip: VST3 e AU.

## Installazione
- VST3: copia `PsyFM.vst3` in `/Library/Audio/Plug-Ins/VST3`
- AU (Ableton/Logic): copia `PsyFM.component` in `/Library/Audio/Plug-Ins/Components`
- Togli la quarantena:
  `sudo xattr -rd com.apple.quarantine /Library/Audio/Plug-Ins/VST3/PsyFM.vst3`
  `sudo xattr -rd com.apple.quarantine /Library/Audio/Plug-Ins/Components/PsyFM.component`
- Cubase: Studio > VST Plug-in Manager > Rescan. Ableton: Preferenze > Plug-ins > Rescan (attiva VST3 e/o AU).

## Motore
- 6 operatori (A-F), 16 waveform: Sine, Half/Abs/Quarter/Alt Sine, Camel, Soft Square, Triangle, Saw, Square,
  Pulse, Sine+Oct, Sine+3rd, Metal, Formant, Noise. Ratio 0.25x-32x + fine, frequenza fissa, ADSR per operatore,
  velocity e key scaling.
- Matrice FM 6x6 libera (diagonale = feedback) + colonna OUT, 12 algoritmi pronti, FM Index globale.
- Pitch envelope (zap, kick, laser), unison FM fino a 4 voci, oversampling 2x anti-aliasing.
- Filtro 7 modelli, 3 inviluppi, 3 LFO disegnabili, matrice di modulazione 16 slot con drag & drop.
- Step sequencer / arpeggiatore / generativo con 15 scale.
- FX stile Serum: Hyper/Dimension, Distortion (10 modi), Flanger, Phaser, Chorus, Delay, Compressore OTT
  multibanda, Filter, EQ, Reverb.

## Preset
85 preset in 14 famiglie (Zap, Rolling, Gurgle, Metal, Darkpsy, Acid, FM Lead, Screamer, Pluck/Bell, Laser,
Pad, Perc/Glitch, Noise, Arp). SMART: scegli una famiglia e premi GENERATE per un patch nuovo sempre diverso;
MUTATE crea variazioni del suono corrente. SAVE salva in Documenti/PsyFM/Presets.
Macro: M1 FM Index (o equivalente), M2 Cutoff/Pitch env, M3 Reverb, M4 Delay.
