#pragma once

namespace anomaly::energia
{

void Forget();
void Update(float deltaSeconds);

void Indoors(bool inside);
void Cut();
bool IsCut();

}
