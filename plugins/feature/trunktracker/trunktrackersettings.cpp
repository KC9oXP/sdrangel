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

#include <QColor>
#include <QRegularExpression>

#include <utility>

#include "util/simpleserializer.h"
#include "settings/serializable.h"

#include "trunktrackersettings.h"

TrunkTrackerSettings::TrunkTrackerSettings() :
    m_rollupState(nullptr)
{
    resetToDefaults();
}

void TrunkTrackerSettings::resetToDefaults()
{
    m_enabled = false;
    m_controlChannel.clear();
    m_voiceChannels.clear();
    m_controlFrequencies.clear();
    m_systemName.clear();
    m_hangMs = 1500;
    m_grantTimeoutMs = 3000;
    m_controlTimeoutMs = 5000;
    m_ignoreEncrypted = true;
    m_followUnitCalls = false;
    m_singleAudio = true;
    m_followUnlisted = true;
    m_logToFile = false;
    m_logFileName = "trunktracker_calls.csv";
    m_aliases.clear();
    m_title = "Trunk Tracker";
    m_rgbColor = QColor(225, 25, 99).rgb();
    m_useReverseAPI = false;
    m_reverseAPIAddress = "127.0.0.1";
    m_reverseAPIPort = 8888;
    m_reverseAPIFeatureSetIndex = 0;
    m_reverseAPIFeatureIndex = 0;
    m_workspaceIndex = 0;
    m_geometryBytes.clear();
}

QByteArray TrunkTrackerSettings::serialize() const
{
    SimpleSerializer s(1);

    s.writeBool(1, m_enabled);
    s.writeString(2, m_controlChannel);
    s.writeString(3, m_voiceChannels.join("\n"));
    s.writeString(4, m_controlFrequencies);
    s.writeString(5, m_systemName);
    s.writeS32(6, m_hangMs);
    s.writeS32(7, m_grantTimeoutMs);
    s.writeS32(8, m_controlTimeoutMs);
    s.writeBool(9, m_ignoreEncrypted);
    s.writeBool(10, m_followUnitCalls);
    s.writeBool(11, m_singleAudio);
    s.writeBool(12, m_followUnlisted);
    s.writeBool(13, m_logToFile);
    s.writeString(14, m_logFileName);
    s.writeString(15, aliasesToCSV(m_aliases));

    s.writeString(20, m_title);
    s.writeU32(21, m_rgbColor);
    s.writeBool(22, m_useReverseAPI);
    s.writeString(23, m_reverseAPIAddress);
    s.writeU32(24, m_reverseAPIPort);
    s.writeU32(25, m_reverseAPIFeatureSetIndex);
    s.writeU32(26, m_reverseAPIFeatureIndex);

    if (m_rollupState) {
        s.writeBlob(27, m_rollupState->serialize());
    }

    s.writeS32(28, m_workspaceIndex);
    s.writeBlob(29, m_geometryBytes);

    return s.final();
}

bool TrunkTrackerSettings::deserialize(const QByteArray& data)
{
    SimpleDeserializer d(data);

    if (!d.isValid())
    {
        resetToDefaults();
        return false;
    }

    if (d.getVersion() == 1)
    {
        QByteArray bytetmp;
        uint32_t utmp;
        QString strtmp;

        d.readBool(1, &m_enabled, false);
        d.readString(2, &m_controlChannel, "");
        d.readString(3, &strtmp, "");
        m_voiceChannels = strtmp.isEmpty() ? QStringList() : strtmp.split("\n");
        d.readString(4, &m_controlFrequencies, "");
        d.readString(5, &m_systemName, "");
        d.readS32(6, &m_hangMs, 1500);
        d.readS32(7, &m_grantTimeoutMs, 3000);
        d.readS32(8, &m_controlTimeoutMs, 5000);
        d.readBool(9, &m_ignoreEncrypted, true);
        d.readBool(10, &m_followUnitCalls, false);
        d.readBool(11, &m_singleAudio, true);
        d.readBool(12, &m_followUnlisted, true);
        d.readBool(13, &m_logToFile, false);
        d.readString(14, &m_logFileName, "trunktracker_calls.csv");
        d.readString(15, &strtmp, "");
        QString error;
        m_aliases.clear();
        aliasesFromCSV(strtmp, m_aliases, error);

        d.readString(20, &m_title, "Trunk Tracker");
        d.readU32(21, &m_rgbColor, QColor(225, 25, 99).rgb());
        d.readBool(22, &m_useReverseAPI, false);
        d.readString(23, &m_reverseAPIAddress, "127.0.0.1");
        d.readU32(24, &utmp, 0);

        if ((utmp > 1023) && (utmp < 65535)) {
            m_reverseAPIPort = utmp;
        } else {
            m_reverseAPIPort = 8888;
        }

        d.readU32(25, &utmp, 0);
        m_reverseAPIFeatureSetIndex = utmp > 99 ? 99 : utmp;
        d.readU32(26, &utmp, 0);
        m_reverseAPIFeatureIndex = utmp > 99 ? 99 : utmp;

        if (m_rollupState)
        {
            d.readBlob(27, &bytetmp);
            m_rollupState->deserialize(bytetmp);
        }

        d.readS32(28, &m_workspaceIndex, 0);
        d.readBlob(29, &m_geometryBytes);

        return true;
    }
    else
    {
        resetToDefaults();
        return false;
    }
}

