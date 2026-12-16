#pragma once

// Las pantallas que alguien puede encender y apagar.
//
// POR QUE HACE FALTA UN REGISTRO Y NO UN PUNTERO
//
// En Godot, `phase_one.gd` recibia sus monitores por `@export`: el editor
// guardaba los NodePath y la secuencia los encendia uno a uno, con 0,45 s entre
// medio. Ese escalonado es la mitad del efecto - la sala "despertando" - y no se
// puede hacer si cada monitor se enciende solo al arrancar.
//
// Aqui una secuencia no puede recibir punteros a instancias de script, asi que
// cada monitor se anota al arrancar y quien dirige los busca. Es el mismo patron
// -y el mismo motivo- que el registro de interactuables de `GameWorld`.
//
// Un monitor cuya pantalla todavia no este portada simplemente no aparece aqui,
// y la secuencia lo salta sin enterarse. Eso es correcto: R2 va a ir llenando
// la lista sin que R4 cambie una linea.

#include "Engine/Scene/GameObject.h"

#include <vector>

namespace anomaly {

class Powerable {
public:
    virtual ~Powerable() = default;
    virtual void PowerOn() = 0;
    virtual void PowerOff() = 0;
    // La crisis (R6-c/d). Con cuerpo vacio por defecto: una pantalla que no
    // sepa fallar simplemente no falla, que es mejor que obligar a todas.
    //
    // Interferencia de la onda expansiva: franjas corridas que se apagan solas.
    virtual void Glitch(float amount) { (void)amount; }
    // Sin datos: el nucleo paso el punto de no retorno.
    virtual void Fail() {}
};

class Monitors {
public:
    static void Register(const strace::GameObject* node, Powerable* screen);
    static void Unregister(const strace::GameObject* node);

    // nullptr si ese objeto no tiene pantalla portada todavia.
    static Powerable* Find(const strace::GameObject* node);
    static int Count();

    // Todas apagadas. Lo llama la direccion al empezar una partida: el estado
    // de un `Scripts.dll` sobrevive a Detener y volver a Play.
    static void AllOff();

    // A todas las pantallas registradas a la vez: la onda expansiva cruza la
    // sala entera, no un monitor.
    static void GlitchAll(float amount);
    // Todas, en orden de registro, para que el climax las apague escalonadas.
    static std::vector<Powerable*> All();

private:
    Monitors() = delete;
};

} // namespace anomaly
