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
#include "Creature.h"
#include "CreatureData.h"
#include "Field.h"
#include "GameObject.h"
#include "GameObjectAI.h"
#include "GameObjectData.h"
#include "ObjectGuid.h"
#include "PassiveAI.h"
#include "QuestDef.h"
#include "ScriptDefines/AllCreatureScript.h"
#include "ScriptDefines/AllGameObjectScript.h"
#include "ScriptDefines/CreatureScript.h"
#include "ScriptDefines/GameObjectScript.h"
#include "ScriptMgr.h"
#include "TestCreature.h"
#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace
{
// Every override records its own hook, so a dispatcher that uses another hook's list is noticed.
class RecordingAllCreatureScript : public AllCreatureScript
{
public:
    explicit RecordingAllCreatureScript(std::vector<uint16> enabledHooks = {}, bool claim = false)
        : AllCreatureScript("RecordingAllCreatureScript", std::move(enabledHooks)), _claim(claim) { }

    void OnAllCreatureUpdate(Creature* /*creature*/, uint32 /*diff*/) override { Record(ALLCREATUREHOOK_ON_ALL_CREATURE_UPDATE); }
    void OnBeforeCreatureSelectLevel(CreatureTemplate const* /*cinfo*/, Creature* /*creature*/, uint8& /*level*/) override { Record(ALLCREATUREHOOK_ON_BEFORE_CREATURE_SELECT_LEVEL); }
    void OnCreatureSelectLevel(CreatureTemplate const* /*cinfo*/, Creature* /*creature*/) override { Record(ALLCREATUREHOOK_ON_CREATURE_SELECT_LEVEL); }
    void OnCreatureAddWorld(Creature* /*creature*/) override { Record(ALLCREATUREHOOK_ON_CREATURE_ADD_WORLD); }
    void OnCreatureRemoveWorld(Creature* /*creature*/) override { Record(ALLCREATUREHOOK_ON_CREATURE_REMOVE_WORLD); }
    void OnCreatureSaveToDB(Creature* /*creature*/) override { Record(ALLCREATUREHOOK_ON_CREATURE_SAVE_TO_DB); }
    bool CanCreatureGossipHello(Player* /*player*/, Creature* /*creature*/) override { return Claim(ALLCREATUREHOOK_CAN_CREATURE_GOSSIP_HELLO); }
    bool CanCreatureGossipSelect(Player* /*player*/, Creature* /*creature*/, uint32 /*sender*/, uint32 /*action*/) override { return Claim(ALLCREATUREHOOK_CAN_CREATURE_GOSSIP_SELECT); }
    bool CanCreatureGossipSelectCode(Player* /*player*/, Creature* /*creature*/, uint32 /*sender*/, uint32 /*action*/, char const* /*code*/) override { return Claim(ALLCREATUREHOOK_CAN_CREATURE_GOSSIP_SELECT_CODE); }
    bool CanCreatureQuestAccept(Player* /*player*/, Creature* /*creature*/, Quest const* /*quest*/) override { return Claim(ALLCREATUREHOOK_CAN_CREATURE_QUEST_ACCEPT); }
    bool CanCreatureQuestReward(Player* /*player*/, Creature* /*creature*/, Quest const* /*quest*/, uint32 /*opt*/) override { return Claim(ALLCREATUREHOOK_CAN_CREATURE_QUEST_REWARD); }
    CreatureAI* GetCreatureAI(Creature* /*creature*/) const override { Record(ALLCREATUREHOOK_GET_CREATURE_AI); return nullptr; }
    void OnFfaPvpStateUpdate(Creature* /*creature*/, bool /*inPvp*/) override { Record(ALLCREATUREHOOK_ON_FFA_PVP_STATE_UPDATE); }

    mutable std::vector<uint16> Calls;

private:
    void Record(uint16 hook) const { Calls.push_back(hook); }
    bool Claim(uint16 hook) const { Record(hook); return _claim; }

    bool const _claim;
};

class RecordingAllGameObjectScript : public AllGameObjectScript
{
public:
    explicit RecordingAllGameObjectScript(std::vector<uint16> enabledHooks = {}, bool claim = false)
        : AllGameObjectScript("RecordingAllGameObjectScript", std::move(enabledHooks)), _claim(claim) { }

    void OnGameObjectAddWorld(GameObject* /*go*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_ADD_WORLD); }
    void OnGameObjectSaveToDB(GameObject* /*go*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_SAVE_TO_DB); }
    void OnGameObjectRemoveWorld(GameObject* /*go*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_REMOVE_WORLD); }
    void OnGameObjectUpdate(GameObject* /*go*/, uint32 /*diff*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_UPDATE); }
    bool CanGameObjectGossipHello(Player* /*player*/, GameObject* /*go*/) override { return Claim(ALLGAMEOBJECTHOOK_CAN_GAME_OBJECT_GOSSIP_HELLO); }
    bool CanGameObjectGossipSelect(Player* /*player*/, GameObject* /*go*/, uint32 /*sender*/, uint32 /*action*/) override { return Claim(ALLGAMEOBJECTHOOK_CAN_GAME_OBJECT_GOSSIP_SELECT); }
    bool CanGameObjectGossipSelectCode(Player* /*player*/, GameObject* /*go*/, uint32 /*sender*/, uint32 /*action*/, char const* /*code*/) override { return Claim(ALLGAMEOBJECTHOOK_CAN_GAME_OBJECT_GOSSIP_SELECT_CODE); }
    bool CanGameObjectQuestAccept(Player* /*player*/, GameObject* /*go*/, Quest const* /*quest*/) override { return Claim(ALLGAMEOBJECTHOOK_CAN_GAME_OBJECT_QUEST_ACCEPT); }
    bool CanGameObjectQuestReward(Player* /*player*/, GameObject* /*go*/, Quest const* /*quest*/, uint32 /*opt*/) override { return Claim(ALLGAMEOBJECTHOOK_CAN_GAME_OBJECT_QUEST_REWARD); }
    void OnGameObjectDestroyed(GameObject* /*go*/, Player* /*player*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_DESTROYED); }
    void OnGameObjectDamaged(GameObject* /*go*/, Player* /*player*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_DAMAGED); }
    void OnGameObjectModifyHealth(GameObject* /*go*/, Unit* /*attackerOrHealer*/, int32& /*change*/, SpellInfo const* /*spellInfo*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_MODIFY_HEALTH); }
    void OnGameObjectLootStateChanged(GameObject* /*go*/, uint32 /*state*/, Unit* /*unit*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_LOOT_STATE_CHANGED); }
    void OnGameObjectStateChanged(GameObject* /*go*/, uint32 /*state*/) override { Record(ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_STATE_CHANGED); }
    GameObjectAI* GetGameObjectAI(GameObject* /*go*/) const override { Record(ALLGAMEOBJECTHOOK_GET_GAME_OBJECT_AI); return nullptr; }

    mutable std::vector<uint16> Calls;

private:
    void Record(uint16 hook) const { Calls.push_back(hook); }
    bool Claim(uint16 hook) const { Record(hook); return _claim; }

    bool const _claim;
};

// Unregisters on destruction, so later tests in the process do not call a test script.
template<class TRegistry, class TScript>
class ScopedScript
{
public:
    template<typename... Args>
    explicit ScopedScript(Args&&... args) : _script(new TScript(std::forward<Args>(args)...)) { }

    ScopedScript(ScopedScript const&) = delete;

    ~ScopedScript()
    {
        for (auto& hookScripts : ScriptRegistry<TRegistry>::EnabledHooks)
            std::erase(hookScripts, _script);

        std::erase_if(ScriptRegistry<TRegistry>::ScriptPointerList, [this](auto const& entry) { return entry.second == _script; });
        delete _script;
    }

    TScript* operator->() const { return _script; }

private:
    TScript* const _script;
};

using ScopedCreatureRecorder = ScopedScript<AllCreatureScript, RecordingAllCreatureScript>;
using ScopedGameObjectRecorder = ScopedScript<AllGameObjectScript, RecordingAllGameObjectScript>;

class OwnCreatureScript : public CreatureScript
{
public:
    OwnCreatureScript() : CreatureScript("OwnCreatureScript") { }

    bool OnGossipHello(Player* /*player*/, Creature* /*creature*/) override { ++CallCount; return true; }
    bool OnGossipSelect(Player* /*player*/, Creature* /*creature*/, uint32 /*sender*/, uint32 /*action*/) override { ++CallCount; return true; }
    bool OnGossipSelectCode(Player* /*player*/, Creature* /*creature*/, uint32 /*sender*/, uint32 /*action*/, char const* /*code*/) override { ++CallCount; return true; }
    bool OnQuestAccept(Player* /*player*/, Creature* /*creature*/, Quest const* /*quest*/) override { ++CallCount; return true; }
    bool OnQuestReward(Player* /*player*/, Creature* /*creature*/, Quest const* /*quest*/, uint32 /*opt*/) override { ++CallCount; return true; }
    CreatureAI* GetAI(Creature* creature) const override { ++CallCount; return new NullCreatureAI(creature); }

    mutable uint32 CallCount = 0;
};

class OwnGameObjectScript : public GameObjectScript
{
public:
    OwnGameObjectScript() : GameObjectScript("OwnGameObjectScript") { }

    bool OnGossipHello(Player* /*player*/, GameObject* /*go*/) override { ++CallCount; return true; }
    bool OnGossipSelect(Player* /*player*/, GameObject* /*go*/, uint32 /*sender*/, uint32 /*action*/) override { ++CallCount; return true; }
    bool OnGossipSelectCode(Player* /*player*/, GameObject* /*go*/, uint32 /*sender*/, uint32 /*action*/, char const* /*code*/) override { ++CallCount; return true; }
    bool OnQuestAccept(Player* /*player*/, GameObject* /*go*/, Quest const* /*quest*/) override { ++CallCount; return true; }
    bool OnQuestReward(Player* /*player*/, GameObject* /*go*/, Quest const* /*quest*/, uint32 /*opt*/) override { ++CallCount; return true; }
    GameObjectAI* GetAI(GameObject* go) const override { ++CallCount; return new NullGameObjectAI(go); }

    mutable uint32 CallCount = 0;
};

class TestScriptedCreature : public TestCreature
{
public:
    void SetData(CreatureData const* data) { m_creatureData = data; }
};

class TestScriptedGameObject : public GameObject
{
public:
    void Init(GameObjectTemplate const* goInfo)
    {
        Object::_Create(1, goInfo->entry, HighGuid::GameObject);
        m_goInfo = goInfo;
    }
};

constexpr std::size_t QUEST_TEMPLATE_FIELDS = 104;

class EmptyQuest : public Quest
{
public:
    EmptyQuest() : Quest(EmptyFields().data()) { }

private:
    static std::vector<::Field>& EmptyFields()
    {
        static std::vector<::Field> fields(QUEST_TEMPLATE_FIELDS);
        return fields;
    }
};

class AllObjectScriptHooksTest : public IntegrationTestFixture
{
protected:
    static constexpr uint32 OWN_SCRIPT_ID = 1;

    void SetUp() override
    {
        IntegrationTestFixture::SetUp();

        player = CreateTestPlayer(9301, "HookTester");

        // Created here, not as members: their constructors need the world mock and hook lists set up above
        creature = std::make_unique<TestScriptedCreature>();
        creatureData.id = 2;
        creatureData.ScriptId = OWN_SCRIPT_ID;
        creature->ForceInitValues(9302, creatureData.id);
        creature->SetEntry(creatureData.id);
        creature->SetData(&creatureData);

        go = std::make_unique<TestScriptedGameObject>();
        goInfo.ScriptId = OWN_SCRIPT_ID;
        go->Init(&goInfo);

        quest = std::make_unique<EmptyQuest>();
    }

    void TearDown() override
    {
        quest.reset();
        creature.reset();
        go.reset();
        IntegrationTestFixture::TearDown();
    }

    void CallEveryCreatureHook()
    {
        uint8 level = 1;
        sScriptMgr->OnCreatureUpdate(creature.get(), 1);
        sScriptMgr->OnBeforeCreatureSelectLevel(nullptr, creature.get(), level);
        sScriptMgr->OnCreatureSelectLevel(nullptr, creature.get());
        sScriptMgr->OnCreatureAddWorld(creature.get());
        sScriptMgr->OnCreatureRemoveWorld(creature.get());
        sScriptMgr->OnCreatureSaveToDB(creature.get());
        sScriptMgr->OnGossipHello(player, creature.get());
        sScriptMgr->OnGossipSelect(player, creature.get(), 0, 0);
        sScriptMgr->OnGossipSelectCode(player, creature.get(), 0, 0, "");
        sScriptMgr->OnQuestAccept(player, creature.get(), quest.get());
        sScriptMgr->OnQuestReward(player, creature.get(), quest.get(), 0);
        std::unique_ptr<CreatureAI> ai(sScriptMgr->GetCreatureAI(creature.get()));
        sScriptMgr->OnFfaPvpStateUpdate(creature.get(), true);
    }

    void CallEveryGameObjectHook()
    {
        int32 change = 0;
        sScriptMgr->OnGameObjectAddWorld(go.get());
        sScriptMgr->OnGameObjectSaveToDB(go.get());
        sScriptMgr->OnGameObjectRemoveWorld(go.get());
        sScriptMgr->OnGameObjectUpdate(go.get(), 1);
        sScriptMgr->OnGossipHello(player, go.get());
        sScriptMgr->OnGossipSelect(player, go.get(), 0, 0);
        sScriptMgr->OnGossipSelectCode(player, go.get(), 0, 0, "");
        sScriptMgr->OnQuestAccept(player, go.get(), quest.get());
        sScriptMgr->OnQuestReward(player, go.get(), quest.get(), 0);
        sScriptMgr->OnGameObjectDestroyed(go.get(), player);
        sScriptMgr->OnGameObjectDamaged(go.get(), player);
        sScriptMgr->OnGameObjectModifyHealth(go.get(), player, change, nullptr);
        sScriptMgr->OnGameObjectLootStateChanged(go.get(), 0, player);
        sScriptMgr->OnGameObjectStateChanged(go.get(), 0);
        std::unique_ptr<GameObjectAI> ai(sScriptMgr->GetGameObjectAI(go.get()));
    }

    static std::vector<uint16> Sorted(std::vector<uint16> hooks)
    {
        std::sort(hooks.begin(), hooks.end());
        return hooks;
    }

    static std::vector<uint16> AllHooks(uint16 end)
    {
        std::vector<uint16> hooks;
        for (uint16 i = 0; i < end; ++i)
            hooks.push_back(i);

        return hooks;
    }

    TestPlayer* player = nullptr;
    CreatureData creatureData;
    std::unique_ptr<TestScriptedCreature> creature;
    GameObjectTemplate goInfo{};
    std::unique_ptr<TestScriptedGameObject> go;
    std::unique_ptr<EmptyQuest> quest;
};
}

