#pragma once

#include <algorithm>
#include <cmath>

// Largest input magnitude accepted, +80 dBFS. Nothing musical is this loud, and squaring it in the
// level detectors and spectral stages stays far from float overflow.
constexpr float kMaxInput = 1.0e4f;

// Every stage keeps recursive state (envelope followers, filters, delay lines, spectral frames), so
// a NaN, an infinity or a value large enough to overflow when squared would circulate there and mute
// the plugin until it is reloaded. Non-finite samples become silence and the rest are limited to
// kMaxInput.
inline void sanitizeInput (float* samples, int count) noexcept
{
    for (int i = 0; i < count; ++i)
        samples[i] = std::isfinite (samples[i]) ? std::clamp (samples[i], -kMaxInput, kMaxInput) : 0.0f;
}
