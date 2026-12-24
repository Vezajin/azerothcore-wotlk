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
#include "AchievementMgr.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "ReputationMgr.h"
#include "ScriptDefines/AchievementScript.h"
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <vector>

namespace
{
    constexpr uint32 TEST_FACTION_ID = 99531;
    constexpr int32 TEST_REPUTATION_LIST_ID = 121;

    // Records which reputation counts the achievement system was asked to check.
    class ReputationCriteriaCapture : public AchievementScript
    {
    public:
        ReputationCriteriaCapture() : AchievementScript("ReputationCriteriaCapture",
            { ACHIEVEMENTHOOK_ON_BEFORE_CHECK_CRITERIA }) { }

        void OnBeforeCheckCriteria(AchievementMgr* /*mgr*/,
            std::list<AchievementCriteriaEntry const*> const* achievementCriteriaList) override
        {
            if (!Capturing)
                return;

            for (AchievementCriteriaTypes type : { ACHIEVEMENT_CRITERIA_TYPE_KNOWN_FACTIONS,
                ACHIEVEMENT_CRITERIA_TYPE_GAIN_EXALTED_REPUTATION, ACHIEVEMENT_CRITERIA_TYPE_GAIN_REVERED_REPUTATION,
                ACHIEVEMENT_CRITERIA_TYPE_GAIN_HONORED_REPUTATION })
                if (achievementCriteriaList == sAchievementMgr->GetAchievementCriteriaByType(type))
                    Checked.push_back(type);
        }

        static void EnsureRegistered()
        {
            if (!Instance)
                Instance = new ReputationCriteriaCapture();
        }

        inline static ReputationCriteriaCapture* Instance = nullptr;
        inline static bool Capturing = false;
        inline static std::vector<AchievementCriteriaTypes> Checked;
    };
}

class ReputationOnChangeTest : public IntegrationTestFixture
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        ReputationCriteriaCapture::EnsureRegistered();
        CharacterDatabase.InitPreparedStatementSizesForTest(MAX_CHARACTERDATABASE_STATEMENTS, 32);

        auto* faction = new FactionEntry{};
        faction->ID = TEST_FACTION_ID;
        faction->reputationListID = TEST_REPUTATION_LIST_ID;
        for (auto& name : faction->name)
            name = "";
        sFactionStore.SetEntry(TEST_FACTION_ID, faction); // the store owns it and deletes it in TearDown
        Faction = faction;

        Owner = CreateTestPlayer(9531, "Repgainer");
        Owner->GetReputationMgr().LoadFromDB(nullptr);
    }

    void TearDown() override
    {
        ReputationCriteriaCapture::Capturing = false;
        IntegrationTestFixture::TearDown();
        sFactionStore.SetEntry(TEST_FACTION_ID, nullptr);
    }

    // Saves what is marked for save and returns the number of statements it took.
    std::size_t Save()
    {
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        Owner->GetReputationMgr().SaveToDB(trans);
        return trans->GetSize();
    }

    // Sets the standing, saves it and starts recording the criteria checks.
    void StartAt(int32 standing)
    {
        ASSERT_TRUE(Owner->GetReputationMgr().SetOneFactionReputation(Faction, float(standing), false));
        Save();
        ReputationCriteriaCapture::Checked.clear();
        ReputationCriteriaCapture::Capturing = true;
    }

    bool Gain(float amount)
    {
        return Owner->GetReputationMgr().SetOneFactionReputation(Faction, amount, true);
    }

    FactionEntry const* Faction = nullptr;
    TestPlayer* Owner = nullptr;
};

// cppcheck-suppress syntaxError
TEST_F(ReputationOnChangeTest, GainAtCapSavesNothing)
{
    StartAt(ReputationMgr::Reputation_Cap);

    EXPECT_TRUE(Gain(100.0f));

    EXPECT_EQ(Save(), 0u);
}

TEST_F(ReputationOnChangeTest, GainAtCapSkipsRankCriteria)
{
    StartAt(ReputationMgr::Reputation_Cap);

    Gain(100.0f);

    EXPECT_THAT(ReputationCriteriaCapture::Checked, ElementsAre(ACHIEVEMENT_CRITERIA_TYPE_KNOWN_FACTIONS));
}

TEST_F(ReputationOnChangeTest, GainWithinRankSavesWithoutRankCriteria)
{
    StartAt(100);

    Gain(100.0f);

    EXPECT_EQ(Owner->GetReputationMgr().GetReputation(Faction), 200);
    EXPECT_THAT(ReputationCriteriaCapture::Checked, ElementsAre(ACHIEVEMENT_CRITERIA_TYPE_KNOWN_FACTIONS));
    EXPECT_GT(Save(), 0u);
}

TEST_F(ReputationOnChangeTest, RankChangeChecksRankCriteria)
{
    StartAt(8999);

    Gain(1.0f);

    EXPECT_EQ(Owner->GetReputationMgr().GetHonoredFactionCount(), 1);
    EXPECT_THAT(ReputationCriteriaCapture::Checked, ElementsAre(ACHIEVEMENT_CRITERIA_TYPE_KNOWN_FACTIONS,
        ACHIEVEMENT_CRITERIA_TYPE_GAIN_EXALTED_REPUTATION, ACHIEVEMENT_CRITERIA_TYPE_GAIN_REVERED_REPUTATION,
        ACHIEVEMENT_CRITERIA_TYPE_GAIN_HONORED_REPUTATION));
}

// A faction that becomes visible without a new standing is still saved and counted.
TEST_F(ReputationOnChangeTest, NewFactionAtSameStandingIsSavedAndCounted)
{
    Save();
    ReputationCriteriaCapture::Checked.clear();
    ReputationCriteriaCapture::Capturing = true;
    uint8 const visible = Owner->GetReputationMgr().GetVisibleFactionCount();

    Gain(0.0f);

    EXPECT_EQ(Owner->GetReputationMgr().GetVisibleFactionCount(), visible + 1);
    EXPECT_THAT(ReputationCriteriaCapture::Checked, ElementsAre(ACHIEVEMENT_CRITERIA_TYPE_KNOWN_FACTIONS));
    EXPECT_GT(Save(), 0u);
}

// A loss at the bottom puts the faction back at war, and that flag is saved.
TEST_F(ReputationOnChangeTest, WarFlagAtSameStandingIsSaved)
{
    StartAt(ReputationMgr::Reputation_Bottom);
    Owner->GetReputationMgr().SetAtWar(TEST_REPUTATION_LIST_ID, false);
    Save();

    Gain(-100.0f);

    EXPECT_TRUE(Owner->GetReputationMgr().IsAtWar(Faction));
    EXPECT_GT(Save(), 0u);
}
