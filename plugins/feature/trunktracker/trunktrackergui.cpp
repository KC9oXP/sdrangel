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

#include <algorithm>
#include <functional>

#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>

#include "gui/basicfeaturesettingsdialog.h"
#include "gui/dialogpositioner.h"
#include "feature/featureuiset.h"
#include "maincore.h"

#include "trunktracker.h"
#include "trunktrackerplaylist.h"
#include "trunktrackergui.h"

TrunkTrackerGUI* TrunkTrackerGUI::create(PluginAPI* pluginAPI, FeatureUISet *featureUISet, Feature *feature)
{
    return new TrunkTrackerGUI(pluginAPI, featureUISet, feature);
}

void TrunkTrackerGUI::destroy()
{
    delete this;
}

TrunkTrackerGUI::TrunkTrackerGUI(PluginAPI* pluginAPI, FeatureUISet *featureUISet, Feature *feature, QWidget* parent) :
    FeatureGUI(parent),
    m_trunkTracker(reinterpret_cast<TrunkTracker*>(feature)),
    m_doApplySettings(true),
    m_aliasTableUpdating(false),
    m_callsFollowed(0)
{
    (void) pluginAPI;
    (void) featureUISet;
    m_feature = feature;
    setAttribute(Qt::WA_DeleteOnClose, true);
    m_helpURL = "plugins/feature/trunktracker/readme.md";

    buildUI();

    RollupContents *rollupContents = getRollupContents();
    rollupContents->arrangeRollups();
    connect(rollupContents, SIGNAL(widgetRolled(QWidget*,bool)), this, SLOT(onWidgetRolled(QWidget*,bool)));
    connect(this, SIGNAL(customContextMenuRequested(const QPoint &)), this, SLOT(onMenuDialogCalled(const QPoint &)));

    m_trunkTracker->setMessageQueueToGUI(&m_inputMessageQueue);
    connect(getInputMessageQueue(), SIGNAL(messageEnqueued()), this, SLOT(handleInputMessages()));

    m_aliasApplyTimer.setSingleShot(true);
    m_aliasApplyTimer.setInterval(700);
    connect(&m_aliasApplyTimer, &QTimer::timeout, this, [this]() {
        aliasesFromTable();
        applySetting("aliases");
    });

    connect(&m_durationTimer, &QTimer::timeout, this, &TrunkTrackerGUI::updateDurations);
    m_durationTimer.start(1000);

    m_settings.setRollupState(&m_rollupState);
    m_availableChannels = m_trunkTracker->getAvailableChannels();
    displaySettings();
    applyAllSettings();
    sizeToContents();
    m_resizer.enableChildMouseTracking();
}

TrunkTrackerGUI::~TrunkTrackerGUI()
{
    m_trunkTracker->setMessageQueueToGUI(nullptr);
}

void TrunkTrackerGUI::setWorkspaceIndex(int index)
{
    m_settings.m_workspaceIndex = index;
    m_feature->setWorkspaceIndex(index);
}

// UI -----------------------------------------------------------------------------------------

void TrunkTrackerGUI::buildUI()
{
    RollupContents *rollupContents = getRollupContents();
    rollupContents->setObjectName("TrunkTrackerGUI");
    rollupContents->setWindowTitle("Trunk Tracker");
    rollupContents->setMinimumSize(560, 300);
    buildSettingsSection(rollupContents);
    buildVoiceSection(rollupContents);
    buildTalkgroupSection(rollupContents);
    buildCallSection(rollupContents);
}

static QHBoxLayout *newRow(QVBoxLayout *layout)
{
    QHBoxLayout *row = new QHBoxLayout();
    row->setSpacing(4);
    layout->addLayout(row);
    return row;
}

static QWidget *newSection(QWidget *parent, const char *name, const QString& title, bool expanding, QVBoxLayout *&layout)
{
    QWidget *section = new QWidget(parent);
    section->setObjectName(name);
    section->setWindowTitle(title);
    section->setSizePolicy(QSizePolicy::Expanding, expanding ? QSizePolicy::Expanding : QSizePolicy::Fixed);
    layout = new QVBoxLayout(section);
    layout->setContentsMargins(3, 3, 3, 3);
    layout->setSpacing(3);
    return section;
}

