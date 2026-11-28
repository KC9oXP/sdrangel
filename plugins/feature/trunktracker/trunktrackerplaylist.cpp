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

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

#include "trunktrackerplaylist.h"

std::vector<TTAlias> TTPlaylist::aliasesOf(const std::string& aliasList, const std::string& protocol) const
{
    std::vector<TTAlias> aliases;

    for (const auto& entry : m_aliases)
    {
        if (!aliasList.empty() && (entry.first != aliasList)) {
            continue;
        }

        if (!protocol.empty() && !entry.second.m_protocol.empty() && (entry.second.m_protocol != protocol)) {
            continue;
        }

        aliases.push_back(entry.second);
    }

    return aliases;
}

std::string TTPlaylistReader::Tag::attribute(const std::string& name) const
{
    auto it = m_attributes.find(name);

    if (it != m_attributes.end()) {
        return it->second;
    }

    // Namespaced (xsi:type, wstxns1:type...)
    for (const auto& a : m_attributes)
    {
        const size_t colon = a.first.find(':');

        if ((colon != std::string::npos) && (a.first.substr(colon + 1) == name)) {
            return a.second;
        }
    }

    return std::string();
}

std::string TTPlaylistReader::colorOf(long long javaColor)
{
    char text[8];
    snprintf(text, sizeof(text), "#%06X", (unsigned) (javaColor & 0xFFFFFF));
    return text;
}

std::string TTPlaylistReader::decodeEntities(const std::string& text)
{
    std::string out;
    out.reserve(text.size());

    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] != '&')
        {
            out += text[i];
            continue;
        }

        const size_t semi = text.find(';', i);

        if ((semi == std::string::npos) || (semi - i > 10))
        {
            out += text[i];
            continue;
        }

        const std::string entity = text.substr(i + 1, semi - i - 1);
        unsigned long code = 0;
        bool known = true;

        if (entity == "amp") { code = '&'; }
        else if (entity == "lt") { code = '<'; }
        else if (entity == "gt") { code = '>'; }
        else if (entity == "quot") { code = '"'; }
        else if (entity == "apos") { code = '\''; }
        else if ((entity.size() > 1) && (entity[0] == '#')) {
            code = (entity[1] == 'x') || (entity[1] == 'X') ? strtoul(entity.c_str() + 2, nullptr, 16) : strtoul(entity.c_str() + 1, nullptr, 10);
        } else {
            known = false;
        }

        if (!known)
        {
            out += text[i];
            continue;
        }

        // UTF-8 of the code point
        if (code < 0x80) {
            out += (char) code;
        } else if (code < 0x800) {
            out += (char) (0xC0 | (code >> 6));
            out += (char) (0x80 | (code & 0x3F));
        } else if (code < 0x10000) {
            out += (char) (0xE0 | (code >> 12));
            out += (char) (0x80 | ((code >> 6) & 0x3F));
            out += (char) (0x80 | (code & 0x3F));
        } else {
            out += (char) (0xF0 | (code >> 18));
            out += (char) (0x80 | ((code >> 12) & 0x3F));
            out += (char) (0x80 | ((code >> 6) & 0x3F));
            out += (char) (0x80 | (code & 0x3F));
        }

        i = semi;
    }

    return out;
}

bool TTPlaylistReader::parseTag(const std::string& text, Tag& tag)
{
    // text is what is between < and >
    size_t p = 0;
    tag = Tag();

    if (!text.empty() && (text[0] == '/'))
    {
        tag.m_closing = true;
        p = 1;
    }

    size_t end = text.size();

    if ((end > 0) && (text[end - 1] == '/'))
    {
        tag.m_selfClosing = true;
        end--;
    }

    size_t nameEnd = p;

    while ((nameEnd < end) && !isspace((unsigned char) text[nameEnd])) {
        nameEnd++;
    }

    tag.m_name = text.substr(p, nameEnd - p);

    if (tag.m_name.empty()) {
        return false;
    }

    p = nameEnd;

    while (p < end)
    {
        while ((p < end) && isspace((unsigned char) text[p])) {
            p++;
        }

        if (p >= end) {
            break;
        }

        const size_t eq = text.find('=', p);

        if ((eq == std::string::npos) || (eq >= end)) {
            break;
        }

        std::string key = text.substr(p, eq - p);
        key.erase(std::remove_if(key.begin(), key.end(), [](unsigned char c) { return isspace(c); }), key.end());
        size_t q = eq + 1;

        while ((q < end) && isspace((unsigned char) text[q])) {
            q++;
        }

        if ((q >= end) || ((text[q] != '"') && (text[q] != '\''))) {
            break;
        }

        const char quote = text[q];
        const size_t close = text.find(quote, q + 1);

        if ((close == std::string::npos) || (close > end)) {
            break;
        }

        tag.m_attributes[key] = decodeEntities(text.substr(q + 1, close - q - 1));
        p = close + 1;
    }

    return true;
}

