// HolyKeys.cpp - "Holy Keys" v1.1: an original worship-keys instrument for the MPC.
//
// SPDX-License-Identifier: MIT
//
// Built by Muse for Christian (Bless) with Akai's official MPC Plugin SDK.
// Every sound here is synthesized from scratch in this file - no samples,
// no third-party code or content. (See README.md for the source list.)
//
// One plugin, layers stacked on every note, plus a fixed-key drone:
//   Piano   - baby-grand impression (v1.1): triangle body + inharmonic sine
//             partials + a short hammer transient, through a per-voice
//             low-pass that opens with velocity and closes as the note
//             decays. Low notes ring longer than high ones; pan follows
//             the keyboard (low left, high right).
//   Pad     - two detuned saws through a dark low-pass, slow swell.
//   Strings - two detuned saws, brighter, gentle vibrato, slow swell.
//   Shimmer - sine one octave up, slowest swell, sent mostly to the reverb.
//   Drone   - (v1.1) fixed-key worship drone: root + fifth + octave,
//             detuned and dark, breathing slowly. Independent of played
//             notes and chords; two banks crossfade (~1.5 s) on key change.
//             Drone knob down = off. It keeps sounding through note-offs
//             and all-notes-off while its level is up (that is the point);
//             turn Drone to 0 for silence.
// All layers -> master brightness low-pass -> stereo Schroeder-style reverb
// (4 feedback combs + 2 allpasses per side, written for this plugin)
// -> master volume. Sustain pedal, pitch bend and all-notes-off supported.
//
// CPU: 12 voices x 10 oscillators + 2 drone banks (only audible banks run).
// Designed to stay modest on the MPC Key 37 (Gen 1); envelope/filter
// coefficients update at control rate.

#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/oscillator.h"
#include "dsp/adsr.h"
#include "dsp/onepole.h"
#include "dsp/smoother.h"
#include "dsp/voice.h"
#include "dsp/midi_cc.h"

#include <cmath>
#include <cstring>

using namespace mpc::dsp;

namespace {

// ---- tiny original stereo reverb -------------------------------------------
// Classic Schroeder topology (parallel feedback combs into series allpasses),
// implemented here from first principles with our own delay lengths.
struct Comb {
    static constexpr int kMax = 4096;
    float buf[kMax] = {0};
    int len = 1024, idx = 0;
    float lp = 0.0f;            // damping low-pass state inside the loop
    void init(int length) { len = length < kMax ? length : kMax; idx = 0; lp = 0.0f; std::memset(buf, 0, sizeof(buf)); }
    void clear() { idx = 0; lp = 0.0f; std::memset(buf, 0, sizeof(buf)); }
    float process(float in, float feedback, float damp) {
        const float out = buf[idx];
        lp += damp * (out - lp);                       // darker tail over time
        buf[idx] = in + lp * feedback;
        if (++idx >= len) idx = 0;
        return out;
    }
};

struct Allpass {
    static constexpr int kMax = 1024;
    float buf[kMax] = {0};
    int len = 256, idx = 0;
    void init(int length) { len = length < kMax ? length : kMax; idx = 0; std::memset(buf, 0, sizeof(buf)); }
    void clear() { idx = 0; std::memset(buf, 0, sizeof(buf)); }
    float process(float in) {
        const float bufOut = buf[idx];
        const float out = bufOut - in;
        buf[idx] = in + bufOut * 0.5f;
        if (++idx >= len) idx = 0;
        return out;
    }
};

struct ReverbSide {
    Comb combs[4];
    Allpass aps[2];
    void init(double sr, float spreadSamples) {
        // Our own lengths (samples at 44.1 kHz, scaled by sample rate).
        const float base[4] = {1429.0f, 1553.0f, 1621.0f, 1741.0f};
        const float scale = (float)(sr / 44100.0);
        for (int i = 0; i < 4; ++i) combs[i].init((int)((base[i] + spreadSamples) * scale));
        aps[0].init((int)((331.0f + spreadSamples) * scale));
        aps[1].init((int)((197.0f + spreadSamples) * scale));
    }
    void clear() { for (auto& c : combs) c.clear(); for (auto& a : aps) a.clear(); }
    float process(float in, float feedback, float damp) {
        float sum = 0.0f;
        for (auto& c : combs) sum += c.process(in, feedback, damp);
        sum *= 0.25f;
        sum = aps[0].process(sum);
        sum = aps[1].process(sum);
        return sum;
    }
};

} // namespace