QWidget *TrunkTrackerGUI::buildSettingsSection(QWidget *parent)
{
    QVBoxLayout *layout;
    QWidget *section = newSection(parent, "settingsContainer", "Settings", false, layout);

    QHBoxLayout *row = newRow(layout);
    m_enabled = new QCheckBox("Track", section);
    m_enabled->setToolTip("Follow the control channel's grants with the voice channels");
    row->addWidget(m_enabled);
    row->addWidget(new QLabel("Control", section));
    m_controlChannel = new QComboBox(section);
    m_controlChannel->setToolTip("DSD demodulator that receives the control channel");
    m_controlChannel->setMinimumWidth(150);
    row->addWidget(m_controlChannel, 1);
    row->addWidget(new QLabel("CC MHz", section));
    m_controlFrequencies = new QLineEdit(section);
    m_controlFrequencies->setToolTip("Control channel frequencies in MHz, comma separated: hunted in turn when the control channel is lost");
    m_controlFrequencies->setPlaceholderText("851.0125, 851.2625");
    row->addWidget(m_controlFrequencies, 2);

    row = newRow(layout);
    row->addWidget(new QLabel("System", section));
    m_systemName = new QLineEdit(section);
    m_systemName->setPlaceholderText("SAFE-T");
    m_systemName->setMaximumWidth(120);
    row->addWidget(m_systemName);
    m_systemStatus = new QLabel("-", section);
    m_systemStatus->setToolTip("Control channel: state, system identity, grants and patches heard");
    row->addWidget(m_systemStatus, 1);

    row = newRow(layout);
    m_singleAudio = new QCheckBox("One call", section);
    m_singleAudio->setToolTip("Only the best call (priority, emergency, then the oldest) is audible");
    row->addWidget(m_singleAudio);
    m_ignoreEncrypted = new QCheckBox("Skip enc", section);
    m_ignoreEncrypted->setToolTip("Do not follow calls granted as encrypted");
    row->addWidget(m_ignoreEncrypted);
    m_followUnlisted = new QCheckBox("Unlisted", section);
    m_followUnlisted->setToolTip("Follow talkgroups that are not in the table (at priority 100)");
    row->addWidget(m_followUnlisted);
    m_followUnitCalls = new QCheckBox("Unit calls", section);
    m_followUnitCalls->setToolTip("Follow unit to unit (private) calls");
    row->addWidget(m_followUnitCalls);
    row->addStretch(1);

    row = newRow(layout);
    row->addWidget(new QLabel("Hang", section));
    m_hangMs = new QSpinBox(section);
    m_hangMs->setRange(200, 10000);
    m_hangMs->setSingleStep(100);
    m_hangMs->setSuffix(" ms");
    m_hangMs->setToolTip("Quiet time on a voice channel that ends the call");
    row->addWidget(m_hangMs);
    row->addWidget(new QLabel("Grant", section));
    m_grantTimeoutMs = new QSpinBox(section);
    m_grantTimeoutMs->setRange(500, 15000);
    m_grantTimeoutMs->setSingleStep(250);
    m_grantTimeoutMs->setSuffix(" ms");
    m_grantTimeoutMs->setToolTip("A granted call nothing is heard of in this time is dropped");
    row->addWidget(m_grantTimeoutMs);
    row->addWidget(new QLabel("CC lost", section));
    m_controlTimeoutMs = new QSpinBox(section);
    m_controlTimeoutMs->setRange(1000, 60000);
    m_controlTimeoutMs->setSingleStep(500);
    m_controlTimeoutMs->setSuffix(" ms");
    m_controlTimeoutMs->setToolTip("Control channel silent this long: the next control frequency is tried");
    row->addWidget(m_controlTimeoutMs);
    row->addStretch(1);

    row = newRow(layout);
    m_logToFile = new QCheckBox("Log", section);
    m_logToFile->setToolTip("Append every call to a CSV file (relative names go to Documents/SDRangel)");
    row->addWidget(m_logToFile);
    m_logFileName = new QLineEdit(section);
    row->addWidget(m_logFileName, 1);
    QPushButton *browse = new QPushButton("...", section);
    browse->setMaximumWidth(30);
    row->addWidget(browse);

    row = newRow(layout);
    row->addWidget(new QLabel("Voice channels (DSD demodulators in the same device)", section), 1);
    m_addCount = new QSpinBox(section);
    m_addCount->setRange(1, 16);
    m_addCount->setValue(4);
    row->addWidget(m_addCount);
    m_addVoiceChannels = new QPushButton("Add", section);
    m_addVoiceChannels->setToolTip("Add DSD demodulators to the control channel's device, for the voice channel pool");
    row->addWidget(m_addVoiceChannels);
    m_voiceChannelList = new QListWidget(section);
    m_voiceChannelList->setMaximumHeight(90);
    m_voiceChannelList->setToolTip("Check the DSD demodulators the calls are followed with");
    layout->addWidget(m_voiceChannelList);

    connect(m_enabled, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.m_enabled = checked;
        applySetting("enabled");
    });
    connect(m_controlChannel, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if ((index >= 0) && (index < m_availableChannels.size()))
        {
            m_settings.m_controlChannel = m_availableChannels.at(index).getLongId();
            m_settings.m_voiceChannels.removeAll(m_settings.m_controlChannel);
            displayChannels();
            applySettings(QStringList{"controlChannel", "voiceChannels"});
        }
    });
    connect(m_controlFrequencies, &QLineEdit::editingFinished, this, [this]() {
        m_settings.m_controlFrequencies = m_controlFrequencies->text();
        applySetting("controlFrequencies");
    });
    connect(m_systemName, &QLineEdit::editingFinished, this, [this]() {
        m_settings.m_systemName = m_systemName->text();
        applySetting("systemName");
    });
    connect(m_singleAudio, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.m_singleAudio = checked;
        applySetting("singleAudio");
    });
    connect(m_ignoreEncrypted, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.m_ignoreEncrypted = checked;
        applySetting("ignoreEncrypted");
    });
    connect(m_followUnlisted, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.m_followUnlisted = checked;
        applySetting("followUnlisted");
    });
    connect(m_followUnitCalls, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.m_followUnitCalls = checked;
        applySetting("followUnitCalls");
    });
    connect(m_hangMs, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        m_settings.m_hangMs = value;
        applySetting("hangMs");
    });
    connect(m_grantTimeoutMs, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        m_settings.m_grantTimeoutMs = value;
        applySetting("grantTimeoutMs");
    });
    connect(m_controlTimeoutMs, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        m_settings.m_controlTimeoutMs = value;
        applySetting("controlTimeoutMs");
    });
    connect(m_logToFile, &QCheckBox::toggled, this, [this](bool checked) {
        m_settings.m_logToFile = checked;
        applySetting("logToFile");
    });
    connect(m_logFileName, &QLineEdit::editingFinished, this, [this]() {
        m_settings.m_logFileName = m_logFileName->text();
        applySetting("logFileName");
    });
    connect(browse, &QPushButton::clicked, this, [this]() {
        QString fileName = QFileDialog::getSaveFileName(this, "Call log file", m_settings.m_logFileName, "CSV files (*.csv)",
            nullptr, QFileDialog::DontConfirmOverwrite);

        if (!fileName.isEmpty())
        {
            m_settings.m_logFileName = fileName;
            m_logFileName->setText(fileName);
            applySetting("logFileName");
        }
    });
    connect(m_voiceChannelList, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if (!m_doApplySettings) {
            return;
        }

        const QString id = item->data(Qt::UserRole).toString();

        if ((item->checkState() == Qt::Checked) && !m_settings.m_voiceChannels.contains(id)) {
            m_settings.m_voiceChannels.append(id);
        } else if (item->checkState() != Qt::Checked) {
            m_settings.m_voiceChannels.removeAll(id);
        }

        applySetting("voiceChannels");
    });
    connect(m_addVoiceChannels, &QPushButton::clicked, this, [this]() {
        const int index = m_availableChannels.indexOfLongId(m_settings.m_controlChannel);

        if (index < 0)
        {
            QMessageBox::information(this, "Trunk Tracker", "Select the control channel's DSD demodulator first: the voice channels are added to its device.");
            return;
        }

        m_trunkTracker->getInputMessageQueue()->push(TrunkTracker::MsgAddVoiceChannels::create(m_availableChannels.at(index).m_superIndex, m_addCount->value()));
    });

    return section;
}

