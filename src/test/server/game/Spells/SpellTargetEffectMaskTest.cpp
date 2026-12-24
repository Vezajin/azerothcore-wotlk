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
#include "DBCStores.h"
#include "ObjectMgr.h"
#include "Spell.h"
#include "IntegrationTestFixture.h"
#include "SpellInfoTestHelper.h"
#include "gtest/gtest.h"
#include <memory>

namespace
{
constexpr uint32 TEST_DISPLAY_ID = 99500;

class SpellTargetEffectMaskTest : public IntegrationTestFixture
{
protected:
    static void SetUpTestSuite()
    {
        // A line of sight check reads the collision height of a creature's model.
        auto* modelData = new CreatureModelDataEntry{};
        modelData->Id = TEST_DISPLAY_ID;
        modelData->Scale = 1.0f;
        modelData->CollisionHeight = 2.0f;
        sCreatureModelDataStore.SetEntry(TEST_DISPLAY_ID, modelData);

        auto* displayInfo = new CreatureDisplayInfoEntry{};
        displayInfo->Displayid = TEST_DISPLAY_ID;
        displayInfo->ModelId = TEST_DISPLAY_ID;
        displayInfo->scale = 1.0f;
        sCreatureDisplayInfoStore.SetEntry(TEST_DISPLAY_ID, displayInfo);
    }

    static void TearDownTestSuite()
    {
        sCreatureDisplayInfoStore.SetEntry(TEST_DISPLAY_ID, nullptr);
        sCreatureModelDataStore.SetEntry(TEST_DISPLAY_ID, nullptr);
    }

    void SetUp() override
    {
        IntegrationTestFixture::SetUp();

        Caster = CreateTestCreature(1, 99001, TEST_FACTION_HOSTILE_TO_MONSTERS);
        Target = CreateTestCreature(2, 99002, TEST_FACTION_HOSTILE_TO_ALL);
        Caster->SetNativeDisplayId(TEST_DISPLAY_ID);
        Target->SetNativeDisplayId(TEST_DISPLAY_ID);
    }

    static SpellInfoBuilder DamageSpell(uint8 effects)
    {
        SpellInfoBuilder builder;
        builder.WithId(99500);
        for (uint8 i = 0; i < effects; ++i)
            builder.WithEffect(i, SPELL_EFFECT_SCHOOL_DAMAGE)
                .WithEffectImplicitTargets(i, TARGET_UNIT_TARGET_ENEMY);

        return builder;
    }

    // Returns the effect mask the target was added with, 0 when it was not added.
    uint32 SelectTargets(SpellInfoBuilder builder)
    {
        std::unique_ptr<SpellInfo> spellInfo = builder.BuildUnique();
        spellInfo->_InitializeExplicitTargetMask();

        Spell spell(Caster, spellInfo.get(), TRIGGERED_NONE);
        SpellCastTargets targets;
        targets.SetUnitTarget(Target);
        spell.InitExplicitTargets(targets);
        spell.SelectSpellTargets();

        uint32 mask = 0;
        for (TargetInfo const& targetInfo : *spell.GetUniqueTargetInfo())
            mask |= targetInfo.effectMask;

        return mask;
    }

    // Every line of sight check reads this option once.
    void ExpectLineOfSightChecks(int count)
    {
        EXPECT_CALL(*GetWorldMock(), getBoolConfig(_)).Times(AnyNumber());
        EXPECT_CALL(*GetWorldMock(), getBoolConfig(CONFIG_CHECK_GOBJECT_LOS)).Times(count);
    }

    TestCreature* Caster = nullptr;
    TestCreature* Target = nullptr;
};
}

TEST_F(SpellTargetEffectMaskTest, OneEffectChecksLineOfSightOnce)
{
    ExpectLineOfSightChecks(1);

    EXPECT_EQ(SelectTargets(DamageSpell(1)), 0x1u);
}

TEST_F(SpellTargetEffectMaskTest, TwoEffectsCheckLineOfSightOnceEach)
{
    ExpectLineOfSightChecks(2);

    EXPECT_EQ(SelectTargets(DamageSpell(2)), 0x3u);
}

TEST_F(SpellTargetEffectMaskTest, ThreeEffectsCheckLineOfSightOnceEach)
{
    ExpectLineOfSightChecks(3);

    EXPECT_EQ(SelectTargets(DamageSpell(3)), 0x7u);
}

TEST_F(SpellTargetEffectMaskTest, RejectedEffectLeavesTheOthers)
{
    SpellInfoBuilder builder = DamageSpell(3);
    // A charm that only takes targets up to level 10.
    builder.WithEffect(EFFECT_1, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_MOD_CHARM)
        .WithEffectBasePoints(EFFECT_1, 10);

    EXPECT_EQ(SelectTargets(builder), 0x5u);
}

TEST_F(SpellTargetEffectMaskTest, TargetOutOfSightGetsNoEffect)
{
    Target->SetInWorld(false);

    EXPECT_EQ(SelectTargets(DamageSpell(3)), 0u);

    Target->SetInWorld(true);
}
