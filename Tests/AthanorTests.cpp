// Pushes synthetic audio through each Athanor stage and through the whole chain and
// checks the output waveform (and, where a stage's behaviour is a time course, its
// telemetry) against the behaviour the stage is designed to have. A test that only
// checks "did it compile" can pass while a stage is wired to nothing; running real
// numbers through processBlock catches that class of bug.

#include <cmath>
#include <limits>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <juce_dsp/juce_dsp.h>
#include "AthanorDSP.h"
#include "AutoEq.h"
#include "PhiCascade.h"

namespace
{
    constexpr double kFs = 44100.0;
    constexpr double kTwoPi = 6.283185307179586;

    int failures = 0;

    void check (bool ok, const std::string& what)
    {
        std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
        if (! ok)
            ++failures;
    }

    std::string num (double v) { return std::to_string (v); }

    using Generator = std::function<float (int)>;

    Generator sine (double hz, double amp, double fs = kFs) { return [=] (int n) { return (float) (amp * std::sin (kTwoPi * hz * n / fs)); }; }

    // Deterministic in the sample index, so repeated runs see identical input.
    Generator noise (double amp, uint32_t seed = 1)
    {
        return [=] (int n)
        {
            uint32_t h = (uint32_t) n * 2654435761u + seed * 97u;
            h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
            return (float) (amp * ((double) h / 2147483648.0 - 1.0));
        };
    }

    Generator sum (std::vector<Generator> parts)
    {
        return [parts] (int n) { float v = 0; for (auto& p : parts) v += p (n); return v; };
    }

