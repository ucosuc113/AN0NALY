#pragma once

#include <array>

namespace anomaly
{

enum class CoilState
{
    Cold,
    Arming,
    Dumped,
    Burned
};

struct RingRules
{
    int barrierLife = 3;
    float armingSeconds = 2.5f;
};

class AnilloDeBobinas
{
public:
    static constexpr int kCoils = 16;

    void Reset(const RingRules& rules);
    void Tick(float deltaSeconds);

    bool Dump(int coil);
    void Ignite(int coil);
    int Spread();

    int FarthestCold() const;
    bool Contained() const;

    CoilState State(int coil) const;
    float Wear(int coil) const;
    bool InDanger(int coil) const;
    int Cold() const;
    int Burned() const;

private:
    struct Coil
    {
        CoilState state = CoilState::Cold;
        float arming = 0.0f;
        int wear = 0;
    };

    static int Wrap(int coil);
    bool Reinforced(int coil, int direction) const;

    RingRules m_rules;
    std::array<Coil, kCoils> m_coils{};
    int m_direction = 1;
    int m_last = 0;
};

}