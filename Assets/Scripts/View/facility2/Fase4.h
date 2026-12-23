#pragma once
#include "Fase3.h"

namespace anomaly::fase4 {

void Init();
void Update(float deltaSeconds);
void Shutdown();

bool Start();
void Stop();
bool Toggle();
bool Running();
bool Holding();
float Drift();

float InjectorReach(int injector);
float FoldLevel(fase3::Organ organ, int index);
float LampLevel(fase3::Organ organ, int side, int index, float depth);
void PaintWall(float (&params)[8][4]);

}
