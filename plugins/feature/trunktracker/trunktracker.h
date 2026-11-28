///////////////////////////////////////////////////////////////////////////////////
// Copyright (C) 2026 Michael Rippey, KC9OXP                                     //
// Trunk tracking after SDRTrunk (Dennis Sheirer)                                //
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

#ifndef INCLUDE_FEATURE_TRUNKTRACKER_H_
#define INCLUDE_FEATURE_TRUNKTRACKER_H_

#include <QFile>
#include <QList>
#include <QMap>
#include <QTimer>

#include "feature/feature.h"
#include "util/message.h"
#include "availablechannelorfeaturehandler.h"

#include "trunktrackercontroller.h"
#include "trunktrackersettings.h"

class WebAPIAdapterInterface;
class ChannelAPI;
class MessageQueue;
class MsgDVTrunking;

/**
 * Trunk Tracker: follows a trunked radio system (P25 Phase 1 and 2 first) with DSD
 * demodulators of SDRangel, as SDRTrunk does. One DSD demodulator sits on the control channel,
 * the others (the voice channel pool, in the same device) are retuned to the calls the control
 * channel grants and muted between them. Talkgroup aliases, priorities and lock outs come from
 * the Trunk Tracker's table, which can be imported from an SDRTrunk playlist.
 */
class TrunkTracker : public Feature
{
    Q_OBJECT
public:
    class MsgConfigureTrunkTracker : public Message {
        MESSAGE_CLASS_DECLARATION

    public:
        const TrunkTrackerSettings& getSettings() const { return m_settings; }
        const QStringList& getSettingsKeys() const { return m_settingsKeys; }
        bool getForce() const { return m_force; }

        static MsgConfigureTrunkTracker* create(const TrunkTrackerSettings& settings, const QStringList& settingsKeys, bool force) {
            return new MsgConfigureTrunkTracker(settings, settingsKeys, force);
        }

    private:
        TrunkTrackerSettings m_settings;
        QStringList m_settingsKeys;
        bool m_force;

        MsgConfigureTrunkTracker(const TrunkTrackerSettings& settings, const QStringList& settingsKeys, bool force) :
            Message(),
            m_settings(settings),
            m_settingsKeys(settingsKeys),
            m_force(force)
        { }
    };

    //! A call started, changed or ended (to the GUI)
    class MsgReportCall : public Message {
        MESSAGE_CLASS_DECLARATION

    public:
        enum Kind { Started, Updated, Ended };

        Kind getKind() const { return m_kind; }
        const TTCall& getCall() const { return m_call; }

        static MsgReportCall* create(Kind kind, const TTCall& call) {
            return new MsgReportCall(kind, call);
        }

    private:
        Kind m_kind;
        TTCall m_call;

        MsgReportCall(Kind kind, const TTCall& call) :
            Message(),
            m_kind(kind),
            m_call(call)
        { }
    };

    //! The state of the system and of the voice channels (to the GUI, periodic)
    class MsgReportStatus : public Message {
        MESSAGE_CLASS_DECLARATION

    public:
        struct VoiceChannelState
        {
            QString m_id;
            bool m_found = false;       //!< The DSD demodulator exists
            bool m_tuned = false;
            double m_frequencyHz = 0.0;
            bool m_tdma = false;
            bool m_audible = false;
            QString m_calls;            //!< Text of its active calls
        };

        bool m_controlFound = false;
        bool m_controlAlive = false;
        bool m_controlLocked = false;
        QString m_controlProtocol;
        double m_controlFrequencyHz = 0.0;
        quint32 m_wacn = 0;
        int m_sysid = -1;
        int m_rfss = -1;
        int m_site = -1;
        int m_nac = -1;
        int m_grants = 0;               //!< Grants received since enabled
        int m_patches = 0;
        QString m_message;              //!< A warning (frequency outside the device, no channel...)
        QList<VoiceChannelState> m_voiceChannels;

        static MsgReportStatus* create() { return new MsgReportStatus(); }

    private:
        MsgReportStatus() : Message() {}
    };

    //! The DSD demodulators the tracker can use (to the GUI)
    class MsgReportChannels : public Message {
        MESSAGE_CLASS_DECLARATION

    public:
        const AvailableChannelOrFeatureList& getChannels() const { return m_channels; }