QWidget *TrunkTrackerGUI::buildVoiceSection(QWidget *parent)
{
    QVBoxLayout *layout;
    QWidget *section = newSection(parent, "voiceContainer", "Voice channels", false, layout);
    m_voiceTable = new QTableWidget(0, VoiceColumns, section);
    m_voiceTable->setHorizontalHeaderLabels({"#", "Demodulator", "Frequency", "Audio", "Calls"});
    m_voiceTable->horizontalHeader()->setStretchLastSection(true);
    m_voiceTable->verticalHeader()->setVisible(false);
    m_voiceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_voiceTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_voiceTable->setMinimumHeight(80);
    m_voiceTable->setMaximumHeight(150);
    layout->addWidget(m_voiceTable);
    return section;
}

QWidget *TrunkTrackerGUI::buildTalkgroupSection(QWidget *parent)
{
    QVBoxLayout *layout;
    QWidget *section = newSection(parent, "talkgroupContainer", "Talkgroups", true, layout);

    QHBoxLayout *row = newRow(layout);
    QPushButton *importPlaylistButton = new QPushButton("SDRTrunk...", section);
    importPlaylistButton->setToolTip("Import the aliases (and control channel frequencies) of an SDRTrunk playlist");
    row->addWidget(importPlaylistButton);
    QPushButton *importCSVButton = new QPushButton("Import CSV...", section);
    row->addWidget(importCSVButton);
    QPushButton *exportCSVButton = new QPushButton("Export CSV...", section);
    row->addWidget(exportCSVButton);
    QPushButton *addButton = new QPushButton("+", section);
    addButton->setToolTip("Add a talkgroup");
    addButton->setMaximumWidth(30);
    row->addWidget(addButton);
    QPushButton *removeButton = new QPushButton("-", section);
    removeButton->setToolTip("Remove the selected talkgroups");
    removeButton->setMaximumWidth(30);
    row->addWidget(removeButton);
    m_aliasFilter = new QLineEdit(section);
    m_aliasFilter->setPlaceholderText("Filter");
    row->addWidget(m_aliasFilter, 1);

    m_aliasTable = new QTableWidget(0, AliasColumns, section);
    m_aliasTable->setHorizontalHeaderLabels({"Type", "ID", "To", "Name", "Group", "Priority", "Rec", "Protocol"});
    m_aliasTable->setToolTip("Priority: 1 highest to 100 lowest, -1 do not monitor (lock out). Type: TG or Radio. To: last ID of a range");
    m_aliasTable->horizontalHeader()->setSectionResizeMode(AliasName, QHeaderView::Stretch);
    m_aliasTable->verticalHeader()->setVisible(false);
    m_aliasTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_aliasTable->setMinimumHeight(120);
    layout->addWidget(m_aliasTable);

    connect(importPlaylistButton, &QPushButton::clicked, this, &TrunkTrackerGUI::importPlaylist);
    connect(importCSVButton, &QPushButton::clicked, this, &TrunkTrackerGUI::importCSV);
    connect(exportCSVButton, &QPushButton::clicked, this, &TrunkTrackerGUI::exportCSV);
    connect(addButton, &QPushButton::clicked, this, [this]() {
        TTAlias alias;
        alias.m_name = "New talkgroup";
        alias.m_protocol = "APCO25";
        m_settings.m_aliases.push_back(alias);
        displayAliases();
        m_aliasTable->scrollToBottom();
        applySetting("aliases");
    });
    connect(removeButton, &QPushButton::clicked, this, [this]() {
        QList<int> rows;

        for (const QModelIndex& index : m_aliasTable->selectionModel()->selectedRows()) {
            rows.append(m_aliasTable->item(index.row(), AliasType)->data(Qt::UserRole).toInt());
        }

        std::sort(rows.begin(), rows.end(), std::greater<int>());

        for (int row : rows)
        {
            if ((row >= 0) && (row < (int) m_settings.m_aliases.size())) {
                m_settings.m_aliases.erase(m_settings.m_aliases.begin() + row);
            }
        }

        displayAliases();
        applySetting("aliases");
    });
    connect(m_aliasTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *) {
        if (!m_aliasTableUpdating) {
            m_aliasApplyTimer.start();
        }
    });
    connect(m_aliasFilter, &QLineEdit::textChanged, this, &TrunkTrackerGUI::filterAliases);

    return section;
}

