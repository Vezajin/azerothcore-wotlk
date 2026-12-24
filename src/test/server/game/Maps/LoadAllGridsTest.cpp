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

// Game headers first: IntegrationTestFixture.h has using namespace testing, whose Field and Optional clash with them
#include "Map.h"
#include "ObjectMgr.h"
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <tuple>
#include <utility>
#include <vector>

namespace
{
class LoadAllGridsTest : public IntegrationTestFixture
{
protected:
    // The map links each new grid in front of the others, so this is the newest first.
    std::vector<std::pair<uint32, uint32>> NewestGridsFirst()
    {
        std::vector<std::pair<uint32, uint32>> grids;
        for (GridReference<MapGridType>* ref = GetTestMap()->getFirst(); ref; ref = ref->next())
            grids.emplace_back(ref->GetSource()->GetX(), ref->GetSource()->GetY());

        return grids;
    }

    uint32 CountLoadedGrids()
    {
        uint32 count = 0;
        for (uint32 x = 0; x < MAX_NUMBER_OF_GRIDS; ++x)
            for (uint32 y = 0; y < MAX_NUMBER_OF_GRIDS; ++y)
                if (GetTestMap()->IsGridLoaded(GridCoord(x, y)))
                    ++count;

        return count;
    }
};
}

TEST_F(LoadAllGridsTest, LoadsEveryGridOnceFromTheHighestCoordinatesDown)
{
    GetTestMap()->LoadAllGrids();

    std::vector<std::pair<uint32, uint32>> expected;
    for (uint32 x = 0; x < MAX_NUMBER_OF_GRIDS; ++x)
        for (uint32 y = 0; y < MAX_NUMBER_OF_GRIDS; ++y)
            expected.emplace_back(x, y);

    EXPECT_EQ(NewestGridsFirst(), expected);
    EXPECT_EQ(GetTestMap()->GetLoadedGridsCount(), uint32(MAX_NUMBER_OF_GRIDS * MAX_NUMBER_OF_GRIDS));
    EXPECT_EQ(CountLoadedGrids(), uint32(MAX_NUMBER_OF_GRIDS * MAX_NUMBER_OF_GRIDS));
}

TEST_F(LoadAllGridsTest, LoadsGridsThatWereAlreadyLoadedOrOnlyCreated)
{
    GetTestMap()->LoadGrid(0.0f, 0.0f);
    // A height query creates the grid at (10, 20) without loading its objects.
    std::ignore = GetTestMap()->GetHeight(21.5f * SIZE_OF_GRIDS, 11.5f * SIZE_OF_GRIDS, 0.0f);
    ASSERT_TRUE(GetTestMap()->IsGridCreated(GridCoord(10, 20)));
    ASSERT_FALSE(GetTestMap()->IsGridLoaded(GridCoord(10, 20)));

    GetTestMap()->LoadAllGrids();

    EXPECT_TRUE(GetTestMap()->IsGridLoaded(GridCoord(10, 20)));
    EXPECT_EQ(GetTestMap()->GetLoadedGridsCount(), uint32(MAX_NUMBER_OF_GRIDS * MAX_NUMBER_OF_GRIDS));
    EXPECT_EQ(CountLoadedGrids(), uint32(MAX_NUMBER_OF_GRIDS * MAX_NUMBER_OF_GRIDS));
}