class HolyKeys : public mpc::Plugin
{
public:
    enum Params
    {
        kVolume,      // 0: harmless when the host nudges it on load
        kPiano, kPad, kShimmer, kStrings,
        kReverb, kBrightness, kSwell,
        kRelease, kVelocity, kRoomSize,
        kDrone, kDroneKey,   // v1.1: appended, v1 order/ids unchanged
        kNumParams
    };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Holy Keys";
        i.vendor = "Bless";
        i.uniqueId = MPC_FOURCC('B', 'P', 'E', 'C');   // == "uid" in plugin.json
        i.version = 1100;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 44100 * 4;                     // reverb + release tail
        return i;
    }

    HolyKeys() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        addParam(floatParam("volume",     "Volume",     -40.0f, 6.0f,   -6.0f, "dB", 1));
        addParam(floatParam("piano",      "Piano",      0.0f, 100.0f,   80.0f, "%", 0));
        addParam(floatParam("pad",        "Pad",        0.0f, 100.0f,   65.0f, "%", 0));
        addParam(floatParam("shimmer",    "Shimmer",    0.0f, 100.0f,   40.0f, "%", 0));
        addParam(floatParam("strings",    "Strings",    0.0f, 100.0f,   45.0f, "%", 0));
        addParam(floatParam("reverb",     "Reverb",     0.0f, 100.0f,   45.0f, "%", 0));
        addParam(floatParam("brightness", "Brightness", 0.0f, 100.0f,   65.0f, "%", 0));
        addParam(floatParam("swell",      "Swell",      0.0f, 100.0f,   50.0f, "%", 0));
        addParam(floatParam("release",    "Release",    0.0f, 100.0f,   50.0f, "%", 0));
        addParam(floatParam("velocity",   "Velocity",   0.0f, 100.0f,   60.0f, "%", 0));
        addParam(floatParam("roomsize",   "Room Size",  0.0f, 100.0f,   50.0f, "%", 0));
        // v1.1 drone. Default level 0 so v1 projects/presets open unchanged.
        addParam(floatParam("drone",      "Drone",      0.0f, 100.0f,    0.0f, "%", 0));
        addParam(choiceParam("dronekey",  "Drone Key",
                             {"C", "C#", "D", "Eb", "E", "F",
                              "F#", "G", "Ab", "A", "Bb", "B"}, 0));
        if (numParams() != kNumParams) mpc::log("HolyKeys: parameter count mismatch");

        // Factory presets (built-in programs). First one is the default.
        auto program = [this](const char* name, std::initializer_list<std::pair<int, float>> overrides)
        {
            std::vector<float> v((size_t)numParams());
            for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
            for (const auto& o : overrides) v[(size_t)o.first] = o.second;
            addProgram(name, std::move(v));
        };
        program("Sunday Morning", {});
        program("Altar Call",    {{kVolume, -8}, {kPiano, 55}, {kPad, 85}, {kShimmer, 60},
                                  {kStrings, 30}, {kReverb, 70}, {kBrightness, 45},
                                  {kSwell, 80}, {kRelease, 75}, {kRoomSize, 65}});
        program("Full Worship",  {{kVolume, -4}, {kPiano, 95}, {kPad, 75}, {kShimmer, 55},
                                  {kStrings, 85}, {kReverb, 40}, {kBrightness, 80},
                                  {kSwell, 35}, {kRelease, 45}, {kRoomSize, 55}});
        program("Walk In Blessed", {{kPiano, 85}, {kPad, 50}, {kShimmer, 30}, {kStrings, 55},
                                    {kReverb, 35}, {kBrightness, 70}, {kSwell, 40}});
        // v1.1 presets appended after the v1 four (indices 4 and 5), so
        // existing preset numbers in saved projects keep their meaning.
        // Drone Key is left at its default (C) in both: set the song key
        // with the Drone Key knob; switching preset fades the drone level
        // and crossfades the key instead of cutting it.
        program("Drone + Baby Grand", {{kVolume, -6}, {kPiano, 90}, {kPad, 35},
                                       {kShimmer, 45}, {kStrings, 35}, {kReverb, 55},
                                       {kBrightness, 75}, {kSwell, 50}, {kRelease, 60},
                                       {kRoomSize, 55}, {kDrone, 55}});
        program("Altar Drone", {{kVolume, -8}, {kPiano, 55}, {kPad, 70}, {kShimmer, 60},
                                {kStrings, 30}, {kReverb, 70}, {kBrightness, 50},
                                {kSwell, 80}, {kRelease, 75}, {kRoomSize, 65},
                                {kDrone, 70}});
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = sampleRate;
        for (auto& v : voices_)
        {
            v.pianoOsc.setSampleRate(sampleRate);  v.pianoPartial.setSampleRate(sampleRate);
            v.pianoPartial3.setSampleRate(sampleRate); v.pianoPartial4.setSampleRate(sampleRate);
            v.hammerOsc.setSampleRate(sampleRate);
            v.padOscL.setSampleRate(sampleRate);   v.padOscR.setSampleRate(sampleRate);
            v.strOscL.setSampleRate(sampleRate);   v.strOscR.setSampleRate(sampleRate);
            v.shimmerOsc.setSampleRate(sampleRate);
            v.pianoEnv.setSampleRate(sampleRate);  v.padEnv.setSampleRate(sampleRate);
            v.strEnv.setSampleRate(sampleRate);    v.shimmerEnv.setSampleRate(sampleRate);
            v.padFilterL.setCutoff(900.0f, sampleRate);
            v.padFilterR.setCutoff(900.0f, sampleRate);
            v.strFilterL.setCutoff(3200.0f, sampleRate);
            v.strFilterR.setCutoff(3200.0f, sampleRate);
        }
        revL_.init(sampleRate, 0.0f);
        revR_.init(sampleRate, 23.0f);          // slight stereo spread
        volume_.setTime(10.0f, sampleRate);
        volume_.snap(dbToGain(get(kVolume)));
        for (auto* s : {&pianoLvl_, &padLvl_, &shimmerLvl_, &stringsLvl_, &reverbMix_})
        {
            s->setTime(20.0f, sampleRate);
        }
        pianoLvl_.snap(get(kPiano) * 0.01f);   padLvl_.snap(get(kPad) * 0.01f);
        shimmerLvl_.snap(get(kShimmer) * 0.01f); stringsLvl_.snap(get(kStrings) * 0.01f);
        reverbMix_.snap(get(kReverb) * 0.01f);
        hammerDecay_ = (float)std::exp(-1.0 / (0.045 * sampleRate));  // ~45 ms

        // Drone banks: both start on the current key, bank 0 audible.
        droneLvl_.setTime(250.0f, sampleRate);   // slow, musical fade in/out
        droneLvl_.snap(get(kDrone) * 0.01f);
        const int key = droneKeyParam();
        for (int b = 0; b < 2; ++b)
        {
            DroneBank& bank = droneBanks_[b];
            bank.rootL.setSampleRate(sampleRate); bank.rootR.setSampleRate(sampleRate);
            bank.fifth.setSampleRate(sampleRate); bank.octave.setSampleRate(sampleRate);
            bank.filterL.setCutoff(520.0f, sampleRate);
            bank.filterR.setCutoff(520.0f, sampleRate);
            bank.filterL.reset(); bank.filterR.reset();
            setDroneBank(b, key);
        }
        droneActive_ = 0; droneFrom_ = 0; droneTo_ = 0;
        droneFading_ = false; droneFadePos_ = 0.0f; droneBreathPhase_ = 0.0f;
    }

    void reset() override
    {
        for (auto& v : voices_)
        {
            v.pianoEnv.reset(); v.padEnv.reset(); v.strEnv.reset(); v.shimmerEnv.reset();
            v.note = -1;
        }
        alloc_.reset();
        revL_.clear(); revR_.clear();
        brightL_.reset(); brightR_.reset();
        volume_.snap(dbToGain(get(kVolume)));
        // Drone: settle instantly on the current key/level (no stuck fade).
        for (int b = 0; b < 2; ++b)
        {
            droneBanks_[b].filterL.reset(); droneBanks_[b].filterR.reset();
            setDroneBank(b, droneKeyParam());
        }
        droneActive_ = 0; droneFrom_ = 0; droneTo_ = 0;
        droneFading_ = false; droneFadePos_ = 0.0f;
        droneLvl_.snap(get(kDrone) * 0.01f);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        updateBlockSettings(ctx);

        int pos = 0;
        for (int e = 0; e < ctx.numMidiEvents; ++e)
        {
            const mpc::MidiEvent& ev = ctx.midi[e];
            if (ev.sampleOffset > pos) { render(ctx, pos, ev.sampleOffset); pos = ev.sampleOffset; }
            handleMidi(ev);
        }
        render(ctx, pos, ctx.numFrames);
    }