QWidget *TrunkTrackerGUI::buildCallSection(QWidget *parent)
{
    QVBoxLayout *layout;
    QWidget *section = newSection(parent, "callContainer", "Calls", true, layout);

    QHBoxLayout *row = newRow(layout);
    m_callCount = new QLabel("0 calls", section);
    row->addWidget(m_callCount, 1);
    QPushButton *saveButton = new QPushButton("Save...", section);
    saveButton->setToolTip("Save the calls to a CSV file");
    row->addWidget(saveButton);
    QPushButton *clearButton = new QPushButton("Clear", section);
    row->addWidget(clearButton);

    m_callTable = new QTableWidget(0, CallColumns, section);
    m_callTable->setHorizontalHeaderLabels({"Start", "Dur", "TG", "Alias", "Source", "Source alias", "Frequency", "Slot", "Ch", "Status"});
    m_callTable->horizontalHeader()->setSectionResizeMode(CallAlias, QHeaderView::Stretch);
    m_callTable->verticalHeader()->setVisible(false);
    m_callTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_callTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_callTable->setMinimumHeight(120);
    layout->addWidget(m_callTable);

    connect(saveButton, &QPushButton::clicked, this, &TrunkTrackerGUI::saveCallLog);
    connect(clearButton, &QPushButton::clicked, this, [this]() {
        m_callTable->setRowCount(0);
        m_callsFollowed = 0;
        m_callCount->setText("0 calls");
    });

    return section;
}

// Settings -----------------------------------------------------------------------------------

void TrunkTrackerGUI::displaySettings()
{
    setTitleColor(m_settings.m_rgbColor);
    setWindowTitle(m_settings.m_title);
    setTitle(m_settings.m_title);
    blockApplySettings(true);
    m_enabled->setChecked(m_settings.m_enabled);
    m_controlFrequencies->setText(m_settings.m_controlFrequencies);
    m_systemName->setText(m_settings.m_systemName);
    m_singleAudio->setChecked(m_settings.m_singleAudio);
    m_ignoreEncrypted->setChecked(m_settings.m_ignoreEncrypted);
    m_followUnlisted->setChecked(m_settings.m_followUnlisted);
    m_followUnitCalls->setChecked(m_settings.m_followUnitCalls);
    m_hangMs->setValue(m_settings.m_hangMs);
    m_grantTimeoutMs->setValue(m_settings.m_grantTimeoutMs);
    m_controlTimeoutMs->setValue(m_settings.m_controlTimeoutMs);
    m_logToFile->setChecked(m_settings.m_logToFile);
    m_logFileName->setText(m_settings.m_logFileName);
    displayChannels();
    displayAliases();
    blockApplySettings(false);
    getRollupContents()->restoreState(m_rollupState);
    getRollupContents()->arrangeRollups();
}

void TrunkTrackerGUI::displayChannels()
{
    const bool wasApplying = m_doApplySettings;
    blockApplySettings(true);

    m_controlChannel->blockSignals(true);
    m_controlChannel->clear();
    int controlIndex = -1;

    for (int i = 0; i < m_availableChannels.size(); i++)
    {
        const QString id = m_availableChannels.at(i).getLongId();
        m_controlChannel->addItem(id);

        if (id == m_settings.m_controlChannel) {
            controlIndex = i;
        }
    }

    if (controlIndex < 0 && !m_settings.m_controlChannel.isEmpty())
    {
        // Keep showing the selection while its demodulator is not there (yet)
        m_controlChannel->addItem(m_settings.m_controlChannel + " (missing)");
        controlIndex = m_controlChannel->count() - 1;
    }

    m_controlChannel->setCurrentIndex(controlIndex);
    m_controlChannel->blockSignals(false);

    m_voiceChannelList->blockSignals(true);
    m_voiceChannelList->clear();

    for (int i = 0; i < m_availableChannels.size(); i++)
    {
        const QString id = m_availableChannels.at(i).getLongId();

        if (id == m_settings.m_controlChannel) {
            continue;
        }

        QListWidgetItem *item = new QListWidgetItem(id, m_voiceChannelList);
        item->setData(Qt::UserRole, id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(m_settings.m_voiceChannels.contains(id) ? Qt::Checked : Qt::Unchecked);
    }

    for (const QString& id : m_settings.m_voiceChannels)
    {
        if (m_availableChannels.indexOfLongId(id) < 0)
        {
            QListWidgetItem *item = new QListWidgetItem(id + " (missing)", m_voiceChannelList);
            item->setData(Qt::UserRole, id);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Checked);
        }
    }

    m_voiceChannelList->blockSignals(false);
    blockApplySettings(!wasApplying);
}

