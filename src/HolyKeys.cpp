// HolyKeys.cpp - "Holy Keys" v1: an original worship-keys instrument for the MPC.
//
// SPDX-License-Identifier: MIT
//
// Built by Muse for Christian (Bless) with Akai's official MPC Plugin SDK.
// Every sound here is synthesized from scratch in this file - no samples,
// no third-party code or content. (See README.md for the source list.)
//
// One plugin, four layers stacked on every note:
//   Piano   - triangle + octave sine partial, fast attack, decaying like a
//             felt piano; velocity opens its brightness.
//   Pad     - two detuned saws through a dark low-pass, slow swell.
//   Strings - two detuned saws, brighter, gentle vibrato, slow swell.
//   Shimmer - sine one octave up, slowest swell, sent mostly to the reverb.
// All layers -> master brightness low-pass -> stereo Schroeder-style reverb
// (4 feedback combs + 2 allpasses per side, written for this plugin)
// -> master volume. Sustain pedal, pitch bend and all-notes-off supported.
//
// CPU: 12 voices x 7 oscillators. Designed to stay modest on the MPC
// Key 37 (Gen 1); envelope/filter coefficients update at control rate.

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
        kNumParams
    };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Holy Keys";
        i.vendor = "Bless";
        i.uniqueId = MPC_FOURCC('B', 'P', 'E', 'C');   // == "uid" in plugin.json
        i.version = 1000;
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
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = sampleRate;
        for (auto& v : voices_)
        {
            v.pianoOsc.setSampleRate(sampleRate);  v.pianoPartial.setSampleRate(sampleRate);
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
        PolyBlepOsc padOscL, padOscR;      // detuned saws, dark
        PolyBlepOsc strOscL, strOscR;      // detuned saws, brighter + vibrato
        WavetableSine shimmerOsc;          // sine, +12 semitones
        OnePoleLP padFilterL, padFilterR, strFilterL, strFilterR;
        ADSR pianoEnv, padEnv, strEnv, shimmerEnv;
        int note = -1;
        float velGain = 1.0f;
        float panL = 0.7f, panR = 0.7f;    // piano pan follows pitch
        float vibPhase = 0.0f;
        int ctrl = 0;
        bool active() const
        {
            return pianoEnv.isActive() || padEnv.isActive() || strEnv.isActive() || shimmerEnv.isActive();
        }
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
            v.pianoEnv.set(3.0f, 900.0f, 0.25f, 1200.0f * relScale);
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
            v.velGain = lerp(1.0f, ev.velocity() / 127.0f, s_.velSens);
            // Piano pan follows the keyboard: low notes lean left, high right.
            const float pan = clamp((ev.note() - 60) / 36.0f, -0.6f, 0.6f);
            equalPowerPan(pan, v.panL, v.panR);
            if (!wasSounding)
            {
                v.pianoOsc.resetPhase(); v.pianoPartial.resetPhase();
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
        v.pianoOsc.setWave(Wave::Triangle);
        v.pianoOsc.setFrequency(hz);
        v.pianoPartial.setFrequency(hz * 2.0f);
        v.padOscL.setWave(Wave::Saw); v.padOscR.setWave(Wave::Saw);
        v.padOscL.setFrequency(hz * centsToRatio(-7.0f));
        v.padOscR.setFrequency(hz * centsToRatio(7.0f));
        v.strOscL.setWave(Wave::Saw); v.strOscR.setWave(Wave::Saw);
        v.strOscL.setFrequency(hz * centsToRatio(-4.0f));
        v.strOscR.setFrequency(hz * centsToRatio(4.0f));
        v.shimmerOsc.setFrequency(hz * 2.0f);   // octave up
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

                // Gentle strings vibrato, control rate.
                if ((v.ctrl++ % kCtrlInterval) == 0)
                {
                    v.vibPhase += (float)kCtrlInterval * 5.0f / (float)sr_;   // ~5 Hz
                    if (v.vibPhase >= 1.0f) v.vibPhase -= 1.0f;
                    const float vibCents = fastSin01(v.vibPhase) * 6.0f * strEnv;
                    const float hz = alloc_.noteToHz((float)v.note);
                    v.strOscL.setFrequency(hz * centsToRatio(-4.0f + vibCents));
                    v.strOscR.setFrequency(hz * centsToRatio(4.0f + vibCents));
                }

                const float vel = v.velGain;
                // Piano: triangle body + octave partial that fades faster.
                const float piano = (v.pianoOsc.process() * 0.8f
                                   + v.pianoPartial.process() * 0.35f * pEnv)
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
    double sr_ = 44100.0;
};

MPC_PLUGIN_ENTRY(HolyKeys)
