///////////////////////////////////////////////////////////////////////////////////
// Copyright (C) 2026 Michael Rippey, KC9OXP                                     //
// Call following after SDRTrunk's P25TrafficChannelManager (Dennis Sheirer)     //
//                                                                               //
// This program is free software; you can redistribute it and/or modify          //
// it under the terms of the GNU General Public License as published by          //
// the Free Software Foundation as version 3 of the License, or                  //
// (at your option) any later version.                                           //
//                                                                               //
// This program is distributed in the hope that it will be useful,               //
// but WITHOUT ANY WARRANTY; without even the implied warranty of                //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                  //
// GNU General Public License V3 for more details.                               //
//                                                                               //
// You should have received a copy of the GNU General Public License             //
// along with this program. If not, see <http://www.gnu.org/licenses/>.          //
///////////////////////////////////////////////////////////////////////////////////

#include <algorithm>

#include "trunktrackercontroller.h"

const TTAlias *TTAliasTable::lookup(uint32_t id, bool radio) const
{
    const TTAlias *range = nullptr;

    for (const TTAlias& alias : m_aliases)
    {
        if (alias.m_radio != radio) {
            continue;
        }

        if (alias.m_min == alias.m_max)
        {
            if (alias.m_min == id) {
                return &alias;  // a single identifier wins over ranges
            }
        }
        else if (!range && (id >= alias.m_min) && (id <= alias.m_max))
        {
            range = &alias;
        }
    }

    return range;
}

int TTController::VoiceChannel::bestPriority() const
{
    int best = 1000;

    for (const SlotState& s : m_slots)
    {
        if (s.m_active) {
            best = std::min(best, s.m_call.m_priority);
        }
    }

    return best;
}

TTController::TTController(TTActions& actions) :
    m_actions(actions)
{
}

void TTController::setVoiceChannelCount(int count, int64_t nowMs)
{
    reset(nowMs);
    m_channels.assign(std::max(0, count), VoiceChannel());
}

void TTController::setControlFrequencies(const std::vector<double>& frequencies)
{
    m_controlFrequencies = frequencies;
    m_controlIndex = 0;
    m_lastControlMs = 0;
    m_controlTunedMs = 0;
}

void TTController::onControlActivity(int64_t nowMs)
{
    m_lastControlMs = nowMs;
}

const TTAlias *TTController::aliasOf(uint32_t talkgroup) const
{
    return m_aliases.lookup(talkgroup, false);
}

int TTController::priorityOf(uint32_t talkgroup) const
{
    auto priorityOfOne = [this](uint32_t tg) -> int {
        const TTAlias *alias = m_aliases.lookup(tg, false);

        if (alias) {
            return alias->m_priority;
        }

        return m_config.m_followUnlisted ? TTAlias::DefaultPriority : TTAlias::DoNotMonitor;
    };

    int best = priorityOfOne(talkgroup);
    auto patch = m_patches.find(talkgroup);

    if (patch != m_patches.end())
    {
        // A patch is heard when any of its talkgroups is, at the best of their priorities
        for (uint32_t member : patch->second)
        {
            const int p = priorityOfOne(member);

            if ((p != TTAlias::DoNotMonitor) && ((best == TTAlias::DoNotMonitor) || (p < best))) {
                best = p;
            }
        }
    }

    return best;
}

void TTController::onPatch(uint32_t supergroup, const uint32_t members[3], bool add)
{
    std::set<uint32_t>& set = m_patches[supergroup];

    for (int i = 0; i < 3; i++)
    {
        if (members[i] == 0) {
            continue;
        }

        if (add) {
            set.insert(members[i]);
        } else {
            set.erase(members[i]);
        }
    }

    if (set.empty()) {
        m_patches.erase(supergroup);
    }
}

int TTController::findChannelOn(double frequencyHz) const
{
    for (int i = 0; i < (int) m_channels.size(); i++)
    {
        const VoiceChannel& c = m_channels[i];

        if (c.m_tuned && c.busy() && sameFrequency(c.m_frequencyHz, frequencyHz)) {
            return i;
        }
    }

    return -1;
}

