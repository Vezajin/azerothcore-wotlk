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
#include "ByteBuffer.h"
#include "CreatureData.h"
#include "Group.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Pet.h"
#include "Player.h"
#include "ScriptDefines/ServerScript.h"
#include "SpellAuras.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "IntegrationTestFixture.h"
#include "SpellInfoTestHelper.h"
#include "gtest/gtest.h"
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

/*
 * Party aura lists in SMSG_PARTY_MEMBER_STATS(_FULL): uint64 mask, then per set bit uint32 spell id + uint8 flags.
 * The client stores entry i at bit i and stops reading the list at the first empty entry, so the list must stay
 * packed: removing an aura resends every index from it to the end and clears the old last one.
 */

namespace
{
    constexpr uint32 FIRST_BUFF_ID  = 90601;
    constexpr uint32 MIDDLE_BUFF_ID = 90602;
    constexpr uint32 LAST_BUFF_ID   = 90603;

    class PartyStatsCapture : public ServerScript
    {
    public:
        PartyStatsCapture() : ServerScript("PartyStatsCapture", { SERVERHOOK_ON_PACKET_SENT }) { }

        void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
        {
            if (!Capturing)
                return;

            if (packet.GetOpcode() == SMSG_PARTY_MEMBER_STATS_FULL)
                Sent.push_back(packet);
            else if (packet.GetOpcode() == SMSG_PARTY_MEMBER_STATS)
                Changes.emplace_back(session, packet);
        }

        static void EnsureRegistered()
        {
            if (!Instance)
                Instance = new PartyStatsCapture();
        }

        inline static PartyStatsCapture* Instance = nullptr;
        inline static bool Capturing = false;
        inline static std::vector<WorldPacket> Sent;
        inline static std::vector<std::pair<WorldSession*, WorldPacket>> Changes;
    };

    // index -> spell id, as the client stores it
    std::map<uint8, uint32> ReadAuraBlock(WorldPacket& packet, std::map<uint8, uint8>* flags = nullptr)
    {
        std::map<uint8, uint32> entries;
        uint64 mask = packet.read<uint64>();
        for (uint8 i = 0; i < 64; ++i)
        {
            if (mask & (uint64(1) << i))
            {
                entries[i] = packet.read<uint32>();
                uint8 entryFlags = packet.read<uint8>();
                if (flags)
                    (*flags)[i] = entryFlags;
            }
        }

        return entries;
    }

    // The flag byte of the aura's SMSG_AURA_UPDATE entry: slot, spell id, flags
    uint8 AuraUpdateFlags(AuraApplication const* app)
    {
        ByteBuffer data;
        app->BuildUpdatePacket(data, false);
        data.read_skip<uint8>();
        data.read_skip<uint32>();
        return data.read<uint8>();
    }

    std::map<uint8, uint32> ReadChangedAuras(WorldPacket packet, std::map<uint8, uint8>* flags = nullptr)
    {
        ObjectGuid guid;
        packet >> guid.ReadAsPacked();
        uint32 mask = packet.read<uint32>();
        EXPECT_TRUE(mask & GROUP_UPDATE_FLAG_AURAS);
        EXPECT_EQ(mask & ~uint32(GROUP_UPDATE_FLAG_AURAS | GROUP_UPDATE_FLAG_PET_AURAS), 0u);
        std::map<uint8, uint32> entries = ReadAuraBlock(packet, flags);
        uint64 petAuraMask = (mask & GROUP_UPDATE_FLAG_PET_AURAS) ? packet.read<uint64>() : 0;
        EXPECT_EQ(petAuraMask, 0u);                         // no pet
        EXPECT_EQ(packet.rpos(), packet.size());
        return entries;
    }

    std::map<uint8, uint32> ReadFullAuras(WorldPacket packet)
    {
        packet.read_skip<uint8>();
        ObjectGuid guid;
        packet >> guid.ReadAsPacked();
        uint32 flags = packet.read<uint32>();
        packet.read_skip<uint16>();                         // status
        packet.read_skip<uint32>();                         // health
        packet.read_skip<uint32>();                         // max health
        if (flags & GROUP_UPDATE_FLAG_POWER_TYPE)
            packet.read_skip<uint8>();

        for (uint8 i = 0; i < 6; ++i)                       // power, max power, level, zone, x, y
            packet.read_skip<uint16>();

        return ReadAuraBlock(packet);
    }