    double rmsDb (const std::vector<float>& x, int from, int to)
    {
        double s = 0;
        for (int i = from; i < to; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
        return 10.0 * std::log10 (juce::jmax (s / juce::jmax (1, to - from), 1.0e-14));
    }

    // Level in dB of the spectrum between lo and hi Hz (Hann, 16384 points, ending at `end`),
    // Returns the mean power per bin.
    double bandDb (const std::vector<float>& x, int end, double lo, double hi, double fs = kFs)
    {
        constexpr int order = 14, n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> data ((size_t) n * 2, 0.0f);
        for (int i = 0; i < n; ++i)
            data[(size_t) i] = x[(size_t) (end - n + i)] * (float) (0.5 - 0.5 * std::cos (kTwoPi * i / n));
        fft.performFrequencyOnlyForwardTransform (data.data());

        double p = 0; int count = 0;
        for (int k = 1; k < n / 2; ++k)
        {
            const double hz = k * fs / n;
            if (hz < lo || hz > hi) continue;
            p += (double) data[(size_t) k] * data[(size_t) k];
            ++count;
        }
        return 10.0 * std::log10 (juce::jmax (p / juce::jmax (1, count), 1.0e-20));
    }

    double toneDb (const std::vector<float>& x, int end, double hz, double fs = kFs) { return bandDb (x, end, hz - 15.0, hz + 15.0, fs); }

    // Runs a generator through any processor-like callable block by block.
    template <typename Process>
    std::vector<float> run (const Generator& g, int total, int block, Process&& process, int channels = 2)
    {
        std::vector<float> out;
        out.reserve ((size_t) total);
        juce::AudioBuffer<float> buf (channels, block);
        for (int start = 0; start < total; start += block)
        {
            const int len = juce::jmin (block, total - start);
            buf.setSize (channels, len, false, false, true);
            for (int i = 0; i < len; ++i)
                for (int ch = 0; ch < channels; ++ch)
                    buf.setSample (ch, i, g (start + i));
            process (buf);
            for (int i = 0; i < len; ++i)
                out.push_back (buf.getSample (0, i));
        }
        return out;
    }

    bool finite (const std::vector<float>& x)
    {
        for (float v : x) if (! std::isfinite (v)) return false;
        return true;
    }

    std::vector<float> runChain (const Generator& g, int total, AthanorDSP::Parameters p, int block = 512, int* latency = nullptr, double fs = kFs)
    {
        AthanorDSP dsp;
        dsp.prepare (fs, block, 2);
        dsp.setParameters (p);
        if (latency) *latency = dsp.getLatencySamples();
        return run (g, total, block, [&] (juce::AudioBuffer<float>& b) { dsp.processBlock (b); });
    }
}

int main()
{
    std::printf ("Athanor DSP tests (%.0f Hz)\n\n", kFs);

    // --- Chain at zero -----------------------------------------------------------
    {
        std::printf ("Test 1: both macros at zero pass audio unchanged apart from the reported latency\n");
        int latency = 0;
        const int total = 60000;
        auto g = noise (0.3);
        const auto in = run (g, total, 512, [] (juce::AudioBuffer<float>&) {});
        const auto out = runChain (g, total, {}, 512, &latency);

        double maxDiff = 0;
        for (int i = latency; i < total; ++i)
            maxDiff = juce::jmax (maxDiff, (double) std::abs (out[(size_t) i] - in[(size_t) (i - latency)]));
        check (finite (out), "output contains no NaN/Inf");
        check (latency > ResonanceSuppressor::kLatency + (int) std::round (0.005 * kFs), "latency covers the dissolver, the harmonic stage and the limiter (" + std::to_string (latency) + ")");
        check (maxDiff <= 1.0e-4, "output equals input delayed by the latency (max diff " + num (maxDiff) + ")");
    }

    // --- Solutio -----------------------------------------------------------------
    const double toneHz = 70.0 * kFs / 1024.0;   // bin centred, ~3015 Hz
    const double lowHz = 16.0 * kFs / 1024.0;    // ~689 Hz masker
    const double midHz = 23.0 * kFs / 1024.0;    // ~991 Hz probe
    {
        std::printf ("Test 2: Solutio reduces an isolated resonance and leaves the noise around it\n");
        AthanorDSP::Parameters off, on;
        off.vessel = on.vessel = AthanorDSP::Vessel::mix;
        on.solve = 1.0f;
        const int total = 3 * 44100;
        auto g = sum ({ noise (0.05), sine (toneHz, 0.04) });
        const auto a = runChain (g, total, off), b = runChain (g, total, on);

        const double cut = toneDb (a, total, toneHz) - toneDb (b, total, toneHz);
        const double noiseChange = bandDb (b, total, 5000, 9000) - bandDb (a, total, 5000, 9000);
        check (finite (b), "output contains no NaN/Inf");
        check (cut >= 6.0, "3 kHz resonance reduced by at least 6 dB (measured " + num (cut) + " dB)");
        check (std::abs (noiseChange) <= 1.0, "noise from 5 to 9 kHz changed by under 1 dB (measured " + num (noiseChange) + " dB)");
    }

    {
        std::printf ("Test 3: Solutio is masking-aware: a louder neighbour below shields a peak above it\n");
        AthanorDSP::Parameters off, on;
        off.vessel = on.vessel = AthanorDSP::Vessel::mix;
        on.solve = 1.0f;
        const int total = 3 * 44100;

        auto isolated = sum ({ noise (0.02), sine (midHz, 0.02) });
        auto masked = sum ({ noise (0.02), sine (midHz, 0.02), sine (lowHz, 0.5) });
        const auto ia = runChain (isolated, total, off), ib = runChain (isolated, total, on);
        const auto ma = runChain (masked, total, off), mb = runChain (masked, total, on);

        const double cutIsolated = toneDb (ia, total, midHz) - toneDb (ib, total, midHz);
        const double cutMasked = toneDb (ma, total, midHz) - toneDb (mb, total, midHz);
        check (cutIsolated >= 4.0, "the 1 kHz probe alone is reduced (measured " + num (cutIsolated) + " dB)");
        check (cutMasked <= cutIsolated - 3.0, "with a strong 700 Hz masker the same probe is reduced at least 3 dB less (measured " + num (cutMasked) + " dB)");
    }

    // --- Calcinatio --------------------------------------------------------------
    {
        std::printf ("Test 4: the gate lowers the noise floor between phrases and leaves phrases alone\n");
        const int total = 12 * 44100;
        // 0.4 s phrases of broadband signal every second over a constant -55 dB floor.
        Generator phrase = [bed = noise (0.003, 5), loud = noise (0.3, 9)] (int n)
        {
            const double t = std::fmod (n / kFs, 1.0);
            return bed (n) + (t < 0.4 ? loud (n) : 0.0f);
        };

        auto runGate = [&] (float amount)
        {
            AutoGate gate;
            gate.prepare (kFs, 2);
            gate.setAmount (amount);
            return run (phrase, total, 512, [&] (juce::AudioBuffer<float>& b) { gate.process (b); });
        };

        const auto dry = runGate (0.0f), wet = runGate (1.0f);
        // Last two seconds: gaps are 0.6 s to 1.0 s of each second, phrases 0.0 s to 0.4 s.
        double gapDelta = 0, phraseDelta = 0;
        for (int sec = 10; sec < 12; ++sec)
        {
            const int s = sec * 44100;
            gapDelta += rmsDb (wet, s + (int) (0.7 * kFs), s + (int) (0.95 * kFs)) - rmsDb (dry, s + (int) (0.7 * kFs), s + (int) (0.95 * kFs));
            phraseDelta += rmsDb (wet, s + (int) (0.1 * kFs), s + (int) (0.35 * kFs)) - rmsDb (dry, s + (int) (0.1 * kFs), s + (int) (0.35 * kFs));
        }
        gapDelta /= 2; phraseDelta /= 2;
        check (finite (wet), "output contains no NaN/Inf");
        check (gapDelta <= -5.0, "gaps are lowered by at least 5 dB (measured " + num (gapDelta) + " dB)");
        check (std::abs (phraseDelta) <= 0.5, "phrases change by under 0.5 dB (measured " + num (phraseDelta) + " dB)");
    }

    // --- Conjunctio --------------------------------------------------------------
    {
        std::printf ("Test 5: the golden-ratio cascade recovers quickly from a blip and slowly from sustained loudness\n");
        auto trace = [&] (double burstSeconds)
        {
            PhiCascade cascade;
            cascade.prepare (kFs);
            const int total = 6 * 44100, burstStart = 44100, burstEnd = burstStart + (int) (burstSeconds * kFs);
            std::vector<float> out;
            for (int n = 0; n < total; ++n)
                out.push_back (cascade.process (n >= burstStart && n < burstEnd ? 6.0f : 0.0f));

            float peak = 0;
            for (float v : out) peak = juce::jmax (peak, v);
            int t90 = -1;
            for (int n = burstEnd; n < total; ++n)
                if (out[(size_t) n] < 0.1f * peak) { t90 = n - burstEnd; break; }
            return std::make_pair (peak, t90 < 0 ? 1.0e9 : t90 / kFs);
        };

        const auto brief = trace (0.03), sustained = trace (2.0);
        check (brief.first >= 4.0f && sustained.first >= 5.5f, "both bursts are compressed (" + num (brief.first) + " dB, " + num (sustained.first) + " dB)");
        check (brief.second <= 0.25, "recovery after a 30 ms blip takes under 250 ms (measured " + num (brief.second) + " s)");
        check (sustained.second >= 3.0 * brief.second, "recovery after 2 s of loudness takes at least three times as long (" + num (sustained.second) + " s vs " + num (brief.second) + " s)");
    }

    {
        std::printf ("Test 6: the leveller narrows the gap between a quiet and a loud passage\n");
        const int segment = 14 * 44100, total = 2 * segment;
        Generator g = [q = noise (0.01, 3), l = noise (0.15, 4), segment] (int n) { return n < segment ? q (n) : l (n); };

        AthanorDSP::Parameters off, on;
        off.vessel = on.vessel = AthanorDSP::Vessel::mix;
        on.coagula = 1.0f;
        const auto a = runChain (g, total, off), b = runChain (g, total, on);
        const double gapIn = rmsDb (a, total - 3 * 44100, total) - rmsDb (a, segment - 3 * 44100, segment);
        const double gapOut = rmsDb (b, total - 3 * 44100, total) - rmsDb (b, segment - 3 * 44100, segment);
        check (finite (b), "output contains no NaN/Inf");
        check (gapOut <= 0.6 * gapIn, "level gap reduced from " + num (gapIn) + " dB to " + num (gapOut) + " dB");
    }

    // --- Fermentatio -------------------------------------------------------------
    {
        std::printf ("Test 7: Fermentatio adds even and odd harmonics with unity small-signal gain\n");
        const int total = 2 * 44100;
        auto run1 = [&] (const Generator& g, float amount)
        {
            Ferment f;
            f.prepare (kFs, 2);
            f.setAmount (amount);
            return run (g, total, 512, [&] (juce::AudioBuffer<float>& b) { f.process (b); });
        };

        const double f0 = 1000.0;
        const auto loud = run1 (sine (f0, 0.5), 1.0f);
        const double fund = toneDb (loud, total, f0);
        const double h2 = toneDb (loud, total, 2 * f0) - fund, h3 = toneDb (loud, total, 3 * f0) - fund;

        double mean = 0;
        for (int i = total - 20000; i < total; ++i) mean += loud[(size_t) i];
        mean /= 20000;

        const auto small = run1 (sine (f0, 0.005), 1.0f), smallRef = run1 (sine (f0, 0.005), 0.0f);
        const double smallGain = toneDb (small, total, f0) - toneDb (smallRef, total, f0);

        Ferment probe;
        probe.prepare (kFs, 2);
        const int delay = probe.getLatencySamples();
        const auto zero = run1 (noise (0.4), 0.0f), ref = run (noise (0.4), total, 512, [] (juce::AudioBuffer<float>&) {});
        double maxDiff = 0;
        for (size_t i = (size_t) delay; i < zero.size(); ++i) maxDiff = juce::jmax (maxDiff, (double) std::abs (zero[i] - ref[i - (size_t) delay]));

        // Harmonics above Nyquist must be removed rather than folded back: a 9 kHz tone's 3rd
        // harmonic (27 kHz) would alias to 17.1 kHz at 44.1 kHz.
        const auto hot = run1 (sine (9000.0, 0.8), 1.0f);
        const double alias = toneDb (hot, total, 17100.0) - toneDb (hot, total, 9000.0);

        check (finite (loud), "output contains no NaN/Inf");
        check (h2 > -45.0 && h2 < -10.0, "2nd harmonic present (" + num (h2) + " dB re fundamental)");
        check (h3 > -45.0 && h3 < -5.0, "3rd harmonic present (" + num (h3) + " dB re fundamental)");
        check (std::abs (mean) <= 2.0e-3, "no DC offset (mean " + num (mean) + ")");
        check (std::abs (smallGain) <= 0.3, "small-signal gain is unity (" + num (smallGain) + " dB)");
        check (maxDiff == 0.0, "amount 0 returns the input exactly, delayed by " + std::to_string (delay) + " samples");
        check (alias <= -55.0, "aliased 3rd harmonic stays below -55 dB re the 9 kHz tone (measured " + num (alias) + " dB)");
    }

    // --- Distillatio -------------------------------------------------------------
    {
        std::printf ("Test 8: Distillatio lifts quiet high-frequency detail and leaves loud highs alone\n");
        const int total = 3 * 44100;
        auto run1 = [&] (const Generator& g, float amount)
        {
            DynamicAir a;
            a.prepare (kFs, 2);
            a.setAmount (amount);
            return run (g, total, 512, [&] (juce::AudioBuffer<float>& b) { a.process (b); });
        };
        const double hz = 10000.0;
        const double quiet = toneDb (run1 (sine (hz, 0.003), 1.0f), total, hz) - toneDb (run1 (sine (hz, 0.003), 0.0f), total, hz);
        const double loud = toneDb (run1 (sine (hz, 0.5), 1.0f), total, hz) - toneDb (run1 (sine (hz, 0.5), 0.0f), total, hz);
        check (quiet >= 2.5, "quiet 10 kHz tone raised by at least 2.5 dB (measured " + num (quiet) + " dB)");
        check (loud <= 0.5, "loud 10 kHz tone raised by at most 0.5 dB (measured " + num (loud) + " dB)");
    }

    // --- Whole chain -------------------------------------------------------------
    {
        std::printf ("Test 9: the full chain stays finite, under the ceiling, and independent of block size\n");
        const int total = 8 * 44100;
        auto g = sum ({ noise (0.4, 7), sine (180.0, 0.5), sine (toneHz, 0.3) });
        const double ceiling = juce::Decibels::decibelsToGain (AthanorDSP::kCeilingDb);

        bool allFinite = true;
        double worstPeak = 0;
        for (float s : { 0.0f, 0.5f, 1.0f })
            for (float c : { 0.0f, 0.5f, 1.0f })
                for (auto v : { AthanorDSP::Vessel::voice, AthanorDSP::Vessel::mix })
                {
                    AthanorDSP::Parameters p;
                    p.solve = s; p.coagula = c; p.vessel = v; p.space = c; p.grit = c;
                    const auto out = runChain (g, total, p);
                    allFinite = allFinite && finite (out);
                    for (float x : out) worstPeak = juce::jmax (worstPeak, (double) std::abs (x));
                }
        check (allFinite, "every macro combination is finite");
        check (worstPeak <= ceiling * 1.01, "peak stays at or under the -1 dB ceiling (measured " + num (worstPeak) + ", ceiling " + num (ceiling) + ")");

        AthanorDSP::Parameters p;
        p.solve = 0.7f; p.coagula = 0.7f; p.space = 0.7f;
        const auto small = runChain (g, 3 * 44100, p, 64), large = runChain (g, 3 * 44100, p, 1000);
        double maxDiff = 0;
        for (size_t i = 0; i < small.size(); ++i) maxDiff = juce::jmax (maxDiff, (double) std::abs (small[i] - large[i]));
        check (maxDiff <= 1.0e-6, "64-sample and 1000-sample blocks give identical output (max diff " + num (maxDiff) + ")");
    }

    {
        std::printf ("Test 10: a mono buffer is processed\n");
        AthanorDSP dsp;
        dsp.prepare (kFs, 512, 1);
        AthanorDSP::Parameters p;
        p.solve = 1.0f; p.coagula = 1.0f;
        dsp.setParameters (p);
        const auto out = run (noise (0.2), 44100, 512, [&] (juce::AudioBuffer<float>& b) { dsp.processBlock (b); }, 1);
        check (finite (out), "output contains no NaN/Inf");
        check (rmsDb (out, 30000, 44100) > -60.0, "mono output is not silent");
    }

    {
        std::printf ("Test 11: the chain behaves at 48 kHz and 96 kHz\n");
        for (double fs : { 48000.0, 96000.0 })
        {
            const std::string tag = std::to_string ((int) fs) + " Hz: ";
            const int total = (int) (3 * fs);
            int latency = 0;
            const auto in = run (noise (0.3), total, 512, [] (juce::AudioBuffer<float>&) {});
            const auto out = runChain (noise (0.3), total, {}, 512, &latency, fs);
            double maxDiff = 0;
            for (int i = latency; i < total; ++i)
                maxDiff = juce::jmax (maxDiff, (double) std::abs (out[(size_t) i] - in[(size_t) (i - latency)]));
            check (maxDiff <= 1.0e-4, tag + "zero is transparent apart from latency (max diff " + num (maxDiff) + ")");

            AthanorDSP::Parameters off, on;
            off.vessel = on.vessel = AthanorDSP::Vessel::mix;
            on.solve = 1.0f;
            const double tone = 70.0 * fs / 1024.0;
            auto g = sum ({ noise (0.05), sine (tone, 0.04, fs) });
            const auto a = runChain (g, total, off, 512, nullptr, fs), b = runChain (g, total, on, 512, nullptr, fs);
            const double cut = toneDb (a, total, tone, fs) - toneDb (b, total, tone, fs);
            check (finite (b), tag + "output contains no NaN/Inf");
            check (cut >= 6.0, tag + "resonance reduced by at least 6 dB (measured " + num (cut) + " dB)");

            AthanorDSP::Parameters full;
            full.solve = full.coagula = 1.0f;
            const auto loud = runChain (sum ({ noise (0.4, 7), sine (180.0, 0.5, fs) }), total, full, 512, nullptr, fs);
            double peak = 0;
            for (float x : loud) peak = juce::jmax (peak, (double) std::abs (x));
            check (finite (loud) && peak <= juce::Decibels::decibelsToGain (AthanorDSP::kCeilingDb) * 1.01, tag + "full chain finite and under the ceiling");
        }
    }

    {
        std::printf ("Test 12: NaN and infinite input samples are treated as silence, absurdly large ones stay harmless\n");
        AthanorDSP::Parameters p;
        p.solve = 0.6f; p.coagula = 0.6f;
        const int total = 3 * 44100, at = 30000;
        const auto g = noise (0.2);
        const auto expected = runChain ([&] (int i) { return i == at ? 0.0f : g (i); }, total, p);
        for (const float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                                 -std::numeric_limits<float>::infinity() })
        {
            const auto out = runChain ([&] (int i) { return i == at ? bad : g (i); }, total, p);
            const std::string tag = std::to_string (bad) + " sample: ";
            check (finite (out), tag + "output stays finite");
            check (out == expected, tag + "output equals that of a zero sample");
        }
        double peak = 0;
        for (const auto& [big, label] : { std::pair { 1.0e30f, "+1e30" }, std::pair { -3.0e38f, "-3e38" } })
        {
            const auto out = runChain ([&] (int i) { return i == at ? big : g (i); }, total, p);
            for (float x : out) peak = juce::jmax (peak, (double) std::abs (x));
            check (finite (out), std::string ("a ") + label + " sample leaves the output finite");
        }
        check (peak <= juce::Decibels::decibelsToGain (AthanorDSP::kCeilingDb) * 1.01, "and the limiter still holds the ceiling (peak " + num (peak) + ")");
    }

