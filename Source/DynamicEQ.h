#pragma once
/*
    DynamicEQ.h  -  JUCE implementations of:
      1. ISO-226-style loudness-tracking shelves  (LoudnessShelves, TPT/Simper SVF shelves)
      2. Narrowband spectral dynamic EQ            (NarrowbandDynamicEQ, TPT SVF bell)
      3. Linear-phase FFT dynamic EQ               (LinearPhaseDynamicEQ, zero-padded, aliasing-free)

    All processors are MONO. Create one instance per channel.

    Usage (per channel, in prepareToPlay / processBlock):
        shelves.prepare (fs);  shelves.setCalibration (85.0);  shelves.setMasterGainDb (-30.0);
        for (n...) data[n] = shelves.processSample (data[n]);

    LinearPhaseDynamicEQ: pick the FFT size with recommendedFftSize(); narrow LF bands need a LOT
    of latency (see notes on that class). For low-latency narrowband work use NarrowbandDynamicEQ.
*/

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace dyneq
{
//==============================================================================
// Helpers
inline double dbToLin (double dB) noexcept            { return std::pow (10.0, dB * 0.05); }
inline double linToDb (double x) noexcept             { return 20.0 * std::log10 (x + 1.0e-7); }
inline double onePoleAlpha (double fs, double tau) noexcept { return 1.0 - std::exp (-1.0 / (fs * tau)); }

//==============================================================================
// Direct-form II transposed biquad (double precision)
struct Biquad
{
    struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    Coeffs c;
    double z1 = 0, z2 = 0;

    void reset() noexcept { z1 = z2 = 0; }

    double process (double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

// RBJ shelves, Q form: alpha = sin(w0) / (2Q). (The earlier sqrt(...(1/Q-1)...) form is the
// cookbook's SLOPE form; fed a Q > 1 it went negative under the sqrt -> NaN.)
// Static-coefficient use only. For modulated gains use TptShelf below.
inline Biquad::Coeffs makeLowShelf (double fc, double gainDb, double Q, double fs)
{
    const double A  = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * fc / fs;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * Q);
    const double tsa = 2.0 * std::sqrt (A) * alpha;

    const double a0 = (A + 1) + (A - 1) * cw + tsa;
    Biquad::Coeffs c;
    c.b0 =  A * ((A + 1) - (A - 1) * cw + tsa) / a0;
    c.b1 =  2.0 * A * ((A - 1) - (A + 1) * cw) / a0;
    c.b2 =  A * ((A + 1) - (A - 1) * cw - tsa) / a0;
    c.a1 = -2.0 * ((A - 1) + (A + 1) * cw) / a0;
    c.a2 =  ((A + 1) + (A - 1) * cw - tsa) / a0;
    return c;
}

inline Biquad::Coeffs makeHighShelf (double fc, double gainDb, double Q, double fs)
{
    const double A  = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * fc / fs;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * Q);
    const double tsa = 2.0 * std::sqrt (A) * alpha;

    const double a0 = (A + 1) - (A - 1) * cw + tsa;
    Biquad::Coeffs c;
    c.b0 =  A * ((A + 1) + (A - 1) * cw + tsa) / a0;
    c.b1 = -2.0 * A * ((A - 1) + (A + 1) * cw) / a0;
    c.b2 =  A * ((A + 1) + (A - 1) * cw - tsa) / a0;
    c.a1 =  2.0 * ((A - 1) - (A + 1) * cw) / a0;
    c.a2 =  ((A + 1) - (A - 1) * cw - tsa) / a0;
    return c;
}

// Constant 0 dB peak-gain band-pass (RBJ)
inline Biquad::Coeffs makeBandPass (double f0, double Q, double fs)
{
    const double w0 = juce::MathConstants<double>::twoPi * f0 / fs;
    const double alpha = std::sin (w0) / (2.0 * Q);
    const double a0 = 1.0 + alpha;
    Biquad::Coeffs c;
    c.b0 =  alpha / a0;
    c.b1 =  0.0;
    c.b2 = -alpha / a0;
    c.a1 = -2.0 * std::cos (w0) / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

// ITU-R BS.1770 K-weighting stages, derived for arbitrary fs
inline Biquad::Coeffs makeKWeightStage1 (double fs)   // high-shelf "head" filter
{
    const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
    const double K  = std::tan (juce::MathConstants<double>::pi * f0 / fs);
    const double Vh = std::pow (10.0, G / 20.0);
    const double Vb = std::pow (Vh, 0.4996667741545416);
    const double a0 = 1.0 + K / Q + K * K;

    Biquad::Coeffs c;
    c.b0 = (Vh + Vb * K / Q + K * K) / a0;
    c.b1 = 2.0 * (K * K - Vh) / a0;
    c.b2 = (Vh - Vb * K / Q + K * K) / a0;
    c.a1 = 2.0 * (K * K - 1.0) / a0;
    c.a2 = (1.0 - K / Q + K * K) / a0;
    return c;
}

inline Biquad::Coeffs makeKWeightStage2 (double fs)   // RLB high-pass
{
    const double f0 = 38.13547087602444, Q = 0.5003270373238773;
    const double K  = std::tan (juce::MathConstants<double>::pi * f0 / fs);
    const double a0 = 1.0 + K / Q + K * K;

    Biquad::Coeffs c;
    c.b0 = 1.0;  c.b1 = -2.0;  c.b2 = 1.0;   // BS.1770: unnormalised {1,-2,1}
    c.a1 = 2.0 * (K * K - 1.0) / a0;
    c.a2 = (1.0 - K / Q + K * K) / a0;
    return c;
}

//==============================================================================
// 1A. Program loudness tracker: K-weight -> one-pole energy -> dB
//     Returns dBFS-referenced mean-square (a 0 dBFS sine reads ~ -3 dB), per the spec.
class LoudnessTracker
{
public:
    void prepare (double sampleRate, double tauInt = 0.4)
    {
        k1.c = makeKWeightStage1 (sampleRate);
        k2.c = makeKWeightStage2 (sampleRate);
        k1.reset(); k2.reset();
        alpha  = onePoleAlpha (sampleRate, tauInt);
        energy = 0.0;
    }

    void process (double x) noexcept
    {
        const double z = k2.process (k1.process (x));
        energy = (1.0 - alpha) * energy + alpha * z * z;
    }

    double getDb() const noexcept { return 10.0 * std::log10 (energy + 1.0e-12); }

private:
    Biquad k1, k2;
    double alpha = 0.0, energy = 0.0;
};

//==============================================================================
// TPT / trapezoidal SVF shelf (Simper/Cytomic form). Gain can be modulated every sample;
// state is the integrator memory, so there are no coefficient-step discontinuities.
//   low shelf : g = tan(w)/sqrt(A), m = {1,      k(A-1),   A^2-1}
//   high shelf: g = tan(w)*sqrt(A), m = {A^2, k(1-A)A,   1-A^2}      (A = 10^(G/40), k = 1/Q)
class TptShelf
{
public:
    enum class Type { low, high };

    void prepare (double sampleRate, Type t, double fc, double Q)
    {
        type = t;
        k    = 1.0 / Q;
        tanw = std::tan (juce::MathConstants<double>::pi * fc / sampleRate);
        ic1 = ic2 = 0.0;
        setGainDb (0.0);
    }

    void setGainDb (double gDb) noexcept
    {
        const double A = std::pow (10.0, gDb / 40.0);
        if (type == Type::low)
        {
            g = tanw / std::sqrt (A);
            m0 = 1.0;     m1 = k * (A - 1.0);       m2 = A * A - 1.0;
        }
        else
        {
            g = tanw * std::sqrt (A);
            m0 = A * A;   m1 = k * (1.0 - A) * A;   m2 = 1.0 - A * A;
        }
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    double process (double x) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return m0 * x + m1 * v1 + m2 * v2;
    }

private:
    Type type = Type::low;
    double k = 1.414, tanw = 0.0, g = 0.0, a1 = 1.0, a2 = 0.0, a3 = 0.0, m0 = 1.0, m1 = 0.0, m2 = 0.0;
    double ic1 = 0.0, ic2 = 0.0;
};

//==============================================================================
// 1B/1C. Loudness-compensating low/high shelves
class LoudnessShelves
{
public:
    struct Params
    {
        double Lref = 85.0;                         // reference mix level (dBSPL / phon)
        double betaLF = 0.35, gammaLF = 1.25, maxLF = 18.0;
        double betaHF = 0.10, gammaHF = 1.05, maxHF = 5.0;
        double fcLF = 100.0, fcHF = 7000.0, Q = 0.707;
        double gainSmoothSec = 0.05;                // smoothing of shelf gains
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        tracker.prepare (fs);
        lowShelf.prepare  (fs, TptShelf::Type::low,  params.fcLF, params.Q);
        highShelf.prepare (fs, TptShelf::Type::high, params.fcHF, params.Q);
        gLF.reset (fs, params.gainSmoothSec);
        gHF.reset (fs, params.gainSmoothSec);
        gLF.setCurrentAndTargetValue (0.0);
        gHF.setCurrentAndTargetValue (0.0);
        controlCounter = 0;
    }

    // Lref, betas, gammas and maxima take effect immediately; fc* and Q are read in prepare().
    void setParams (const Params& p) { params = p; }
    void setCalibration (double Lcal) { calibrationDb = Lcal; }  // dBSPL for 0 dBFS 1 kHz sine
    void setMasterGainDb (double g)   { masterGainDb = g; }      // negative = attenuation
    void setXmaxLimitLF (double maxDb) { xmaxLimitDb = maxDb; }  // excursion clamp on LF boost

    // L_eff = L_cal + G_vol + L_prog
    double getEffectiveSpl() const noexcept { return calibrationDb + masterGainDb + tracker.getDb(); }

    static void computeShelfGains (double Leff, const Params& p, double xmaxLimitDb,
                                   double& G_LF, double& G_HF) noexcept
    {
        const double d = std::max (0.0, p.Lref - Leff);
        G_LF = std::min ({ p.maxLF, xmaxLimitDb, p.betaLF * std::pow (d, p.gammaLF) });
        G_HF = std::min (p.maxHF, p.betaHF * std::pow (d, p.gammaHF));
    }

    float processSample (float x) noexcept
    {
        tracker.process ((double) x);

        if (controlCounter-- <= 0)                       // retarget every kControlRate samples
        {
            controlCounter = kControlRate - 1;
            double glf, ghf;
            computeShelfGains (getEffectiveSpl(), params, xmaxLimitDb, glf, ghf);
            gLF.setTargetValue (glf);
            gHF.setTargetValue (ghf);
        }

        // per-sample gain modulation straight into the SVF (no coefficient stepping)
        if (gLF.isSmoothing()) lowShelf.setGainDb  (gLF.getNextValue());
        if (gHF.isSmoothing()) highShelf.setGainDb (gHF.getNextValue());

        return (float) highShelf.process (lowShelf.process ((double) x));
    }

private:
    static constexpr int kControlRate = 32;

    Params params;
    double fs = 44100.0, calibrationDb = 85.0, masterGainDb = 0.0, xmaxLimitDb = 18.0;
    LoudnessTracker tracker;
    TptShelf lowShelf, highShelf;
    juce::SmoothedValue<double> gLF, gHF;
    int controlCounter = 0;
};

//==============================================================================
// 2A. Attack/release peak envelope follower (decoupled ballistics)
class EnvelopeDetector
{
public:
    void prepare (double fs, double attackSec, double releaseSec)
    {
        setTimes (fs, attackSec, releaseSec);
        env = 0.0;
    }

    // Changes the ballistics without disturbing the envelope state.
    void setTimes (double fs, double attackSec, double releaseSec)
    {
        aA = onePoleAlpha (fs, attackSec);
        aR = onePoleAlpha (fs, releaseSec);
    }

    double process (double x) noexcept
    {
        const double v = std::abs (x);
        const double a = (v > env) ? aA : aR;
        env = a * v + (1.0 - a) * env;
        return env;
    }

    double getDb() const noexcept { return linToDb (env); }

private:
    double aA = 0.0, aR = 0.0, env = 0.0;
};

//==============================================================================
// 2B. Soft-knee gain computer. Returns gain in dB (<= 0).
inline double softKneeGainDb (double EdB, double thresholdDb, double ratio, double kneeDb) noexcept
{
    const double dE    = EdB - thresholdDb;
    const double slope = 1.0 - 1.0 / ratio;

    if (kneeDb <= 0.0)
        return dE > 0.0 ? -slope * dE : 0.0;

    if (dE < -0.5 * kneeDb) return 0.0;
    if (dE >  0.5 * kneeDb) return -slope * dE;

    const double t = dE + 0.5 * kneeDb;
    return -(slope / (2.0 * kneeDb)) * t * t;
}

//==============================================================================
// 3. TPT (Zavalishin) SVF dynamic bell. Gain is smoothed per sample; no coefficient crossfade.
class DynamicBellTPT
{
public:
    void prepare (double sampleRate, double smoothSec = 0.007)
    {
        fs = sampleRate;
        lambda = std::exp (-1.0 / (fs * smoothSec));
        s1 = s2 = 0.0;
        Asmooth = 1.0;
    }

    void setFrequencyAndQ (double f0, double Q)
    {
        g = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        R = 1.0 / (2.0 * Q);
        D = 1.0 + 2.0 * R * g + g * g;
    }

    // gDynDb: dynamic gain in dB (negative = cut)
    double process (double x, double gDynDb) noexcept
    {
        const double Alin = dbToLin (gDynDb);
        Asmooth = lambda * Asmooth + (1.0 - lambda) * Alin;

        const double v0 = (x - 2.0 * R * s1 - g * s1 - s2) / D;
        const double v1 = g * v0 + s1;
        const double v2 = g * v1 + s2;

        s1 = g * v0 + v1;
        s2 = g * v1 + v2;

        return x + 2.0 * R * (Asmooth - 1.0) * v1;
    }

private:
    double fs = 44100.0, g = 0.0, R = 0.5, D = 1.0, lambda = 0.0, Asmooth = 1.0, s1 = 0.0, s2 = 0.0;
};

//==============================================================================
// 2 (full chain): BPF sidechain -> envelope -> soft-knee -> TPT bell
class NarrowbandDynamicEQ
{
public:
    struct Params
    {
        double f0 = 120.0, Q = 8.0;
        double thresholdDb = -24.0, ratio = 4.0, kneeDb = 6.0;
        double attackSec = 0.003, releaseSec = 0.1;
    };

    // Resets all filter and envelope state.
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        bpf.reset();
        detector.prepare (fs, params.attackSec, params.releaseSec);
        bell.prepare (fs);
        applyParams();
    }

    // Safe to call while processing: coefficients and ballistics change, state is kept.
    void setParams (const Params& p) { params = p; if (fs > 0) applyParams(); }

    float processSample (float x) noexcept
    {
        const double sc  = bpf.process ((double) x);
        detector.process (sc);
        const double gDyn = softKneeGainDb (detector.getDb(), params.thresholdDb,
                                            params.ratio, params.kneeDb);
        return (float) bell.process ((double) x, gDyn);
    }

private:
    void applyParams()
    {
        bpf.c = makeBandPass (params.f0, params.Q, fs);
        detector.setTimes (fs, params.attackSec, params.releaseSec);
        bell.setFrequencyAndQ (params.f0, params.Q);
    }

    Params params;
    double fs = 0.0;
    Biquad bpf;
    EnvelopeDetector detector;
    DynamicBellTPT bell;
};

//==============================================================================
// 3 (Pattern 2): Linear-phase dynamic EQ, aliasing-free.
//
//   FFT size N. Input window length L = N/2 (periodic Hann, hop L/2 = N/4, COLA, no synthesis
//   window). Per hop the real zero-phase mask H(k) is turned into an FIR: IFFT -> rotate by N/4
//   -> Hann-taper to N/2 taps -> FFT. Linear convolution length L + N/2 - 1 = N - 1 fits the
//   FFT exactly, so there is no circular wrap-around. The FIR is symmetric about N/4, so the
//   response is exactly linear phase.
//
//   Latency = L + N/4 = 3N/4 samples (getLatencySamples()).
//   Frequency resolution is limited by the N/2-tap taper: mainlobe ~ 8*fs/N Hz.
//   Control ballistics run at the hop rate (fs / (N/4)), so attack/release below the hop
//   time are not achievable. This is an offline/mastering-grade design, not a low-latency one.
//   Per-hop cost is 4 FFTs of size N on the audio thread; for big N move processFrame() to a worker.
class LinearPhaseDynamicEQ
{
public:
    struct Params
    {
        double f0 = 120.0, Q = 8.0;
        double thresholdDb = -24.0, ratio = 4.0, kneeDb = 6.0;
        double attackSec = 0.003, releaseSec = 0.1;
    };

    // Smallest power-of-2 N such that the filter resolution (~8 fs / N) is <= the band's FWHM (f0/Q).
    static int recommendedFftSize (double fs, double f0, double Q)
    {
        const double bw = f0 / Q;
        int n = 512;
        while (n < 65536 && 8.0 * fs / n > bw) n *= 2;
        return n;
    }

    void prepare (double sampleRate, int fftSize)
    {
        fs = sampleRate;
        N  = fftSize;                       // power of 2, >= 512
        L  = N / 2;
        Lh = N / 2;
        hop = N / 4;

        order = (int) std::round (std::log2 ((double) N));
        fft = std::make_unique<juce::dsp::FFT> (order);

        inWin.resize ((size_t) L);
        winPow = 0.0;
        for (int i = 0; i < L; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / L); // periodic
            inWin[(size_t) i] = (float) w;
            winPow += w * w;
        }

        taper.resize ((size_t) Lh);
        for (int n = 0; n < Lh; ++n)        // periodic Hann, peak at n = Lh/2 = N/4
            taper[(size_t) n] = (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * n / Lh));

        inFifo.assign ((size_t) L, 0.0f);
        outAccum.assign ((size_t) N, 0.0f);
        frame.assign ((size_t) (2 * N), 0.0f);
        maskBuf.assign ((size_t) (2 * N), 0.0f);
        h2.assign ((size_t) N, 0.0f);
        iw = ir = hopCount = 0;
        envDb = -120.0;
        updateCoeffs();
    }

    // Clears the signal and envelope state without allocating. Call only after prepare().
    void reset() noexcept
    {
        std::fill (inFifo.begin(), inFifo.end(), 0.0f);
        std::fill (outAccum.begin(), outAccum.end(), 0.0f);
        iw = ir = hopCount = 0;
        envDb = -120.0;
    }

    void setParams (const Params& p) { params = p; if (fs > 0) updateCoeffs(); }
    int  getLatencySamples() const noexcept { return L + N / 4; }

    float processSample (float x) noexcept
    {
        const float y = outAccum[(size_t) ir];
        outAccum[(size_t) ir] = 0.0f;
        ir = (ir + 1) % N;

        inFifo[(size_t) iw] = x;
        iw = (iw + 1) % L;

        if (++hopCount >= hop)
        {
            hopCount = 0;
            processFrame();
        }
        return y;
    }

