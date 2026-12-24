// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Game/AiTargetScoreCore.h"
#include <cassert>
#include <limits>
using namespace ExtraUtilities::AiTargetScoreCore;

int main()
{
    const float range = 200.0f * 200.0f;

    // Inside the limits a score is only squared.
    assert(ToEngineScore(50.0, range, 0) == 2500.0f);
    assert(ToEngineScore(-5.0, range, 1) == 0.0f);

    // The search needs score < range, and score <= 4900 for a building.
    assert(ToEngineScore(200.0, range, 0) < range);
    assert(ToEngineScore(1.0e30, range, 1) < range);
    assert(ToEngineScore(60.0 + 120.0, range, 2) == 4900.0f);
    assert(ToEngineScore(60.0, 900.0f, 2) < 900.0f);

    // A pushed-back target still ranks behind a normal one.
    assert(ToEngineScore(60.0 + 120.0, range, 2) > ToEngineScore(65.0, range, 2));

    // No usable limit: stay finite.
    assert(ToEngineScore(1.0e30, std::numeric_limits<float>::infinity(), 0) == FLT_MAX);
    assert(ToEngineScore(10.0, 0.0f, 0) == 100.0f);
    return 0;
}