int TTController::findFreeChannel(double frequencyHz) const
{
    int found = -1;

    for (int i = 0; i < (int) m_channels.size(); i++)
    {
        const VoiceChannel& c = m_channels[i];

        if (c.busy() || !m_actions.canTune(i, frequencyHz)) {
            continue;
        }

        // One already sitting on the frequency needs no retune
        if (c.m_tuned && sameFrequency(c.m_frequencyHz, frequencyHz)) {
            return i;
        }

        if (found < 0) {
            found = i;
        }
    }

    return found;
}

int TTController::findPreemptable(int priority) const
{
    int found = -1;
    int worst = priority;

    for (int i = 0; i < (int) m_channels.size(); i++)
    {
        const VoiceChannel& c = m_channels[i];

        if (c.busy() && (c.bestPriority() > worst))
        {
            worst = c.bestPriority();
            found = i;
        }
    }

    return found;
}

bool TTController::better(const TTCall& call, const TTCall& other)
{
    if (call.m_priority != other.m_priority) {
        return call.m_priority < other.m_priority;
    }

    if (call.m_emergency != other.m_emergency) {
        return call.m_emergency;
    }

    return call.m_startMs < other.m_startMs;
}

void TTController::onGrant(const TTGrant& grant, int64_t nowMs)
{
    onControlActivity(nowMs);

    if (grant.m_frequencyHz <= 0.0) {
        return; // the channel plan (identifier updates) has not been heard yet
    }

    const int slot = slotIndex(grant.m_tdma, grant.m_slot);
    int ch = findChannelOn(grant.m_frequencyHz);

    if (ch >= 0)
    {
        SlotState& s = m_channels[ch].m_slots[slot];

        if (s.m_active)
        {
            if ((s.m_call.m_talkgroup == grant.m_talkgroup) && (s.m_call.m_group == grant.m_group))
            {
                s.m_grantMs = nowMs;

                if ((grant.m_source != 0) && (s.m_call.m_source != grant.m_source))
                {
                    if (s.m_call.m_source == 0)
                    {
                        s.m_call.m_source = grant.m_source;
                        const TTAlias *radio = m_aliases.lookup(grant.m_source, true);
                        s.m_call.m_sourceAlias = radio ? radio->m_name : std::string();
                        m_actions.callUpdated(s.m_call);
                        return;
                    }

                    endCall(ch, slot, nowMs, "next talker"); // a new transmission on the same talkgroup
                }
                else
                {
                    if (grant.m_emergency && !s.m_call.m_emergency)
                    {
                        s.m_call.m_emergency = true;
                        m_actions.callUpdated(s.m_call);
                    }

                    return;
                }
            }
            else
            {
                endCall(ch, slot, nowMs, "superseded");
            }
        }
    }

    TTCall call;
    call.m_protocol = grant.m_protocol;
    call.m_frequencyHz = grant.m_frequencyHz;
    call.m_slot = grant.m_tdma ? grant.m_slot : 0;
    call.m_talkgroup = grant.m_talkgroup;
    call.m_source = grant.m_source;
    call.m_group = grant.m_group;
    call.m_encrypted = grant.m_encrypted;
    call.m_emergency = grant.m_emergency;
    call.m_startMs = nowMs;

    if (grant.m_group)
    {
        call.m_priority = priorityOf(grant.m_talkgroup);
        const TTAlias *alias = aliasOf(grant.m_talkgroup);

        if (alias)
        {
            call.m_alias = alias->m_name;
            call.m_record = alias->m_record;
        }
    }
    else
    {
        call.m_priority = m_config.m_followUnitCalls ? TTAlias::DefaultPriority : TTAlias::DoNotMonitor;
        const TTAlias *target = m_aliases.lookup(grant.m_talkgroup, true);

        if (target) {
            call.m_alias = target->m_name;
        }
    }

    const TTAlias *radio = grant.m_source ? m_aliases.lookup(grant.m_source, true) : nullptr;

    if (radio) {
        call.m_sourceAlias = radio->m_name;
    }

    const char *ignored = nullptr;

    if (call.m_priority == TTAlias::DoNotMonitor) {
        ignored = grant.m_group ? "ignored: do not monitor" : "ignored: unit call";
    } else if (call.m_encrypted && m_config.m_ignoreEncrypted) {
        ignored = "ignored: encrypted";
    }

    if (!ignored && (ch < 0))
    {
        ch = findFreeChannel(grant.m_frequencyHz);

        if (ch < 0)
        {
            const int victim = findPreemptable(call.m_priority);

            if (victim >= 0)
            {
                for (int i = 0; i < 2; i++)
                {
                    if (m_channels[victim].m_slots[i].m_active) {
                        endCall(victim, i, nowMs, "pre-empted");
                    }
                }

                ch = victim;
            }
        }

        if (ch < 0)
        {
            ignored = m_channels.empty() ? "no voice channel" : "no free voice channel";
        }
        else
        {
            VoiceChannel& c = m_channels[ch];

            if (!c.m_tuned || !sameFrequency(c.m_frequencyHz, grant.m_frequencyHz) || (c.m_tdma != grant.m_tdma)) {
                m_actions.tune(ch, grant.m_frequencyHz, grant.m_tdma);
            }

            c.m_tuned = true;
            c.m_frequencyHz = grant.m_frequencyHz;
            c.m_tdma = grant.m_tdma;
        }
    }

    if (ignored)
    {
        // Logged once per talkgroup and frequency while the grants keep coming
        const uint64_t key = ((uint64_t) grant.m_talkgroup << 32) ^ (uint64_t) (grant.m_frequencyHz / 100.0) ^ (uint64_t) slot;
        auto it = m_ignored.find(key);

        if ((it != m_ignored.end()) && (nowMs - it->second < 10000))
        {
            it->second = nowMs;
            return;
        }

        m_ignored[key] = nowMs;
        call.m_id = m_nextCallId++;
        call.m_status = ignored;
        call.m_endMs = nowMs;
        m_actions.callStarted(call);
        m_actions.callEnded(call);
        return;
    }

    startCall(ch, grant, call, nowMs);
    updateAudio();
}

