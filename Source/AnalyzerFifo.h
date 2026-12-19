#pragma once

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

// Lock-free hand-off of the plugin's output from the audio thread to the editor.
// The audio thread mixes to mono and writes; the editor thread reads. If the
// editor falls behind the audio thread drops samples rather than waiting.
class AnalyzerFifo
{
public:
    void push (const float* left, const float* right, int numSamples) noexcept
    {
        int start1, size1, start2, size2;
        fifo.prepareToWrite (numSamples, start1, size1, start2, size2);

        auto mix = [&] (int dest, int count, int src)
        {
            for (int i = 0; i < count; ++i)
                data[(size_t) (dest + i)] = right != nullptr ? 0.5f * (left[src + i] + right[src + i]) : left[src + i];
        };
        mix (start1, size1, 0);
        mix (start2, size2, size1);

        fifo.finishedWrite (size1 + size2);
    }

    int pull (float* dest, int maxSamples) noexcept
    {
        int start1, size1, start2, size2;
        fifo.prepareToRead (maxSamples, start1, size1, start2, size2);

        std::copy_n (data.begin() + start1, size1, dest);
        std::copy_n (data.begin() + start2, size2, dest + size1);

        fifo.finishedRead (size1 + size2);
        return size1 + size2;
    }

private:
    static constexpr int kSize = 16384;
    juce::AbstractFifo fifo { kSize };
    std::array<float, kSize> data {};
};