    std::map<uint8, uint32> ReadChangedPetAuras(WorldPacket packet)
    {
        ObjectGuid guid;
        packet >> guid.ReadAsPacked();
        EXPECT_EQ(packet.read<uint32>(), uint32(GROUP_UPDATE_FLAG_PET_AURAS));
        std::map<uint8, uint32> entries = ReadAuraBlock(packet);
        EXPECT_EQ(packet.rpos(), packet.size());
        return entries;
    }

    // The client keeps what it got and overwrites only the entries an update holds
    void Apply(std::map<uint8, uint32>& kept, std::map<uint8, uint32> const& changes)
    {
        for (auto const& [index, spellId] : changes)
            kept[index] = spellId;
    }

    // What a viewer that knows nothing gets: every index, the given ones set and the rest cleared
    std::map<uint8, uint32> WholeList(std::map<uint8, uint32> const& set)
    {
        std::map<uint8, uint32> entries;
        for (uint8 i = 0; i < MAX_AURAS_GROUP_UPDATE; ++i)
            entries[i] = 0;

        for (auto const& [index, spellId] : set)
            entries[index] = spellId;

        return entries;
    }

    class TestGroup : public Group
    {
    public:
        ~TestGroup()
        {
            for (Player* player : _linked)
                if (player->GetGroup() == this)
                    player->SetGroup(nullptr);
        }

        void MakeRaid() { m_groupType = GROUPTYPE_RAID; }

        // A member that is not logged in has a slot but no reference
        void AddOffline(ObjectGuid guid, std::string const& name, uint8 subGroup)
        {
            MemberSlot slot;
            slot.guid = guid;
            slot.name = name;
            slot.group = subGroup;
            slot.flags = 0;
            slot.roles = 0;
            m_memberSlots.push_back(slot);
        }

        void Add(Player* player, uint8 subGroup = 0)
        {
            if (m_memberSlots.empty())
            {
                m_leaderGuid = player->GetGUID();
                m_leaderName = player->GetName();
            }

            MemberSlot slot;
            slot.guid = player->GetGUID();
            slot.name = player->GetName();
            slot.group = subGroup;
            slot.flags = 0;
            slot.roles = 0;
            m_memberSlots.push_back(slot);
            player->SetGroup(this, subGroup);
            _linked.push_back(player);
        }

    private:
        std::vector<Player*> _linked;
    };

    class TestHunterPet : public Pet
    {
    public:
        explicit TestHunterPet(Player* owner) : Pet(owner, HUNTER_PET) { }

        void UpdateObjectVisibility(bool /*forced*/ = true, bool /*fromUpdate*/ = false) override { }
        void AddToWorld() override { Object::AddToWorld(); }
        void RemoveFromWorld() override { Object::RemoveFromWorld(); }
        void CleanupsBeforeDelete(bool /*finalCleanup*/ = true) override { }

        void ForceInitValues(ObjectGuid::LowType guidLow, CreatureTemplate const* tmpl)
        {
            Object::_Create(guidLow, 0, HighGuid::Pet);
            m_objectType |= TYPEMASK_UNIT;
            m_objectTypeId = TYPEID_UNIT;
            m_creatureInfo = tmpl;
            GetCharmInfo()->SetPetNumber(guidLow, false);
        }
    };

    class PartyMemberAurasTest : public IntegrationTestFixture
    {
    protected:
        void SetUp() override
        {
            IntegrationTestFixture::SetUp();
            PartyStatsCapture::EnsureRegistered();
            PartyStatsCapture::Sent.clear();

            _first = BuildBuff(FIRST_BUFF_ID);
            _middle = BuildBuff(MIDDLE_BUFF_ID);
            _last = BuildBuff(LAST_BUFF_ID);

            _member = CreateTestPlayer(90611, "Auramember");
            _viewer = CreateTestPlayer(90612, "Auraviewer");
            _group = std::make_unique<TestGroup>();
            _group->Add(_member);
            _group->Add(_viewer);
        }

        void TearDown() override
        {
            PartyStatsCapture::Capturing = false;
            PartyStatsCapture::Sent.clear();
            PartyStatsCapture::Changes.clear();
            if (_pet)
                RemovePet();

            _group.reset();
            IntegrationTestFixture::TearDown();
        }

        static std::unique_ptr<SpellInfo> BuildBuff(uint32 id)
        {
            return SpellInfoBuilder()
                .WithId(id)
                .WithEffect(EFFECT_0, SPELL_EFFECT_APPLY_AURA, SPELL_AURA_DUMMY)
                .BuildUnique();
        }

        void AddThreeBuffs()
        {
            _member->AddAura(_first.get(), 1, _member);
            _member->AddAura(_middle.get(), 1, _member);
            _member->AddAura(_last.get(), 1, _member);
        }

