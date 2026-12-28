#pragma once
#include "Voice.h"
#include "Generator.h"

namespace tw
{
class Engine
{
public:
    static constexpr int kVoices = 24, kPoly = 16;
    struct Transport { bool playing = false; double ppq = 0; double bpm = 120; };

    std::array<Voice, kVoices> voices;
    Sequencer seq; Arp arp;
    std::atomic<float> peak[2] { 0.f, 0.f };
    // Positions for the display: value < 0 = inactive voice
    std::array<std::atomic<float>, kVoices> shown;
    std::array<std::atomic<int>, kVoices> shownNote;
    std::array<std::atomic<float>, kPads> padLight;

    Engine() { for (auto& s : shown) s = -1.f; for (auto& s : shownNote) s = -1; for (auto& p : padLight) p = 0.f; }

    void prepare (double rate)
    {
        sr = (float) rate;
        for (auto& f : fx) f.prepare (sr);
        rev.prepare (sr);
        for (auto& d : dly) d.prepare ((int) (sr * 2.2f));
        for (auto& d : cho) d.prepare ((int) (sr * 0.06f));
        for (auto& v : voices) v.kill();
        reset();
    }
    void reset()
    {
        arp.reset(); seq.reset(); nKeys = 0; keySeqOn = false; pedal = false; wasPlaying = false; bend = wheel = press = 0; nFxLocks = 0;
        for (auto& d : dly) d.clear();
        for (auto& d : cho) d.clear();
        rev.reset(); warmth.reset(); for (auto& f : fx) f.reset();
    }
    void allNotesOff() { for (auto& v : voices) if (v.active) v.choke(); arp.reset(); nKeys = 0; keySeqOn = false; pedal = false; }

    void process (juce::AudioBuffer<float>& buf, const juce::MidiBuffer& midi, const Values& P, const Pattern& pat, const Bank& bank, Transport tr)
    {
        const int N = buf.getNumSamples();
        float* L = buf.getWritePointer (0);
        float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : nullptr;
        ctx.bank = &bank; ctx.sr = sr; ctx.bpm = (float) tr.bpm;
        base = P;
        applyFxLocks();
        ctx.G = &G;

        seq.newBlock();
        const double beatsPerSample = tr.bpm / 60.0 / sr;
        const int seqMode = (int) P[SEQ];
        const bool run = tr.playing && seqMode == 1;
        EventList pre; pre.clear();
        if ((wasPlaying && ! run) || (run && wasPlaying && std::abs (tr.ppq - nextPpq) > 0.02)) seq.stop (pre, 0);
        if (! run && ! keySeqOn && nFxLocks > 0) { nFxLocks = 0; applyFxLocks(); }
        if (keySeqOn && seqMode != 2) { seq.stop (pre, 0); keySeqOn = false; }
        double ppq = run && wasPlaying && std::abs (tr.ppq - nextPpq) <= 0.02 ? nextPpq : tr.ppq;
        wasPlaying = run;
        if ((int) P[ARP] == 0) arp.stop (pre, 0);
        if ((int) P[MODE] != lastMode) { for (auto& v : voices) if (v.active) v.choke(); lastMode = (int) P[MODE]; }
        for (int i = 0; i < pre.n; ++i) handle (pre.e[(size_t) i]);

        auto it = midi.cbegin();
        float pk[2] { 0, 0 };
        int pos = 0;
        while (pos < N)
        {
            EventList ev; ev.clear();
            while (it != midi.cend() && (*it).samplePosition <= pos) { onMidi ((*it).getMessage(), ev, P); ++it; }
            int n = juce::jmin (32, N - pos);
            if (it != midi.cend()) n = juce::jmin (n, juce::jmax (1, (*it).samplePosition - pos));

            if (run) { seq.collect (pat, P, ppq, ppq + n * beatsPerSample, 1.0 / beatsPerSample, 0, n, ev, 0, 1.f, lastMode == ModeKit); ppq += n * beatsPerSample; }
            if (keySeqOn)
            {
                seq.collect (pat, P, keyPpq, keyPpq + n * beatsPerSample, 1.0 / beatsPerSample, 0, n, ev, keys[(size_t) nKeys - 1].n - 60, keys[(size_t) nKeys - 1].v, lastMode == ModeKit);
                keyPpq += n * beatsPerSample;
            }
            if ((int) P[ARP] > 0) arp.collect (P, n * beatsPerSample, 1.0 / beatsPerSample, 0, n, ev);

            int done = 0;
            for (int i = 0; i <= ev.n; ++i)
            {
                const int to = i < ev.n ? juce::jlimit (done, n, ev.e[(size_t) i].offset) : n;
                if (to > done) { chunk (L + pos + done, R != nullptr ? R + pos + done : nullptr, to - done, pk); done = to; }
                if (i < ev.n) handle (ev.e[(size_t) i]);
            }
            pos += n;
        }
        // Events a misbehaving host places outside the block
        for (; it != midi.cend(); ++it) { EventList ev; ev.clear(); onMidi ((*it).getMessage(), ev, P); for (int i = 0; i < ev.n; ++i) handle (ev.e[(size_t) i]); }
        nextPpq = ppq;

        for (int c = 0; c < 2; ++c) peak[c] = juce::jmax (pk[c], peak[c].load() * 0.9f);
        for (int i = 0; i < kVoices; ++i)
        {
            auto& v = voices[(size_t) i];
            if (! v.active) v.smp = nullptr;
            shown[(size_t) i] = v.active ? v.displayPos : -1.f;
            shownNote[(size_t) i] = v.active ? v.note : -1;
        }
        for (auto& p : padLight) p = p.load() * std::exp (-(float) N / (0.12f * sr));
    }

private:
    struct Key { int n; float v; };
    float sr = 48000; VoiceCtx ctx {}; Values base {}, G {};
    FxSlot fx[2]; Reverb rev; Warmth warmth; Delay dly[2], cho[2]; OnePole dtone[2], dhp[2];
    float choPh = 0, dTime = -1, gz = 0; double xph[2] {};
    std::array<Key, 32> keys; int nKeys = 0; bool keySeqOn = false, pedal = false, wasPlaying = false;
    double keyPpq = 0, nextPpq = 0; float bend = 0, wheel = 0, press = 0, lastPitch = -1;
    int lastMode = -1; juce::uint32 stamp = 0;
    LockVal fxLocks[kMaxLocks]; int nFxLocks = 0;