void TrunkTrackerSettings::applySettings(const QStringList& settingsKeys, const TrunkTrackerSettings& settings)
{
    if (settingsKeys.contains("enabled")) {
        m_enabled = settings.m_enabled;
    }
    if (settingsKeys.contains("controlChannel")) {
        m_controlChannel = settings.m_controlChannel;
    }
    if (settingsKeys.contains("voiceChannels")) {
        m_voiceChannels = settings.m_voiceChannels;
    }
    if (settingsKeys.contains("controlFrequencies")) {
        m_controlFrequencies = settings.m_controlFrequencies;
    }
    if (settingsKeys.contains("systemName")) {
        m_systemName = settings.m_systemName;
    }
    if (settingsKeys.contains("hangMs")) {
        m_hangMs = settings.m_hangMs;
    }
    if (settingsKeys.contains("grantTimeoutMs")) {
        m_grantTimeoutMs = settings.m_grantTimeoutMs;
    }
    if (settingsKeys.contains("controlTimeoutMs")) {
        m_controlTimeoutMs = settings.m_controlTimeoutMs;
    }
    if (settingsKeys.contains("ignoreEncrypted")) {
        m_ignoreEncrypted = settings.m_ignoreEncrypted;
    }
    if (settingsKeys.contains("followUnitCalls")) {
        m_followUnitCalls = settings.m_followUnitCalls;
    }
    if (settingsKeys.contains("singleAudio")) {
        m_singleAudio = settings.m_singleAudio;
    }
    if (settingsKeys.contains("followUnlisted")) {
        m_followUnlisted = settings.m_followUnlisted;
    }
    if (settingsKeys.contains("logToFile")) {
        m_logToFile = settings.m_logToFile;
    }
    if (settingsKeys.contains("logFileName")) {
        m_logFileName = settings.m_logFileName;
    }
    if (settingsKeys.contains("aliases")) {
        m_aliases = settings.m_aliases;
    }
    if (settingsKeys.contains("title")) {
        m_title = settings.m_title;
    }
    if (settingsKeys.contains("rgbColor")) {
        m_rgbColor = settings.m_rgbColor;
    }
    if (settingsKeys.contains("useReverseAPI")) {
        m_useReverseAPI = settings.m_useReverseAPI;
    }
    if (settingsKeys.contains("reverseAPIAddress")) {
        m_reverseAPIAddress = settings.m_reverseAPIAddress;
    }
    if (settingsKeys.contains("reverseAPIPort")) {
        m_reverseAPIPort = settings.m_reverseAPIPort;
    }
    if (settingsKeys.contains("reverseAPIFeatureSetIndex")) {
        m_reverseAPIFeatureSetIndex = settings.m_reverseAPIFeatureSetIndex;
    }
    if (settingsKeys.contains("reverseAPIFeatureIndex")) {
        m_reverseAPIFeatureIndex = settings.m_reverseAPIFeatureIndex;
    }
    if (settingsKeys.contains("workspaceIndex")) {
        m_workspaceIndex = settings.m_workspaceIndex;
    }
}

std::vector<double> TrunkTrackerSettings::getControlFrequenciesHz() const
{
    std::vector<double> frequencies;
    const QStringList parts = m_controlFrequencies.split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);

    for (const QString& part : parts)
    {
        bool ok;
        double mhz = part.toDouble(&ok);

        if (ok && (mhz > 0.0)) {
            frequencies.push_back(mhz > 1e5 ? mhz : mhz * 1e6); // Hz given as is
        }
    }

    return frequencies;
}