        WorldPacket BuildChanges()
        {
            WorldPacket data;
            _member->GetSession()->BuildPartyMemberStatsChangedPacket(_member, &data);
            _member->SendUpdateToOutOfRangeGroupMembers();
            return data;
        }

        // One server tick: the packets the out-of-range members get, and who got them
        std::vector<std::pair<WorldSession*, WorldPacket>> Tick()
        {
            PartyStatsCapture::Changes.clear();
            PartyStatsCapture::Capturing = true;
            _member->SendUpdateToOutOfRangeGroupMembers();
            PartyStatsCapture::Capturing = false;
            return PartyStatsCapture::Changes;
        }

        static void LeaveRange(Player* player) { player->Relocate(1000.0f, 0.0f, 0.0f); }
        static void ComeIntoRange(Player* player) { player->Relocate(0.0f, 0.0f, 0.0f); }

        void SummonPet()
        {
            _petTemplate = std::make_unique<CreatureTemplate>();
            _petTemplate->family = CREATURE_FAMILY_WOLF;

            _pet = std::make_unique<TestHunterPet>(_member);
            _pet->ForceInitValues(90621, _petTemplate.get());
            _pet->SetMap(_member->GetMap());
            _member->GetMap()->GetObjectsStore().Insert<Creature>(_pet->GetGUID(), _pet.get());
            _pet->AddToWorld();
            _member->SetMinion(_pet.get(), true);
            ObjectAccessor::AddObject(static_cast<Player*>(_member));
        }

        void RemovePet()
        {
            ObjectAccessor::RemoveObject(static_cast<Player*>(_member));
            _member->SetMinion(_pet.get(), false);
            _member->GetMap()->GetObjectsStore().Remove<Creature>(_pet->GetGUID());
            _pet->RemoveAllAuras();
            _pet->RemoveFromWorld();
            _pet.reset();
        }

        // Brings the viewers up to date, so the next update holds only what changes after this
        void SyncViewers()
        {
            _member->SetGroupUpdateFlag(GROUP_UPDATE_FLAG_AURAS);
            BuildChanges();
        }

        WorldPacket RequestFull()
        {
            ObjectAccessor::AddObject(static_cast<Player*>(_member));
            PartyStatsCapture::Sent.clear();
            PartyStatsCapture::Capturing = true;
            WorldPacket request(CMSG_REQUEST_PARTY_MEMBER_STATS, 8);
            request << _member->GetGUID();
            _viewer->GetSession()->HandleRequestPartyMemberStatsOpcode(request);
            PartyStatsCapture::Capturing = false;
            ObjectAccessor::RemoveObject(static_cast<Player*>(_member));
            EXPECT_EQ(PartyStatsCapture::Sent.size(), 1u);
            return PartyStatsCapture::Sent.empty() ? WorldPacket() : PartyStatsCapture::Sent.front();
        }

        std::unique_ptr<SpellInfo> _first;
        std::unique_ptr<SpellInfo> _middle;
        std::unique_ptr<SpellInfo> _last;
        TestPlayer* _member = nullptr;
        TestPlayer* _viewer = nullptr;
        std::unique_ptr<TestGroup> _group;
        std::unique_ptr<CreatureTemplate> _petTemplate;
        std::unique_ptr<TestHunterPet> _pet;
    };
}

// The first update after login (or a group join) also clears what the viewers may still hold
// cppcheck-suppress syntaxError
TEST_F(PartyMemberAurasTest, FirstUpdateSendsTheWholeList)
{
    AddThreeBuffs();

    std::map<uint8, uint32> const set = { { 0, FIRST_BUFF_ID }, { 1, MIDDLE_BUFF_ID }, { 2, LAST_BUFF_ID } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), WholeList(set));
}

TEST_F(PartyMemberAurasTest, NewAurasAreSentPacked)
{
    SyncViewers();

    AddThreeBuffs();

    std::map<uint8, uint32> const expected = { { 0, FIRST_BUFF_ID }, { 1, MIDDLE_BUFF_ID }, { 2, LAST_BUFF_ID } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), expected);
}

// Joining a group, or the original group after a battleground
TEST_F(PartyMemberAurasTest, GroupJoinResendsTheWholeList)
{
    AddThreeBuffs();
    BuildChanges();

    _member->ResendPartyAuras();

    std::map<uint8, uint32> const set = { { 0, FIRST_BUFF_ID }, { 1, MIDDLE_BUFF_ID }, { 2, LAST_BUFF_ID } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), WholeList(set));
}

