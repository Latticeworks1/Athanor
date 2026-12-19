#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

// Echo and reverb that duck under the voice.
//
// The effect is keyed by the signal it is applied to, so it needs no side-chain: while the
// voice is sounding the tails are held down, and they rise into the gaps. The echo is a
// dotted eighth at the host tempo, alternating gently between the two sides; the reverb
// starts 30 ms late so it does not blur consonants. Both are fed through a high-pass to
// keep the low end clear. The level settings are convention-carried, not swept.
// At zero the stage is exactly transparent.
class Space
{
public:
    static constexpr int kMaxBlock = 64;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& line : echo)
            line.assign ((size_t) (2.0 * sr), 0.0f);
        preDelay.assign ((size_t) (0.030 * sr), 0.0f);

        reverb.setSampleRate (sr);
        juce::Reverb::Parameters p;
        p.roomSize = 0.62f;
        p.damping = 0.55f;
        p.wetLevel = 0.35f;
        p.dryLevel = 0.0f;
        p.width = 0.7f;
        reverb.setParameters (p);

        highPass = coefficient (250.0);
        echoTone = coefficient (3500.0);
        envAttack = smoothing (0.005);
        envRelease = smoothing (0.060);
        duckDown = smoothing (0.010);
        duckUp = smoothing (0.150);
        glide = smoothing (0.050);
        referenceDecay = (float) std::pow (10.0, -6.0 / (20.0 * sr));   // 6 dB per second
        reset();
    }

    void reset()
    {
        for (auto& line : echo)
            std::fill (line.begin(), line.end(), 0.0f);
        std::fill (preDelay.begin(), preDelay.end(), 0.0f);
        reverb.reset();
        echoState = {};
        lowState = envelope = reference = 0.0f;
        duckGain = 1.0f;
        level = 0.0f;
        echoPosition = prePosition = 0;
        running = false;
    }

    void setAmount (float newAmount) { amount = juce::jlimit (0.0f, 1.0f, newAmount); }
    void setTempo (double bpm) { tempo = juce::jlimit (60.0, 240.0, bpm); }

    void process (juce::AudioBuffer<float>& buffer)
    {
        if (amount <= 0.0f && level < 1.0e-4f)
        {
            if (running)
                reset();   // so old tails do not return when the knob comes back up
            return;
        }
        running = true;

        for (int start = 0; start < buffer.getNumSamples(); start += kMaxBlock)
            processChunk (buffer, start, juce::jmin (kMaxBlock, buffer.getNumSamples() - start));
    }

private:
    float smoothing (double seconds) const { return (float) std::exp (-1.0 / (seconds * sr)); }
    float coefficient (double hz) const { return (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * hz / sr)); }

    void processChunk (juce::AudioBuffer<float>& buffer, int start, int length)
    {
        float* left = buffer.getWritePointer (0) + start;
        float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + start : nullptr;

        const int size = (int) echo[0].size();
        const int delay = juce::jlimit (1, size - 1, (int) std::round (0.75 * 60.0 / tempo * sr));

        std::array<float, kMaxBlock> wetLeft {}, wetRight {}, echoLeft {}, echoRight {}, gain {};

        for (int n = 0; n < length; ++n)
        {
            const float mono = right != nullptr ? 0.5f * (left[n] + right[n]) : left[n];

            // Ducking: how far the voice is above a threshold that follows its own recent peak.
            const float magnitude = std::abs (mono);
            const float c = magnitude > envelope ? envAttack : envRelease;
            envelope = c * envelope + (1.0f - c) * magnitude;
            reference = juce::jmax (envelope, reference * referenceDecay);

            const float envelopeDb = juce::Decibels::gainToDecibels (envelope, -100.0f);
            const float thresholdDb = juce::jmax (-50.0f, juce::Decibels::gainToDecibels (reference, -100.0f) - 18.0f);
            const float duck = juce::jlimit (0.0f, 1.0f, (envelopeDb - thresholdDb) / 10.0f);
            const float target = juce::Decibels::decibelsToGain (-kDuckDb * duck);
            const float dc = target < duckGain ? duckDown : duckUp;
            duckGain = dc * duckGain + (1.0f - dc) * target;

            level = glide * level + (1.0f - glide) * amount;
            gain[(size_t) n] = level * duckGain;

            lowState += highPass * (mono - lowState);
            const float send = mono - lowState;

            const int readPosition = (echoPosition - delay + size) % size;
            const float fromLeft = echo[0][(size_t) readPosition];
            const float fromRight = echo[1][(size_t) readPosition];
            echoState[0] += echoTone * (fromRight - echoState[0]);
            echoState[1] += echoTone * (fromLeft - echoState[1]);
            echo[0][(size_t) echoPosition] = send + kFeedback * echoState[0];
            echo[1][(size_t) echoPosition] = kFeedback * echoState[1];
            echoPosition = (echoPosition + 1) % size;

            echoLeft[(size_t) n] = 0.8f * fromLeft + 0.2f * fromRight;
            echoRight[(size_t) n] = 0.8f * fromRight + 0.2f * fromLeft;

            wetLeft[(size_t) n] = wetRight[(size_t) n] = preDelay[(size_t) prePosition];
            preDelay[(size_t) prePosition] = send;
            prePosition = (prePosition + 1) % (int) preDelay.size();
        }

        reverb.processStereo (wetLeft.data(), wetRight.data(), length);

        for (int n = 0; n < length; ++n)
        {
            const float l = gain[(size_t) n] * (kEchoLevel * echoLeft[(size_t) n] + wetLeft[(size_t) n]);
            const float r = gain[(size_t) n] * (kEchoLevel * echoRight[(size_t) n] + wetRight[(size_t) n]);
            if (right != nullptr)
            {
                left[n] += l;
                right[n] += r;
            }
            else
            {
                left[n] += 0.5f * (l + r);
            }
        }
    }

    static constexpr float kDuckDb = 14.0f;
    static constexpr float kFeedback = 0.35f;
    static constexpr float kEchoLevel = 0.55f;

    double sr = 44100.0, tempo = 120.0;
    float amount = 0.0f, level = 0.0f;
    bool running = false;

    juce::Reverb reverb;
    std::array<std::vector<float>, 2> echo;
    std::vector<float> preDelay;
    std::array<float, 2> echoState {};
    int echoPosition = 0, prePosition = 0;

    float highPass = 0.0f, echoTone = 0.0f, lowState = 0.0f;
    float envAttack = 0.0f, envRelease = 0.0f, duckDown = 0.0f, duckUp = 0.0f, glide = 0.0f, referenceDecay = 0.0f;
    float envelope = 0.0f, reference = 0.0f, duckGain = 1.0f;
};
