// R6-a (la vigilancia de la crisis), comprobado.
//
// POR QUE ESTA PIEZA SE PRUEBA CASI ENTERA SIN ESCENA
//
// Sus dos condiciones tardan medio minuto en cumplirse y dependen de una
// temperatura que solo se mueve con inercia. Jugarlas seria veintiseis segundos
// por intento y una combinacion de palancas que hay que acertar; construir un
// `CrisisWatch` a mano y darle delta con un `for` son microsegundos y CUALQUIER
// combinacion, incluidas las que el reactor tardaria un minuto en alcanzar.
//
// Por eso `Core/CrisisWatch` no incluye el motor, y por eso la mitad de este
// archivo no necesita frame. Vive aqui - y no en `Tools/CoreTests` - solo porque
// el juego todavia no tiene un binario de pruebas propio; el dia que lo tenga, la
// primera mitad se muda tal cual.
//
// LA SEGUNDA MITAD SI NECESITA LA SALA: que el tiron de luz DEVUELVA las
// intensidades donde estaban (un tiron que se deja un 1% se ve a la decima vez,
// no a la primera), que la sobrecarga de los emisores llegue a los siete, y que
// el cartel no reinicie su fundido cuando se le pide lo mismo cada frame.

#include "Core/CrisisWatch.h"
#include "Data/CrisisTuning.h"
#include "Services/AlertOverlay.h"
#include "Services/Lasers.h"
#include "Services/Lighting.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/Text.h"
#include "Engine/UI/UiService.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace strace;
using namespace anomaly;
using namespace anomaly::crisis;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r6] OK   " : L"[r6] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }

// Un frame de 1/60, que es la unidad en la que estan escritos los umbrales.
constexpr float kStep = 1.0f / 60.0f;

// Las entradas de un nucleo que se esta pasando de vueltas, con el escudo sano.
CrisisInputs Hot(float temp = 12000.0f) {
    CrisisInputs in;
    in.temp = temp;
    in.shieldOnline = true;
    in.shieldIntegrity = 100.0f;
    in.fans = 3;
    in.shieldCoolant = 3;
    return in;
}

// Uno frio de verdad.
CrisisInputs Cold(float temp = 50.0f) {
    CrisisInputs in;
    in.temp = temp;
    in.shieldOnline = true;
    return in;
}

// Corre la vigilancia hasta que devuelva algo o se agote el tiempo. Devuelve los
// segundos que tardo, o -1 si no paso nada.
float RunUntil(CrisisWatch& watch, const CrisisInputs& in, CrisisOutcome wanted,
               float limitSeconds = 120.0f) {
    float t = 0.0f;
    while (t < limitSeconds) {
        const CrisisOutcome got = watch.Tick(kStep, in);
        t += kStep;
        if (got == wanted) return t;
        if (got != CrisisOutcome::None) return -1.0f;
    }
    return -1.0f;
}

// --- La mitad que no necesita escena -------------------------------------