// Removing the middle aura moves the last one down to index 1 and clears index 2.
TEST_F(PartyMemberAurasTest, RemovedAuraShiftsTheRestDown)
{
    AddThreeBuffs();
    BuildChanges();

    _member->RemoveAurasDueToSpell(MIDDLE_BUFF_ID);

    std::map<uint8, uint32> const expected = { { 1, LAST_BUFF_ID }, { 2, 0 } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), expected);
}

// A new aura taking the freed slot goes to the end of the client's list.
TEST_F(PartyMemberAurasTest, AuraInFreedSlotIsResentInOrder)
{
    AddThreeBuffs();
    _member->RemoveAurasDueToSpell(MIDDLE_BUFF_ID);
    BuildChanges();

    _member->AddAura(_middle.get(), 1, _member);

    std::map<uint8, uint32> const expected = { { 1, MIDDLE_BUFF_ID }, { 2, LAST_BUFF_ID } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), expected);
}

TEST_F(PartyMemberAurasTest, UnchangedListSendsNoEntries)
{
    AddThreeBuffs();
    BuildChanges();

    _member->SetGroupUpdateFlag(GROUP_UPDATE_FLAG_AURAS);

    EXPECT_TRUE(ReadChangedAuras(BuildChanges()).empty());
}

TEST_F(PartyMemberAurasTest, FullStatsListIsContiguous)
{
    AddThreeBuffs();
    _member->RemoveAurasDueToSpell(MIDDLE_BUFF_ID);

    std::map<uint8, uint32> const expected = { { 0, FIRST_BUFF_ID }, { 1, LAST_BUFF_ID } };
    EXPECT_EQ(ReadFullAuras(RequestFull()), expected);
}

// A FULL list sent before the next update holds an aura the other viewers don't have yet: when that aura goes
// before the update, its entry is still cleared.
TEST_F(PartyMemberAurasTest, FullStatsBeforeUpdateIsClearedLater)
{
    _member->AddAura(_first.get(), 1, _member);
    _member->AddAura(_middle.get(), 1, _member);
    BuildChanges();

    _member->AddAura(_last.get(), 1, _member);
    std::map<uint8, uint32> const full = { { 0, FIRST_BUFF_ID }, { 1, MIDDLE_BUFF_ID }, { 2, LAST_BUFF_ID } };
    EXPECT_EQ(ReadFullAuras(RequestFull()), full);
    _member->RemoveAurasDueToSpell(LAST_BUFF_ID);

    std::map<uint8, uint32> const expected = { { 2, 0 } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), expected);
}

// The other way round: an aura the requester missed in its FULL list is sent again when it comes back
TEST_F(PartyMemberAurasTest, AuraMissingFromFullStatsIsResent)
{
    AddThreeBuffs();
    BuildChanges();

    _member->RemoveAurasDueToSpell(LAST_BUFF_ID);
    std::map<uint8, uint32> const full = { { 0, FIRST_BUFF_ID }, { 1, MIDDLE_BUFF_ID } };
    EXPECT_EQ(ReadFullAuras(RequestFull()), full);
    _member->AddAura(_last.get(), 1, _member);

    std::map<uint8, uint32> const expected = { { 2, LAST_BUFF_ID } };
    EXPECT_EQ(ReadChangedAuras(BuildChanges()), expected);
}

// No resend when the FULL list matches what the viewers already have
TEST_F(PartyMemberAurasTest, FullStatsInSyncSendsNoEntries)
{
    AddThreeBuffs();
    BuildChanges();

    RequestFull();
    _member->SetGroupUpdateFlag(GROUP_UPDATE_FLAG_AURAS);

    EXPECT_TRUE(ReadChangedAuras(BuildChanges()).empty());
}

// The client copies the flag byte of the aura update, duration bit included
TEST_F(PartyMemberAurasTest, EntriesCarryTheAuraUpdateFlags)
{
    SyncViewers();
    Aura* aura = _member->AddAura(_first.get(), 1, _member);
    ASSERT_NE(aura, nullptr);
    aura->SetMaxDuration(60000);
    aura->SetDuration(60000);
    AuraApplication const* app = aura->GetApplicationOfTarget(_member->GetGUID());
    ASSERT_NE(app, nullptr);

    std::map<uint8, uint8> flags;
    ReadChangedAuras(BuildChanges(), &flags);

    ASSERT_EQ(flags.size(), 1u);
    EXPECT_EQ(flags[0], AuraUpdateFlags(app));
    EXPECT_TRUE(flags[0] & AFLAG_DURATION);
}

