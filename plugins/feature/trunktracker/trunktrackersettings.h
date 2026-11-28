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

#ifndef INCLUDE_FEATURE_TRUNKTRACKERSETTINGS_H_
#define INCLUDE_FEATURE_TRUNKTRACKERSETTINGS_H_

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <vector>

#include "trunktrackercontroller.h"

class Serializable;

struct TrunkTrackerSettings
{
    bool m_enabled;                 //!< Follow the control channel's grants
    QString m_controlChannel;       //!< Long id of the DSD demodulator on the control channel ("R0:0 DSDDemod")
    QStringList m_voiceChannels;    //!< Long ids of the DSD demodulators that follow the calls
    QString m_controlFrequencies;   //!< Control channel frequencies in MHz, comma separated, hunted in turn
    QString m_systemName;
    int m_hangMs;
    int m_grantTimeoutMs;
    int m_controlTimeoutMs;
    bool m_ignoreEncrypted;
    bool m_followUnitCalls;
    bool m_singleAudio;
    bool m_followUnlisted;
    bool m_logToFile;
    QString m_logFileName;          //!< Call log as CSV, appended
    std::vector<TTAlias> m_aliases;

    QString m_title;
    quint32 m_rgbColor;
    bool m_useReverseAPI;
    QString m_reverseAPIAddress;
    uint16_t m_reverseAPIPort;
    uint16_t m_reverseAPIFeatureSetIndex;
    uint16_t m_reverseAPIFeatureIndex;
    Serializable *m_rollupState;
    int m_workspaceIndex;
    QByteArray m_geometryBytes;

    TrunkTrackerSettings();
    void resetToDefaults();
    QByteArray serialize() const;
    bool deserialize(const QByteArray& data);
    void setRollupState(Serializable *rollupState) { m_rollupState = rollupState; }
    void applySettings(const QStringList& settingsKeys, const TrunkTrackerSettings& settings);

    //! The control frequencies in Hz
    std::vector<double> getControlFrequenciesHz() const;
    //! The controller's configuration from the settings
    TTController::Config getControllerConfig() const;

    //! Aliases as CSV (header line: type,min,max,protocol,name,group,priority,record,color)
    static QString aliasesToCSV(const std::vector<TTAlias>& aliases);
    //! Aliases from CSV, false with an error when a line cannot be read
    static bool aliasesFromCSV(const QString& csv, std::vector<TTAlias>& aliases, QString& error);
    static QStringList splitCSVLine(const QString& line);
    static QString csvField(const QString& field);
};

#endif // INCLUDE_FEATURE_TRUNKTRACKERSETTINGS_H_