TEST_F(AllObjectScriptHooksTest, CreatureScriptWithoutHookListGetsEveryHook)
{
    ScopedCreatureRecorder recorder;

    CallEveryCreatureHook();

    EXPECT_EQ(Sorted(recorder->Calls), AllHooks(ALLCREATUREHOOK_END));
}

TEST_F(AllObjectScriptHooksTest, CreatureScriptWithHookListGetsOnlyThoseHooks)
{
    for (uint16 hook = 0; hook < ALLCREATUREHOOK_END; ++hook)
    {
        ScopedCreatureRecorder recorder(std::vector<uint16>{ hook });

        CallEveryCreatureHook();

        EXPECT_EQ(recorder->Calls, std::vector<uint16>{ hook });
    }
}

TEST_F(AllObjectScriptHooksTest, GameObjectScriptWithoutHookListGetsEveryHook)
{
    ScopedGameObjectRecorder recorder;

    CallEveryGameObjectHook();

    EXPECT_EQ(Sorted(recorder->Calls), AllHooks(ALLGAMEOBJECTHOOK_END));
}

TEST_F(AllObjectScriptHooksTest, GameObjectScriptWithHookListGetsOnlyThoseHooks)
{
    for (uint16 hook = 0; hook < ALLGAMEOBJECTHOOK_END; ++hook)
    {
        ScopedGameObjectRecorder recorder(std::vector<uint16>{ hook });

        CallEveryGameObjectHook();

        EXPECT_EQ(recorder->Calls, std::vector<uint16>{ hook });
    }
}

