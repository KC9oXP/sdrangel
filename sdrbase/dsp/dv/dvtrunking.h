///////////////////////////////////////////////////////////////////////////////////
// Copyright (C) 2026 Michael Rippey, KC9OXP                                     //
// Trunking concepts after SDRTrunk (Dennis Sheirer) and OP25                    //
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

#ifndef INCLUDE_DSP_DV_DVTRUNKING_H
#define INCLUDE_DSP_DV_DVTRUNKING_H

#include <QObject>
#include <QString>
#include <QtGlobal>

#include "export.h"
#include "util/message.h"

/**
 * One trunking event from a digital voice receiver, sent on the "trunking" message pipe of the
 * channel to the features that follow trunked systems (Trunk Tracker).
 *
 * A receiver parked on a control channel sends what the control channel broadcasts: channel
 * grants and grant updates (who talks on which frequency and slot), the network and site
 * identity, and the patches (Motorola regroups). Every receiver also sends its own state about
 * four times a second (ChannelStatus): locked or not, the protocol, and per slot whether voice is
 * playing and who is talking, which tells a follower when a call on a voice channel has ended.
 */
struct DVTrunkingEvent
{
    static constexpr int Version = 1;

    enum Kind
    {
        Grant,          //!< Channel grant: a call starts on frequency/slot
        GrantUpdate,    //!< A call still going on frequency/slot (late entry)
        NetworkStatus,  //!< WACN and system ID (P25)
        SiteStatus,     //!< System, RFSS and site of the control channel heard (P25)
        PatchAdd,       //!< A patch (supergroup) and up to 3 of its member talkgroups
        PatchDelete,    //!< Members removed from a patch
        ChannelStatus   //!< The receiver's own state (periodic)
    };

    int version = Version;
    Kind kind = ChannelStatus;
    QString protocol;           //!< "P25", "P25P2", "DMR", "NXDN48", "NXDN96"...
    // Grants
    qint64 frequencyHz = 0;     //!< Downlink frequency granted, 0 when the channel plan is not known yet
    int channel = -1;           //!< Raw channel field (P25: 4 bit identifier and 12 bit number)
    int slot = 0;               //!< 0 for FDMA, else the TDMA slot (1 or 2)
    quint32 talkgroup = 0;      //!< Talkgroup, or target unit when not group
    quint32 source = 0;         //!< Source unit, 0 when not given
    bool group = true;          //!< Group call (false: unit to unit)
    bool encrypted = false;
    bool emergency = false;
    int priority = 0;           //!< Service option priority (P25: 0-7)
    bool tdma = false;          //!< The granted channel is TDMA (P25 Phase 2)
    // Identity
    quint32 wacn = 0;
    int sysid = -1;
    int rfss = -1;
    int site = -1;
    int nac = -1;               //!< Network access code / colour code heard, -1 when not known
    // Patches
    quint32 members[3] = { 0, 0, 0 };
    // Channel status
    bool locked = false;
    bool slotVoice[2] = { false, false };       //!< Voice heard in the last ~0.5 s, per slot (FDMA: slot 1)
    quint32 slotTalkgroup[2] = { 0, 0 };
    quint32 slotSource[2] = { 0, 0 };
    bool slotEncrypted[2] = { false, false };
    // Text of the message as decoded, for logs
    QString text;
};

class SDRBASE_API MsgDVTrunking : public Message
{
    MESSAGE_CLASS_DECLARATION

public:
    const DVTrunkingEvent& getEvent() const { return m_event; }
    //! The channel (ChannelAPI) that sent the event
    const QObject *getChannel() const { return m_channel; }

    static MsgDVTrunking *create(const QObject *channel, const DVTrunkingEvent& event)
    {
        return new MsgDVTrunking(channel, event);
    }

private:
    const QObject *m_channel;
    DVTrunkingEvent m_event;

    MsgDVTrunking(const QObject *channel, const DVTrunkingEvent& event) :
        Message(),
        m_channel(channel),
        m_event(event)
    {}
};

#endif // INCLUDE_DSP_DV_DVTRUNKING_H