void DomainChecks() {
    // 1. En reposo no hay nada que avisar.
    {
        CrisisWatch w;
        CrisisInputs in;
        in.temp = 22.0f;
        for (int i = 0; i < 60; ++i) w.Tick(kStep, in);
        Check(L"en reposo no hay aviso", w.Report().step == CrisisStep::Quiet &&
                                            w.Report().title.empty(),
              std::wstring(L"paso=") + Utf8ToWide(CrisisStepName(w.Report().step)));
    }

    // 2. El primer aviso ambar, sin cuenta y sin alarma.
    {
        CrisisWatch w;
        CrisisInputs in = Hot(6000.0f);
        w.Tick(kStep, in);
        const CrisisReport& r = w.Report();
        Check(L"aviso termico a 6000 K",
              r.step == CrisisStep::ThermalWarning && r.title == "THERMAL WARNING" && !r.alert,
              Utf8ToWide(r.title) + L" alerta=" + (r.alert ? L"si" : L"no"));
        // La barra mide cuanto queda para el umbral de sobrecalentamiento.
        const float esperado = (6000.0f - kWarnTemp) / (kOverheatTemp - kWarnTemp);
        Check(L"la barra del aviso mide el camino al umbral",
              std::fabs(r.progress - esperado) < 0.01f,
              Num(r.progress) + L" (esperado " + Num(esperado) + L")");
    }

    // 3 y 4. La pista DICE que hacer, y cambia con lo que el jugador ya puso.
    {
        CrisisWatch w;
        CrisisInputs in = Hot(6000.0f);
        in.fans = 2;
        in.shieldCoolant = 2;
        w.Tick(kStep, in);
        Check(L"con refrigeracion baja pide refrigeracion",
              w.Report().hint == "MORE FANS / SHIELD COOLANT", Utf8ToWide(w.Report().hint));

        CrisisWatch w2;
        CrisisInputs full = Hot(6000.0f);
        full.fans = 5;
        full.shieldCoolant = 5;
        w2.Tick(kStep, full);
        Check(L"con refrigeracion al maximo pide bajar los lasers",
              w2.Report().hint == "CUT LASER POWER", Utf8ToWide(w2.Report().hint));

        CrisisWatch w3;
        CrisisInputs breach = Hot(2000.0f);
        breach.shieldIntegrity = 10.0f;
        w3.Tick(kStep, breach);
        Check(L"con el escudo roto pide refrigerante de escudo",
              w3.Report().hint == "RAISE SHIELD COOLANT", Utf8ToWide(w3.Report().hint));
    }

    // 5. Los emisores se sobrecargan con el calor, y no mas de lo previsto.
    {
        CrisisWatch w;
        w.Tick(kStep, Hot(kOverheatTemp - 1.0f));
        const float alTope = w.Report().overload;
        CrisisWatch w2;
        w2.Tick(kStep, Hot(kWarnTemp + 1.0f));
        Check(L"la sobrecarga de los emisores sigue al calor",
              alTope > w2.Report().overload && alTope <= kWarnOverload + 0.001f,
              Num(w2.Report().overload) + L" -> " + Num(alTope) + L" (tope " + Num(kWarnOverload) +
                  L")");
    }

    // 6 y 7. El reloj de la contencion: alarma de verdad, y cede a su hora.
    {
        CrisisWatch w;
        const CrisisInputs in = Hot();
        w.Tick(kStep, in);
        Check(L"pasado el umbral es ALARMA, no aviso",
              w.Report().alert && w.Report().step == CrisisStep::CoreOverheat,
              Utf8ToWide(w.Report().title));

        const float tardo = RunUntil(w, in, CrisisOutcome::Meltdown);
        Check(L"la contencion cede a su hora", std::fabs(tardo - kMeltdownHold) < 0.1f,
              Num(tardo) + L" s (esperado " + Num(kMeltdownHold) + L")");
    }

    // 8. El escudo roto corre al DOBLE. Es la asimetria del original y la que no
    //    se ve mirando: las dos fallas se ven igual en pantalla.
    {
        CrisisWatch w;
        CrisisInputs in = Hot(2000.0f); // frio: la falla es el escudo, no el calor
        in.shieldIntegrity = 10.0f;
        const float tardo = RunUntil(w, in, CrisisOutcome::Meltdown);
        Check(L"con el escudo roto la contencion cede al doble de rapido",
              std::fabs(tardo - kMeltdownHold / kBreachRate) < 0.15f,
              Num(tardo) + L" s (esperado " + Num(kMeltdownHold / kBreachRate) + L")");
    }

    // 9 y 10. La cuenta atras, y que los bips se ACELEREN.
    {
        CrisisWatch w;
        const CrisisInputs in = Hot();
        // Hasta el borde de la cuenta final.
        float t = 0.0f;
        while (t < kMeltdownHold - kFinalCount - 0.1f) {
            w.Tick(kStep, in);
            t += kStep;
        }
        Check(L"antes de los ultimos segundos todavia no hay cuenta",
              w.Report().step == CrisisStep::CoreOverheat, Utf8ToWide(w.Report().title));

        int primeros = 0;
        int ultimos = 0;
        float dentro = 0.0f;
        while (dentro < kFinalCount - 0.2f) {
            if (w.Tick(kStep, in) != CrisisOutcome::None) break;
            dentro += kStep;
            if (w.Report().tick) {
                if (dentro < kFinalCount * 0.5f) {
                    ++primeros;
                } else {
                    ++ultimos;
                }
            }
        }
        Check(L"en los ultimos segundos hay cuenta atras",
              w.Report().step == CrisisStep::ContainmentFail &&
                  w.Report().title == "CONTAINMENT FAILURE",
              Utf8ToWide(w.Report().title) + L" / " + Utf8ToWide(w.Report().detail));
        Check(L"los bips se aceleran hacia el final", ultimos > primeros,
              Num(primeros) + L" bips en la primera mitad, " + Num(ultimos) + L" en la segunda");
    }

    // 11. Enfriar a tiempo: la contencion se recupera, y mas rapido de lo que
    //     cedio.
    {
        CrisisWatch w;
        const CrisisInputs caliente = Hot();
        for (float t = 0.0f; t < 10.0f; t += kStep) w.Tick(kStep, caliente);
        const float subio = w.MeltdownProgress();

        const CrisisInputs templado = Hot(3000.0f);
        w.Tick(kStep, templado);
        Check(L"al enfriar, la contencion se recupera",
              w.Report().step == CrisisStep::Recovering, Utf8ToWide(w.Report().title));

        float bajando = 0.0f;
        while (w.MeltdownProgress() > 0.0f && bajando < 30.0f) {
            w.Tick(kStep, templado);
            bajando += kStep;
        }
        // Subio 10 s; a 2,5x tendria que bajar en 4.
        Check(L"se recupera mas rapido de lo que cedio",
              std::fabs(bajando - 10.0f / kRecoverRate) < 0.2f,
              Num(bajando) + L" s para deshacer 10 s (esperado " + Num(10.0f / kRecoverRate) + L")");
        Check(L"y despues vuelve a estar en silencio",
              w.Report().step == CrisisStep::Quiet && w.Report().title.empty(),
              std::wstring(L"paso=") + Utf8ToWide(CrisisStepName(w.Report().step)) + L" subio=" +
                  Num(subio));
    }

    // 12, 13 y 14. La rama fria, entera.
    {
        CrisisWatch w;
        CrisisInputs fresco = Cold(500.0f);
        w.Tick(kStep, fresco);
        Check(L"el nucleo muy frio avisa antes de congelarse",
              w.Report().step == CrisisStep::Supercooled && w.Report().title == "CORE SUPERCOOLED",
              Utf8ToWide(w.Report().title));

        CrisisWatch w2;
        const CrisisInputs helado = Cold(50.0f);
        w2.Tick(kStep, helado);
        Check(L"bajo el umbral empieza la cuenta del congelamiento",
              w2.Report().step == CrisisStep::CryoLock && w2.Report().title == "CRYO LOCK",
              Utf8ToWide(w2.Report().title) + L" / " + Utf8ToWide(w2.Report().detail));

        const float tardo = RunUntil(w2, helado, CrisisOutcome::Freeze);
        Check(L"y el congelamiento llega a su hora", std::fabs(tardo - kFreezeHold) < 0.1f,
              Num(tardo) + L" s (esperado " + Num(kFreezeHold) + L")");
    }

    // 15. La cuenta del frio RETROCEDE si se calienta, en vez de perderse.
    {
        CrisisWatch w;
        const CrisisInputs helado = Cold(50.0f);
        for (float t = 0.0f; t < 4.0f; t += kStep) w.Tick(kStep, helado);
        const float llego = w.FreezeProgress();

        const CrisisInputs templado = Cold(2000.0f);
        w.Tick(kStep, templado);
        Check(L"al calentarse, la cuenta del frio se pierde pero no se borra",
              w.Report().step == CrisisStep::CryoLockLost && w.FreezeProgress() > 0.0f,
              Utf8ToWide(w.Report().title) + L" progreso=" + Num(w.FreezeProgress()));

        float bajando = 0.0f;
        while (w.FreezeProgress() > 0.0f && bajando < 20.0f) {
            w.Tick(kStep, templado);
            bajando += kStep;
        }
        Check(L"y retrocede al doble de velocidad",
              std::fabs(bajando - 4.0f / kFreezeLossRate) < 0.2f,
              Num(bajando) + L" s para deshacer 4 s (llego a " + Num(llego) + L")");
    }

    // 16. La purga criogenica congela EN SILENCIO. Es del diseno: no hay un solo
    //     cartel, y un port que avisara estaria contando el final antes de que
    //     pase.
    {
        CrisisWatch w;
        CrisisInputs purgado = Cold(50.0f);
        purgado.purged = true;
        purgado.quenchHolds = false;
        w.Tick(kStep, purgado);
        Check(L"el congelamiento por purga no dice nada",
              w.Report().step == CrisisStep::CryoLock && w.Report().title.empty(),
              std::wstring(L"titulo=\"") + Utf8ToWide(w.Report().title) + L"\"");
        const float tardo = RunUntil(w, purgado, CrisisOutcome::Freeze);
        Check(L"pero llega igual", std::fabs(tardo - kFreezeHold) < 0.1f, Num(tardo) + L" s");
    }

    // 17. Con la purga buena en curso, el pico de calor NO cuenta: la suerte ya
    //     se decidio al apretar el boton.
    {
        CrisisWatch w;
        CrisisInputs pico = Hot();
        pico.purged = true;
        pico.quenchHolds = true;
        for (float t = 0.0f; t < 5.0f; t += kStep) w.Tick(kStep, pico);
        Check(L"con la purga aguantando, el pico de calor no arranca la cuenta",
              w.MeltdownProgress() == 0.0f, Num(w.MeltdownProgress()));
    }

    // 18. Una cinematica para la vigilancia SIN borrar la cuenta. Borrarla haria
    //     que un cambio de vista regalara segundos de contencion.
    {
        CrisisWatch w;
        CrisisInputs in = Hot();
        for (float t = 0.0f; t < 5.0f; t += kStep) w.Tick(kStep, in);
        const float antes = w.MeltdownProgress();
        in.busy = true;
        for (float t = 0.0f; t < 5.0f; t += kStep) w.Tick(kStep, in);
        Check(L"una cinematica congela la cuenta sin borrarla",
              std::fabs(w.MeltdownProgress() - antes) < 0.001f && antes > 0.0f,
              Num(antes) + L" -> " + Num(w.MeltdownProgress()));
    }

    // 18b y 18c. LOS DOS LADOS DE LA ASIMETRIA EVENTO/ESTADO durante una
    // cinematica. Las dos salen de un bug que encontro releer y no correr, asi
    // que quedan escritas para que no pueda volver.
    //
    // El informe se sigue LEYENDO mientras la cinematica dura (quien lo lee no
    // sabe que hay una), asi que un crujido que sobreviviera a su frame se
    // dispararia una vez por frame: una sacudida y un parpadeo continuos justo
    // encima de un plano de camara. Y al reves, la sobrecarga tiene que
    // sobrevivir, porque el nucleo sigue caliente mientras la camara mira a otro
    // lado.
    {
        CrisisWatch w;
        CrisisInputs in = Hot(6000.0f);
        // Correr hasta cazar un frame CON crujido, que es el estado peligroso.
        bool cazado = false;
        for (float t = 0.0f; t < 30.0f && !cazado; t += kStep) {
            w.Tick(kStep, in);
            cazado = w.Report().creak;
        }
        const float sobrecargaAntes = w.Report().overload;

        in.busy = true;
        int crujidosEnCinematica = 0;
        for (float t = 0.0f; t < 3.0f; t += kStep) {
            w.Tick(kStep, in);
            if (w.Report().creak) ++crujidosEnCinematica;
        }
        Check(L"un crujido no se repite durante una cinematica",
              cazado && crujidosEnCinematica == 0,
              Num(crujidosEnCinematica) + L" crujidos en 3 s de cinematica (cazado uno antes: " +
                  std::wstring(cazado ? L"si" : L"NO") + L")");
        Check(L"pero la sobrecarga de los emisores sobrevive a la cinematica",
              sobrecargaAntes > 0.0f &&
                  std::fabs(w.Report().overload - sobrecargaAntes) < 0.001f,
              Num(sobrecargaAntes) + L" -> " + Num(w.Report().overload));
    }

    // 19. El rato de gracia despues de estabilizar.
    {
        CrisisWatch w;
        w.Hold(3.0f);
        const CrisisInputs in = Hot();
        for (float t = 0.0f; t < 2.0f; t += kStep) w.Tick(kStep, in);
        Check(L"durante el rato de gracia no se vigila", w.MeltdownProgress() == 0.0f,
              L"queda " + Num(w.HoldLeft()) + L" s de gracia");
        for (float t = 0.0f; t < 2.0f; t += kStep) w.Tick(kStep, in);
        Check(L"y despues vuelve a vigilar", w.MeltdownProgress() > 0.0f,
              Num(w.MeltdownProgress()));
    }

    // 20. Un final apaga la vigilancia. Si siguiera, el nucleo enfriandose tras
    //     un derretimiento podria disparar el congelamiento encima.
    {
        CrisisWatch w;
        RunUntil(w, Hot(), CrisisOutcome::Meltdown);
        Check(L"tras un final la vigilancia se apaga", !w.Watching(), L"Watching()=false");
        const float otro = RunUntil(w, Cold(50.0f), CrisisOutcome::Freeze, 20.0f);
        Check(L"y no puede disparar el otro final encima", otro < 0.0f,
              otro < 0.0f ? L"no disparo" : L"disparo a los " + Num(otro) + L" s");
    }

    // 21. Los crujidos son al azar pero REPRODUCIBLES. No es purismo: una prueba
    //     que corre dos veces tiene que dar lo mismo las dos, y con `rand()`
    //     global dependeria de quien lo haya tocado antes.
    {
        auto contar = [](CrisisWatch& w) {
            int n = 0;
            const CrisisInputs in = Hot(6000.0f);
            for (float t = 0.0f; t < 20.0f; t += kStep) {
                w.Tick(kStep, in);
                if (w.Report().creak) ++n;
            }
            return n;
        };
        CrisisWatch a;
        CrisisWatch b;
        const int na = contar(a);
        const int nb = contar(b);
        Check(L"los crujidos de la sala son reproducibles", na == nb && na > 0,
              Num(na) + L" y " + Num(nb) + L" crujidos en 20 s");
    }
}