        static MsgReportChannels* create(const AvailableChannelOrFeatureList& channels) {
            return new MsgReportChannels(channels);
        }

    private:
        AvailableChannelOrFeatureList m_channels;

        MsgReportChannels(const AvailableChannelOrFeatureList& channels) :
            Message(),
            m_channels(channels)
        { }
    };

    //! Add DSD demodulators to a device set for the voice channel pool (from the GUI)
    class MsgAddVoiceChannels : public Message {
        MESSAGE_CLASS_DECLARATION

    public:
        int getDeviceSetIndex() const { return m_deviceSetIndex; }
        int getCount() const { return m_count; }

        static MsgAddVoiceChannels* create(int deviceSetIndex, int count) {
            return new MsgAddVoiceChannels(deviceSetIndex, count);
        }

    private:
        int m_deviceSetIndex;
        int m_count;

        MsgAddVoiceChannels(int deviceSetIndex, int count) :
            Message(),
            m_deviceSetIndex(deviceSetIndex),
            m_count(count)
        { }
    };

    TrunkTracker(WebAPIAdapterInterface *webAPIAdapterInterface);
    ~TrunkTracker() override;

    void destroy() override { delete this; }
    bool handleMessage(const Message& cmd) override;

    void getIdentifier(QString& id) const override { id = objectName(); }
    QString getIdentifier() const override { return objectName(); }
    void getTitle(QString& title) const override { title = m_settings.m_title; }

    QByteArray serialize() const override;
    bool deserialize(const QByteArray& data) override;

    const AvailableChannelOrFeatureList& getAvailableChannels() const { return m_availableChannels; }

    static const char* const m_featureIdURI;
    static const char* const m_featureId;

private:
    /** The controller's requests carried out on SDRangel channels */
    class Actions : public TTActions
    {
    public:
        explicit Actions(TrunkTracker& tracker) : m_tracker(tracker) {}
        bool canTune(int voiceChannel, double frequencyHz) const override;
        void tune(int voiceChannel, double frequencyHz, bool tdma) override;
        void release(int voiceChannel) override;
        void setAudible(int voiceChannel, bool audible) override;
        void tuneControl(double frequencyHz) override;
        void callStarted(const TTCall& call) override;
        void callUpdated(const TTCall& call) override;
        void callEnded(const TTCall& call) override;
    private:
        TrunkTracker& m_tracker;
    };

    struct DeviceSpan
    {
        double m_centerHz = 0.0;
        double m_spanHz = 0.0;
        bool m_valid = false;
    };

    TrunkTrackerSettings m_settings;
    Actions m_actions;
    TTController m_controller;
    AvailableChannelOrFeatureHandler m_availableChannelHandler;
    AvailableChannelOrFeatureList m_availableChannels;
    ChannelAPI *m_controlChannel;
    QList<ChannelAPI*> m_voiceChannels;     //!< Indexed as the settings' voice channels, null when not found
    QMap<int, DeviceSpan> m_deviceSpans;    //!< Device set index to its tuning range, refreshed on tick
    QTimer m_timer;
    int m_ticks;
    quint32 m_wacn;
    int m_sysid;
    int m_rfss;
    int m_site;
    int m_nac;
    bool m_controlLocked;
    QString m_controlProtocol;
    double m_controlFrequencyHz;
    int m_grants;
    QString m_warning;
    QFile m_logFile;

    void applySettings(const TrunkTrackerSettings& settings, const QStringList& settingsKeys, bool force = false);
    void resolveChannels();
    void notifyChannels();
    void sendStatus();
    void handleTrunking(const MsgDVTrunking& msg);
    int voiceIndexOf(const QObject *channel) const;
    ChannelAPI *channelOfLongId(const QString& longId) const;
    DeviceSpan spanOf(int deviceSetIndex);
    bool setOffset(ChannelAPI *channel, double frequencyHz);
    void muteVoiceChannels();
    void openLogFile();
    void logCall(const TTCall& call);
    QString systemText() const;

private slots:
    void handleChannelMessageQueue(MessageQueue *messageQueue);
    void channelsChanged(const QStringList& renameFrom, const QStringList& renameTo, const QStringList& removed, const QStringList& added);
    void tick();
};

#endif // INCLUDE_FEATURE_TRUNKTRACKER_H_
