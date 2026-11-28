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

#include <QtPlugin>

#include "plugin/pluginapi.h"

#ifndef SERVER_MODE
#include "trunktrackergui.h"
#endif

#include "trunktracker.h"
#include "trunktrackerplugin.h"

const PluginDescriptor TrunkTrackerPlugin::m_pluginDescriptor = {
    TrunkTracker::m_featureId,
    QStringLiteral("Trunk Tracker"),
    QStringLiteral("8.0.0"),
    QStringLiteral("(c) Michael Rippey, KC9OXP"),
    QStringLiteral("https://github.com/f4exb/sdrangel"),
    true,
    QStringLiteral("https://github.com/f4exb/sdrangel")
};

TrunkTrackerPlugin::TrunkTrackerPlugin(QObject* parent) :
    QObject(parent),
    m_pluginAPI(nullptr)
{
}

const PluginDescriptor& TrunkTrackerPlugin::getPluginDescriptor() const
{
    return m_pluginDescriptor;
}

void TrunkTrackerPlugin::initPlugin(PluginAPI* pluginAPI)
{
    m_pluginAPI = pluginAPI;
    m_pluginAPI->registerFeature(TrunkTracker::m_featureIdURI, TrunkTracker::m_featureId, this);
}

#ifdef SERVER_MODE
FeatureGUI* TrunkTrackerPlugin::createFeatureGUI(FeatureUISet *featureUISet, Feature *feature) const
{
    (void) featureUISet;
    (void) feature;
    return nullptr;
}
#else
FeatureGUI* TrunkTrackerPlugin::createFeatureGUI(FeatureUISet *featureUISet, Feature *feature) const
{
    return TrunkTrackerGUI::create(m_pluginAPI, featureUISet, feature);
}
#endif

Feature* TrunkTrackerPlugin::createFeature(WebAPIAdapterInterface* webAPIAdapterInterface) const
{
    return new TrunkTracker(webAPIAdapterInterface);
}
