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

#include <cmath>

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariant>

#include "channel/channelapi.h"
#include "channel/channelwebapiutils.h"
#include "dsp/dv/dvtrunking.h"
#include "util/messagequeue.h"
#include "maincore.h"

#include "trunktracker.h"

MESSAGE_CLASS_DEFINITION(TrunkTracker::MsgConfigureTrunkTracker, Message)
MESSAGE_CLASS_DEFINITION(TrunkTracker::MsgReportCall, Message)
MESSAGE_CLASS_DEFINITION(TrunkTracker::MsgReportStatus, Message)
MESSAGE_CLASS_DEFINITION(TrunkTracker::MsgReportChannels, Message)
MESSAGE_CLASS_DEFINITION(TrunkTracker::MsgAddVoiceChannels, Message)

const char* const TrunkTracker::m_featureIdURI = "sdrangel.feature.trunktracker";
const char* const TrunkTracker::m_featureId = "TrunkTracker";

static const char* const dsdDemodURI = "sdrangel.channel.dsddemod";

TrunkTracker::TrunkTracker(WebAPIAdapterInterface *webAPIAdapterInterface) :
    Feature(m_featureIdURI, webAPIAdapterInterface),
    m_actions(*this),
    m_controller(m_actions),
    m_availableChannelHandler(QStringList{dsdDemodURI}, QStringList{"trunking"}, "RM"),
    m_controlChannel(nullptr),
    m_ticks(0),
    m_wacn(0),
    m_sysid(-1),
    m_rfss(-1),
    m_site(-1),
    m_nac(-1),
    m_controlLocked(false),
    m_controlFrequencyHz(0.0),
    m_grants(0)
{
    qDebug("TrunkTracker::TrunkTracker: webAPIAdapterInterface: %p", webAPIAdapterInterface);
    setObjectName(m_featureId);
    setState(StIdle);

    QObject::connect(
        &m_availableChannelHandler,
        &AvailableChannelOrFeatureHandler::messageEnqueued,
        this,
        &TrunkTracker::handleChannelMessageQueue
    );
    QObject::connect(
        &m_availableChannelHandler,
        &AvailableChannelOrFeatureHandler::channelsOrFeaturesChanged,
        this,
        &TrunkTracker::channelsChanged
    );
    m_availableChannelHandler.scanAvailableChannelsAndFeatures();
    m_availableChannels = m_availableChannelHandler.getAvailableChannelOrFeatureList();
    resolveChannels();

    QObject::connect(&m_timer, &QTimer::timeout, this, &TrunkTracker::tick);
    m_timer.start(200);
}

TrunkTracker::~TrunkTracker()
{
    m_timer.stop();
    QObject::disconnect(&m_timer, &QTimer::timeout, this, &TrunkTracker::tick);
    QObject::disconnect(
        &m_availableChannelHandler,
        &AvailableChannelOrFeatureHandler::messageEnqueued,
        this,
        &TrunkTracker::handleChannelMessageQueue
    );
    QObject::disconnect(
        &m_availableChannelHandler,
        &AvailableChannelOrFeatureHandler::channelsOrFeaturesChanged,
        this,
        &TrunkTracker::channelsChanged
    );
    // No reset of the controller here: at exit the channels it would mute may be gone already

    if (m_logFile.isOpen()) {
        m_logFile.close();
    }
}

bool TrunkTracker::handleMessage(const Message& cmd)
{
    if (MsgConfigureTrunkTracker::match(cmd))
    {
        const MsgConfigureTrunkTracker& cfg = (const MsgConfigureTrunkTracker&) cmd;
        qDebug() << "TrunkTracker::handleMessage: MsgConfigureTrunkTracker";
        applySettings(cfg.getSettings(), cfg.getSettingsKeys(), cfg.getForce());
        return true;
    }
    else if (MsgAddVoiceChannels::match(cmd))
    {
        const MsgAddVoiceChannels& add = (const MsgAddVoiceChannels&) cmd;

        for (int i = 0; i < add.getCount(); i++) {
            ChannelWebAPIUtils::addChannel(add.getDeviceSetIndex(), dsdDemodURI, 0);
        }

        return true;
    }

    return false;
}