    {
        std::printf ("Test 13: the first words at the start and after a pause come out at the settled level\n");
        AthanorDSP::Parameters p;
        p.vessel = AthanorDSP::Vessel::mix;
        for (const float amount : { 0.3f, 1.0f })
        {
            p.coagula = amount;
            const int fs = 44100, total = 12 * fs, second = 8 * fs;
            const auto tone = sine (220.0, 0.2);
            const auto g = [&] (int i) { return (i < 3 * fs || i >= second) ? tone (i) : 0.0f; };
            int latency = 0;
            const auto out = runChain (g, total, p, 512, &latency);
            const auto level = [&] (int from, double a, double b)
            { return rmsDb (out, from + latency + (int) (a * fs), from + latency + (int) (b * fs)); };
            const double start = level (0, 0.03, 0.13) - level (0, 2.0, 2.5);
            const double after = level (second, 0.03, 0.13) - level (second, 2.0, 2.5);
            const std::string tag = "coagula " + num (amount) + ": ";
            check (start > -4.0, tag + "onset at the start relative to settled level " + num (start) + " dB");
            check (std::abs (after) < 2.0, tag + "onset after a 5 s pause relative to settled level " + num (after) + " dB");
        }
    }

    {
        std::printf ("Test 14: turning a knob to zero while playing does not step the level\n");
        struct Case { const char* name; AthanorDSP::Vessel vessel; float solve, coagula; Generator signal; float space = 0.0f, grit = 0.0f; };
        const Case cases[] = {
            { "leveller and compressor", AthanorDSP::Vessel::mix, 0.0f, 1.0f, sine (220.0, 0.02) },
            { "air shelf", AthanorDSP::Vessel::mix, 0.0f, 1.0f, sine (10000.0, 0.0008) },
            { "gate", AthanorDSP::Vessel::voice, 1.0f, 0.0f, noise (0.002) },
            { "grit", AthanorDSP::Vessel::mix, 0.0f, 0.0f, sine (220.0, 0.2), 0.0f, 1.0f },
            { "echo and reverb", AthanorDSP::Vessel::mix, 0.0f, 0.0f, sine (220.0, 0.2), 1.0f },
        };
        for (const auto& c : cases)
        {
            AthanorDSP dsp;
            dsp.prepare (kFs, 512, 2);
            AthanorDSP::Parameters p;
            p.vessel = c.vessel; p.solve = c.solve; p.coagula = c.coagula; p.space = c.space; p.grit = c.grit;
            const int total = 14 * 44100, change = 10 * 44100 / 512 * 512;
            std::vector<float> out;
            for (int pos = 0; pos < total; pos += 512)
            {
                if (pos == change)
                    p.solve = p.coagula = p.space = p.grit = 0.0f;
                dsp.setParameters (p);
                juce::AudioBuffer<float> b (2, 512);
                for (int i = 0; i < 512; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                        b.setSample (ch, i, c.signal (pos + i));
                dsp.processBlock (b);
                for (int i = 0; i < 512; ++i)
                    out.push_back (b.getSample (0, i));
            }
            double worst = 0.0;
            for (int i = change; i < change + 2 * 44100; i += 441)
                worst = juce::jmax (worst, std::abs (rmsDb (out, i, i + 441) - rmsDb (out, i - 441, i)));
            const double moved = rmsDb (out, total - 4410, total) - rmsDb (out, change - 4410, change);
            check (c.grit > 0.0f || std::abs (moved) > (c.space > 0.0f ? 0.02 : 2.0), std::string (c.name) + ": the stage was active before the change (" + num (moved) + " dB)");
            check (worst < 1.5, std::string (c.name) + ": largest change between neighbouring 10 ms windows " + num (worst) + " dB");
        }
    }

    {
        std::printf ("Test 15: host bypass delays the input by the reported latency\n");
        AthanorDSP dsp;
        dsp.prepare (kFs, 512, 2);
        AthanorDSP::Parameters p;
        p.coagula = 0.5f;
        dsp.setParameters (p);
        const auto g = noise (0.2);
        const int total = 40 * 512, from = 20 * 512, latency = dsp.getLatencySamples();
        double worst = 0.0;
        for (int pos = 0; pos < total; pos += 512)
        {
            juce::AudioBuffer<float> b (2, 512);
            for (int i = 0; i < 512; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, i, g (pos + i));
            if (pos < from)
            {
                dsp.processBlock (b);
                continue;
            }
            dsp.processBypassed (b);
            for (int i = 0; i < 512; ++i)
                worst = juce::jmax (worst, (double) std::abs (b.getSample (0, i) - g (pos + i - latency)));
        }
        check (worst == 0.0, "bypassed output is the input " + std::to_string (latency) + " samples late (max diff " + num (worst) + ")");
    }

    {
        std::printf ("Test 16: Space ducks its tails under the voice and lets them up in the gap\n");
        const int fs = 44100, total = 9 * fs, stop = 4 * fs;
        const auto tone = sine (220.0, 0.2);
        const auto g = [&] (int i) { return i < stop ? tone (i) : 0.0f; };
        AthanorDSP::Parameters off, on;
        off.vessel = on.vessel = AthanorDSP::Vessel::mix;
        on.space = 1.0f;
        int latency = 0;
        const auto dry = runChain (g, total, off, 512, &latency), wet = runChain (g, total, on);
        std::vector<float> added (dry.size());
        for (size_t i = 0; i < added.size(); ++i) added[i] = wet[i] - dry[i];
        const auto level = [&] (const std::vector<float>& x, double a, double b)
        { return rmsDb (x, stop + latency + (int) (a * fs), stop + latency + (int) (b * fs)); };
        const double during = level (added, -1.0, 0.0), gap = level (added, 0.35, 0.85), voice = level (dry, -1.0, 0.0);
        check (gap > -40.0, "a tail is heard in the gap (" + num (gap) + " dB)");
        check (gap - during > 3.0, "the tail is louder in the gap than under the voice (" + num (gap - during) + " dB)");
        check (voice - during > 18.0, "under the voice it sits well below it (" + num (voice - during) + " dB)");
        check (level (added, 3.5, 4.0) < -55.0, "and dies away (" + num (level (added, 3.5, 4.0)) + " dB after 3.5 s)");
    }

    {
        std::printf ("Test 17: Grit adds odd harmonics at any input level without changing the loudness\n");
        const int total = 3 * 44100;
        const double hz = 82.0 * kFs / 16384.0;
        for (const double amp : { 0.3, 0.03 })
        {
            AthanorDSP::Parameters off;
            off.vessel = AthanorDSP::Vessel::mix;
            const auto clean = runChain (sine (hz, amp), total, off);
            double previous = -200.0;
            for (const float grit : { 0.25f, 1.0f })
            {
                auto on = off;
                on.grit = grit;
                const auto out = runChain (sine (hz, amp), total, on);
                const double third = toneDb (out, total, 3.0 * hz) - toneDb (out, total, hz);
                const double change = rmsDb (out, 44100, total) - rmsDb (clean, 44100, total);
                const std::string tag = "grit " + num (grit) + " at amplitude " + num (amp) + ": ";
                check (third > -40.0 && third > previous + 3.0, tag + "third harmonic " + num (third) + " dB below the note");
                check (std::abs (change) < 1.0, tag + "loudness changes by " + num (change) + " dB");
                previous = third;
            }
        }
    }

    {
        std::printf ("Test 18: the dynamic EQ cuts a band that jumps out, and leaves steady sound alone\n");
        const int fs = 44100, total = 8 * fs, from = 5 * fs, to = from + fs / 2;
        const auto eq = [&] (const Generator& g, float amount)
        {
            AutoEq stage;
            stage.prepare (kFs, 2);
            stage.setAmount (amount);
            return run (g, total, 512, [&] (juce::AudioBuffer<float>& b) { stage.process (b); });
        };
        for (const double hz : { 160.0, 450.0, 3500.0 })
            for (const double scale : { 1.0, 0.1 })
            {
                const auto quiet = sine (hz, 0.02 * scale), loud = sine (hz, 0.2 * scale);
                const auto other = sine (1100.0, 0.05 * scale);
                const Generator g = [&] (int i) { return other (i) + ((i >= from && i < to) ? loud (i) : quiet (i)); };
                const auto in = eq (g, 0.0f), out = eq (g, 1.0f);
                const double burst = rmsDb (out, from + fs / 20, to) - rmsDb (in, from + fs / 20, to);
                const double steady = rmsDb (out, 7 * fs, total) - rmsDb (in, 7 * fs, total);
                const double beside = toneDb (out, to, 1100.0) - toneDb (in, to, 1100.0);
                const std::string tag = std::to_string ((int) hz) + " Hz, level x" + num (scale) + ": ";
                check (burst < -3.0, tag + "the jump is turned down (" + num (burst) + " dB)");
                check (std::abs (steady) < 0.5, tag + "steady sound is left alone (" + num (steady) + " dB)");
                check (beside > -1.5, tag + "a tone elsewhere keeps its level (" + num (beside) + " dB)");
            }
        const auto g = sum ({ noise (0.2), sine (450.0, 0.2) });
        check (eq (g, 0.0f) == run (g, total, 512, [] (juce::AudioBuffer<float>&) {}), "at zero it is exactly transparent");
    }

    std::printf ("\n%s\n", failures == 0 ? "All tests passed." : "SOME TESTS FAILED.");
    return failures == 0 ? 0 : 1;
}
