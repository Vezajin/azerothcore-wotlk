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

// Game headers before IntegrationTestFixture.h (which pulls in using namespace testing).
#include "CellImpl.h"
#include "GameObject.h"
#include "GameObjectData.h"
#include "ObjectGuid.h"
#include "SmartScript.h"
#include "SmartScriptMgr.h"
#include "IntegrationTestFixture.h"
#include "TestCreature.h"
#include "TestMap.h"
#include "TestPlayer.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include <memory>

namespace
{
    constexpr uint32 CREATURE_ENTRY = 99601;
    constexpr uint32 GAMEOBJECT_ENTRY = 99602;
    constexpr uint32 COUNTER_ID = 1;

    // A game object with an empty template and no database row.
    class SearchGameObject : public GameObject
    {
    public:
        void Init(ObjectGuid::LowType guidLow)
        {
            Object::_Create(guidLow, GAMEOBJECT_ENTRY, HighGuid::GameObject);
            SetEntry(GAMEOBJECT_ENTRY);
            m_goInfo = &_template;
        }

    private:
        GameObjectTemplate _template{};
    };
}

// A creature, a player and a game object stand within reach of the scripted creature.
class SmartScriptSearchTypeTest : public IntegrationTestFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        Me = CreateTestCreature(9601, CREATURE_ENTRY, TEST_FACTION_HOSTILE_TO_ALL);
        Me->SetEntry(CREATURE_ENTRY);
        Grid = static_cast<TestMap*>(Me->GetMap());
        Grid->LoadGridsInRange(Position(100.0f, 100.0f), 100.0f);
        Place<Creature>(Me, 100.0f);
        Other = CreateTestCreature(9602, CREATURE_ENTRY, TEST_FACTION_HOSTILE_TO_ALL);
        Other->SetEntry(CREATURE_ENTRY);
        Place<Creature>(Other, 103.0f);
        Hero = CreateTestPlayer(9603, "Searched");
        Place<Player>(Hero, 104.0f);

        // made here, as object constructors run script hooks that the fixture sets up
        Chest = std::make_unique<SearchGameObject>();
        Chest->Init(9604);
        Chest->SetMap(Grid);
        Place<GameObject>(Chest.get(), 105.0f);

        Script.OnInitialize(Me);
    }

    void TearDown() override
    {
        Me->CleanupCombatState();
        Me->RemoveFromGrid();
        Other->RemoveFromGrid();
        Hero->RemoveFromGrid();
        Chest->RemoveFromGrid();
        Chest->ResetMap();
        Chest.reset();
        IntegrationTestFixture::TearDown();
    }

    template<class T>
    void Place(T* object, float x)
    {
        object->Relocate(x, 100.0f, 0.0f);
        Grid->AddToGrid(object, Cell(x, 100.0f));
    }

    ObjectVector Targets(SMARTAI_TARGETS type, uint32 param1, uint32 param2 = 0, uint32 param3 = 0, uint32 param4 = 0)
    {
        SmartScriptHolder e;
        e.target.type = type;
        e.target.raw.param1 = param1;
        e.target.raw.param2 = param2;
        e.target.raw.param3 = param3;
        e.target.raw.param4 = param4;

        ObjectVector targets;
        Script.GetTargets(targets, e);
        return targets;
    }

    // Runs a proximity event whose action counts that it fired.
    bool Fires(SMART_EVENT type, uint32 param1, uint32 param2, uint32 param3 = 0, uint32 param4 = 0)
    {
        SmartScriptHolder e;
        e.event.type = type;
        e.event.raw.param1 = param1;
        e.event.raw.param2 = param2;
        e.event.raw.param3 = param3;
        e.event.raw.param4 = param4;
        e.action.type = SMART_ACTION_SET_COUNTER;
        e.action.setCounter.counterId = COUNTER_ID;
        e.action.setCounter.value = 1;
        e.action.setCounter.reset = 1;
        e.target.type = SMART_TARGET_NONE;
        e.active = true;

        Script.StoreCounter(COUNTER_ID, 0, 1, 0);
        Script.ProcessEvent(e);
        return Script.GetCounterValue(COUNTER_ID) == 1;
    }

    TestMap* Grid = nullptr;
    TestCreature* Me = nullptr;
    TestCreature* Other = nullptr;
    TestPlayer* Hero = nullptr;
    std::unique_ptr<SearchGameObject> Chest;
    SmartScript Script;
};

