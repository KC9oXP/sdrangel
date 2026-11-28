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

#ifndef INCLUDE_FEATURE_TRUNKTRACKERCONTROLLER_H_
#define INCLUDE_FEATURE_TRUNKTRACKERCONTROLLER_H_

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

/**
 * Talkgroup and radio aliases, as SDRTrunk's playlist has them: a name, a group, a priority
 * (1 highest to 100 lowest, -1 do not monitor) and whether the calls are recorded. Single
 * identifiers and ranges; the first match of a single identifier wins over ranges.
 */
struct TTAlias
{
    static constexpr int DoNotMonitor = -1;
    static constexpr int DefaultPriority = 100;

    uint32_t m_min = 0;         //!< Identifier, or first of a range
    uint32_t m_max = 0;         //!< Same as m_min for a single identifier
    bool m_radio = false;       //!< A radio (unit) identifier rather than a talkgroup
    std::string m_protocol;     //!< SDRTrunk protocol name (APCO25, DMR, NXDN...), empty: any
    std::string m_name;
    std::string m_group;
    std::string m_color;        //!< "#RRGGBB" or empty
    int m_priority = DefaultPriority;
    bool m_record = false;
};

class TTAliasTable
{
public:
    void clear() { m_aliases.clear(); }
    void add(const TTAlias& alias) { m_aliases.push_back(alias); }
    const std::vector<TTAlias>& getAliases() const { return m_aliases; }
    std::vector<TTAlias>& getAliases() { return m_aliases; }
    //! The alias of a talkgroup (radio false) or a radio, null when none
    const TTAlias *lookup(uint32_t id, bool radio) const;

private:
    std::vector<TTAlias> m_aliases;
};

/** A grant from a control channel, protocol independent */
struct TTGrant
{
    std::string m_protocol;
    double m_frequencyHz = 0.0;
    int m_slot = 0;             //!< 0 FDMA, else TDMA slot 1 or 2
    bool m_tdma = false;
    uint32_t m_talkgroup = 0;   //!< Talkgroup, or target unit when not group
    uint32_t m_source = 0;
    bool m_group = true;
    bool m_encrypted = false;
    bool m_emergency = false;
    bool m_update = false;      //!< A grant update (no source; late entry)
};

/** A call, from its grant to the end of its voice */
struct TTCall
{
    uint64_t m_id = 0;
    int64_t m_startMs = 0;
    int64_t m_endMs = 0;        //!< 0 while active
    std::string m_protocol;
    double m_frequencyHz = 0.0;
    int m_slot = 0;
    uint32_t m_talkgroup = 0;
    uint32_t m_source = 0;
    bool m_group = true;
    bool m_encrypted = false;
    bool m_emergency = false;
    int m_priority = TTAlias::DefaultPriority;
    std::string m_alias;        //!< Talkgroup alias name
    std::string m_sourceAlias;  //!< Radio alias name
    bool m_record = false;
    int m_voiceChannel = -1;    //!< Index of the voice channel that follows it, -1 when not followed
    bool m_heard = false;       //!< Voice (or carrier) heard on the voice channel
    std::string m_status;       //!< "followed", "ignored: do not monitor", "no free channel"...
};

/** What the controller asks of the radio: implemented by the feature (and by the tests) */
class TTActions
{
public:
    virtual ~TTActions() {}
    //! Can a voice channel be tuned to this frequency (inside the device's bandwidth)?
    virtual bool canTune(int voiceChannel, double frequencyHz) const = 0;
    //! Tune voice channel to frequency (TDMA: both slots are decoded by one channel)
    virtual void tune(int voiceChannel, double frequencyHz, bool tdma) = 0;
    //! The voice channel is no longer needed
    virtual void release(int voiceChannel) = 0;
    //! Audio of the voice channel on or off
    virtual void setAudible(int voiceChannel, bool audible) = 0;
    //! Move the control channel receiver to another frequency (control channel hunt)
    virtual void tuneControl(double frequencyHz) = 0;
    virtual void callStarted(const TTCall& call) = 0;
    virtual void callUpdated(const TTCall& call) = 0;
    virtual void callEnded(const TTCall& call) = 0;
};

/**
 * Follows the calls a control channel grants with a pool of voice channels (receivers in the
 * same device), as SDRTrunk's traffic channel manager does:
 *  - a grant to a talkgroup that is not "do not monitor" (and not encrypted, when those are
 *    ignored) takes a free voice channel tuned to the granted frequency, or one already on it
 *    (TDMA: the other slot of the same carrier);
 *  - with no free channel, the call of the lowest priority is pre-empted by a higher one;
 *  - the call ends when its voice channel has been quiet for the hang time, or has heard nothing
 *    for the grant timeout after the grant;
 *  - with "one call audible" only the voice channel with the best call (priority, then
 *    emergency, then the oldest) plays.
 * The control channel is hunted through its list of frequencies when it has been silent for
 * the control timeout.
 */