void TTController::startCall(int voiceChannel, const TTGrant& grant, TTCall& call, int64_t nowMs)
{
    SlotState& s = m_channels[voiceChannel].m_slots[slotIndex(grant.m_tdma, grant.m_slot)];
    call.m_id = m_nextCallId++;
    call.m_voiceChannel = voiceChannel;
    call.m_status = "followed";
    s.m_active = true;
    s.m_call = call;
    s.m_grantMs = nowMs;
    s.m_lastHeardMs = 0;
    m_actions.callStarted(s.m_call);
}

void TTController::endCall(int voiceChannel, int slot, int64_t nowMs, const char *status)
{
    SlotState& s = m_channels[voiceChannel].m_slots[slot];

    if (!s.m_active) {
        return;
    }

    s.m_active = false;
    s.m_call.m_endMs = nowMs;

    if (status) {
        s.m_call.m_status = status;
    }

    m_actions.callEnded(s.m_call);
}

void TTController::releaseIfIdle(int voiceChannel)
{
    VoiceChannel& c = m_channels[voiceChannel];

    if (!c.busy() && c.m_tuned && c.m_audible)
    {
        c.m_audible = false;
        m_actions.setAudible(voiceChannel, false);
    }

    if (!c.busy() && c.m_tuned && !c.m_released)
    {
        c.m_released = true;
        m_actions.release(voiceChannel);
    }

    if (c.busy()) {
        c.m_released = false;
    }
}

