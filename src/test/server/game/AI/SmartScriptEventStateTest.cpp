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

#include "ConditionMgr.h"
#include "PassiveAI.h"
#include "SmartScript.h"
// last, its "using namespace testing" makes Field ambiguous in the headers above
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <memory>

namespace
{
constexpr uint32 RAN = 1; // emote state the event's action sets
constexpr uint32 COOLDOWN = 5000;

// answers a CONDITION_AI_DATA condition, so every evaluation is counted
class CountingAI : public NullCreatureAI
{
public:
    using NullCreatureAI::NullCreatureAI;

    uint32 GetData(uint32 /*id*/) const override
    {
        ++Evaluations;
        return 0;
    }

    mutable uint32 Evaluations = 0;
};
} // namespace

class SmartScriptEventStateTest : public IntegrationTestFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();

        Owner = std::make_unique<TestCreature>();
        Owner->ForceInitValues(1, 1000);
        Owner->SetTestMap(GetTestMap());
        Owner->SetInWorld(true);
        Owner->SetAlive(true);
        TestAI = std::make_unique<CountingAI>(Owner.get());
        Owner->SetAI(TestAI.get());

        TestCondition.ConditionType = CONDITION_AI_DATA;
        TestCondition.ConditionTarget = 1; // the script's own object
        // every event a script adds here has entry 0, source type creature and id 0
        sConditionMgr->SmartEventConditionStore[{ 0, SMART_SCRIPT_TYPE_CREATURE }][1] = { &TestCondition };

        Script = std::make_unique<SmartScript>();
        Script->OnInitialize(Owner.get());
    }

    void TearDown() override
    {
        sConditionMgr->SmartEventConditionStore.erase({ 0, SMART_SCRIPT_TYPE_CREATURE });
        Script.reset();
        Owner->SetAI(nullptr);
        TestAI.reset();
        Owner.reset();
        IntegrationTestFixture::TearDown();
    }

    void AddEvent(SMART_EVENT event, uint32 flags, uint32 cooldown, uint32 phaseMask,
        SMART_ACTION action = SMART_ACTION_SET_EMOTE_STATE)
    {
        Script->AddEvent(event, flags, cooldown, cooldown, 0, 0, 0, 0, action, RAN, 0, 0, 0, 0, 0,
            SMART_TARGET_SELF, 0, 0, 0, 0, phaseMask);
        Script->OnUpdate(1); // installs the event
    }

    // returns how often the kill event's conditions were evaluated, and checks that it ran if they were
    uint32 Kill()
    {
        Owner->SetEmoteState(EMOTE_ONESHOT_NONE);
        TestAI->Evaluations = 0;
        Script->ProcessEventsFor(SMART_EVENT_KILL, Owner.get());
        EXPECT_EQ(TestAI->Evaluations != 0, Owner->GetUInt32Value(UNIT_NPC_EMOTESTATE) == RAN);
        return TestAI->Evaluations;
    }

    std::unique_ptr<TestCreature> Owner;
    std::unique_ptr<CountingAI> TestAI;
    std::unique_ptr<SmartScript> Script;
    Condition TestCondition;
};

TEST_F(SmartScriptEventStateTest, AnEventOnCooldownDoesNotEvaluateItsConditions)
{
    AddEvent(SMART_EVENT_KILL, 0, COOLDOWN, 0);

    EXPECT_EQ(1u, Kill());
    EXPECT_EQ(0u, Kill());

    Script->OnUpdate(COOLDOWN + 1);
    EXPECT_EQ(1u, Kill());
}

TEST_F(SmartScriptEventStateTest, AnEventThatAlreadyRanDoesNotEvaluateItsConditions)
{
    AddEvent(SMART_EVENT_KILL, SMART_EVENT_FLAG_NOT_REPEATABLE, 0, 0);

    EXPECT_EQ(1u, Kill());
    EXPECT_EQ(0u, Kill());
}

TEST_F(SmartScriptEventStateTest, AnEventOfAnotherPhaseDoesNotEvaluateItsConditions)
{
    AddEvent(SMART_EVENT_KILL, 0, 0, 1);
    AddEvent(SMART_EVENT_RESET, 0, 0, 0, SMART_ACTION_SET_EVENT_PHASE); // RAN is also the first phase

    EXPECT_EQ(0u, Kill());

    Script->ProcessEventsFor(SMART_EVENT_RESET);
    EXPECT_EQ(1u, Kill());
}

TEST_F(SmartScriptEventStateTest, AnEventThatDoesNotRunWhileCharmedDoesNotEvaluateItsConditions)
{
    AddEvent(SMART_EVENT_KILL, 0, 0, 0);
    Owner->SetGuidValue(UNIT_FIELD_CHARMEDBY, ObjectGuid::Create<HighGuid::Player>(2));

    EXPECT_EQ(0u, Kill());

    Owner->SetGuidValue(UNIT_FIELD_CHARMEDBY, ObjectGuid::Empty);
    EXPECT_EQ(1u, Kill());
}
