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
#include "CreatureAI.h"
#include "DBCStores.h"
#include "DBCStructure.h"
#include "MotionMaster.h"
#include "MoveSpline.h"
#include "MovementGenerator.h"
#include "Opcodes.h"
#include "PathGenerator.h"
#include "SharedDefines.h"
#include "TestCreature.h"
#include "WorldPacket.h"
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <utility>
#include <vector>

namespace
{
    constexpr uint32 TEST_DISPLAY_ID = 90170;
    constexpr uint32 TEST_MODEL_ID = 90170;

    class ChargeCaptureCreature : public TestCreature
    {
    public:
        using TestCreature::SendMessageToSet;

        void SendMessageToSet(WorldPacket const* data, bool /*self*/) const override { _sent.push_back(data->GetOpcode()); }

        std::vector<uint16> const& Sent() const { return _sent; }

    private:
        mutable std::vector<uint16> _sent;
    };

    class ChargeRecordingAI : public CreatureAI
    {
    public:
        explicit ChargeRecordingAI(Creature* creature) : CreatureAI(creature) { }

        void UpdateAI(uint32 /*diff*/) override { }
        void MovementInform(uint32 type, uint32 id) override { Informs.emplace_back(type, id); }

        std::vector<std::pair<uint32, uint32>> Informs;
    };

    Position const ChargeStart(10.0f, 20.0f, 30.0f, 0.0f);
    Position const ChargeEnd(30.0f, 20.0f, 30.0f, 0.0f);
    std::vector<uint16> const OneMonsterMove{ SMSG_MONSTER_MOVE };

    class ChargeSplineTest : public IntegrationTestFixture
    {
    protected:
        // The path generator reads the collision height of the creature's display
        static void SetUpTestSuite()
        {
            auto* modelData = new CreatureModelDataEntry{};
            modelData->Id = TEST_MODEL_ID;
            modelData->Scale = 1.0f;
            modelData->CollisionWidth = 1.0f;
            modelData->CollisionHeight = 2.0f;
            sCreatureModelDataStore.SetEntry(TEST_MODEL_ID, modelData);

            auto* displayInfo = new CreatureDisplayInfoEntry{};
            displayInfo->Displayid = TEST_DISPLAY_ID;
            displayInfo->ModelId = TEST_MODEL_ID;
            displayInfo->scale = 1.0f;
            sCreatureDisplayInfoStore.SetEntry(TEST_DISPLAY_ID, displayInfo);
        }

        static void TearDownTestSuite()
        {
            sCreatureDisplayInfoStore.SetEntry(TEST_DISPLAY_ID, nullptr);
            sCreatureModelDataStore.SetEntry(TEST_MODEL_ID, nullptr);
        }

        void SetUp() override
        {
            IntegrationTestFixture::SetUp();

            if (!sMovementGeneratorRegistry->HasItem(IDLE_MOTION_TYPE))
                (new IdleMovementFactory())->RegisterSelf();

            Charger = new ChargeCaptureCreature();
            Charger->ForceInitValues(1, 90170);
            Charger->SetTestMap(GetTestMap());
            Charger->SetInWorld(true);
            Charger->SetAlive(true);
            Charger->SetPhase(1);
            Charger->SetUInt32Value(UNIT_FIELD_DISPLAYID, TEST_DISPLAY_ID);
            Charger->SetUInt32Value(UNIT_FIELD_NATIVEDISPLAYID, TEST_DISPLAY_ID);
            Charger->Relocate(ChargeStart);
            Charger->GetMotionMaster()->Initialize();
        }

        void TearDown() override
        {
            Charger->SetInWorld(false);
            delete Charger;
            IntegrationTestFixture::TearDown();
        }

        // Charges along a path computed beforehand, as the charge spell does
        void ChargeAlongPath()
        {
            PathGenerator path(Charger);
            ASSERT_TRUE(path.CalculatePath(ChargeEnd.GetPositionX(), ChargeEnd.GetPositionY(),
                ChargeEnd.GetPositionZ(), false));
            Charger->GetMotionMaster()->MoveCharge(path);
        }

        ChargeCaptureCreature* Charger = nullptr;
    };
}

// cppcheck-suppress syntaxError
TEST_F(ChargeSplineTest, ChargeAlongPathLaunchesOneSpline)
{
    ChargeAlongPath();

    EXPECT_EQ(Charger->Sent(), OneMonsterMove);
    EXPECT_FALSE(Charger->movespline->Finalized());
    EXPECT_FLOAT_EQ(Charger->movespline->FinalDestination().x, ChargeEnd.GetPositionX());
    EXPECT_TRUE(Charger->HasUnitState(UNIT_STATE_CHARGING));
    EXPECT_TRUE(Charger->HasUnitState(UNIT_STATE_ROAMING));
    EXPECT_TRUE(Charger->HasUnitState(UNIT_STATE_ROAMING_MOVE));
}

TEST_F(ChargeSplineTest, ChargeAlongPathIsNotRelaunchedAndInformsOnArrival)
{
    ChargeRecordingAI* ai = new ChargeRecordingAI(Charger);
    Charger->SetAI(ai);
    ChargeAlongPath();
    std::size_t const sent = Charger->Sent().size();

    Charger->GetMotionMaster()->propagateSpeedChange();
    Charger->GetMotionMaster()->UpdateMotion(1);

    EXPECT_EQ(Charger->Sent().size(), sent);
    EXPECT_TRUE(ai->Informs.empty());

    Charger->movespline->updateState(Charger->movespline->Duration());
    Charger->GetMotionMaster()->UpdateMotion(1);

    std::vector<std::pair<uint32, uint32>> const arrived{ { POINT_MOTION_TYPE, EVENT_CHARGE_PREPATH } };
    EXPECT_EQ(ai->Informs, arrived);
    EXPECT_FALSE(Charger->HasUnitState(UNIT_STATE_CHARGING));
    EXPECT_EQ(Charger->Sent().size(), sent);
}

TEST_F(ChargeSplineTest, ChargeToPointLaunchesItsOwnSpline)
{
    Charger->GetMotionMaster()->MoveCharge(ChargeEnd.GetPositionX(), ChargeEnd.GetPositionY(), ChargeEnd.GetPositionZ());

    EXPECT_EQ(Charger->Sent(), OneMonsterMove);
    EXPECT_FLOAT_EQ(Charger->movespline->FinalDestination().x, ChargeEnd.GetPositionX());
}