void TTController::onVoiceStatus(int voiceChannel, bool locked, const bool voice[2], const uint32_t talkgroup[2], const uint32_t source[2], int64_t nowMs)
{
    (void) talkgroup;

    if ((voiceChannel < 0) || (voiceChannel >= (int) m_channels.size())) {
        return;
    }

    VoiceChannel& c = m_channels[voiceChannel];
    bool changed = false;

    for (int i = 0; i < (c.m_tdma ? 2 : 1); i++)
    {
        SlotState& s = c.m_slots[i];

        if (!s.m_active) {
            continue;
        }

        // FDMA: the carrier of the voice channel is the call's; TDMA: each slot's own voice
        const bool heard = voice[i] || (!c.m_tdma && locked);

        if (!heard) {
            continue;
        }

        if (!s.m_call.m_heard)
        {
            s.m_call.m_heard = true;
            changed = true;
        }

        s.m_lastHeardMs = nowMs;

        // The link control of the voice channel names the talker (late entry, or a grant update)
        if ((source[i] != 0) && (source[i] != s.m_call.m_source))
        {
            s.m_call.m_source = source[i];
            const TTAlias *radio = m_aliases.lookup(source[i], true);
            s.m_call.m_sourceAlias = radio ? radio->m_name : std::string();
            m_actions.callUpdated(s.m_call);
        }
    }

    if (changed)
    {
        for (int i = 0; i < 2; i++)
        {
            if (c.m_slots[i].m_active) {
                m_actions.callUpdated(c.m_slots[i].m_call);
            }
        }

        updateAudio();
    }
}

void TTController::tick(int64_t nowMs)
{
    for (int ch = 0; ch < (int) m_channels.size(); ch++)
    {
        VoiceChannel& c = m_channels[ch];

        for (int i = 0; i < 2; i++)
        {
            SlotState& s = c.m_slots[i];

            if (!s.m_active) {
                continue;
            }

            if (s.m_lastHeardMs == 0)
            {
                if (nowMs - s.m_grantMs > m_config.m_grantTimeoutMs) {
                    endCall(ch, i, nowMs, "not heard");
                }
            }
            else if (nowMs - s.m_lastHeardMs > m_config.m_hangMs)
            {
                endCall(ch, i, nowMs, "ended");
            }
        }

        releaseIfIdle(ch);
    }

    updateAudio();

    // Forget the ignored grants not repeated for a while
    for (auto it = m_ignored.begin(); it != m_ignored.end(); )
    {
        if (nowMs - it->second > 10000) {
            it = m_ignored.erase(it);
        } else {
            ++it;
        }
    }

    // Control channel hunt
    if (m_controlFrequencies.empty()) {
        return;
    }

    if (m_controlTunedMs == 0)
    {
        m_controlTunedMs = nowMs;
        m_actions.tuneControl(m_controlFrequencies[m_controlIndex]);
        return;
    }

    const int64_t since = std::max(m_lastControlMs, m_controlTunedMs);

    if ((m_controlFrequencies.size() > 1) && (nowMs - since > m_config.m_controlTimeoutMs))
    {
        m_controlIndex = (m_controlIndex + 1) % (int) m_controlFrequencies.size();
        m_controlTunedMs = nowMs;
        m_actions.tuneControl(m_controlFrequencies[m_controlIndex]);
    }
}

bool TTController::isControlAlive(int64_t nowMs) const
{
    return (m_lastControlMs > 0) && (nowMs - m_lastControlMs <= m_config.m_controlTimeoutMs);
}

void TTController::reset(int64_t nowMs)
{
    for (int ch = 0; ch < (int) m_channels.size(); ch++)
    {
        for (int i = 0; i < 2; i++) {
            endCall(ch, i, nowMs, "stopped");
        }

        releaseIfIdle(ch);
    }

    m_patches.clear();
    m_ignored.clear();
}

void TTController::updateAudio()
{
    int best = -1;
    const TTCall *bestCall = nullptr;

    if (m_config.m_singleAudio)
    {
        for (int ch = 0; ch < (int) m_channels.size(); ch++)
        {
            for (const SlotState& s : m_channels[ch].m_slots)
            {
                if (s.m_active && s.m_call.m_heard && (!bestCall || better(s.m_call, *bestCall)))
                {
                    bestCall = &s.m_call;
                    best = ch;
                }
            }
        }
    }

    for (int ch = 0; ch < (int) m_channels.size(); ch++)
    {
        VoiceChannel& c = m_channels[ch];
        const bool audible = m_config.m_singleAudio ? (ch == best) : c.busy();

        if (audible != c.m_audible)
        {
            c.m_audible = audible;
            m_actions.setAudible(ch, audible);
        }
    }
}