void TrunkTrackerGUI::displayAliases()
{
    m_aliasTableUpdating = true;
    m_aliasTable->setSortingEnabled(false);
    m_aliasTable->setRowCount((int) m_settings.m_aliases.size());

    for (int row = 0; row < (int) m_settings.m_aliases.size(); row++)
    {
        const TTAlias& a = m_settings.m_aliases[row];
        QTableWidgetItem *type = new QTableWidgetItem(a.m_radio ? "Radio" : "TG");
        type->setData(Qt::UserRole, row);   // index in the settings, rows can be sorted
        m_aliasTable->setItem(row, AliasType, type);
        QTableWidgetItem *min = new QTableWidgetItem();
        min->setData(Qt::DisplayRole, (uint) a.m_min);
        m_aliasTable->setItem(row, AliasMin, min);
        m_aliasTable->setItem(row, AliasMax, new QTableWidgetItem(a.m_max != a.m_min ? QString::number(a.m_max) : QString()));
        QTableWidgetItem *name = new QTableWidgetItem(QString::fromStdString(a.m_name));

        if ((a.m_color.size() == 7) && (a.m_color[0] == '#'))
        {
            bool ok;
            const uint rgb = QString::fromStdString(a.m_color.substr(1)).toUInt(&ok, 16);

            if (ok) {
                name->setForeground(QColor::fromRgb((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF));
            }
        }

        m_aliasTable->setItem(row, AliasName, name);
        m_aliasTable->setItem(row, AliasGroup, new QTableWidgetItem(QString::fromStdString(a.m_group)));
        QTableWidgetItem *priority = new QTableWidgetItem();
        priority->setData(Qt::DisplayRole, a.m_priority);
        priority->setToolTip(priorityText(a.m_priority));

        if (a.m_priority == TTAlias::DoNotMonitor) {
            priority->setForeground(Qt::red);
        }

        m_aliasTable->setItem(row, AliasPriority, priority);
        QTableWidgetItem *record = new QTableWidgetItem();
        record->setFlags((record->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
        record->setCheckState(a.m_record ? Qt::Checked : Qt::Unchecked);
        m_aliasTable->setItem(row, AliasRecord, record);
        m_aliasTable->setItem(row, AliasProtocol, new QTableWidgetItem(QString::fromStdString(a.m_protocol)));
    }

    m_aliasTable->setSortingEnabled(true);
    m_aliasTableUpdating = false;
    filterAliases(m_aliasFilter->text());
}

void TrunkTrackerGUI::aliasesFromTable()
{
    std::vector<TTAlias> aliases(m_settings.m_aliases.size());

    for (int row = 0; row < m_aliasTable->rowCount(); row++)
    {
        QTableWidgetItem *typeItem = m_aliasTable->item(row, AliasType);

        if (!typeItem) {
            continue;
        }

        const int index = typeItem->data(Qt::UserRole).toInt();

        if ((index < 0) || (index >= (int) aliases.size())) {
            continue;
        }

        auto text = [&](int column) -> QString {
            QTableWidgetItem *item = m_aliasTable->item(row, column);
            return item ? item->text().trimmed() : QString();
        };

        TTAlias a = m_settings.m_aliases[index]; // keeps the colour
        a.m_radio = text(AliasType).startsWith("R", Qt::CaseInsensitive);
        a.m_min = text(AliasMin).toUInt();
        a.m_max = text(AliasMax).isEmpty() ? a.m_min : text(AliasMax).toUInt();

        if (a.m_max < a.m_min) {
            std::swap(a.m_min, a.m_max);
        }

        a.m_name = text(AliasName).toStdString();
        a.m_group = text(AliasGroup).toStdString();
        bool ok;
        a.m_priority = text(AliasPriority).toInt(&ok);

        if (!ok || ((a.m_priority != TTAlias::DoNotMonitor) && ((a.m_priority < 1) || (a.m_priority > 100)))) {
            a.m_priority = TTAlias::DefaultPriority;
        }

        QTableWidgetItem *record = m_aliasTable->item(row, AliasRecord);
        a.m_record = record && (record->checkState() == Qt::Checked);
        a.m_protocol = text(AliasProtocol).toStdString();
        aliases[index] = a;
    }

    m_settings.m_aliases = aliases;
}

void TrunkTrackerGUI::filterAliases(const QString& text)
{
    for (int row = 0; row < m_aliasTable->rowCount(); row++)
    {
        bool match = text.isEmpty();

        for (int column = 0; !match && (column < AliasColumns); column++)
        {
            QTableWidgetItem *item = m_aliasTable->item(row, column);
            match = item && item->text().contains(text, Qt::CaseInsensitive);
        }

        m_aliasTable->setRowHidden(row, !match);
    }
}

void TrunkTrackerGUI::applySettings(const QStringList& settingsKeys, bool force)
{
    m_settingsKeys.append(settingsKeys);

    if (m_doApplySettings)
    {
        TrunkTracker::MsgConfigureTrunkTracker *msg = TrunkTracker::MsgConfigureTrunkTracker::create(m_settings, m_settingsKeys, force);
        m_trunkTracker->getInputMessageQueue()->push(msg);
        m_settingsKeys.clear();
    }
}

void TrunkTrackerGUI::resetToDefaults()
{
    m_settings.resetToDefaults();
    displaySettings();
    applyAllSettings();
}

QByteArray TrunkTrackerGUI::serialize() const
{
    return m_settings.serialize();
}

bool TrunkTrackerGUI::deserialize(const QByteArray& data)
{
    if (m_settings.deserialize(data))
    {
        m_feature->setWorkspaceIndex(m_settings.m_workspaceIndex);
        displaySettings();
        applyAllSettings();
        return true;
    }
    else
    {
        resetToDefaults();
        return false;
    }
}

void TrunkTrackerGUI::onWidgetRolled(QWidget* widget, bool rollDown)
{
    (void) widget;
    (void) rollDown;
    getRollupContents()->saveState(m_rollupState);
    applySetting("rollupState");
}

void TrunkTrackerGUI::onMenuDialogCalled(const QPoint &p)
{
    if (m_contextMenuType == ContextMenuChannelSettings)
    {
        BasicFeatureSettingsDialog dialog(this);
        dialog.setTitle(m_settings.m_title);
        dialog.setUseReverseAPI(m_settings.m_useReverseAPI);
        dialog.setReverseAPIAddress(m_settings.m_reverseAPIAddress);
        dialog.setReverseAPIPort(m_settings.m_reverseAPIPort);
        dialog.setReverseAPIFeatureSetIndex(m_settings.m_reverseAPIFeatureSetIndex);
        dialog.setReverseAPIFeatureIndex(m_settings.m_reverseAPIFeatureIndex);
        dialog.setDefaultTitle(m_displayedName);

        dialog.move(p);
        new DialogPositioner(&dialog, false);
        dialog.exec();

        m_settings.m_title = dialog.getTitle();
        m_settings.m_useReverseAPI = dialog.useReverseAPI();
        m_settings.m_reverseAPIAddress = dialog.getReverseAPIAddress();
        m_settings.m_reverseAPIPort = dialog.getReverseAPIPort();
        m_settings.m_reverseAPIFeatureSetIndex = dialog.getReverseAPIFeatureSetIndex();
        m_settings.m_reverseAPIFeatureIndex = dialog.getReverseAPIFeatureIndex();

        setTitle(m_settings.m_title);
        setTitleColor(m_settings.m_rgbColor);

        applySettings(QStringList{"title", "rgbColor", "useReverseAPI", "reverseAPIAddress", "reverseAPIPort",
            "reverseAPIFeatureSetIndex", "reverseAPIFeatureIndex"});
    }

    resetContextMenuType();
}

// Messages from the feature ----------------------------------------------------------------

void TrunkTrackerGUI::handleInputMessages()
{
    Message* message;

    while ((message = getInputMessageQueue()->pop()))
    {
        if (!handleMessage(*message)) {
            qDebug("TrunkTrackerGUI::handleInputMessages: unhandled message: %s", message->getIdentifier());
        }

        delete message;
    }
}

bool TrunkTrackerGUI::handleMessage(const Message& message)
{
    if (TrunkTracker::MsgConfigureTrunkTracker::match(message))
    {
        const TrunkTracker::MsgConfigureTrunkTracker& cfg = (const TrunkTracker::MsgConfigureTrunkTracker&) message;

        if (cfg.getForce()) {
            m_settings = cfg.getSettings();
        } else {
            m_settings.applySettings(cfg.getSettingsKeys(), cfg.getSettings());
        }

        m_settings.setRollupState(&m_rollupState);
        displaySettings();
        return true;
    }
    else if (TrunkTracker::MsgReportChannels::match(message))
    {
        const TrunkTracker::MsgReportChannels& report = (const TrunkTracker::MsgReportChannels&) message;
        m_availableChannels = report.getChannels();
        displayChannels();
        return true;
    }
    else if (TrunkTracker::MsgReportCall::match(message))
    {
        const TrunkTracker::MsgReportCall& report = (const TrunkTracker::MsgReportCall&) message;
        reportCall((int) report.getKind(), report.getCall());
        return true;
    }
    else if (TrunkTracker::MsgReportStatus::match(message))
    {
        reportStatus(message);
        return true;
    }

    return false;
}

void TrunkTrackerGUI::reportStatus(const Message& message)
{
    const TrunkTracker::MsgReportStatus& status = (const TrunkTracker::MsgReportStatus&) message;
    QString text;

    if (!status.m_controlFound) {
        text = "no control demodulator";
    } else if (!m_settings.m_enabled) {
        text = "not tracking";
    } else if (status.m_controlAlive) {
        text = QString("CC %1 %2").arg(frequencyText(status.m_controlFrequencyHz)).arg(status.m_controlProtocol);
    } else {
        text = QString("CC %1 searching").arg(frequencyText(status.m_controlFrequencyHz));
    }

    if (status.m_wacn != 0) {
        text += QString(" | WACN %1").arg(QString::number(status.m_wacn, 16).toUpper());
    }
    if (status.m_sysid >= 0) {
        text += QString(" SYS %1").arg(QString::number(status.m_sysid, 16).toUpper());
    }
    if (status.m_nac >= 0) {
        text += QString(" NAC %1").arg(QString::number(status.m_nac, 16).toUpper());
    }
    if (status.m_rfss >= 0) {
        text += QString(" RFSS %1 site %2").arg(status.m_rfss).arg(status.m_site);
    }

    text += QString(" | %1 grants").arg(status.m_grants);

    if (status.m_patches > 0) {
        text += QString(", %1 patches").arg(status.m_patches);
    }
    if (!status.m_message.isEmpty()) {
        text += " | " + status.m_message;
    }

    m_systemStatus->setText(text);
    m_systemStatus->setStyleSheet(status.m_controlAlive ? "QLabel { color: #40c040; }" : (m_settings.m_enabled ? "QLabel { color: #e0a000; }" : ""));

    m_voiceTable->setRowCount(status.m_voiceChannels.size());

    for (int i = 0; i < status.m_voiceChannels.size(); i++)
    {
        const TrunkTracker::MsgReportStatus::VoiceChannelState& v = status.m_voiceChannels[i];
        auto set = [this, i](int column, const QString& text) {
            QTableWidgetItem *item = m_voiceTable->item(i, column);

            if (!item)
            {
                item = new QTableWidgetItem();
                m_voiceTable->setItem(i, column, item);
            }

            item->setText(text);
        };

        set(VoiceIndex, QString::number(i + 1));
        set(VoiceId, v.m_found ? v.m_id : v.m_id + " (missing)");
        set(VoiceFrequency, v.m_tuned ? frequencyText(v.m_frequencyHz) + (v.m_tdma ? " TDMA" : "") : "-");
        set(VoiceAudio, v.m_audible ? "on" : "");
        set(VoiceCalls, v.m_calls);
    }
}

int TrunkTrackerGUI::findCallRow(quint64 id) const
{
    // The active calls are the most recent: near the top
    const int rows = std::min(m_callTable->rowCount(), 200);

    for (int row = 0; row < rows; row++)
    {
        QTableWidgetItem *item = m_callTable->item(row, CallStart);

        if (item && (item->data(Qt::UserRole).toULongLong() == id)) {
            return row;
        }
    }

    return -1;
}

void TrunkTrackerGUI::setCallRow(int row, const TTCall& call)
{
    auto set = [this, row](int column, const QString& text) -> QTableWidgetItem* {
        QTableWidgetItem *item = m_callTable->item(row, column);

        if (!item)
        {
            item = new QTableWidgetItem();
            m_callTable->setItem(row, column, item);
        }

        item->setText(text);
        return item;
    };

    QTableWidgetItem *start = set(CallStart, QDateTime::fromMSecsSinceEpoch(call.m_startMs).toString("HH:mm:ss"));
    start->setData(Qt::UserRole, (qulonglong) call.m_id);
    start->setData(Qt::UserRole + 1, (qlonglong) call.m_startMs);
    start->setData(Qt::UserRole + 2, (qlonglong) call.m_endMs);
    start->setToolTip(QDateTime::fromMSecsSinceEpoch(call.m_startMs).toString(Qt::ISODate));
    const qint64 endMs = call.m_endMs > 0 ? call.m_endMs : QDateTime::currentMSecsSinceEpoch();
    set(CallDuration, QString::number((endMs - call.m_startMs) / 1000.0, 'f', 1));
    set(CallTalkgroup, call.m_group ? QString::number(call.m_talkgroup) : QString("U %1").arg(call.m_talkgroup));
    QTableWidgetItem *alias = set(CallAlias, QString::fromStdString(call.m_alias) + (call.m_emergency ? " [EMERGENCY]" : ""));
    alias->setForeground(call.m_emergency ? QBrush(Qt::red) : QBrush());
    set(CallSource, call.m_source ? QString::number(call.m_source) : QString());
    set(CallSourceAlias, QString::fromStdString(call.m_sourceAlias));
    set(CallFrequency, frequencyText(call.m_frequencyHz));
    set(CallSlot, call.m_slot > 0 ? QString::number(call.m_slot) : QString());
    set(CallChannel, call.m_voiceChannel >= 0 ? QString::number(call.m_voiceChannel + 1) : QString());
    QTableWidgetItem *status = set(CallStatus, QString::fromStdString(call.m_status) + (call.m_encrypted ? " (enc)" : ""));
    const bool active = call.m_endMs == 0;
    status->setForeground(active ? QBrush(QColor(64, 192, 64)) : QBrush());
}

void TrunkTrackerGUI::reportCall(int kind, const TTCall& call)
{
    int row = findCallRow(call.m_id);

    if (row < 0)
    {
        if (kind == TrunkTracker::MsgReportCall::Updated) {
            return;
        }

        m_callTable->insertRow(0);
        row = 0;

        if (call.m_voiceChannel >= 0) {
            m_callsFollowed++;
        }

        static const int maxRows = 2000;

        if (m_callTable->rowCount() > maxRows) {
            m_callTable->setRowCount(maxRows);
        }
    }

    setCallRow(row, call);
    m_callCount->setText(QString("%1 calls followed, %2 listed").arg(m_callsFollowed).arg(m_callTable->rowCount()));
}

void TrunkTrackerGUI::updateDurations()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int rows = std::min(m_callTable->rowCount(), 50);

    for (int row = 0; row < rows; row++)
    {
        QTableWidgetItem *start = m_callTable->item(row, CallStart);

        if (start && (start->data(Qt::UserRole + 2).toLongLong() == 0))
        {
            QTableWidgetItem *duration = m_callTable->item(row, CallDuration);

            if (duration) {
                duration->setText(QString::number((now - start->data(Qt::UserRole + 1).toLongLong()) / 1000.0, 'f', 0));
            }
        }
    }
}

// Import, export -----------------------------------------------------------------------------

void TrunkTrackerGUI::importPlaylist()
{
    const QString fileName = QFileDialog::getOpenFileName(this, "SDRTrunk playlist", QString(), "SDRTrunk playlists (*.xml);;All files (*)");

    if (fileName.isEmpty()) {
        return;
    }

    QFile file(fileName);

    if (!file.open(QIODevice::ReadOnly))
    {
        QMessageBox::warning(this, "Trunk Tracker", "Cannot open " + fileName);
        return;
    }

    const QByteArray data = file.readAll();
    TTPlaylist playlist;
    std::string error;

    if (!TTPlaylistReader::parse(data.toStdString(), playlist, error))
    {
        QMessageBox::warning(this, "Trunk Tracker", QString("%1: %2").arg(fileName).arg(QString::fromStdString(error)));
        return;
    }

    // Which alias list
    QString aliasList;

    if (playlist.m_aliasLists.size() > 1)
    {
        QStringList lists{"(all)"};

        for (const std::string& name : playlist.m_aliasLists) {
            lists.append(QString::fromStdString(name));
        }

        bool ok;
        const QString choice = QInputDialog::getItem(this, "Trunk Tracker", "Alias list to import:", lists, 1, false, &ok);

        if (!ok) {
            return;
        }

        aliasList = choice == "(all)" ? QString() : choice;
    }
    else if (playlist.m_aliasLists.size() == 1)
    {
        aliasList = QString::fromStdString(playlist.m_aliasLists[0]);
    }

    // Which protocol
    bool ok;
    const QStringList protocols{"APCO25 (P25)", "DMR", "NXDN", "(all)"};
    const QString protocolChoice = QInputDialog::getItem(this, "Trunk Tracker", "Protocol of the identifiers to import:", protocols, 0, false, &ok);

    if (!ok) {
        return;
    }

    const std::string protocol = protocolChoice.startsWith("APCO25") ? "APCO25" : (protocolChoice == "(all)" ? "" : protocolChoice.toStdString());
    const std::vector<TTAlias> aliases = playlist.aliasesOf(aliasList.toStdString(), protocol);

    if (aliases.empty())
    {
        QMessageBox::information(this, "Trunk Tracker", "No talkgroup or radio aliases of that list and protocol in the playlist.");
        return;
    }

    bool replace = true;

    if (!m_settings.m_aliases.empty())
    {
        QMessageBox::StandardButton answer = QMessageBox::question(this, "Trunk Tracker",
            QString("Import %1 aliases. Replace the %2 in the table (Yes) or add to them (No)?").arg(aliases.size()).arg(m_settings.m_aliases.size()),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);

        if (answer == QMessageBox::Cancel) {
            return;
        }

        replace = answer == QMessageBox::Yes;
    }

    if (replace) {
        m_settings.m_aliases = aliases;
    } else {
        m_settings.m_aliases.insert(m_settings.m_aliases.end(), aliases.begin(), aliases.end());
    }

    QStringList keys{"aliases"};

    // A P25 channel using that list: its control channel frequencies
    for (const TTPlaylistChannel& channel : playlist.m_channels)
    {
        const bool p25 = channel.m_decoder.find("P25") != std::string::npos;

        if (!p25 || channel.m_frequencies.empty() || (!aliasList.isEmpty() && (channel.m_aliasList != aliasList.toStdString()))) {
            continue;
        }

        QStringList mhz;

        for (double f : channel.m_frequencies) {
            mhz.append(QString::number(f * 1e-6, 'f', 5));
        }

        QString question = QString("SDRTrunk channel \"%1\" (%2 / %3) has control channel frequencies %4 MHz. Use them?")
            .arg(QString::fromStdString(channel.m_name))
            .arg(QString::fromStdString(channel.m_system))
            .arg(QString::fromStdString(channel.m_site))
            .arg(mhz.join(", "));

        if (channel.m_modulation == "CQPSK") {
            question += "\n\nThis channel uses CQPSK (LSM, simulcast) modulation: the DSD demodulator receives C4FM, "
                "simulcast sites may decode poorly.";
        }

        if (QMessageBox::question(this, "Trunk Tracker", question) == QMessageBox::Yes)
        {
            m_settings.m_controlFrequencies = mhz.join(", ");
            keys.append("controlFrequencies");

            if (m_settings.m_systemName.isEmpty())
            {
                m_settings.m_systemName = QString::fromStdString(channel.m_system);
                keys.append("systemName");
            }

            break;
        }
    }

    displaySettings();
    applySettings(keys);
}

void TrunkTrackerGUI::importCSV()
{
    const QString fileName = QFileDialog::getOpenFileName(this, "Talkgroups CSV", QString(), "CSV files (*.csv);;All files (*)");

    if (fileName.isEmpty()) {
        return;
    }

    QFile file(fileName);

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, "Trunk Tracker", "Cannot open " + fileName);
        return;
    }

    std::vector<TTAlias> aliases;
    QString error;

    if (!TrunkTrackerSettings::aliasesFromCSV(QString::fromUtf8(file.readAll()), aliases, error))
    {
        QMessageBox::warning(this, "Trunk Tracker", fileName + ": " + error);
        return;
    }

    m_settings.m_aliases = aliases;
    displayAliases();
    applySetting("aliases");
}