// --- La mitad que si necesita la sala ------------------------------------

void OverlayChecks() {
    AlertOverlay::Reset();

    AlertOverlay::ShowAlert("CORE OVERHEAT");
    AlertOverlay::Draw(UiService::Frame(), 0.2f);
    const float fundido = AlertOverlay::Vignette();

    // Lo mismo otra vez, como lo llama quien avisa: todos los frames.
    for (int i = 0; i < 5; ++i) {
        AlertOverlay::ShowAlert("CORE OVERHEAT");
        AlertOverlay::Draw(UiService::Frame(), 0.05f);
    }
    Check(L"pedir el mismo cartel cada frame no reinicia el fundido",
          AlertOverlay::Vignette() > fundido, Num(fundido) + L" -> " + Num(AlertOverlay::Vignette()));

    AlertOverlay::FlashBanner("MELTDOWN", 2.0f);
    AlertOverlay::ShowAlert("CORE OVERHEAT");
    AlertOverlay::SetDetail("pisame si podes");
    Check(L"el cartel grande manda sobre el aviso de cada frame", AlertOverlay::BannerActive(),
          L"banner activo con ShowAlert llamado despues");

    AlertOverlay::Draw(UiService::Frame(), 2.5f);
    Check(L"y se va solo cuando se le acaba el tiempo", !AlertOverlay::BannerActive(),
          L"banner apagado tras 2,5 s de 2,0");

    AlertOverlay::Clear();
    Check(L"limpiar deja el aviso vacio",
          AlertOverlay::Title().empty() && AlertOverlay::Progress() < 0.0f,
          std::wstring(L"titulo=\"") + Utf8ToWide(AlertOverlay::Title()) + L"\" barra=" +
              Num(AlertOverlay::Progress()));
}

