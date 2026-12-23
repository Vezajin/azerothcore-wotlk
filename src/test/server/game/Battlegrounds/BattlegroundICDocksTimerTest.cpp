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

#include "BattlegroundIC.h"
#include "DBCStores.h"
#include "MovementGenerator.h"
#include "ScriptDefines/AllBattlegroundScript.h"
#include "ScriptMgr.h"
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <memory>

namespace
{
constexpr uint32 TEST_CATAPULT_GUID = 9901;
constexpr uint32 TEST_CATAPULT_DISPLAY_ID = 98766;
}

// Drives the real PostUpdateImpl with a destroyed catapult whose respawn is already due
class BattlegroundICDocksTimerTest : public IntegrationTestFixture
{
protected:
    // Respawning needs a movement factory and the model in these stores
    static void SetUpTestSuite()
    {
        if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();

        auto* modelData = new CreatureModelDataEntry{};
        modelData->Id = TEST_CATAPULT_DISPLAY_ID;
        modelData->Scale = 1.0f;
        modelData->CollisionHeight = 2.0f;
        sCreatureModelDataStore.SetEntry(TEST_CATAPULT_DISPLAY_ID, modelData);

        auto* displayInfo = new CreatureDisplayInfoEntry{};
        displayInfo->Displayid = TEST_CATAPULT_DISPLAY_ID;
        displayInfo->ModelId = TEST_CATAPULT_DISPLAY_ID;
        displayInfo->scale = 1.0f;
        sCreatureDisplayInfoStore.SetEntry(TEST_CATAPULT_DISPLAY_ID, displayInfo);
    }

    static void TearDownTestSuite()
    {
        sCreatureDisplayInfoStore.SetEntry(TEST_CATAPULT_DISPLAY_ID, nullptr);
        sCreatureModelDataStore.SetEntry(TEST_CATAPULT_DISPLAY_ID, nullptr);
    }

    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        ScriptRegistry<AllBattlegroundScript>::InitEnabledHooksIfNeeded(ALLBATTLEGROUNDHOOK_END);

        TestBattleground = std::make_unique<BattlegroundIC>();
        TestBattleground->SetBgMap(reinterpret_cast<BattlegroundMap*>(GetTestMap()));
        TestBattleground->SetStatus(STATUS_IN_PROGRESS);
        TestBattleground->doorsClosed = true;

        Catapult = new TestCreature();
        Catapult->ForceInitValues(TEST_CATAPULT_GUID, NPC_CATAPULT);
        Catapult->SetTestMap(GetTestMap());
        Catapult->SetInWorld(true);
        Catapult->SetDisplayId(TEST_CATAPULT_DISPLAY_ID);
        Catapult->SetNativeDisplayId(TEST_CATAPULT_DISPLAY_ID);
        GetTestMap()->GetObjectsStore().Insert<Creature>(Catapult->GetGUID(), Catapult);
        TestBattleground->BgCreatures[BG_IC_NPC_CATAPULT_1_A] = Catapult->GetGUID();
    }

    void TearDown() override
    {
        GetTestMap()->GetObjectsStore().Remove<Creature>(Catapult->GetGUID());
        Catapult->SetInWorld(false);
        delete Catapult;
        // the destructor would otherwise treat the TestMap as a real BattlegroundMap
        TestBattleground->BgCreatures[BG_IC_NPC_CATAPULT_1_A].Clear();
        TestBattleground->SetBgMap(nullptr);
        TestBattleground.reset();
        IntegrationTestFixture::TearDown();
    }

    // bannerTimer is what is left of the node's own banner change countdown
    void HoldDocks(uint32 bannerTimer)
    {
        ICNodePoint& docks = TestBattleground->nodePoint[NODE_TYPE_DOCKS];
        docks.nodeState = NODE_STATE_CONTROLLED_A;
        docks.faction = TEAM_ALLIANCE;
        docks.timer = bannerTimer;
    }

    void DestroyCatapult()
    {
        Catapult->SetAlive(false);
        TestBattleground->respawnMap[Catapult->GetGUID()] = 0;
    }

    bool UpdateRespawnsCatapult(uint32 diff)
    {
        TestBattleground->PostUpdateImpl(diff);
        return Catapult->IsAlive();
    }

    std::unique_ptr<BattlegroundIC> TestBattleground;
    TestCreature* Catapult = nullptr;
};

TEST_F(BattlegroundICDocksTimerTest, HeldDocksCheckVehiclesOncePerInterval)
{
    HoldDocks(BANNER_STATE_CHANGE_TIME);
    DestroyCatapult();

    EXPECT_FALSE(UpdateRespawnsCatapult(DOCKS_UPDATE_TIME - 1));
    EXPECT_TRUE(UpdateRespawnsCatapult(1));

    DestroyCatapult();

    EXPECT_FALSE(UpdateRespawnsCatapult(DOCKS_UPDATE_TIME - 1));
    EXPECT_TRUE(UpdateRespawnsCatapult(1));
}

TEST_F(BattlegroundICDocksTimerTest, ElapsedBannerTimerDoesNotTriggerTheDocksCheck)
{
    HoldDocks(0);
    DestroyCatapult();

    EXPECT_FALSE(UpdateRespawnsCatapult(1));
}
