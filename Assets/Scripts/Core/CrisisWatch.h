#pragma once

// La vigilancia de la crisis: lo que pasa cuando las palancas quedan
// desbloqueadas y el jugador puede llevar el reactor a cualquier parte.
//
// Port de la parte de vigilancia de
// `Proyectos godot/AN0MALY/scripts/crisis_director.gd` (su `_watch`, con
// `_cooling_hint`, `_warning_tick` y `_strain`).
//
// DOS FINALES, Y NINGUNO SE DISPARA POR LAS PALANCAS
//
// Los dispara la TEMPERATURA DEL NUCLEO, que es lo que el reactor esta haciendo
// de verdad. No es un detalle de implementacion: quiere decir que no hay una
// combinacion exacta que haya que adivinar, hay dos REGIONES - bastante frio,
// bastante caliente - y las dos se ven venir en el monitor. El jugador no tiene
// que acertar, tiene que entender.
//
//   CONGELAMIENTO  el nucleo baja de `kCryoTemp` y se sostiene `kFreezeHold`
//                  segundos -> la singularidad colapsa sin danos
//   DERRETIMIENTO  el nucleo se pasa de `kOverheatTemp` (o el escudo se rompe)
//                  y la contencion aguanta `kMeltdownHold` antes de ceder
//
// Ninguno es un salto: los dos avisan en escalones, y las dos cuentas
// RETROCEDEN si el jugador corrige.
//
// POR QUE ESTO DECIDE Y NO DIBUJA
//
// En el original, `_watch` hace las dos cosas en la misma linea: mira la
// temperatura y llama a `overlay.show_notice(...)` ahi mismo. Aqui la
// vigilancia devuelve un INFORME - en que escalon esta, que texto le
// corresponde, cuanto lleva la cuenta, si toca un crujido este frame - y quien
// lo pinta es `Services/AlertOverlay`, y quien sacude la sala es la direccion.
//
// No es prolijidad de capas: es lo que deja simular una crisis entera con un
// `for` que llama a `Tick(1/60, entradas)` y comprobar los nueve escalones y las
// dos cuentas sin GPU, sin ventana y sin esperar 26 segundos de reloj. La regla
// de `docs/01-arquitectura.md` de que `Core/` no incluya el motor existe para
// esto exactamente, y la crisis es la pieza que mas lo necesita: sus dos
// condiciones tardan medio minuto en cumplirse y dependen de una temperatura que
// solo se mueve con inercia.
//
// Los textos van aqui y no en la vista, y eso si merece defensa: "MORE FANS /
// SHIELD COOLANT" no es decoracion, es la RESPUESTA a que le falta al jugador
// para salir de esta, y decidirla es tan de dominio como decidir que se esta
// derritiendo. Que sea comprobable es la mitad del motivo.

#include <string>

namespace anomaly {

// En que escalon esta la sala. El orden es el de gravedad creciente dentro de
// cada rama, no el de evaluacion.
enum class CrisisStep {
    Quiet,
    // Rama fria.
    Supercooled,     // CORE SUPERCOOLED: aviso azul, sin cuenta
    CryoLock,        // CRYO LOCK: la cuenta del congelamiento corre
    CryoLockLost,    // CRYO LOCK LOST: se calento, la cuenta retrocede
    // Rama caliente.
    ThermalWarning,  // THERMAL WARNING: aviso ambar, sin cuenta
    CoreOverheat,    // CORE OVERHEAT: el reloj de la contencion corre
    ShieldBreach,    // igual, pero la causa es el escudo roto (corre al doble)
    ContainmentFail, // CONTAINMENT FAILURE: cuenta atras y bips
    Recovering,      // CONTAINMENT RECOVERING: enfrio a tiempo
};

const char* CrisisStepName(CrisisStep step);

// Lo que la vigilancia consiguio: nada, o uno de los dos finales.
enum class CrisisOutcome { None, Freeze, Meltdown };

// El estado del reactor que la vigilancia mira. Se pasa entero cada frame en vez
// de guardar un puntero al `ReactorSim` para que una prueba pueda inventar
// cualquier combinacion - incluidas las que el reactor tardaria un minuto en
// alcanzar - sin construir un reactor.
struct CrisisInputs {
    float temp = 22.0f;
    bool shieldOnline = false;
    float shieldIntegrity = 100.0f;