QByteArray TrunkTracker::serialize() const
{
    return m_settings.serialize();
}

bool TrunkTracker::deserialize(const QByteArray& data)
{
    bool ok = m_settings.deserialize(data);

    if (!ok) {
        m_settings.resetToDefaults();
    }

    MsgConfigureTrunkTracker *msg = MsgConfigureTrunkTracker::create(m_settings, QStringList(), true);
    m_inputMessageQueue.push(msg);
    return ok;
}

void TrunkTracker::applySettings(const TrunkTrackerSettings& settings, const QStringList& settingsKeys, bool force)
{
    qDebug() << "TrunkTracker::applySettings:" << settingsKeys << " force: " << force;
    const bool wasEnabled = m_settings.m_enabled;
    const QStringList previousVoice = m_settings.m_voiceChannels;
    const QString previousControl = m_settings.m_controlChannel;

    if (force) {
        m_settings = settings;
    } else {
        m_settings.applySettings(settingsKeys, settings);
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool channelSetChanged = force || (previousVoice != m_settings.m_voiceChannels) || (previousControl != m_settings.m_controlChannel);

    if (channelSetChanged || (wasEnabled != m_settings.m_enabled))
    {
        m_controller.setVoiceChannelCount(m_settings.m_voiceChannels.size(), now);
        resolveChannels();

        if (m_settings.m_enabled) {
            muteVoiceChannels();
        }
    }

    m_controller.setConfig(m_settings.getControllerConfig());

    if (force || settingsKeys.contains("aliases"))
    {
        m_controller.getAliases().clear();

        for (const TTAlias& alias : m_settings.m_aliases) {
            m_controller.getAliases().add(alias);
        }
    }

    if (force || settingsKeys.contains("controlFrequencies") || (wasEnabled != m_settings.m_enabled)) {
        m_controller.setControlFrequencies(m_settings.m_enabled ? m_settings.getControlFrequenciesHz() : std::vector<double>());
    }

    if (!m_settings.m_enabled && wasEnabled)
    {
        m_controller.reset(now);
        m_grants = 0;
    }

    if (force || settingsKeys.contains("logToFile") || settingsKeys.contains("logFileName")) {
        openLogFile();
    }

    setState(m_settings.m_enabled ? StRunning : StIdle);
}

void TrunkTracker::openLogFile()
{
    if (m_logFile.isOpen()) {
        m_logFile.close();
    }

    if (!m_settings.m_logToFile || m_settings.m_logFileName.isEmpty()) {
        return;
    }

    QString fileName = m_settings.m_logFileName;

    if (QFileInfo(fileName).isRelative())
    {
        QDir dir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/SDRangel");
        dir.mkpath(".");
        fileName = dir.filePath(fileName);
    }

    m_logFile.setFileName(fileName);
    const bool exists = m_logFile.exists() && (m_logFile.size() > 0);

    if (!m_logFile.open(QIODevice::Append | QIODevice::Text))
    {
        qWarning() << "TrunkTracker::openLogFile: cannot open" << fileName;
        m_warning = "cannot open log file " + fileName;
        return;
    }

    if (!exists)
    {
        QTextStream out(&m_logFile);
        out << "start,end,duration_s,system,protocol,frequency_mhz,slot,talkgroup,alias,source,source_alias,priority,encrypted,emergency,status\n";
    }
}

void TrunkTracker::logCall(const TTCall& call)
{
    if (!m_logFile.isOpen()) {
        return;
    }

    const QString start = QDateTime::fromMSecsSinceEpoch(call.m_startMs).toString(Qt::ISODate);
    const QString end = QDateTime::fromMSecsSinceEpoch(call.m_endMs).toString(Qt::ISODate);
    QTextStream out(&m_logFile);
    out << start << ","
        << end << ","
        << QString::number((call.m_endMs - call.m_startMs) / 1000.0, 'f', 1) << ","
        << TrunkTrackerSettings::csvField(m_settings.m_systemName) << ","
        << QString::fromStdString(call.m_protocol) << ","
        << QString::number(call.m_frequencyHz * 1e-6, 'f', 5) << ","
        << call.m_slot << ","
        << call.m_talkgroup << ","
        << TrunkTrackerSettings::csvField(QString::fromStdString(call.m_alias)) << ","
        << call.m_source << ","
        << TrunkTrackerSettings::csvField(QString::fromStdString(call.m_sourceAlias)) << ","
        << call.m_priority << ","
        << (call.m_encrypted ? 1 : 0) << ","
        << (call.m_emergency ? 1 : 0) << ","
        << TrunkTrackerSettings::csvField(QString::fromStdString(call.m_status)) << "\n";
    out.flush();
}

ChannelAPI *TrunkTracker::channelOfLongId(const QString& longId) const
{
    if (longId.isEmpty()) {
        return nullptr;
    }

    const int index = m_availableChannels.indexOfLongId(longId);

    if (index < 0) {
        return nullptr;
    }

    return qobject_cast<ChannelAPI*>(m_availableChannels.at(index).m_object);
}

void TrunkTracker::resolveChannels()
{
    m_controlChannel = channelOfLongId(m_settings.m_controlChannel);
    m_voiceChannels.clear();

    for (const QString& id : m_settings.m_voiceChannels)
    {
        ChannelAPI *channel = channelOfLongId(id);
        // The control channel cannot be its own voice channel
        m_voiceChannels.append(channel == m_controlChannel ? nullptr : channel);
    }
}

int TrunkTracker::voiceIndexOf(const QObject *channel) const
{
    for (int i = 0; i < m_voiceChannels.size(); i++)
    {
        if (m_voiceChannels[i] && (m_voiceChannels[i] == channel)) {
            return i;
        }
    }

    return -1;
}

void TrunkTracker::notifyChannels()
{
    if (getMessageQueueToGUI()) {
        getMessageQueueToGUI()->push(MsgReportChannels::create(m_availableChannels));
    }
}

void TrunkTracker::channelsChanged(const QStringList& renameFrom, const QStringList& renameTo, const QStringList& removed, const QStringList& added)
{
    (void) removed;
    (void) added;
    m_availableChannels = m_availableChannelHandler.getAvailableChannelOrFeatureList();
    bool renamed = false;

    // Channels move up when one before them is removed: follow them
    for (int i = 0; (i < renameFrom.size()) && (i < renameTo.size()); i++)
    {
        if (m_settings.m_controlChannel == renameFrom[i])
        {
            m_settings.m_controlChannel = renameTo[i];
            renamed = true;
        }

        for (QString& id : m_settings.m_voiceChannels)
        {
            if (id == renameFrom[i])
            {
                id = renameTo[i];
                renamed = true;
            }
        }
    }

    resolveChannels();
    notifyChannels();

    if (renamed && getMessageQueueToGUI()) {
        getMessageQueueToGUI()->push(MsgConfigureTrunkTracker::create(m_settings, QStringList{"controlChannel", "voiceChannels"}, false));
    }
}

void TrunkTracker::handleChannelMessageQueue(MessageQueue *messageQueue)
{
    Message *message;

    while ((message = messageQueue->pop()) != nullptr)
    {
        if (MsgDVTrunking::match(*message)) {
            handleTrunking(*static_cast<const MsgDVTrunking*>(message));
        }

        delete message;
    }
}

void TrunkTracker::handleTrunking(const MsgDVTrunking& msg)
{
    if (!m_settings.m_enabled) {
        return;
    }

    const QObject *channel = msg.getChannel();
    const DVTrunkingEvent& e = msg.getEvent();
    const bool fromControl = m_controlChannel && (channel == m_controlChannel);
    const int voice = voiceIndexOf(channel);

    if (!fromControl && (voice < 0)) {
        return; // a DSD demodulator that is not ours
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    switch (e.kind)
    {
    case DVTrunkingEvent::Grant:
    case DVTrunkingEvent::GrantUpdate:
    {
        TTGrant grant;
        grant.m_protocol = e.tdma ? "P25P2" : e.protocol.toStdString();
        grant.m_frequencyHz = (double) e.frequencyHz;
        grant.m_slot = e.slot;
        grant.m_tdma = e.tdma;
        grant.m_talkgroup = e.talkgroup;
        grant.m_source = e.source;
        grant.m_group = e.group;
        grant.m_encrypted = e.encrypted;
        grant.m_emergency = e.emergency;
        grant.m_update = e.kind == DVTrunkingEvent::GrantUpdate;

        if (fromControl) {
            m_grants++;
        }

        m_controller.onGrant(grant, now);
        break;
    }
    case DVTrunkingEvent::NetworkStatus:
        if (fromControl)
        {
            m_wacn = e.wacn;
            m_sysid = e.sysid;

            if (e.nac >= 0) {
                m_nac = e.nac;
            }

            m_controller.onControlActivity(now);
        }
        break;
    case DVTrunkingEvent::SiteStatus:
        if (fromControl)
        {
            m_sysid = e.sysid;
            m_rfss = e.rfss;
            m_site = e.site;
            m_controller.onControlActivity(now);
        }
        break;
    case DVTrunkingEvent::PatchAdd:
    case DVTrunkingEvent::PatchDelete:
    {
        const uint32_t members[3] = { e.members[0], e.members[1], e.members[2] };
        m_controller.onPatch(e.talkgroup, members, e.kind == DVTrunkingEvent::PatchAdd);
        break;
    }
    case DVTrunkingEvent::ChannelStatus:
        if (fromControl)
        {
            m_controlLocked = e.locked;
            m_controlProtocol = e.protocol;

            if (e.locked && e.protocol.startsWith("P25"))
            {
                m_controller.onControlActivity(now);

                if ((e.protocol == "P25") && (e.nac >= 0)) {
                    m_nac = e.nac;
                }
            }
        }

        if (voice >= 0)
        {
            const bool voiceHeard[2] = { e.slotVoice[0], e.slotVoice[1] };
            const uint32_t talkgroup[2] = { e.slotTalkgroup[0], e.slotTalkgroup[1] };
            const uint32_t source[2] = { e.slotSource[0], e.slotSource[1] };
            m_controller.onVoiceStatus(voice, e.locked, voiceHeard, talkgroup, source, now);
        }
        break;
    }
}

TrunkTracker::DeviceSpan TrunkTracker::spanOf(int deviceSetIndex)
{
    auto it = m_deviceSpans.find(deviceSetIndex);

    if (it != m_deviceSpans.end()) {
        return it.value();
    }

    DeviceSpan span;
    double centerHz;
    int sampleRate;

    if (ChannelWebAPIUtils::getCenterFrequency(deviceSetIndex, centerHz) && ChannelWebAPIUtils::getDevSampleRate(deviceSetIndex, sampleRate) && (sampleRate > 0))
    {
        int log2Decim = 0;

        if (!ChannelWebAPIUtils::getSoftDecim(deviceSetIndex, log2Decim) || (log2Decim < 0) || (log2Decim > 6)) {
            log2Decim = 0;
        }

        span.m_centerHz = centerHz;
        span.m_spanHz = (double) sampleRate / (1 << log2Decim);
        span.m_valid = true;
    }

    m_deviceSpans.insert(deviceSetIndex, span);
    return span;
}

bool TrunkTracker::setOffset(ChannelAPI *channel, double frequencyHz)
{
    if (!channel) {
        return false;
    }

    const DeviceSpan span = spanOf(channel->getDeviceSetIndex());

    if (!span.m_valid) {
        return false;
    }

    const double offset = frequencyHz - span.m_centerHz;

    if (std::fabs(offset) > span.m_spanHz / 2.0) {
        return false;
    }

    return ChannelWebAPIUtils::setFrequencyOffset(channel->getDeviceSetIndex(), channel->getIndexInDeviceSet(), (int) std::lround(offset));
}

void TrunkTracker::muteVoiceChannels()
{
    for (ChannelAPI *channel : m_voiceChannels)
    {
        if (channel) {
            ChannelWebAPIUtils::setAudioMute(channel->getDeviceSetIndex(), channel->getIndexInDeviceSet(), true);
        }
    }
}

void TrunkTracker::tick()
{
    m_deviceSpans.clear();  // device frequency and rate may have changed
    m_ticks++;

    if (m_settings.m_enabled) {
        m_controller.tick(QDateTime::currentMSecsSinceEpoch());
    }

    if ((m_ticks % 2) == 0) {
        sendStatus();
    }
}

QString TrunkTracker::systemText() const
{
    QString text;

    if (m_wacn != 0) {
        text += QString("WACN %1 ").arg(m_wacn, 5, 16, QChar('0')).toUpper();
    }
    if (m_sysid >= 0) {
        text += QString("SYS %1 ").arg(m_sysid, 3, 16, QChar('0')).toUpper();
    }
    if (m_nac >= 0) {
        text += QString("NAC %1 ").arg(m_nac, 3, 16, QChar('0')).toUpper();
    }
    if (m_rfss >= 0) {
        text += QString("RFSS %1 SITE %2").arg(m_rfss).arg(m_site);
    }

    return text.trimmed();
}

void TrunkTracker::sendStatus()
{
    if (!getMessageQueueToGUI()) {
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    MsgReportStatus *msg = MsgReportStatus::create();
    msg->m_controlFound = m_controlChannel != nullptr;
    msg->m_controlAlive = m_settings.m_enabled && m_controller.isControlAlive(now);
    msg->m_controlLocked = m_controlLocked;
    msg->m_controlProtocol = m_controlProtocol;
    msg->m_controlFrequencyHz = m_controlFrequencyHz;
    msg->m_wacn = m_wacn;
    msg->m_sysid = m_sysid;
    msg->m_rfss = m_rfss;
    msg->m_site = m_site;
    msg->m_nac = m_nac;
    msg->m_grants = m_grants;
    msg->m_patches = (int) m_controller.getPatches().size();
    msg->m_message = m_warning;

    const std::vector<TTController::VoiceChannel>& channels = m_controller.getChannels();

    for (int i = 0; i < m_settings.m_voiceChannels.size(); i++)
    {
        MsgReportStatus::VoiceChannelState state;
        state.m_id = m_settings.m_voiceChannels[i];
        state.m_found = (i < m_voiceChannels.size()) && m_voiceChannels[i];

        if (i < (int) channels.size())
        {
            const TTController::VoiceChannel& c = channels[i];
            state.m_tuned = c.m_tuned;
            state.m_frequencyHz = c.m_frequencyHz;
            state.m_tdma = c.m_tdma;
            state.m_audible = c.m_audible;
            QStringList calls;

            for (const TTController::SlotState& s : c.m_slots)
            {
                if (!s.m_active) {
                    continue;
                }

                QString call = QString("TG %1").arg(s.m_call.m_talkgroup);

                if (!s.m_call.m_alias.empty()) {
                    call += " " + QString::fromStdString(s.m_call.m_alias);
                }
                if (c.m_tdma) {
                    call = QString("S%1 ").arg(s.m_call.m_slot) + call;
                }

                calls.append(call);
            }

            state.m_calls = calls.join(" | ");
        }

        msg->m_voiceChannels.append(state);
    }

    getMessageQueueToGUI()->push(msg);
}

// Actions on the channels -------------------------------------------------------------------

bool TrunkTracker::Actions::canTune(int voiceChannel, double frequencyHz) const
{
    if ((voiceChannel < 0) || (voiceChannel >= m_tracker.m_voiceChannels.size())) {
        return false;
    }

    ChannelAPI *channel = m_tracker.m_voiceChannels[voiceChannel];

    if (!channel) {
        return false;
    }

    const DeviceSpan span = m_tracker.spanOf(channel->getDeviceSetIndex());

    // Half a 12.5 kHz channel inside the edge of the device's bandwidth
    return span.m_valid && (std::fabs(frequencyHz - span.m_centerHz) < span.m_spanHz / 2.0 - 6250.0);
}

void TrunkTracker::Actions::tune(int voiceChannel, double frequencyHz, bool tdma)
{
    if ((voiceChannel < 0) || (voiceChannel >= m_tracker.m_voiceChannels.size())) {
        return;
    }

    ChannelAPI *channel = m_tracker.m_voiceChannels[voiceChannel];

    if (!m_tracker.setOffset(channel, frequencyHz))
    {
        m_tracker.m_warning = QString("cannot tune voice channel %1 to %2 MHz").arg(voiceChannel + 1).arg(frequencyHz * 1e-6, 0, 'f', 5);
        return;
    }

    // Phase 2 voice is scrambled with the system's identity
    if (tdma && channel && (m_tracker.m_wacn != 0) && (m_tracker.m_sysid >= 0) && (m_tracker.m_nac >= 0))
    {
        ChannelWebAPIUtils::patchChannelSetting(channel, "p25p2Wacn", QVariant((int) m_tracker.m_wacn));
        ChannelWebAPIUtils::patchChannelSetting(channel, "p25p2Sysid", QVariant(m_tracker.m_sysid));
        ChannelWebAPIUtils::patchChannelSetting(channel, "p25p2Nac", QVariant(m_tracker.m_nac));
    }
}

void TrunkTracker::Actions::release(int voiceChannel)
{
    (void) voiceChannel; // stays on its frequency, muted (setAudible), ready for the next call there
}

void TrunkTracker::Actions::setAudible(int voiceChannel, bool audible)
{
    if ((voiceChannel < 0) || (voiceChannel >= m_tracker.m_voiceChannels.size())) {
        return;
    }

    ChannelAPI *channel = m_tracker.m_voiceChannels[voiceChannel];

    if (channel) {
        ChannelWebAPIUtils::setAudioMute(channel->getDeviceSetIndex(), channel->getIndexInDeviceSet(), !audible);
    }
}

void TrunkTracker::Actions::tuneControl(double frequencyHz)
{
    m_tracker.m_controlFrequencyHz = frequencyHz;
    m_tracker.m_controlLocked = false;

    if (!m_tracker.m_controlChannel)
    {
        m_tracker.m_warning = "no control channel demodulator selected";
        return;
    }

    if (!m_tracker.setOffset(m_tracker.m_controlChannel, frequencyHz)) {
        m_tracker.m_warning = QString("control channel %1 MHz is outside the device bandwidth").arg(frequencyHz * 1e-6, 0, 'f', 5);
    } else {
        m_tracker.m_warning.clear();
    }
}

void TrunkTracker::Actions::callStarted(const TTCall& call)
{
    if (m_tracker.getMessageQueueToGUI()) {
        m_tracker.getMessageQueueToGUI()->push(MsgReportCall::create(MsgReportCall::Started, call));
    }
}

void TrunkTracker::Actions::callUpdated(const TTCall& call)
{
    if (m_tracker.getMessageQueueToGUI()) {
        m_tracker.getMessageQueueToGUI()->push(MsgReportCall::create(MsgReportCall::Updated, call));
    }
}

void TrunkTracker::Actions::callEnded(const TTCall& call)
{
    m_tracker.logCall(call);

    if (m_tracker.getMessageQueueToGUI()) {
        m_tracker.getMessageQueueToGUI()->push(MsgReportCall::create(MsgReportCall::Ended, call));
    }
}
