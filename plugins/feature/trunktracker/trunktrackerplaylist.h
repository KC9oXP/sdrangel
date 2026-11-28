///////////////////////////////////////////////////////////////////////////////////
// Copyright (C) 2026 Michael Rippey, KC9OXP                                     //
// Reads SDRTrunk (Dennis Sheirer) playlist files                                //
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

#ifndef INCLUDE_FEATURE_TRUNKTRACKERPLAYLIST_H_
#define INCLUDE_FEATURE_TRUNKTRACKERPLAYLIST_H_

#include <map>
#include <string>
#include <vector>

#include "trunktrackercontroller.h"

/** A channel of an SDRTrunk playlist: what it decodes and on which frequencies */
struct TTPlaylistChannel
{
    std::string m_name;
    std::string m_system;
    std::string m_site;
    std::string m_aliasList;
    std::string m_decoder;      //!< decode_configuration type, e.g. decodeConfigP25Phase1
    std::string m_modulation;   //!< e.g. C4FM, CQPSK (P25 Phase 1)
    bool m_enabled = false;
    std::vector<double> m_frequencies;  //!< Hz
};

/**
 * The aliases (with the alias list each belongs to) and channels of an SDRTrunk playlist
 * (playlist version 4, the XML SDRTrunk 0.6 writes). Each alias identifier becomes one
 * TTAlias carrying the alias's name, group, colour, priority and record flag.
 */
struct TTPlaylist
{
    std::vector<std::pair<std::string, TTAlias>> m_aliases;     //!< Alias list name and alias
    std::vector<TTPlaylistChannel> m_channels;
    std::vector<std::string> m_aliasLists;                      //!< Names, in order of appearance

    //! The aliases of one alias list (all when empty) for a protocol (all when empty)
    std::vector<TTAlias> aliasesOf(const std::string& aliasList, const std::string& protocol) const;
};

class TTPlaylistReader
{
public:
    //! Parse the XML text of a playlist. False with an error message when it is not one.
    static bool parse(const std::string& xml, TTPlaylist& playlist, std::string& error);
    //! "#RRGGBB" of a Java ARGB integer
    static std::string colorOf(long long javaColor);

private:
    struct Tag
    {
        std::string m_name;
        std::map<std::string, std::string> m_attributes;
        bool m_closing = false;     //!< </name>
        bool m_selfClosing = false; //!< <name ... />
        std::string attribute(const std::string& name) const;
    };

    static std::string decodeEntities(const std::string& text);
    static bool parseTag(const std::string& text, Tag& tag);
};

#endif // INCLUDE_FEATURE_TRUNKTRACKERPLAYLIST_H_