    // La purga criogenica ya paso. Cambia dos cosas: el congelamiento ocurre EN
    // SILENCIO (el diseno pide que no haya un solo cartel) y, mientras el
    // apagado aguanta, el pico de calor no cuenta - la suerte ya se decidio al
    // apretar el boton.
    bool purged = false;
    bool quenchHolds = true;

    // Solo para redactar la pista de que hacer. Lo que dispara los finales es la
    // temperatura.
    int fans = 1;
    int shieldCoolant = 1;

    // Una cinematica o un cambio de vista en curso. La vigilancia se para: un
    // cartel de crisis encima de un plano de camara es ruido, y el reactor no se
    // mueve solo mientras nadie lo toca.
    bool busy = false;
};

// El informe de un frame. Todo lo que hace falta para pintar el aviso y para
// que la sala se queje, y nada mas.
struct CrisisReport {
    CrisisStep step = CrisisStep::Quiet;

    // El cartel. Vacio = no hay aviso que mostrar.
    std::string title;
    std::string detail;
    std::string hint;

    // Borde rojo latiendo (alert) o cartel a secas (notice). Es la distincion
    // que hace `alert_overlay.gd` y separa "esto va a matarte" de "esto esta
    // pasando".
    bool alert = false;

    // Barra bajo el cartel. Negativo = sin barra.
    float progress = -1.0f;

    // Eventos de ESTE frame, para que la direccion no tenga que llevar sus
    // propios relojes:
    bool creak = false;  // un crujido de metal, con sacudida y parpadeo
    bool tick = false;   // un bip de la cuenta atras
    float tickPitch = 1.0f;

    // Cuanto se sobrecargan los emisores (0..1).
    float overload = 0.0f;
};

class CrisisWatch {
public:
    // `delta` en segundos. Devuelve el final alcanzado en ESTE frame, o None.
    //
    // Una vez que devuelve algo distinto de None deja de vigilar: quien recibe
    // el final es quien manda desde ahi, y una vigilancia que siguiera corriendo
    // podria disparar el otro final encima del primero. `Reset` la vuelve a
    // encender.
    CrisisOutcome Tick(float delta, const CrisisInputs& in);

    const CrisisReport& Report() const { return m_report; }

    // Lo que se esta cocinando, para el monitor y para las pruebas.
    float FreezeProgress() const;   // 0..1
    float MeltdownProgress() const; // 0..1
    bool Watching() const { return m_outcome == CrisisOutcome::None; }
    CrisisOutcome Outcome() const { return m_outcome; }

    // Hay un desastre encima que justifica abrir la sala de emergencia: el
    // derretimiento ya empezo, la contencion esta cediendo, o el nucleo paso el
    // primer aviso. Es el `emergency_available` del original, y va aqui porque
    // dos de sus tres condiciones son estado de esta vigilancia.
    //
    // La tercera - la temperatura - se pregunta aparte de la cuenta a
    // proposito: el jugador que ve el aviso ambar tiene que poder ir a la sala
    // ANTES de que empiece a correr el reloj, no recien cuando ya corre.
    bool EmergencyAvailable(float temp) const;

    // Un rato de gracia en el que no se vigila nada. Lo pide quien acaba de
    // estabilizar un derretimiento: el jugador se queda con la energia abajo y
    // el frio arriba, que es justo la receta del congelamiento, y encadenar los
    // dos finales de corrido es raro.
    void Hold(float seconds);
    float HoldLeft() const { return m_cooldown; }

    void Reset();

private:
    void Quiet();
    void Strain(float delta);
    void WarningTick(float delta, float left);

    CrisisReport m_report;
    CrisisOutcome m_outcome = CrisisOutcome::None;

    float m_freezeT = 0.0f;
    float m_heatT = 0.0f;
    float m_cooldown = 0.0f;
    float m_tickT = 0.0f;
    float m_creakT = 0.0f;

    // El azar de los crujidos, propio y sembrado. No se usa `rand()`: una prueba
    // que corre dos veces tiene que dar el mismo resultado las dos, y un
    // generador global lo comparte con quien sea que lo haya tocado antes.
    unsigned int m_seed = 0x5be1u;
    float Random(float lo, float hi);
};

} // namespace anomaly
