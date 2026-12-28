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

#include "AllGameObjectScript.h"
#include "ScriptMgr.h"
#include "ScriptMgrMacros.h"

void ScriptMgr::OnGameObjectAddWorld(GameObject* go)
{
    ASSERT(go);

    CALL_ENABLED_HOOKS(AllGameObjectScript, ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_ADD_WORLD, script->OnGameObjectAddWorld(go));
}

void ScriptMgr::OnGameObjectRemoveWorld(GameObject* go)
{
    ASSERT(go);

    CALL_ENABLED_HOOKS(AllGameObjectScript, ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_REMOVE_WORLD, script->OnGameObjectRemoveWorld(go));
}

void ScriptMgr::OnGameObjectSaveToDB(GameObject* go)
{
    ASSERT(go);

    CALL_ENABLED_HOOKS(AllGameObjectScript, ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_SAVE_TO_DB, script->OnGameObjectSaveToDB(go));
}

AllGameObjectScript::AllGameObjectScript(char const* name, std::vector<uint16> enabledHooks) :
    ScriptObject(name, ALLGAMEOBJECTHOOK_END)
{
    // If empty - enable all available hooks.
    if (enabledHooks.empty())
        for (uint16 i = 0; i < ALLGAMEOBJECTHOOK_END; ++i)
            enabledHooks.emplace_back(i);

    ScriptRegistry<AllGameObjectScript>::AddScript(this, std::move(enabledHooks));
}

template class AC_GAME_API ScriptRegistry<AllGameObjectScript>;
