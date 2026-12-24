#include "LibroDeFinales.h"

#include "../../../Services/SaveData.h"

#include <sstream>

namespace anomaly
{

namespace
{

constexpr const char* kFile = "endings_facility2.cfg";

int IndexOf(std::string_view id)
{
    const auto& all = LibroDeFinales::All();

    for (int i = 0; i < LibroDeFinales::kCount; ++i)
    {
        if (id == all[i].id)
        {
            return i;
        }
    }

    return -1;
}

}

LibroDeFinales& LibroDeFinales::Get()
{
    static LibroDeFinales book;

    if (!book.m_loaded)
    {
        book.Load();
    }

    return book;
}

const std::array<FinalInfo, LibroDeFinales::kCount>& LibroDeFinales::All()
{
    static const std::array<FinalInfo, kCount> all =
    {{
        {"domino", "DOMINO", "LET THE MAGNETS GET WARM", "PLEASE FALL IN ORDER"},
        {"thin_air", "THIN AIR", "THERE IS A FLOOD BUTTON", "BREATHE NORMALLY"},
        {"clean_dump", "CLEAN DUMP", "TURN THE KEY BACK", "LEAVE IT AS YOU FOUND IT"},
        {"five_sigma", "FIVE SIGMA", "KEEP LOOKING", "OPERATOR NO LONGER REQUIRED"},
        {"loose_beam", "LOOSE BEAM", "TOO MANY BUNCHES", "A STRAIGHT LINE THROUGH EVERYTHING"},
        {"resonance", "RESONANCE", "THE RING HAS A NOTE", "THE RING LEARNED TO SING"},
        {"blackout", "BLACKOUT", "ASK THE GRID FOR MORE", "LAST ONE OUT GETS THE LIGHTS"},
        {"off_axis", "OFF AXIS", "PUSH ONE SIDE HARDER", "SLIGHTLY OFF CENTER"},
        {"strangelet", "STRANGELET", "HEAVY AND SLOW", "WE ARE ALL THE SAME NOW"},
        {"minutes_84", "84 MINUTES", "THE VERTICALS HOLD IT UP", "SEE YOU IN 84 MINUTES"},
        {"already_fired", "ALREADY FIRED", "TURN IT ON AGAIN", "YOU ALREADY DID"},
        {"no_warning", "NO WARNING", "SEE THE OTHER ELEVEN", "SOMEONE WAS HERE"}
    }};

    return all;
}

const FinalInfo* LibroDeFinales::Find(std::string_view id)
{
    const int index = IndexOf(id);

    if (index < 0)
    {
        return nullptr;
    }

    return &All()[index];
}

bool LibroDeFinales::Unlock(std::string_view id)
{
    const int index = IndexOf(id);

    if (index < 0 || m_seen[index])
    {
        return false;
    }

    m_seen[index] = true;
    Save();
    return true;
}

bool LibroDeFinales::IsUnlocked(std::string_view id) const
{
    const int index = IndexOf(id);
    return index >= 0 && m_seen[index];
}

int LibroDeFinales::Count() const
{
    int total = 0;

    for (bool seen : m_seen)
    {
        if (seen)
        {
            ++total;
        }
    }

    return total;
}

void LibroDeFinales::Reset()
{
    m_seen.fill(false);
    Save();
}

void LibroDeFinales::Load()
{
    m_loaded = true;
    std::string text;

    if (!SaveData::Read(kFile, text))
    {
        return;
    }

    std::istringstream lines(text);
    std::string line;

    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }

        const size_t equals = line.find('=');

        if (equals == std::string::npos)
        {
            continue;
        }

        const int index = IndexOf(line.substr(0, equals));

        if (index >= 0)
        {
            m_seen[index] = line.substr(equals + 1) == "true";
        }
    }
}

void LibroDeFinales::Save() const
{
    std::string text = "[endings]\n";
    const auto& all = All();

    for (int i = 0; i < kCount; ++i)
    {
        text += all[i].id;
        text += m_seen[i] ? "=true\n" : "=false\n";
    }

    SaveData::Write(kFile, text);
}

}