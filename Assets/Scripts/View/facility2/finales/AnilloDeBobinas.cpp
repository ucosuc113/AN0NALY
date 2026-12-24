#include "AnilloDeBobinas.h"

#include <algorithm>

namespace anomaly
{

int AnilloDeBobinas::Wrap(int coil)
{
    return (coil + kCoils) % kCoils;
}

void AnilloDeBobinas::Reset(const RingRules& rules)
{
    m_rules = rules;
    m_coils.fill(Coil{});
    m_direction = 1;
    m_last = 0;
}

void AnilloDeBobinas::Tick(float deltaSeconds)
{
    for (Coil& coil : m_coils)
    {
        if (coil.state != CoilState::Arming)
        {
            continue;
        }

        coil.arming -= deltaSeconds;

        if (coil.arming <= 0.0f)
        {
            coil.state = CoilState::Dumped;
            coil.wear = 0;
        }
    }
}

bool AnilloDeBobinas::Dump(int index)
{
    if (index < 0 || index >= kCoils)
    {
        return false;
    }

    Coil& coil = m_coils[index];

    if (coil.state == CoilState::Dumped && coil.wear > 0)
    {
        coil.wear = 0;
        return true;
    }

    if (coil.state != CoilState::Cold)
    {
        return false;
    }

    coil.state = CoilState::Arming;
    coil.arming = m_rules.armingSeconds;
    return true;
}

void AnilloDeBobinas::Ignite(int index)
{
    if (index < 0 || index >= kCoils)
    {
        return;
    }

    m_coils[index].state = CoilState::Burned;
    m_last = index;
}

bool AnilloDeBobinas::Reinforced(int coil, int direction) const
{
    return m_coils[Wrap(coil + direction)].state == CoilState::Dumped;
}

int AnilloDeBobinas::Spread()
{
    m_direction = -m_direction;

    for (int side = 0; side < 2; ++side)
    {
        const int direction = side == 0 ? m_direction : -m_direction;

        for (int step = 0; step < kCoils; ++step)
        {
            const int hot = Wrap(m_last + step);
            const int next = Wrap(hot + direction);

            if (m_coils[hot].state != CoilState::Burned)
            {
                continue;
            }

            const CoilState state = m_coils[next].state;

            if (state == CoilState::Cold || state == CoilState::Arming)
            {
                m_coils[next].state = CoilState::Burned;
                return next;
            }
        }
    }

    int broken = -1;

    for (int hot = 0; hot < kCoils; ++hot)
    {
        if (m_coils[hot].state != CoilState::Burned)
        {
            continue;
        }

        for (int direction : {-1, 1})
        {
            const int wall = Wrap(hot + direction);
            Coil& coil = m_coils[wall];

            if (coil.state != CoilState::Dumped || Reinforced(wall, direction))
            {
                continue;
            }

            ++coil.wear;

            if (coil.wear >= m_rules.barrierLife && broken < 0)
            {
                broken = wall;
            }
        }
    }

    if (broken >= 0)
    {
        m_coils[broken].state = CoilState::Burned;
    }

    return broken;
}

int AnilloDeBobinas::FarthestCold() const
{
    int best = -1;
    int bestDistance = 0;

    for (int coil = 0; coil < kCoils; ++coil)
    {
        if (m_coils[coil].state != CoilState::Cold)
        {
            continue;
        }

        int distance = kCoils;

        for (int other = 0; other < kCoils; ++other)
        {
            if (m_coils[other].state == CoilState::Cold)
            {
                continue;
            }

            const int gap = Wrap(coil - other);
            distance = std::min(distance, std::min(gap, kCoils - gap));
        }

        if (distance > bestDistance)
        {
            bestDistance = distance;
            best = coil;
        }
    }

    return best;
}

bool AnilloDeBobinas::Contained() const
{
    for (int hot = 0; hot < kCoils; ++hot)
    {
        if (m_coils[hot].state != CoilState::Burned)
        {
            continue;
        }

        for (int direction : {-1, 1})
        {
            const int next = Wrap(hot + direction);
            const CoilState state = m_coils[next].state;

            if (state == CoilState::Burned)
            {
                continue;
            }

            if (state != CoilState::Dumped || !Reinforced(next, direction))
            {
                return false;
            }
        }
    }

    return true;
}

CoilState AnilloDeBobinas::State(int coil) const
{
    return m_coils[Wrap(coil)].state;
}

float AnilloDeBobinas::Wear(int coil) const
{
    return static_cast<float>(m_coils[Wrap(coil)].wear) / static_cast<float>(std::max(1, m_rules.barrierLife));
}

bool AnilloDeBobinas::InDanger(int coil) const
{
    const CoilState state = State(coil);

    if (state != CoilState::Cold && state != CoilState::Arming)
    {
        return false;
    }

    return State(coil - 1) == CoilState::Burned || State(coil + 1) == CoilState::Burned;
}

int AnilloDeBobinas::Cold() const
{
    int total = 0;

    for (const Coil& coil : m_coils)
    {
        if (coil.state == CoilState::Cold)
        {
            ++total;
        }
    }

    return total;
}

int AnilloDeBobinas::Burned() const
{
    int total = 0;

    for (const Coil& coil : m_coils)
    {
        if (coil.state == CoilState::Burned)
        {
            ++total;
        }
    }

    return total;
}

}