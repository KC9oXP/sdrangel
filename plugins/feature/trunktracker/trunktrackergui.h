///////////////////////////////////////////////////////////////////////////////////
// Copyright (C) 2026 Michael Rippey, KC9OXP                                     //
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

#ifndef INCLUDE_FEATURE_TRUNKTRACKERGUI_H_
#define INCLUDE_FEATURE_TRUNKTRACKERGUI_H_

#include <QTimer>

#include "feature/featuregui.h"
#include "util/messagequeue.h"
#include "settings/rollupstate.h"
#include "availablechannelorfeature.h"

#include "trunktrackersettings.h"

class PluginAPI;
class FeatureUISet;
class Feature;
class TrunkTracker;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTableWidgetItem;
class QWidget;
struct TTCall;

class TrunkTrackerGUI : public FeatureGUI
{
    Q_OBJECT

public:
    static TrunkTrackerGUI* create(PluginAPI* pluginAPI, FeatureUISet *featureUISet, Feature *feature);
    void destroy() override;

    void resetToDefaults() override;
    QByteArray serialize() const override;
    bool deserialize(const QByteArray& data) override;
    MessageQueue *getInputMessageQueue() override { return &m_inputMessageQueue; }
    void setWorkspaceIndex(int index) override;
    int getWorkspaceIndex() const override { return m_settings.m_workspaceIndex; }
    void setGeometryBytes(const QByteArray& blob) override { m_settings.m_geometryBytes = blob; }
    QByteArray getGeometryBytes() const override { return m_settings.m_geometryBytes; }

private:
    enum CallColumn { CallStart, CallDuration, CallTalkgroup, CallAlias, CallSource, CallSourceAlias, CallFrequency, CallSlot, CallChannel, CallStatus, CallColumns };
    enum AliasColumn { AliasType, AliasMin, AliasMax, AliasName, AliasGroup, AliasPriority, AliasRecord, AliasProtocol, AliasColumns };
    enum VoiceColumn { VoiceIndex, VoiceId, VoiceFrequency, VoiceAudio, VoiceCalls, VoiceColumns };

    TrunkTracker *m_trunkTracker;
    TrunkTrackerSettings m_settings;
    QStringList m_settingsKeys;
    RollupState m_rollupState;
    MessageQueue m_inputMessageQueue;
    AvailableChannelOrFeatureList m_availableChannels;
    bool m_doApplySettings;
    bool m_aliasTableUpdating;
    QTimer m_aliasApplyTimer;   //!< Edits of the talkgroup table applied once typing stops
    QTimer m_durationTimer;

    // Settings
    QCheckBox *m_enabled;
    QComboBox *m_controlChannel;
    QLineEdit *m_controlFrequencies;
    QLineEdit *m_systemName;
    QLabel *m_systemStatus;
    QCheckBox *m_singleAudio;
    QCheckBox *m_ignoreEncrypted;
    QCheckBox *m_followUnlisted;
    QCheckBox *m_followUnitCalls;
    QSpinBox *m_hangMs;
    QSpinBox *m_grantTimeoutMs;
    QSpinBox *m_controlTimeoutMs;
    QCheckBox *m_logToFile;
    QLineEdit *m_logFileName;
    QListWidget *m_voiceChannelList;
    QSpinBox *m_addCount;
    QPushButton *m_addVoiceChannels;
    // Voice channels
    QTableWidget *m_voiceTable;
    // Talkgroups
    QTableWidget *m_aliasTable;
    QLineEdit *m_aliasFilter;
    // Calls
    QTableWidget *m_callTable;
    QLabel *m_callCount;
    int m_callsFollowed;

    explicit TrunkTrackerGUI(PluginAPI* pluginAPI, FeatureUISet *featureUISet, Feature *feature, QWidget* parent = nullptr);
    ~TrunkTrackerGUI() override;

    void buildUI();
    QWidget *buildSettingsSection(QWidget *parent);
    QWidget *buildVoiceSection(QWidget *parent);
    QWidget *buildTalkgroupSection(QWidget *parent);
    QWidget *buildCallSection(QWidget *parent);
    void blockApplySettings(bool block) { m_doApplySettings = !block; }
    void displaySettings();
    void displayAliases();
    void displayChannels();
    void applySetting(const QString& settingsKey) { applySettings(QStringList{settingsKey}); }
    void applySettings(const QStringList& settingsKeys, bool force = false);
    void applyAllSettings() { applySettings(QStringList(), true); }
    bool handleMessage(const Message& message);
    void reportCall(int kind, const TTCall& call);
    void reportStatus(const Message& message);
    int findCallRow(quint64 id) const;
    void setCallRow(int row, const TTCall& call);
    void aliasesFromTable();
    void importPlaylist();
    void importCSV();
    void exportCSV();
    void saveCallLog();
    void filterAliases(const QString& text);
    static QString frequencyText(double frequencyHz);
    static QString priorityText(int priority);

private slots:
    void onMenuDialogCalled(const QPoint &p);
    void onWidgetRolled(QWidget* widget, bool rollDown);
    void handleInputMessages();
    void updateDurations();
};

#endif // INCLUDE_FEATURE_TRUNKTRACKERGUI_H_
