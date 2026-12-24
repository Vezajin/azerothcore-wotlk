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

#include "DatabaseEnv.h"
#include "GameEventMgr.h"
#include "ObjectMgr.h"
#include "PreparedStatement.h"
#include "ScriptDefines/GameEventScript.h"
#include "ScriptMgr.h"
#include "WorldState.h"
// After game headers: IntegrationTestFixture.h pulls in using namespace testing (clashes with Field).
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <memory>
#include <vector>

namespace
{
struct WorldStateWrite
{
    uint32 Statement;
    uint32 Value;
    uint32 Index;

    bool operator==(WorldStateWrite const&) const = default;
};

std::vector<WorldStateWrite> DrainWorldStateWrites()
{
    std::vector<WorldStateWrite> writes;
    while (SQLOperation* op = CharacterDatabase.PopQueuedOperationForTest())
    {
        std::unique_ptr<SQLOperation> owner(op);
        auto* task = dynamic_cast<PreparedStatementTask*>(op);
        if (!task)
            continue;

        PreparedStatementBase const* stmt = task->GetStatementForTest();
        if (stmt->GetIndex() == CHAR_UPD_WORLDSTATE)
            writes.push_back({ stmt->GetIndex(), std::get<uint32>(stmt->GetParameters()[0].data),
                std::get<uint32>(stmt->GetParameters()[1].data) });
        else if (stmt->GetIndex() == CHAR_INS_WORLDSTATE)
            writes.push_back({ stmt->GetIndex(), std::get<uint32>(stmt->GetParameters()[1].data),
                std::get<uint32>(stmt->GetParameters()[0].data) });
    }

    return writes;
}

// Two events that are never in their time window: GameEventData starts at 1 and ends at 0.
class GameEventWorldStateTest : public IntegrationTestFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        ScriptRegistry<GameEventScript>::InitEnabledHooksIfNeeded(GAMEEVENTHOOK_END);
        CharacterDatabase.InitPreparedStatementSizesForTest(MAX_CHARACTERDATABASE_STATEMENTS, 32);

        SavedEvents = Events();
        Events().assign(3, GameEventData());
        DrainWorldStateWrites();
    }

    void TearDown() override
    {
        sWorldState->setWorldState(1, 0);
        sWorldState->setWorldState(2, 0);
        DrainWorldStateWrites();
        Events() = SavedEvents;
        IntegrationTestFixture::TearDown();
    }

    static GameEventMgr::GameEventDataMap& Events()
    {
        return const_cast<GameEventMgr::GameEventDataMap&>(sGameEventMgr->GetEventMap());
    }

    GameEventMgr::GameEventDataMap SavedEvents;
};
}

TEST_F(GameEventWorldStateTest, InactiveEventsWithoutAStoredStateWriteNothing)
{
    sGameEventMgr->Update();

    EXPECT_TRUE(DrainWorldStateWrites().empty());
}

TEST_F(GameEventWorldStateTest, InactiveEventClearsAStoredStateOnce)
{
    sWorldState->setWorldState(2, 12345);
    DrainWorldStateWrites();

    sGameEventMgr->Update();

    EXPECT_EQ(sWorldState->getWorldState(2), 0u);
    EXPECT_EQ(DrainWorldStateWrites(), (std::vector<WorldStateWrite>{ { CHAR_UPD_WORLDSTATE, 0, 2 } }));

    sGameEventMgr->Update();

    EXPECT_TRUE(DrainWorldStateWrites().empty());
}