TEST_F(AllObjectScriptHooksTest, UnclaimedCreatureHooksReachTheCreaturesOwnScript)
{
    auto* own = new OwnCreatureScript();
    ScriptRegistry<CreatureScript>::ScriptPointerList[OWN_SCRIPT_ID] = own;
    // Claims every hook it enabled, which is none of the ones below.
    ScopedCreatureRecorder other(std::vector<uint16>{ ALLCREATUREHOOK_ON_ALL_CREATURE_UPDATE }, true);

    EXPECT_TRUE(sScriptMgr->OnGossipHello(player, creature.get()));
    EXPECT_TRUE(sScriptMgr->OnGossipSelect(player, creature.get(), 0, 0));
    EXPECT_TRUE(sScriptMgr->OnGossipSelectCode(player, creature.get(), 0, 0, ""));
    EXPECT_TRUE(sScriptMgr->OnQuestAccept(player, creature.get(), quest.get()));
    EXPECT_TRUE(sScriptMgr->OnQuestReward(player, creature.get(), quest.get(), 0));
    std::unique_ptr<CreatureAI> ai(sScriptMgr->GetCreatureAI(creature.get()));

    EXPECT_NE(ai, nullptr);
    EXPECT_EQ(own->CallCount, 6u);

    ScriptRegistry<CreatureScript>::ScriptPointerList.erase(OWN_SCRIPT_ID);
    delete own;
}

