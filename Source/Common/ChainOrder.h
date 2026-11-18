#pragma once

#include <array>
#include <cstdint>
#include <juce_core/juce_core.h>

namespace CrushJoints
{
    enum class Stage : int
    {
        mech = 0,
        filter,
        tube,
        compressor
    };

    constexpr int kNumStages = 4;
    using ChainOrder = std::array<Stage, kNumStages>;

    inline constexpr ChainOrder kDefaultChainOrder {
        Stage::mech,
        Stage::filter,
        Stage::tube,
        Stage::compressor
    };

    inline constexpr const char* stageId(Stage stage) noexcept
    {
        switch (stage)
        {
            case Stage::mech:       return "mech";
            case Stage::filter:     return "filter";
            case Stage::tube:       return "tube";
            case Stage::compressor: return "compressor";
        }

        return "mech";
    }

    inline constexpr const char* stageDisplayName(Stage stage) noexcept
    {
        switch (stage)
        {
            case Stage::mech:       return "MECH";
            case Stage::filter:     return "FILTER";
            case Stage::tube:       return "TUBE";
            case Stage::compressor: return "COMPRESSOR";
        }

        return "MECH";
    }

    inline bool stageFromId(const juce::String& id, Stage& stage) noexcept
    {
        for (int i = 0; i < kNumStages; ++i)
        {
            const auto candidate = static_cast<Stage>(i);

            if (id.equalsIgnoreCase(stageId(candidate)))
            {
                stage = candidate;
                return true;
            }
        }

        return false;
    }

    inline constexpr bool isValidChainOrder(const ChainOrder& order) noexcept
    {
        int seen = 0;

        for (auto stage : order)
        {
            const int index = static_cast<int>(stage);

            if (index < 0 || index >= kNumStages || (seen & (1 << index)) != 0)
                return false;

            seen |= 1 << index;
        }

        return seen == (1 << kNumStages) - 1;
    }

    // Two bits per stage; used to move the order between threads atomically.
    inline constexpr std::uint32_t encodeChainOrder(const ChainOrder& order) noexcept
    {
        return static_cast<std::uint32_t>(static_cast<int>(order[0]))
             | (static_cast<std::uint32_t>(static_cast<int>(order[1])) << 2)
             | (static_cast<std::uint32_t>(static_cast<int>(order[2])) << 4)
             | (static_cast<std::uint32_t>(static_cast<int>(order[3])) << 6);
    }

    inline constexpr ChainOrder decodeChainOrder(std::uint32_t bits) noexcept
    {
        return {
            static_cast<Stage>(bits & 3),
            static_cast<Stage>((bits >> 2) & 3),
            static_cast<Stage>((bits >> 4) & 3),
            static_cast<Stage>((bits >> 6) & 3)
        };
    }
}