void LaserChecks() {
    Lasers::SetOverloadAll(0.5f);
    int conCarga = 0;
    for (const Laser* l : Lasers::All()) {
        if (std::fabs(l->Overload() - 0.5f) < 0.001f) ++conCarga;
    }
    // Contra `Count()` y no contra siete: cuantos emisores hay lo comprueba R4,
    // que es de quien es ese dato. Lo que esto prueba es que no se quede ninguno
    // sin la orden, que es un fallo distinto.
    Check(L"la sobrecarga llega a todos los emisores registrados",
          conCarga == Lasers::Count() && Lasers::Count() > 0,
          Num(conCarga) + L" de " + Num(Lasers::Count()));

    Lasers::SetOverloadAll(0.0f);
    int limpios = 0;
    for (const Laser* l : Lasers::All()) {
        if (l->Overload() == 0.0f) ++limpios;
    }
    Check(L"y volver a cero los apaga a todos", limpios == Lasers::Count(),
          Num(limpios) + L" de " + Num(Lasers::Count()));

    // El clamp: la crisis calcula el calor y un numero fuera de rango tendria que
    // quedarse en el borde en vez de tenir la sala de un rojo imposible.
    Lasers::SetOverloadAll(3.0f);
    const bool acotado =
        !Lasers::All().empty() && std::fabs(Lasers::All().front()->Overload() - 1.0f) < 0.001f;
    Lasers::SetOverloadAll(0.0f);
    Check(L"la sobrecarga esta acotada a 1", acotado,
          Num(Lasers::All().empty() ? -1.0f : Lasers::All().front()->Overload()));
}

} // namespace