TEST_F(AllObjectScriptHooksTest, UnclaimedGameObjectHooksReachTheObjectsOwnScript)
{
    auto* own = new OwnGameObjectScript();
    ScriptRegistry<GameObjectScript>::ScriptPointerList[OWN_SCRIPT_ID] = own;
    ScopedGameObjectRecorder other(std::vector<uint16>{ ALLGAMEOBJECTHOOK_ON_GAME_OBJECT_UPDATE }, true);

    EXPECT_TRUE(sScriptMgr->OnGossipHello(player, go.get()));
    EXPECT_TRUE(sScriptMgr->OnGossipSelect(player, go.get(), 0, 0));
    EXPECT_TRUE(sScriptMgr->OnGossipSelectCode(player, go.get(), 0, 0, ""));
    EXPECT_TRUE(sScriptMgr->OnQuestAccept(player, go.get(), quest.get()));
    EXPECT_TRUE(sScriptMgr->OnQuestReward(player, go.get(), quest.get(), 0));
    std::unique_ptr<GameObjectAI> ai(sScriptMgr->GetGameObjectAI(go.get()));

    EXPECT_NE(ai, nullptr);
    EXPECT_EQ(own->CallCount, 6u);

    ScriptRegistry<GameObjectScript>::ScriptPointerList.erase(OWN_SCRIPT_ID);
    delete own;
}

TEST_F(AllObjectScriptHooksTest, FirstScriptThatClaimsAGossipHelloStopsTheCall)
{
    auto* own = new OwnCreatureScript();
    ScriptRegistry<CreatureScript>::ScriptPointerList[OWN_SCRIPT_ID] = own;
    std::vector<uint16> const gossipHello{ ALLCREATUREHOOK_CAN_CREATURE_GOSSIP_HELLO };
    ScopedCreatureRecorder declines(gossipHello);
    ScopedCreatureRecorder claims(gossipHello, true);
    ScopedCreatureRecorder after(gossipHello, true);

    EXPECT_TRUE(sScriptMgr->OnGossipHello(player, creature.get()));

    EXPECT_EQ(declines->Calls.size(), 1u);
    EXPECT_EQ(claims->Calls.size(), 1u);
    EXPECT_TRUE(after->Calls.empty());
    EXPECT_EQ(own->CallCount, 0u);

    ScriptRegistry<CreatureScript>::ScriptPointerList.erase(OWN_SCRIPT_ID);
    delete own;
}