void TrunkTrackerGUI::exportCSV()
{
    const QString fileName = QFileDialog::getSaveFileName(this, "Talkgroups CSV", "talkgroups.csv", "CSV files (*.csv)");

    if (fileName.isEmpty()) {
        return;
    }

    QFile file(fileName);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, "Trunk Tracker", "Cannot write " + fileName);
        return;
    }

    file.write(TrunkTrackerSettings::aliasesToCSV(m_settings.m_aliases).toUtf8());
}

void TrunkTrackerGUI::saveCallLog()
{
    const QString fileName = QFileDialog::getSaveFileName(this, "Calls CSV", "calls.csv", "CSV files (*.csv)");

    if (fileName.isEmpty()) {
        return;
    }

    QFile file(fileName);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, "Trunk Tracker", "Cannot write " + fileName);
        return;
    }

    QTextStream out(&file);
    QStringList header;

    for (int column = 0; column < CallColumns; column++) {
        header.append(m_callTable->horizontalHeaderItem(column)->text());
    }

    out << header.join(",") << "\n";

    for (int row = m_callTable->rowCount() - 1; row >= 0; row--)
    {
        QStringList fields;

        for (int column = 0; column < CallColumns; column++)
        {
            QTableWidgetItem *item = m_callTable->item(row, column);
            QString text = item ? item->text() : QString();

            if (column == CallStart && item) {
                text = item->toolTip(); // the full date and time
            }

            fields.append(TrunkTrackerSettings::csvField(text));
        }

        out << fields.join(",") << "\n";
    }
}

QString TrunkTrackerGUI::frequencyText(double frequencyHz)
{
    return frequencyHz > 0.0 ? QString::number(frequencyHz * 1e-6, 'f', 5) : QString("-");
}

QString TrunkTrackerGUI::priorityText(int priority)
{
    if (priority == TTAlias::DoNotMonitor) {
        return "Do not monitor";
    }

    return QString("Priority %1 (1 highest, 100 lowest)").arg(priority);
}