class TTController
{
public:
    struct Config
    {
        int m_hangMs = 1500;            //!< Quiet time after voice that ends a call
        int m_grantTimeoutMs = 3000;    //!< Nothing heard after a grant: the call is dropped
        int m_controlTimeoutMs = 5000;  //!< Control channel silent: hunt the next frequency
        bool m_ignoreEncrypted = true;
        bool m_followUnitCalls = false; //!< Follow unit to unit (private) calls
        bool m_singleAudio = true;      //!< Only the best call is audible
        bool m_followUnlisted = true;   //!< Follow talkgroups that have no alias (at the default priority)
    };

    explicit TTController(TTActions& actions);

    void setConfig(const Config& config) { m_config = config; }
    const Config& getConfig() const { return m_config; }
    TTAliasTable& getAliases() { return m_aliases; }
    const TTAliasTable& getAliases() const { return m_aliases; }

    //! The number of voice channels in the pool (ends the calls and releases them all)
    void setVoiceChannelCount(int count, int64_t nowMs = 0);
    int getVoiceChannelCount() const { return (int) m_channels.size(); }
    //! Control channel frequencies, hunted in turn
    void setControlFrequencies(const std::vector<double>& frequencies);
    int getControlIndex() const { return m_controlIndex; }
    //! The control channel decoded something within the control timeout
    bool isControlAlive(int64_t nowMs) const;

    //! Something decoded on the control channel: it is alive
    void onControlActivity(int64_t nowMs);
    void onGrant(const TTGrant& grant, int64_t nowMs);
    //! A Motorola patch: supergroup and members added (or removed)
    void onPatch(uint32_t supergroup, const uint32_t members[3], bool add);
    //! A voice channel's state: locked, and per slot voice heard and who talks
    void onVoiceStatus(int voiceChannel, bool locked, const bool voice[2], const uint32_t talkgroup[2], const uint32_t source[2], int64_t nowMs);
    //! Timeouts: call ends, control channel hunt
    void tick(int64_t nowMs);
    //! End every call and release every voice channel
    void reset(int64_t nowMs);

    //! The effective priority of a talkgroup: its alias's, or the best of a patch's members
    int priorityOf(uint32_t talkgroup) const;
    const TTAlias *aliasOf(uint32_t talkgroup) const;

    struct SlotState
    {
        bool m_active = false;
        TTCall m_call;
        int64_t m_grantMs = 0;      //!< Last grant (or update) for this call
        int64_t m_lastHeardMs = 0;  //!< 0: nothing heard yet
    };

    struct VoiceChannel
    {
        bool m_tuned = false;
        double m_frequencyHz = 0.0;
        bool m_tdma = false;
        bool m_audible = false;
        bool m_released = true;     //!< release() sent since the last call
        SlotState m_slots[2];       //!< FDMA uses slot 0
        bool busy() const { return m_slots[0].m_active || m_slots[1].m_active; }
        //! Best (numerically lowest) priority of the active calls
        int bestPriority() const;
    };

    const std::vector<VoiceChannel>& getChannels() const { return m_channels; }
    const std::map<uint32_t, std::set<uint32_t>>& getPatches() const { return m_patches; }

private:
    TTActions& m_actions;
    Config m_config;
    TTAliasTable m_aliases;
    std::vector<VoiceChannel> m_channels;
    std::map<uint32_t, std::set<uint32_t>> m_patches;   //!< Supergroup to member talkgroups
    std::vector<double> m_controlFrequencies;
    int m_controlIndex = 0;
    int64_t m_lastControlMs = 0;
    int64_t m_controlTunedMs = 0;   //!< When the control receiver was last tuned, 0: not yet
    uint64_t m_nextCallId = 1;
    std::map<uint64_t, int64_t> m_ignored;  //!< Ignored grants (talkgroup, frequency, slot) last seen

    static int slotIndex(bool tdma, int slot) { return tdma && (slot == 2) ? 1 : 0; }
    static bool sameFrequency(double a, double b) { return (a - b < 100.0) && (b - a < 100.0); }
    int findChannelOn(double frequencyHz) const;
    int findFreeChannel(double frequencyHz) const;
    int findPreemptable(int priority) const;
    void endCall(int voiceChannel, int slot, int64_t nowMs, const char *status);
    void releaseIfIdle(int voiceChannel);
    void startCall(int voiceChannel, const TTGrant& grant, TTCall& call, int64_t nowMs);
    void updateAudio();
    //! Is call a better one to hear than other (priority, emergency, older)
    static bool better(const TTCall& call, const TTCall& other);
};

#endif // INCLUDE_FEATURE_TRUNKTRACKERCONTROLLER_H_