class R6Check : public IScript {
public:
    void OnUpdate(float delta) override {
        ++m_frames;
        m_gameT += delta;

        // Al quinto frame: la sala ya se asento y los emisores ya se registraron.
        if (m_frames == 5) {
            DomainChecks();
            OverlayChecks();
            LaserChecks();
            EmpezarTiron();
        }

        // El tiron de luz se mide DESPUES, porque dura 0,44 s y hay que dejarlo
        // terminar. Medirlo en el mismo frame en que se lanza mediria el primer
        // escalon - que es el error que R5 ya cometio una vez con la vuelta de la
        // sala, y por eso esta anotado en el doc.
        //
        // Y se mide TEMPRANO, en el primer segundo de partida, porque es la unica
        // ventana en la que nadie mas toca las luces de la sala: la primera que
        // las mueve es `DimForShield`, en la fase 2, veinte segundos mas tarde.
        // Mas adelante esta medida no probaria el tiron, probaria quien movio las
        // luces ultimo.
        if (m_midiendo && m_gameT >= m_tTiron + 1.0f) {
            m_midiendo = false;
            const float ahora = Lighting::RoomLightTotal();
            Check(L"el tiron de luz devuelve la sala donde estaba",
                  std::fabs(ahora - m_antes) < 0.001f,
                  Num(m_antes) + L" -> " + Num(ahora));
        }
    }

private:
    void EmpezarTiron() {
        if (Lighting::RoomLightCount() <= 0) {
            Check(L"el tiron de luz devuelve la sala donde estaba", false,
                  L"no hay luces de sala instaladas");
            return;
        }
        m_antes = Lighting::RoomLightTotal();
        m_tTiron = m_gameT;
        m_midiendo = true;
        StartCoroutine(Lighting::Flicker(1.0f), gameObject);
    }

    int m_frames = 0;
    float m_gameT = 0.0f;
    float m_antes = 0.0f;
    float m_tTiron = 0.0f;
    bool m_midiendo = false;
};

AN0NALY_REGISTER_CHECK(R6Check)