private:
    void updateCoeffs()
    {
        const double frameRate = fs / (double) hop;
        aA = onePoleAlpha (frameRate, params.attackSec);
        aR = onePoleAlpha (frameRate, params.releaseSec);
        k0 = params.f0 * N / fs;
        const double sigmaHz = params.f0 / (params.Q * 2.3548);   // FWHM = f0/Q
        sigmaK = std::max (0.5, sigmaHz * N / fs);
    }

    void processFrame()
    {
        // windowed input, zero-padded to N
        for (int i = 0; i < L; ++i)
            frame[(size_t) i] = inFifo[(size_t) ((iw + i) % L)] * inWin[(size_t) i];   // iw = oldest
        std::fill (frame.begin() + L, frame.end(), 0.0f);

        fft->performRealOnlyForwardTransform (frame.data(), true);

        // sidechain: band mean-square around k0 via Parseval (DC/Nyquist counted once)
        const int kLo = std::max (0, (int) std::floor (k0 - 2.0 * sigmaK));
        const int kHi = std::min (N / 2, (int) std::ceil  (k0 + 2.0 * sigmaK));
        double bandPow = 0.0;
        for (int k = kLo; k <= kHi; ++k)
        {
            const double re = frame[(size_t) (2 * k)], im = frame[(size_t) (2 * k + 1)];
            const double w  = (k == 0 || k == N / 2) ? 1.0 : 2.0;
            bandPow += w * (re * re + im * im);
        }
        const double meanSq = bandPow / ((double) N * winPow);
        const double instDb = 10.0 * std::log10 (meanSq + 1.0e-14);

        const double a = (instDb > envDb) ? aA : aR;
        envDb = a * instDb + (1.0 - a) * envDb;

        const double gLin = dbToLin (softKneeGainDb (envDb, params.thresholdDb,
                                                     params.ratio, params.kneeDb));

        // real zero-phase mask H(k) = 1 - (1-g) exp(-(k-k0)^2 / (2 sigma^2))
        std::fill (maskBuf.begin(), maskBuf.end(), 0.0f);
        for (int k = 0; k <= N / 2; ++k)
        {
            const double d = (k - k0) / sigmaK;
            maskBuf[(size_t) (2 * k)] = (float) (1.0 - (1.0 - gLin) * std::exp (-0.5 * d * d));
        }
        fft->performRealOnlyInverseTransform (maskBuf.data());       // zero-phase h[n], circular

        // rotate by N/4, taper to N/2 taps -> causal linear-phase FIR (delay N/4)
        for (int n = 0; n < Lh; ++n)
            h2[(size_t) n] = maskBuf[(size_t) ((n - N / 4 + N) % N)] * taper[(size_t) n];
        std::fill (h2.begin() + Lh, h2.end(), 0.0f);

        std::fill (maskBuf.begin(), maskBuf.end(), 0.0f);
        std::copy (h2.begin(), h2.end(), maskBuf.begin());
        fft->performRealOnlyForwardTransform (maskBuf.data(), true);

        // complex multiply, bins 0..N/2
        for (int k = 0; k <= N / 2; ++k)
        {
            const float xr = frame[(size_t) (2 * k)],   xi = frame[(size_t) (2 * k + 1)];
            const float hr = maskBuf[(size_t) (2 * k)], hi = maskBuf[(size_t) (2 * k + 1)];
            frame[(size_t) (2 * k)]     = xr * hr - xi * hi;
            frame[(size_t) (2 * k + 1)] = xr * hi + xi * hr;
        }

        fft->performRealOnlyInverseTransform (frame.data());

        // overlap-add; ir points at the frame's first output sample
        for (int i = 0; i < N; ++i)
            outAccum[(size_t) ((ir + i) % N)] += frame[(size_t) i];
    }

    Params params;
    double fs = 0.0, winPow = 1.0, aA = 0.0, aR = 0.0, k0 = 0.0, sigmaK = 1.0, envDb = -120.0;
    int N = 1024, L = 512, Lh = 512, hop = 256, order = 10, iw = 0, ir = 0, hopCount = 0;

    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> inWin, taper, inFifo, outAccum, frame, maskBuf, h2;
};

} // namespace dyneq
