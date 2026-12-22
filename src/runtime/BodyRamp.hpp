#pragma once

namespace GmiBodyRamp {
    template <typename T>
    constexpr T sceneRamp(T game, T base) {
        return game ? game : base;
    }

    // Preserve a live game assignment. Only our temporary substitute follows the donor.
    template <typename T>
    constexpr T choose(T current, T substitute, T original, T sameActor) {
        if (current && current != substitute) return current;
        if (original && original != substitute) return original;
        return sameActor ? sameActor : current;
    }
}