    static bool isFxParam (int p) { return p >= F1T && p <= SREV; }
    void applyFxLocks() { G = base; for (int i = 0; i < nFxLocks; ++i) G[(size_t) fxLocks[i].param] = fxLocks[i].value; }

    void onMidi (const juce::MidiMessage& m, EventList& ev, const Values& P)
    {
        if (m.isNoteOn())       keyOn (m.getNoteNumber(), m.getFloatVelocity(), ev, P);
        else if (m.isNoteOff()) keyOff (m.getNoteNumber(), ev, P);
        else if (m.isPitchWheel())      { bend = (float) (m.getPitchWheelValue() - 8192) / 8192.f; }
        else if (m.isChannelPressure()) press = (float) m.getChannelPressureValue() / 127.f;
        else if (m.isController())
        {
            const int c = m.getControllerNumber(), v = m.getControllerValue();
            if (c == 1) wheel = (float) v / 127.f;
            else if (c == 64) { pedal = v >= 64; if (! pedal) for (auto& x : voices) if (x.active && x.sustained) { x.sustained = false; x.release(); } }
            else if (c == 120 || c == 123) allNotesOff();
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
    }
    void keyOn (int n, float v, EventList& ev, const Values& P)
    {
        removeKey (n);
        if (nKeys < (int) keys.size()) keys[(size_t) nKeys++] = { n, v };
        if ((int) P[SEQ] == 2) { if (! keySeqOn) { keySeqOn = true; keyPpq = 0; } return; }
        if ((int) P[ARP] > 0) { arp.noteOn (n, v); return; }
        ev.add ({ 0, true, n, v, 0, nullptr });
    }
    void keyOff (int n, EventList& ev, const Values& P)
    {
        removeKey (n);
        if ((int) P[SEQ] == 2) { if (nKeys == 0 && keySeqOn) { seq.stop (ev, 0); keySeqOn = false; } return; }
        arp.noteOff (n);
        ev.add ({ 0, false, n, 0, 0, nullptr });
    }
    void removeKey (int n) { for (int i = 0; i < nKeys; ++i) if (keys[(size_t) i].n == n) { for (int j = i; j + 1 < nKeys; ++j) keys[(size_t) j] = keys[(size_t) j + 1]; --nKeys; return; } }

    void handle (const Event& e)
    {
        if (e.on)
        {
            if (e.step != nullptr)
            {
                nFxLocks = 0;
                for (int i = 0; i < e.step->numLocks; ++i) if (isFxParam (e.step->locks[i].param)) fxLocks[nFxLocks++] = e.step->locks[i];
                applyFxLocks();
            }
            noteOn (e);
        }
        else noteOff (e.note, e.src);
    }
    void noteOn (const Event& e)
    {
        const bool kit = lastMode == ModeKit;
        const int poly = kit ? 0 : (int) G[POLY];
        if (poly > 0)
        {
            for (auto& v : voices)
                if (v.active && ! v.isChoking())
                {
                    if (poly == 2 && v.held) { v.retarget (e.note); v.src = e.src; lastPitch = (float) e.note; return; }
                    lastPitch = v.currentPitch(); v.choke();
                }
        }
        // Repeating a note cuts the previous one
        int count = 0; Voice* oldest = nullptr; Voice* freeV = nullptr;
        for (auto& v : voices)
        {
            if (! v.active) { if (freeV == nullptr) freeV = &v; continue; }
            if (v.isChoking()) continue;
            if (v.note == e.note) { v.choke(); continue; }
            ++count;
            if (oldest == nullptr || (oldest->held && ! v.held) || (oldest->held == v.held && v.age < oldest->age)) oldest = &v;
        }
        if (count >= kPoly && oldest != nullptr) oldest->choke();
        if (freeV == nullptr)
        {
            for (auto& v : voices) if (freeV == nullptr || (v.isChoking() && ! freeV->isChoking()) || (v.isChoking() == freeV->isChoking() && v.age < freeV->age)) freeV = &v;
        }
        ctx.freePhase[0] = lph[0]; ctx.freePhase[1] = lph[1];
        freeV->start (ctx, e.note, e.vel, e.src, e.step, lastPitch, ++stamp);
        lastPitch = (float) e.note;
        if (kit && freeV->active)
        {
            padLight[(size_t) freeV->pad] = 1.f;
            const int g = freeV->chokeGroup();
            if (g > 0) for (auto& v : voices) if (&v != freeV && v.active && v.pad >= 0 && v.chokeGroup() == g) v.choke();
        }
    }
    void noteOff (int n, int src)
    {
        for (auto& v : voices)
            if (v.active && v.held && v.note == n && v.src == src)
            {
                if (src == 0 && (int) G[POLY] > 0 && lastMode != ModeKit && nKeys > 0) { v.retarget (keys[(size_t) nKeys - 1].n); lastPitch = (float) v.note; continue; }
                if (pedal && src == 0) { v.sustained = true; v.held = false; }
                else v.release();
            }
    }

    double lph[2] {};

    void chunk (float* L, float* R, int n, float* pk)
    {
        float l[32] {}, r[32] {}, pd[64] {}, pr[64] {};
        ctx.bend = bend * G[BEND]; ctx.wheel = wheel; ctx.press = press;
        ctx.freePhase[0] = lph[0]; ctx.freePhase[1] = lph[1];
        const float dt = (float) n / sr;
        for (int i = 0; i < 2; ++i)
        {
            const int o = i * (L2RATE - L1RATE); const float sb = syncBeats ((int) G[(size_t) (L1SYNC + o)]);
            lph[i] = std::fmod (lph[i] + dt * (sb > 0 ? ctx.bpm / 60.f / sb : G[(size_t) (L1RATE + o)]), 1048576.0);
        }
        for (auto& v : voices) if (v.active) v.render (ctx, l, r, pd, pr, n);

        // Effects LFOs
        float m[15] {};
        for (int i = 0; i < 2; ++i)
        {
            const int o = i * (X2RATE - X1RATE); const float sb = syncBeats ((int) G[(size_t) (X1SYNC + o)]);
            const float x = lfoShape ((int) G[(size_t) (X1WAVE + o)], (float) (xph[i] - std::floor (xph[i])), (uint32_t) xph[i], 0);
            m[(int) G[(size_t) (X1DEST + o)]] += G[(size_t) (X1DEP + o)] * x;
            xph[i] = std::fmod (xph[i] + dt * (sb > 0 ? ctx.bpm / 60.f / sb : G[(size_t) (X1RATE + o)]), 1048576.0);
        }
        auto q = [&] (int p, int d) { return juce::jlimit (0.f, 1.f, G[(size_t) p] + m[d]); };
        for (int s = 0; s < 2; ++s)
        {
            float p[5]; for (int i = 0; i < 5; ++i) p[i] = q ((s ? F2A : F1A) + i, 1 + s * 5 + i);
            fx[s].process (l, r, n, (int) G[(size_t) (s ? F2T : F1T)], p, ctx.bpm);
        }

        // Sends
        const float sc = q (SCHO, 11), sd = q (SDLY, 12), se = q (SREV, 13);
        float rl[32], rr[32], wl[32], wr[32];
        const float w = G[CRATE] / sr, dep = G[CDEPTH] * 0.007f * sr;
        const float target = juce::jmin (2.1f * sr, divBeats ((int) G[DTIME]) * 60.f / ctx.bpm * sr);
        if (dTime < 0) dTime = target;
        const float ta = opCoef (500.f * std::pow (32.f, G[DTONE]), sr), ha = opCoef (110.f, sr), fbk = G[DFB], ping = G[DPING], dr = G[DREV];
        for (int i = 0; i < n; ++i)
        {
            choPh += w; choPh -= std::floor (choPh);
            cho[0].push (l[i] * sc); cho[1].push (r[i] * sc);
            const float c0 = cho[0].read (0.009f * sr + dep * (1 + std::sin (kTau * choPh))) + 0.6f * cho[1].read (0.014f * sr + dep * (1 + std::sin (kTau * (choPh + 0.37f))));
            const float c1 = cho[1].read (0.0105f * sr + dep * (1 + std::sin (kTau * (choPh + 0.5f)))) + 0.6f * cho[0].read (0.0155f * sr + dep * (1 + std::sin (kTau * (choPh + 0.81f))));

            dTime += 0.0003f * (target - dTime);
            const float d0 = dly[0].read (dTime), d1 = dly[1].read (dTime);
            const float i0 = l[i] * sd + pd[2 * i], i1 = r[i] * sd + pd[2 * i + 1], mono = 0.5f * (i0 + i1);
            const float f0 = fastTanh (lerp (i0, mono * 1.4f, ping) + fbk * lerp (d0, d1, ping)), f1 = fastTanh (lerp (i1, 0.f, ping) + fbk * lerp (d1, d0, ping));
            const float a = dtone[0].lp (f0, ta), b = dtone[1].lp (f1, ta);
            dly[0].push (a - dhp[0].lp (a, ha)); dly[1].push (b - dhp[1].lp (b, ha));

            wl[i] = c0 * 0.8f + d0; wr[i] = c1 * 0.8f + d1;
            rl[i] = l[i] * se + pr[2 * i] + d0 * dr; rr[i] = r[i] * se + pr[2 * i + 1] + d1 * dr;
        }
        rev.process (rl, rr, n, G[RSIZE], G[RDAMP], G[RPRE]);

        const float g1 = dbGain (G[GAIN]) * juce::jlimit (0.f, 2.f, 1.f + m[14]) * 0.5f, st = (g1 - gz) / (float) n;
        const float warm = G[WARM], aLow = opCoef (140.f, sr), aTop = opCoef (7000.f, sr), aDc = opCoef (8.f, sr);
        for (int i = 0; i < n; ++i)
        {
            gz += st;
            float a = l[i] + wl[i] + rl[i] * 1.5f, b = r[i] + wr[i] + rr[i] * 1.5f;
            if (warm > 0.001f) { a = warmth.next (0, a, warm, aLow, aTop, aDc); b = warmth.next (1, b, warm, aLow, aTop, aDc); }
            a = safety (a * gz); b = safety (b * gz);
            pk[0] = juce::jmax (pk[0], std::abs (a)); pk[1] = juce::jmax (pk[1], std::abs (b));
            if (R != nullptr) { L[i] = a; R[i] = b; } else L[i] = 0.5f * (a + b);
        }
        gz = g1;
    }
    // Transparent up to -3 dB; rounds off above that, never past 0 dB
    static float safety (float x)
    {
        const float a = std::abs (x);
        if (a < 0.7f) return x;
        return std::copysign (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f), x);
    }
};
}