TEST_F(SmartScriptSearchTypeTest, CreatureTargetsAreTheOtherCreatures)
{
    EXPECT_THAT(Targets(SMART_TARGET_CREATURE_RANGE, 0, 0, 30), ElementsAre(Other));
    EXPECT_THAT(Targets(SMART_TARGET_CREATURE_DISTANCE, CREATURE_ENTRY, 30), ElementsAre(Other));
}

TEST_F(SmartScriptSearchTypeTest, GameObjectTargetsAreTheGameObjects)
{
    EXPECT_THAT(Targets(SMART_TARGET_GAMEOBJECT_RANGE, 0, 0, 30), ElementsAre(Chest.get()));
    EXPECT_THAT(Targets(SMART_TARGET_GAMEOBJECT_DISTANCE, GAMEOBJECT_ENTRY, 30), ElementsAre(Chest.get()));
}

TEST_F(SmartScriptSearchTypeTest, PlayerTargetsAreThePlayers)
{
    EXPECT_THAT(Targets(SMART_TARGET_PLAYER_RANGE, 0, 30), ElementsAre(Hero));
    EXPECT_THAT(Targets(SMART_TARGET_PLAYER_DISTANCE, 30), ElementsAre(Hero));
    // the search radius is the first parameter, the aura the player must lack
    EXPECT_THAT(Targets(SMART_TARGET_PLAYER_WITH_AURA, 30, 1, 30), ElementsAre(Hero));
}

TEST_F(SmartScriptSearchTypeTest, CombatWithZoneEngagesThePlayers)
{
    Hero->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
    SmartScriptHolder e;
    e.action.type = SMART_ACTION_SET_IN_COMBAT_WITH_ZONE;
    e.target.type = SMART_TARGET_SELF;
    e.target.raw.param3 = 30; // read as the search radius

    Script.ProcessAction(e);

    EXPECT_TRUE(Me->IsInCombatWith(Hero));
    EXPECT_FALSE(Me->IsInCombatWith(Other));
}

TEST_F(SmartScriptSearchTypeTest, SharedOwnerTargetsKeepTheirType)
{
    ObjectGuid const owner = Hero->GetGUID();
    Me->SetGuidValue(UNIT_FIELD_SUMMONEDBY, owner);
    Other->SetGuidValue(UNIT_FIELD_SUMMONEDBY, owner);
    Chest->SetGuidValue(OBJECT_FIELD_CREATED_BY, owner);

    EXPECT_THAT(Targets(SMART_TARGET_SHARED_OWNER_ENTITIES, 1, 0, 30), ElementsAre(Other));
    EXPECT_THAT(Targets(SMART_TARGET_SHARED_OWNER_ENTITIES, 2, 0, 30), ElementsAre(Chest.get()));
}

TEST_F(SmartScriptSearchTypeTest, ProximityEventsCountTheirType)
{
    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_PLAYERS, 1, 30));
    EXPECT_FALSE(Fires(SMART_EVENT_NEAR_PLAYERS, 2, 30));
    // creatures include the scripted one
    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_UNIT, 0, CREATURE_ENTRY, 2, 30));
    EXPECT_FALSE(Fires(SMART_EVENT_NEAR_UNIT, 0, CREATURE_ENTRY, 3, 30));
    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_UNIT, 1, GAMEOBJECT_ENTRY, 1, 30));
    EXPECT_FALSE(Fires(SMART_EVENT_NEAR_UNIT, 1, GAMEOBJECT_ENTRY, 2, 30));
}

// With nobody of the type near, the scripted creature still finds itself, which lets these events fire.
TEST_F(SmartScriptSearchTypeTest, EventsWithoutAMinimumFireWithNobodyNear)
{
    Hero->Relocate(1000.0f, 1000.0f, 0.0f);

    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_PLAYERS, 0, 2));
    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_UNIT, 1, GAMEOBJECT_ENTRY, 0, 1));
    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_PLAYERS_NEGATION, 1, 2));
    EXPECT_TRUE(Fires(SMART_EVENT_NEAR_UNIT_NEGATION, 1, GAMEOBJECT_ENTRY, 1, 1));
    EXPECT_FALSE(Fires(SMART_EVENT_NEAR_PLAYERS, 1, 2));
}
