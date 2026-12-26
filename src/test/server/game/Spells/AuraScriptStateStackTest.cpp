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

#include "SpellScript.h"
#include "gtest/gtest.h"

namespace
{
    class NestedAuraScript : public AuraScript
    {
        void Register() override { }
    };

    // Only compared, never dereferenced.
    AuraApplication const* FakeApplication(int& storage)
    {
        return reinterpret_cast<AuraApplication const*>(&storage);
    }
}

// A hook that runs inside another one hands the outer one its state back.
TEST(AuraScriptStateStackTest, NestedHooksRestoreTheOuterState)
{
    NestedAuraScript script;
    int first = 0;
    int second = 0;

    script._PrepareScriptCall(AURA_SCRIPT_HOOK_EFFECT_APPLY, FakeApplication(first));
    script.PreventDefaultAction();
    script._PrepareScriptCall(AURA_SCRIPT_HOOK_EFFECT_REMOVE, FakeApplication(second));
    EXPECT_FALSE(script._IsDefaultActionPrevented());
    EXPECT_EQ(script.GetTargetApplication(), FakeApplication(second));

    script._PrepareScriptCall(AURA_SCRIPT_HOOK_EFFECT_PERIODIC, FakeApplication(first));
    script._FinishScriptCall();
    EXPECT_EQ(script.GetTargetApplication(), FakeApplication(second));

    script._FinishScriptCall();
    EXPECT_TRUE(script._IsDefaultActionPrevented());
    EXPECT_EQ(script.GetTargetApplication(), FakeApplication(first));

    script._FinishScriptCall();
}
