/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Position.h"
#include "Transport.h"
#include <cmath>
#include <gtest/gtest.h>

// 2 yards, as the unit visibility settings give it: squared
static constexpr float RequiredMoveDistSq = 4.0f;

TEST(MotionTransportVisibilityTest, NoPassBelowTheDistance)
{
    Position const last(100.0f, 200.0f, 0.0f, 1.0f);

    EXPECT_FALSE(MotionTransport::IsPassengerVisibilityDue(last, last, RequiredMoveDistSq));
    EXPECT_FALSE(MotionTransport::IsPassengerVisibilityDue(last, Position(101.9f, 200.0f, 0.0f, 1.0f),
        RequiredMoveDistSq));
}

TEST(MotionTransportVisibilityTest, PassAtTheDistance)
{
    Position const last(100.0f, 200.0f, 0.0f, 1.0f);

    EXPECT_TRUE(MotionTransport::IsPassengerVisibilityDue(last, Position(102.0f, 200.0f, 0.0f, 1.0f),
        RequiredMoveDistSq));
}

TEST(MotionTransportVisibilityTest, PassAfterATeleport)
{
    Position const last(100.0f, 200.0f, 0.0f, 1.0f);

    EXPECT_TRUE(MotionTransport::IsPassengerVisibilityDue(last, Position(-4000.0f, 1500.0f, 0.0f, 1.0f),
        RequiredMoveDistSq));
}

TEST(MotionTransportVisibilityTest, TurningCountsAsMovement)
{
    Position const last(100.0f, 200.0f, 0.0f, 1.0f);

    // 0.1 radians swing an object 40 yards off the center by 4 yards
    EXPECT_TRUE(MotionTransport::IsPassengerVisibilityDue(last, Position(100.0f, 200.0f, 0.0f, 1.1f),
        RequiredMoveDistSq));
}

TEST(MotionTransportVisibilityTest, TurningPastNorthIsASmallTurn)
{
    Position const last(100.0f, 200.0f, 0.0f, 2.0f * static_cast<float>(M_PI) - 0.01f);

    EXPECT_FALSE(MotionTransport::IsPassengerVisibilityDue(last, Position(100.0f, 200.0f, 0.0f, 0.01f),
        RequiredMoveDistSq));
}
