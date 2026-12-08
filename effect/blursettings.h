// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace GlassMaterials {

inline constexpr int maxBlurStrength = 20;

struct BlurSettings {
    int levels;
    float offset;
    int repaintPadding;
};

inline BlurSettings blurSettings(float strength)
{
    if (strength <= 0) return {};
    static constexpr std::array<BlurSettings, maxBlurStrength> presets = [] {
        struct Level { int steps; float low, high; int padding; };
        constexpr std::array levels{Level{2, .5, 1, 10}, Level{2, 1, 1.5, 20},
            Level{4, 1, 2.5, 50}, Level{7, 1.5, 4, 150}, Level{5, 2.5, 5, 400}};
        std::array<BlurSettings, maxBlurStrength> result{};
        size_t index = 0;
        int level = 0;
        for (const auto &setting : levels) {
            ++level;
            for (int step = 1; step <= setting.steps; ++step) {
                result[index++] = {level, std::lerp(setting.low, setting.high, float(step) / setting.steps), setting.padding};
            }
        }
        return result;
    }();
    const float index = std::clamp(strength - 1, 0.f, float(maxBlurStrength - 1));
    const int lower = int(index);
    const int upper = std::min(lower + 1, maxBlurStrength - 1);
    auto result = presets[upper];
    result.offset = std::lerp(presets[lower].offset, result.offset, index - lower) * std::min(strength, 1.f);
    return result;
}

}