TTController::Config TrunkTrackerSettings::getControllerConfig() const
{
    TTController::Config config;
    config.m_hangMs = m_hangMs;
    config.m_grantTimeoutMs = m_grantTimeoutMs;
    config.m_controlTimeoutMs = m_controlTimeoutMs;
    config.m_ignoreEncrypted = m_ignoreEncrypted;
    config.m_followUnitCalls = m_followUnitCalls;
    config.m_singleAudio = m_singleAudio;
    config.m_followUnlisted = m_followUnlisted;
    return config;
}

QString TrunkTrackerSettings::csvField(const QString& field)
{
    if (field.contains(',') || field.contains('"') || field.contains('\n'))
    {
        QString quoted = field;
        quoted.replace("\"", "\"\"");
        return "\"" + quoted + "\"";
    }

    return field;
}

QStringList TrunkTrackerSettings::splitCSVLine(const QString& line)
{
    QStringList fields;
    QString field;
    bool quoted = false;

    for (int i = 0; i < line.size(); i++)
    {
        const QChar c = line[i];

        if (quoted)
        {
            if (c == '"')
            {
                if ((i + 1 < line.size()) && (line[i + 1] == '"'))
                {
                    field += '"';
                    i++;
                }
                else
                {
                    quoted = false;
                }
            }
            else
            {
                field += c;
            }
        }
        else if (c == '"')
        {
            quoted = true;
        }
        else if (c == ',')
        {
            fields.append(field);
            field.clear();
        }
        else
        {
            field += c;
        }
    }

    fields.append(field);
    return fields;
}

QString TrunkTrackerSettings::aliasesToCSV(const std::vector<TTAlias>& aliases)
{
    QString csv = "type,min,max,protocol,name,group,priority,record,color\n";

    for (const TTAlias& a : aliases)
    {
        csv += QString("%1,%2,%3,%4,%5,%6,%7,%8,%9\n")
            .arg(a.m_radio ? "radio" : "talkgroup")
            .arg(a.m_min)
            .arg(a.m_max)
            .arg(csvField(QString::fromStdString(a.m_protocol)))
            .arg(csvField(QString::fromStdString(a.m_name)))
            .arg(csvField(QString::fromStdString(a.m_group)))
            .arg(a.m_priority)
            .arg(a.m_record ? 1 : 0)
            .arg(QString::fromStdString(a.m_color));
    }

    return csv;
}

bool TrunkTrackerSettings::aliasesFromCSV(const QString& csv, std::vector<TTAlias>& aliases, QString& error)
{
    const QStringList lines = csv.split(QRegularExpression("\r?\n"), Qt::SkipEmptyParts);
    int lineNumber = 0;

    for (const QString& line : lines)
    {
        lineNumber++;

        if (line.startsWith("type,") || line.startsWith("#")) {
            continue; // header, comment
        }

        const QStringList f = splitCSVLine(line);

        if (f.size() < 3)
        {
            error = QString("line %1: expected at least type,min,max").arg(lineNumber);
            return false;
        }

        TTAlias a;
        bool okMin, okMax;
        a.m_radio = f[0].trimmed().compare("radio", Qt::CaseInsensitive) == 0;
        a.m_min = f[1].trimmed().toUInt(&okMin);
        a.m_max = f[2].trimmed().isEmpty() ? a.m_min : f[2].trimmed().toUInt(&okMax);

        if (f[2].trimmed().isEmpty()) {
            okMax = true;
        }

        if (!okMin || !okMax)
        {
            error = QString("line %1: identifier is not a number").arg(lineNumber);
            return false;
        }

        if (a.m_max < a.m_min) {
            std::swap(a.m_min, a.m_max);
        }

        a.m_protocol = f.size() > 3 ? f[3].trimmed().toStdString() : std::string();
        a.m_name = f.size() > 4 ? f[4].toStdString() : std::string();
        a.m_group = f.size() > 5 ? f[5].toStdString() : std::string();
        bool okPriority = true;
        a.m_priority = (f.size() > 6) && !f[6].trimmed().isEmpty() ? f[6].trimmed().toInt(&okPriority) : TTAlias::DefaultPriority;

        if (!okPriority || ((a.m_priority != TTAlias::DoNotMonitor) && ((a.m_priority < 1) || (a.m_priority > 100)))) {
            a.m_priority = TTAlias::DefaultPriority;
        }

        a.m_record = (f.size() > 7) && ((f[7].trimmed() == "1") || (f[7].trimmed().compare("true", Qt::CaseInsensitive) == 0));
        a.m_color = f.size() > 8 ? f[8].trimmed().toStdString() : std::string();
        aliases.push_back(a);
    }

    return true;
}