// Building the packet records the aura list as sent, so an unchanged record shows that none was built
TEST_F(PartyMemberAurasTest, NothingIsBuiltWhileEveryMemberIsInRange)
{
    PartyMemberAuraList const before = _member->GetSentPartyAuras();
    AddThreeBuffs();

    EXPECT_TRUE(Tick().empty());

    EXPECT_EQ(_member->GetSentPartyAuras(), before);
    EXPECT_EQ(_member->GetGroupUpdateFlag(), uint32(GROUP_UPDATE_FLAG_NONE));
}

TEST_F(PartyMemberAurasTest, MemberLeavingRangeGetsTheChangesItDidNotSee)
{
    _member->AddAura(_first.get(), 1, _member);
    _member->AddAura(_middle.get(), 1, _member);
    LeaveRange(_viewer);
    auto sent = Tick();
    ASSERT_EQ(sent.size(), 1u);
    std::map<uint8, uint32> kept = ReadChangedAuras(sent.front().second);

    ComeIntoRange(_viewer);
    _member->RemoveAurasDueToSpell(MIDDLE_BUFF_ID);
    Tick();
    _member->AddAura(_last.get(), 1, _member);              // takes the freed slot
    Tick();

    LeaveRange(_viewer);
    _member->AddAura(_middle.get(), 1, _member);
    sent = Tick();
    ASSERT_EQ(sent.size(), 1u);
    Apply(kept, ReadChangedAuras(sent.front().second));

    EXPECT_EQ(kept, WholeList({ { 0, FIRST_BUFF_ID }, { 1, LAST_BUFF_ID }, { 2, MIDDLE_BUFF_ID } }));
}

TEST_F(PartyMemberAurasTest, MemberLeavingRangeGetsThePetAuraChangesItDidNotSee)
{
    SummonPet();
    _pet->AddAura(_first.get(), 1, _pet.get());
    _pet->AddAura(_middle.get(), 1, _pet.get());
    LeaveRange(_viewer);
    auto sent = Tick();
    ASSERT_EQ(sent.size(), 1u);
    std::map<uint8, uint32> kept = ReadChangedPetAuras(sent.front().second);

    ComeIntoRange(_viewer);
    _pet->RemoveAurasDueToSpell(MIDDLE_BUFF_ID);
    Tick();
    _pet->AddAura(_last.get(), 1, _pet.get());
    Tick();

    LeaveRange(_viewer);
    _pet->AddAura(_middle.get(), 1, _pet.get());
    sent = Tick();
    ASSERT_EQ(sent.size(), 1u);
    Apply(kept, ReadChangedPetAuras(sent.front().second));

    EXPECT_EQ(kept, WholeList({ { 0, FIRST_BUFF_ID }, { 1, LAST_BUFF_ID }, { 2, MIDDLE_BUFF_ID } }));
}

TEST_F(PartyMemberAurasTest, EveryOutOfRangeMemberGetsTheSameBytes)
{
    TestPlayer* loading = CreateTestPlayer(90613, "Auraloading");
    TestPlayer* near = CreateTestPlayer(90614, "Auranear");
    _group->Add(loading);
    _group->Add(near);
    loading->RemoveFromWorld();                             // on a loading screen
    LeaveRange(_viewer);
    AddThreeBuffs();

    auto const sent = Tick();

    ASSERT_EQ(sent.size(), 2u);
    std::set<WorldSession*> const receivers = { sent[0].first, sent[1].first };
    EXPECT_EQ(receivers, (std::set<WorldSession*>{ _viewer->GetSession(), loading->GetSession() }));
    ASSERT_EQ(sent[0].second.size(), sent[1].second.size());
    EXPECT_EQ(0, std::memcmp(sent[0].second.contents(), sent[1].second.contents(), sent[0].second.size()));
}

TEST_F(PartyMemberAurasTest, RaidSendsToTheOutOfRangeMemberOfAnotherSubgroup)
{
    _group->MakeRaid();
    TestPlayer* other = CreateTestPlayer(90613, "Auraother");
    _group->Add(other, 1);
    _group->AddOffline(ObjectGuid::Create<HighGuid::Player>(90615), "Auraoffline", 1);
    PartyMemberAuraList const before = _member->GetSentPartyAuras();
    AddThreeBuffs();

    // the offline member is nobody's receiver
    EXPECT_TRUE(Tick().empty());
    EXPECT_EQ(_member->GetSentPartyAuras(), before);

    LeaveRange(other);
    _member->RemoveAurasDueToSpell(LAST_BUFF_ID);
    auto const sent = Tick();

    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent.front().first, other->GetSession());
    EXPECT_EQ(ReadChangedAuras(sent.front().second), WholeList({ { 0, FIRST_BUFF_ID }, { 1, MIDDLE_BUFF_ID } }));
}