private:
    static constexpr int kNumVoices = 12;
    static constexpr int kCtrlInterval = 16;

    struct Voice
    {
        PolyBlepOsc pianoOsc;        // triangle body
        WavetableSine pianoPartial;  // octave partial, decays with the piano env
        WavetableSine pianoPartial3; // inharmonic 3rd partial (baby grand, v1.1)
        WavetableSine pianoPartial4; // inharmonic 4th partial, fades fastest
        WavetableSine hammerOsc;     // short hammer transient ping (v1.1)
        PolyBlepOsc padOscL, padOscR;      // detuned saws, dark
        PolyBlepOsc strOscL, strOscR;      // detuned saws, brighter + vibrato
        WavetableSine shimmerOsc;          // sine, +12 semitones
        OnePoleLP padFilterL, padFilterR, strFilterL, strFilterR;
        OnePoleLP pianoFilter;             // velocity/decay brightness (v1.1)
        ADSR pianoEnv, padEnv, strEnv, shimmerEnv;
        int note = -1;
        float velGain = 1.0f;
        float vel01 = 0.8f;                // raw velocity for piano brightness
        float hz = 261.6f;
        float hammer = 0.0f;               // hammer transient level, decays fast
        float pianoDecayMs = 1250.0f;      // per-note: low notes ring longer
        float pianoSustain = 0.15f;
        float panL = 0.7f, panR = 0.7f;    // piano pan follows pitch
        float vibPhase = 0.0f;
        int ctrl = 0;
        bool active() const
        {
            return pianoEnv.isActive() || padEnv.isActive() || strEnv.isActive() || shimmerEnv.isActive();
        }
    };

    // One drone bank: root (detuned saw pair, wide) + fifth (saw, centre)
    // + octave (sine, centre), through dark low-passes. Two banks exist so
    // a key change can crossfade instead of jumping or gliding.
    struct DroneBank
    {
        PolyBlepOsc rootL, rootR, fifth;
        WavetableSine octave;
        OnePoleLP filterL, filterR;
        int key = 0;   // 0 = C .. 11 = B
    };

    struct Settings
    {
        float swell01 = 0.5f, release01 = 0.5f, velSens = 0.6f;
        float revFeedback = 0.78f, revDamp = 0.35f;
    } s_{};

    void updateBlockSettings(mpc::ProcessContext& ctx)
    {
        volume_.setTarget(dbToGain(get(kVolume)));
        pianoLvl_.setTarget(get(kPiano) * 0.01f);
        padLvl_.setTarget(get(kPad) * 0.01f);
        shimmerLvl_.setTarget(get(kShimmer) * 0.01f);
        stringsLvl_.setTarget(get(kStrings) * 0.01f);
        reverbMix_.setTarget(get(kReverb) * 0.01f);
        droneLvl_.setTarget(get(kDrone) * 0.01f);
        checkDroneKey();

        s_.swell01 = get(kSwell) * 0.01f;
        s_.release01 = get(kRelease) * 0.01f;
        s_.velSens = get(kVelocity) * 0.01f;
        const float room = get(kRoomSize) * 0.01f;
        s_.revFeedback = 0.68f + room * 0.20f;          // 0.68..0.88, always < 1
        s_.revDamp = 0.45f - room * 0.20f;              // bigger room, brighter tail

        // Brightness: 600 Hz (dark) .. 14 kHz (open), exponential feel.
        const float bright = get(kBrightness) * 0.01f;
        const float cutoff = 600.0f * std::pow(23.0f, bright);
        brightL_.setCutoff(cutoff, ctx.sampleRate);
        brightR_.setCutoff(cutoff, ctx.sampleRate);

        // Layer envelopes. Swell stretches pad/strings/shimmer attacks;
        // Release stretches every layer's release together.
        const float swellMs = 150.0f + s_.swell01 * 1850.0f;        // 150 ms .. 2 s
        const float relScale = 0.4f + s_.release01 * 1.6f;          // 0.4x .. 2x
        for (auto& v : voices_)
        {
            // Baby grand: decay/sustain were chosen per note at note-on
            // (low notes ring longer); Release knob still scales release.
            v.pianoEnv.set(2.0f, v.pianoDecayMs, v.pianoSustain, 1400.0f * relScale);
            v.padEnv.set(swellMs, 400.0f, 0.85f, 2500.0f * relScale);
            v.strEnv.set(swellMs * 0.8f, 400.0f, 0.8f, 2000.0f * relScale);
            v.shimmerEnv.set(swellMs * 1.6f, 600.0f, 0.7f, 3000.0f * relScale);
        }
    }

    void handleMidi(const mpc::MidiEvent& ev)
    {
        if (ev.isNoteOn())
        {
            const int vi = alloc_.noteOn(ev.note(), ev.velocity());
            Voice& v = voices_[vi];
            const bool wasSounding = v.active();
            v.note = ev.note();
            v.vel01 = ev.velocity() / 127.0f;
            v.velGain = lerp(1.0f, v.vel01, s_.velSens);
            // Baby grand decay: low notes ring long, high notes speak short.
            const float low01 = clamp((84.0f - (float)ev.note()) / 48.0f, 0.0f, 1.0f);
            v.pianoDecayMs = 700.0f + low01 * low01 * 2200.0f;   // 0.7 s .. 2.9 s
            v.pianoSustain = 0.10f + low01 * 0.10f;
            v.hammer = 1.0f;   // hammer transient, decays in ~45 ms
            // Piano pan follows the keyboard: low notes lean left, high right.
            const float pan = clamp((ev.note() - 60) / 30.0f, -0.75f, 0.75f);
            equalPowerPan(pan, v.panL, v.panR);
            if (!wasSounding)
            {
                v.pianoOsc.resetPhase(); v.pianoPartial.resetPhase();
                v.pianoPartial3.resetPhase(); v.pianoPartial4.resetPhase();
                v.hammerOsc.resetPhase(); v.pianoFilter.reset();
                v.padOscL.resetPhase(0.0f); v.padOscR.resetPhase(0.37f);
                v.strOscL.resetPhase(0.11f); v.strOscR.resetPhase(0.53f);
                v.shimmerOsc.resetPhase();
                v.padFilterL.reset(); v.padFilterR.reset();
                v.strFilterL.reset(); v.strFilterR.reset();
                v.vibPhase = 0.0f;
            }
            v.pianoEnv.noteOn(); v.padEnv.noteOn(); v.strEnv.noteOn(); v.shimmerEnv.noteOn();
            v.ctrl = 0;
            setVoiceFrequencies(v);
        }
        else if (ev.isNoteOff())
        {
            const int vi = alloc_.noteOff(ev.note());
            if (vi >= 0) releaseVoice(vi);
        }
        else if (ev.isAllNotesOff())
        {
            alloc_.allNotesOff([this](int vi) { releaseVoice(vi); });
        }
        else if (ev.isController() && ev.controller() == cc::Sustain)
        {
            alloc_.setSustain(ev.controllerValue() >= 64, [this](int vi) { releaseVoice(vi); });
        }
        else if (ev.isPitchBend())
        {
            alloc_.setPitchBend(ev.pitchBend());
            for (auto& v : voices_) if (v.note >= 0 && v.active()) setVoiceFrequencies(v);
        }
    }

    void releaseVoice(int vi)
    {
        Voice& v = voices_[vi];
        v.pianoEnv.noteOff(); v.padEnv.noteOff(); v.strEnv.noteOff(); v.shimmerEnv.noteOff();
    }

    void setVoiceFrequencies(Voice& v)
    {
        const float hz = alloc_.noteToHz((float)v.note);
        v.hz = hz;
        v.pianoOsc.setWave(Wave::Triangle);
        v.pianoOsc.setFrequency(hz);
        // Baby-grand partials are slightly inharmonic (short strings):
        // f_n = n*f*sqrt(1 + B*(n^2-1)) with B ~ 0.001.
        v.pianoPartial.setFrequency(hz * 2.003f);
        v.pianoPartial3.setFrequency(hz * 3.012f);
        v.pianoPartial4.setFrequency(hz * 4.030f);
        v.hammerOsc.setFrequency(hz * 6.10f);
        v.padOscL.setWave(Wave::Saw); v.padOscR.setWave(Wave::Saw);
        v.padOscL.setFrequency(hz * centsToRatio(-7.0f));
        v.padOscR.setFrequency(hz * centsToRatio(7.0f));
        v.strOscL.setWave(Wave::Saw); v.strOscR.setWave(Wave::Saw);
        v.strOscL.setFrequency(hz * centsToRatio(-4.0f));
        v.strOscR.setFrequency(hz * centsToRatio(4.0f));
        v.shimmerOsc.setFrequency(hz * 2.0f);   // octave up
    }

    // ---- drone (v1.1) -------------------------------------------------------
    int droneKeyParam() const
    {
        return clamp((int)std::lround(get(kDroneKey)), 0, 11);
    }

    static float droneHz(int key, int semitones)
    {
        // Root sits at MIDI 48+key (C3..B3): low enough to sit under the
        // piano, high enough to hear on small speakers.
        const float midi = 48.0f + (float)key + (float)semitones;
        return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f);
    }

    void setDroneBank(int b, int key)
    {
        DroneBank& bank = droneBanks_[b];
        bank.key = key;
        bank.rootL.setWave(Wave::Saw); bank.rootR.setWave(Wave::Saw);
        bank.fifth.setWave(Wave::Saw);
        bank.rootL.setFrequency(droneHz(key, 0) * centsToRatio(-5.0f));
        bank.rootR.setFrequency(droneHz(key, 0) * centsToRatio(5.0f));
        bank.fifth.setFrequency(droneHz(key, 7));
        bank.octave.setFrequency(droneHz(key, 12));
    }

    // Called per block. A key change starts a ~1.5 s equal-power crossfade
    // to the other bank (retuned while silent). Changing back mid-fade
    // reverses the fade; changing to a third key retunes the incoming bank.
    void checkDroneKey()
    {
        const int key = droneKeyParam();
        const int current = droneFading_ ? droneBanks_[droneTo_].key
                                         : droneBanks_[droneActive_].key;
        if (key == current) return;
        if (!droneFading_)
        {
            droneFrom_ = droneActive_;
            droneTo_ = 1 - droneActive_;
            setDroneBank(droneTo_, key);
            droneFadePos_ = 0.0f;
            droneFading_ = true;
        }
        else if (key == droneBanks_[droneFrom_].key)
        {
            const int tmp = droneFrom_; droneFrom_ = droneTo_; droneTo_ = tmp;
            droneFadePos_ = 1.0f - droneFadePos_;
        }
        else
        {
            setDroneBank(droneTo_, key);
        }
    }

    void render(mpc::ProcessContext& ctx, int from, int to)
    {
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;

        for (int i = from; i < to; ++i)
        {
            float dryL = 0.0f, dryR = 0.0f;
            float sendL = 0.0f, sendR = 0.0f;   // reverb send (shimmer-heavy)

            const float pianoLvl = pianoLvl_.process();
            const float padLvl = padLvl_.process();
            const float shimmerLvl = shimmerLvl_.process();
            const float stringsLvl = stringsLvl_.process();

            for (int vi = 0; vi < kNumVoices; ++vi)
            {
                Voice& v = voices_[vi];
                if (!v.active()) continue;

                const float pEnv = v.pianoEnv.process();
                const float padEnv = v.padEnv.process();
                const float strEnv = v.strEnv.process();
                const float shimEnv = v.shimmerEnv.process();

                // Control-rate updates: piano brightness + strings vibrato.
                if ((v.ctrl++ % kCtrlInterval) == 0)
                {
                    // Baby grand: hard hits open the filter, and it closes
                    // as the note decays, like a real string losing energy.
                    const float reg = clamp(v.hz / 261.6f, 0.6f, 1.6f);
                    const float cutoff = clamp((700.0f + 6800.0f * v.vel01 * v.vel01)
                                               * (0.35f + 0.65f * pEnv) * reg,
                                               400.0f, 9000.0f);
                    const float x = 6.2831853f * cutoff / (float)sr_;
                    v.pianoFilter.setCoeff(x / (1.0f + x));   // cheap 1-pole coef

                    v.vibPhase += (float)kCtrlInterval * 5.0f / (float)sr_;   // ~5 Hz
                    if (v.vibPhase >= 1.0f) v.vibPhase -= 1.0f;
                    const float vibCents = fastSin01(v.vibPhase) * 6.0f * strEnv;
                    const float hz = alloc_.noteToHz((float)v.note);
                    v.strOscL.setFrequency(hz * centsToRatio(-4.0f + vibCents));
                    v.strOscR.setFrequency(hz * centsToRatio(4.0f + vibCents));
                }

                const float vel = v.velGain;
                // Baby grand: body + inharmonic partials that fade faster
                // the higher they are, plus a short hammer transient.
                // Partials/hammer grow with velocity, so soft playing stays
                // warm and hard playing gets bright.
                const float v2 = v.vel01 * v.vel01;
                float pianoRaw = v.pianoOsc.process() * 0.75f
                               + v.pianoPartial.process() * 0.38f * pEnv * (0.4f + 0.6f * v.vel01)
                               + v.pianoPartial3.process() * 0.28f * pEnv * pEnv * v.vel01
                               + v.pianoPartial4.process() * 0.15f * pEnv * pEnv * pEnv * v2
                               + v.hammerOsc.process() * 0.16f * v.hammer * v2;
                v.hammer *= hammerDecay_;
                const float piano = v.pianoFilter.process(pianoRaw)
                                  * pEnv * pianoLvl * vel;
                dryL += piano * v.panL;
                dryR += piano * v.panR;

                // Pad: dark detuned saws, wide.
                const float padL = v.padFilterL.process(v.padOscL.process()) * padEnv * padLvl * vel;
                const float padR = v.padFilterR.process(v.padOscR.process()) * padEnv * padLvl * vel;
                dryL += padL * 0.55f;
                dryR += padR * 0.55f;

                // Strings: brighter detuned saws, wide the other way.
                const float strL = v.strFilterL.process(v.strOscL.process()) * strEnv * stringsLvl * vel;
                const float strR = v.strFilterR.process(v.strOscR.process()) * strEnv * stringsLvl * vel;
                dryL += strL * 0.4f;
                dryR += strR * 0.4f;

                // Shimmer: octave sine, quiet dry, generous reverb send.
                const float shim = v.shimmerOsc.process() * shimEnv * shimmerLvl * vel;
                dryL += shim * 0.18f;
                dryR += shim * 0.18f;
                sendL += shim * 0.9f + (padL + strL) * 0.25f + piano * v.panL * 0.2f;
                sendR += shim * 0.9f + (padR + strR) * 0.25f + piano * v.panR * 0.2f;

                if (!v.active()) alloc_.voiceFinished(vi);
            }

            // Drone: independent of notes; crossfades on key change and
            // breathes slowly. Silent banks are skipped entirely.
            {
                const float dLvl = droneLvl_.process();
                if (droneFading_)
                {
                    droneFadePos_ += 1.0f / (1.5f * (float)sr_);
                    if (droneFadePos_ >= 1.0f)
                    {
                        droneFadePos_ = 1.0f;
                        droneActive_ = droneTo_;
                        droneFading_ = false;
                    }
                }
                if (dLvl > 0.0005f)
                {
                    droneBreathPhase_ += 0.07f / (float)sr_;   // ~14 s cycle
                    if (droneBreathPhase_ >= 1.0f) droneBreathPhase_ -= 1.0f;
                    const float breath = 0.85f + 0.15f * fastSin01(droneBreathPhase_);
                    if ((droneCtrl_++ % kCtrlInterval) == 0)
                    {
                        const float cut = 520.0f + 160.0f * fastSin01(droneBreathPhase_);
                        for (auto& bank : droneBanks_)
                        {
                            bank.filterL.setCutoff(cut, sr_);
                            bank.filterR.setCutoff(cut, sr_);
                        }
                    }
                    float gain[2] = {0.0f, 0.0f};
                    if (droneFading_)
                    {
                        const float p = droneFadePos_ * 1.5707963f;
                        gain[droneFrom_] = std::cos(p);
                        gain[droneTo_] = std::sin(p);
                    }
                    else gain[droneActive_] = 1.0f;

                    float droneL = 0.0f, droneR = 0.0f;
                    for (int b = 0; b < 2; ++b)
                    {
                        if (gain[b] <= 0.0005f) continue;
                        DroneBank& bank = droneBanks_[b];
                        const float fifth = bank.fifth.process() * 0.22f;
                        const float oct = bank.octave.process() * 0.14f;
                        droneL += (bank.filterL.process(bank.rootL.process() * 0.55f + fifth)
                                   + oct) * gain[b];
                        droneR += (bank.filterR.process(bank.rootR.process() * 0.55f + fifth)
                                   + oct) * gain[b];
                    }
                    const float dGain = dLvl * breath * 0.55f;
                    dryL += droneL * dGain;
                    dryR += droneR * dGain;
                    sendL += droneL * dGain * 0.20f;
                    sendR += droneR * dGain * 0.20f;
                }
            }

            // Master brightness, then reverb blend, then volume.
            dryL = brightL_.process(dryL * 0.45f);
            dryR = brightR_.process(dryR * 0.45f);
            const float mix = reverbMix_.process();
            const float wetL = revL_.process(sendL * 0.5f + dryL * 0.3f, s_.revFeedback, s_.revDamp);
            const float wetR = revR_.process(sendR * 0.5f + dryR * 0.3f, s_.revFeedback, s_.revDamp);
            const float g = volume_.process();
            outL[i] += softClip((dryL + wetL * mix * 1.4f) * g);
            if (outR) outR[i] += softClip((dryR + wetR * mix * 1.4f) * g);
        }
    }

    Voice voices_[kNumVoices];
    VoiceAllocator<kNumVoices> alloc_;
    ReverbSide revL_, revR_;
    OnePoleLP brightL_, brightR_;
    Smoother volume_, pianoLvl_, padLvl_, shimmerLvl_, stringsLvl_, reverbMix_;
    DroneBank droneBanks_[2];
    Smoother droneLvl_;
    int droneActive_ = 0, droneFrom_ = 0, droneTo_ = 0;
    bool droneFading_ = false;
    float droneFadePos_ = 0.0f;
    float droneBreathPhase_ = 0.0f;
    int droneCtrl_ = 0;
    float hammerDecay_ = 0.999f;
    double sr_ = 44100.0;
};

MPC_PLUGIN_ENTRY(HolyKeys)