bool TTPlaylistReader::parse(const std::string& xml, TTPlaylist& playlist, std::string& error)
{
    playlist = TTPlaylist();
    bool inPlaylist = false;

    // The alias being read
    bool inAlias = false;
    TTAlias aliasBase;
    std::string aliasList;
    std::vector<TTAlias> aliasIds;
    int aliasPriority = TTAlias::DefaultPriority;
    bool aliasRecord = false;

    // The channel being read
    bool inChannel = false;
    TTPlaylistChannel channel;
    std::string element;        //!< Element whose text is wanted (frequency, alias_list_name)
    std::string text;
    bool inSource = false;

    auto endAlias = [&]()
    {
        for (TTAlias& a : aliasIds)
        {
            a.m_name = aliasBase.m_name;
            a.m_group = aliasBase.m_group;
            a.m_color = aliasBase.m_color;
            a.m_priority = aliasPriority;
            a.m_record = aliasRecord;
            playlist.m_aliases.push_back({aliasList, a});
        }

        if (!aliasList.empty() && (std::find(playlist.m_aliasLists.begin(), playlist.m_aliasLists.end(), aliasList) == playlist.m_aliasLists.end())) {
            playlist.m_aliasLists.push_back(aliasList);
        }

        inAlias = false;
        aliasIds.clear();
    };

    size_t pos = 0;

    while (pos < xml.size())
    {
        const size_t lt = xml.find('<', pos);

        if (lt == std::string::npos) {
            break;
        }

        if (!element.empty()) {
            text += xml.substr(pos, lt - pos);
        }

        // Comments, declarations, CDATA
        if (xml.compare(lt, 4, "<!--") == 0)
        {
            const size_t e = xml.find("-->", lt + 4);
            pos = e == std::string::npos ? xml.size() : e + 3;
            continue;
        }

        if ((xml.compare(lt, 2, "<?") == 0) || (xml.compare(lt, 2, "<!") == 0))
        {
            const size_t e = xml.find('>', lt);
            pos = e == std::string::npos ? xml.size() : e + 1;
            continue;
        }

        const size_t gt = xml.find('>', lt);

        if (gt == std::string::npos)
        {
            error = "unterminated tag";
            return false;
        }

        Tag tag;
        pos = gt + 1;

        if (!parseTag(xml.substr(lt + 1, gt - lt - 1), tag)) {
            continue;
        }

        if (tag.m_closing)
        {
            if (tag.m_name == element)
            {
                const std::string value = decodeEntities(text);

                if (element == "frequency" && inSource)
                {
                    const double f = atof(value.c_str());

                    if (f > 0.0) {
                        channel.m_frequencies.push_back(f);
                    }
                }
                else if (element == "alias_list_name")
                {
                    channel.m_aliasList = value;
                }

                element.clear();
                text.clear();
            }
            else if (tag.m_name == "alias" && inAlias)
            {
                endAlias();
            }
            else if (tag.m_name == "source_configuration")
            {
                inSource = false;
            }
            else if (tag.m_name == "channel" && inChannel)
            {
                playlist.m_channels.push_back(channel);
                inChannel = false;
            }

            continue;
        }

        if (tag.m_name == "playlist")
        {
            inPlaylist = true;
        }
        else if (tag.m_name == "alias")
        {
            inAlias = true;
            aliasBase = TTAlias();
            aliasBase.m_name = tag.attribute("name");
            aliasBase.m_group = tag.attribute("group");
            const std::string color = tag.attribute("color");

            if (!color.empty() && (color != "0")) {
                aliasBase.m_color = colorOf(atoll(color.c_str()));
            }

            aliasList = tag.attribute("list");
            aliasIds.clear();
            aliasPriority = TTAlias::DefaultPriority;
            aliasRecord = false;

            if (tag.m_selfClosing) {
                endAlias();
            }
        }
        else if ((tag.m_name == "id") && inAlias)
        {
            const std::string type = tag.attribute("type");
            TTAlias a;
            a.m_protocol = tag.attribute("protocol");

            if (type == "talkgroup" || type == "radio")
            {
                a.m_radio = type == "radio";
                a.m_min = a.m_max = (uint32_t) strtoul(tag.attribute("value").c_str(), nullptr, 10);
                aliasIds.push_back(a);
            }
            else if (type == "talkgroupRange" || type == "radioRange")
            {
                a.m_radio = type == "radioRange";
                a.m_min = (uint32_t) strtoul(tag.attribute("min").c_str(), nullptr, 10);
                a.m_max = (uint32_t) strtoul(tag.attribute("max").c_str(), nullptr, 10);

                if (a.m_max < a.m_min) {
                    std::swap(a.m_min, a.m_max);
                }

                aliasIds.push_back(a);
            }
            else if (type == "priority")
            {
                aliasPriority = atoi(tag.attribute("priority").c_str());

                if ((aliasPriority != TTAlias::DoNotMonitor) && ((aliasPriority < 1) || (aliasPriority > 100))) {
                    aliasPriority = TTAlias::DefaultPriority;
                }
            }
            else if (type == "record")
            {
                aliasRecord = true;
            }
        }
        else if (tag.m_name == "channel")
        {
            inChannel = true;
            channel = TTPlaylistChannel();
            channel.m_name = tag.attribute("name");
            channel.m_system = tag.attribute("system");
            channel.m_site = tag.attribute("site");
            channel.m_enabled = tag.attribute("enabled") == "true";

            if (tag.m_selfClosing)
            {
                playlist.m_channels.push_back(channel);
                inChannel = false;
            }
        }
        else if (inChannel && (tag.m_name == "decode_configuration"))
        {
            channel.m_decoder = tag.attribute("type");
            channel.m_modulation = tag.attribute("modulation");
        }
        else if (inChannel && (tag.m_name == "source_configuration"))
        {
            inSource = !tag.m_selfClosing;
            const std::string f = tag.attribute("frequency");

            if (!f.empty() && (atof(f.c_str()) > 0.0)) {
                channel.m_frequencies.push_back(atof(f.c_str()));
            }
        }
        else if (inChannel && ((tag.m_name == "frequency") || (tag.m_name == "alias_list_name")) && !tag.m_selfClosing)
        {
            element = tag.m_name;
            text.clear();
        }
    }

    if (!inPlaylist)
    {
        error = "not an SDRTrunk playlist (no <playlist> element)";
        return false;
    }

    return true;
}
