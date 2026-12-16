// R3 (el agujero negro), comprobado donde una captura no llega.
//
// POR QUE ESTA PIEZA NECESITA COMPROBACIONES PROPIAS
//
// Es la que mas facil se rompe en silencio de todo el juego, y por una razon
// concreta: **no tiene geometria**. Lo que se ve sale entero de veintitres
// numeros que el juego escribe en un material cada frame. Si esos numeros
// dejan de llegar -el `MaterialCache` no esta, el material no se resolvio, el
// nombre de la ruta cambio- lo que queda no es un error ni un objeto mal
// dibujado: es **nada**, porque el shader descarta el pixel cuando el volumen
// vale cero.
//
// Y "nada" es exactamente lo que se ve durante los primeros treinta y nueve
// segundos de la fase 3, que es cuando todavia no ha nacido. O sea que el
// sintoma de estar roto y el de ir bien son el mismo durante medio minuto.
//
// LO QUE SE MIDE, Y POR QUE ESO
//
// Todo lo de aqui es del lado del juego y no depende de nadie mas: en que
// momento nace, cuanto crece con cada golpe, si el disco GIRA de verdad, si el
// volumen del trazado envuelve al disco, y si la simulacion llega a tomar el
// mando. Ninguna se puede contestar mirando un frame.

#include "Services/BlackHole.h"
#include "Services/GameWorld.h"
#include "Services/Shield.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Rendering/MaterialCache.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[r3] OK   " : L"[r3] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }

constexpr const char* kVolumePath = "BlackHole/Volume";

// La escala del volumen del trazado, que es su DIAMETRO (la primitiva Sphere
// del motor tiene radio 0,5).
float VolumeDiameter() {
    const GameObject* volume = FindByPath(SceneService::Roots(), kVolumePath);
    return volume ? volume->transform.scale[0] : 0.0f;
}

} // namespace

class R3Check : public IScript {
public:
    void OnUpdate(float delta) override {
        ++m_frames;
        m_gameT += delta;

        if (m_frames == 5) MedirEnReposo();

        // --- Lo que hay que mirar MIENTRAS nace ---------------------------
        if (BlackHole::Visible()) {
            if (!m_nacio) {
                m_nacio = true;
                m_tNacimiento = m_gameT;
                // Donde nacio, contra donde estaba el escudo. Es la unica
                // comprobacion de esta lista que no es un numero del juego sino
                // una RELACION entre dos piezas, y es la que mas se nota si
                // falla: la semilla implosiona en un sitio y el horizonte
                // aparece en otro.
                MedirDondeNacio();
            }
            m_radioMax = std::max(m_radioMax, BlackHole::SphereRadius());
            m_discoMax = std::max(m_discoMax, BlackHole::DiscRadius());
            m_faseMax = std::max(m_faseMax, BlackHole::SwirlPhase());

            // LA ESCALA DEL VOLUMEN, CONTRA LO QUE EL SERVICIO CREE.
            //
            // CUIDADO CON LO QUE ESTO PRUEBA Y LO QUE NO. La primera version
            // decia "el volumen envolvio al disco" y comparaba el radio del
            // volumen contra `disco * 1,8`... que es la formula con la que ese
            // radio se calcula. O sea que no podia dar negativo nunca: medía
            // una identidad y la anunciaba como una propiedad. Dio 0,000000
            // exacto, que es justo como se ve una comprobacion tautologica.
            //
            // Lo que SI prueba, y por eso se queda: que la escala escrita en la
            // ESCENA siga al estado del servicio. Son dos cosas distintas -una
            // es un numero en memoria y la otra el tamano del objeto que se
            // dibuja- y se desincronizan de verdad si `ApplyVolume` deja de
            // correr en algun camino. Entonces el margen se va a negativo,
            // porque el disco sigue creciendo y la esfera se queda.
            //
            // El 1,8 de por que hace falta ese margen esta en `BlackHole.cpp`;
            // comprobar ESO pediria contar rayos, y para eso esta la captura.
            const float radio = VolumeDiameter() * 0.5f;
            const float pide = BlackHole::DiscRadius() * 1.8f;
            if (pide > 0.0001f) m_peorMargen = std::min(m_peorMargen, radio - pide);

            if (BlackHole::Alive() && !m_vivo) {
                m_vivo = true;
                m_tVivo = m_gameT;
                m_radioAlPasarElMando = BlackHole::SphereRadius();
            }
        }

        // El balance, cuando la simulacion lleve un rato mandando: es lo unico
        // que dice que el conductor CORRE, y no solo que se encendio.
        if (m_vivo && !m_midio && m_gameT >= m_tVivo + 3.0f) MedirConductor();
    }

    void OnDestroy() override {
        Check(L"se llego a ver nacer el agujero negro", m_nacio,
              m_nacio ? L"si, en el segundo " + Num(m_tNacimiento) + L" de la corrida"
                      : L"NO - la corrida duro " + Num(m_gameT) +
                            L" s de juego y la fase 3 lo crea sobre los 205");

        Check(L"y se llego a comprobar su conductor", m_midio,
              m_midio ? L"si"
                      : (m_vivo ? L"a medias - tomo el mando y la corrida se corto antes de "
                                  L"los 3 s siguientes"
                                : L"NO - nunca paso el mando a la simulacion"));
    }

private:
    void MedirEnReposo() {
        Check(L"el agujero negro esta en la escena", BlackHole::Ready(),
              BlackHole::Ready() ? L"BlackHole/Volume" : L"NO - mirar el log de la instalacion");

        // Escondido y en cero ANTES de la fase 3. Es lo que impide que un
        // agujero negro que nunca nacio pase por uno que si: si arrancara
        // visible, todo lo de despues no probaria nada.
        Check(L"y arranca escondido y en cero",
              !BlackHole::Visible() && BlackHole::SphereRadius() < 0.0001f &&
                  BlackHole::DiscRadius() < 0.0001f,
              L"visible=" + std::wstring(BlackHole::Visible() ? L"si" : L"no") + L", horizonte " +
                  Num(BlackHole::SphereRadius()) + L", disco " + Num(BlackHole::DiscRadius()));

        // Y que el juego pueda escribirle. Sin esto lo de abajo mide el estado
        // del servicio y no lo que se dibuja - que es la trampa que esta pieza
        // tiene servida.
        Check(L"y el juego puede animar su material", BlackHole::DrivingMaterial(),
              BlackHole::DrivingMaterial()
                  ? L"si"
                  : L"NO - sin MaterialCache el shader no recibe nada y no se dibuja NADA");
    }

    void MedirDondeNacio() {
        const GameObject* shield = FindByPath(SceneService::Roots(), "Outside/GravityShield");
        const GameObject* volume = FindByPath(SceneService::Roots(), kVolumePath);
        if (!shield || !volume) {
            Check(L"nace donde estaba la semilla", false, L"falta el escudo o el volumen");
            return;
        }
        const DirectX::XMFLOAT3 a = ComputeWorldPosition(*shield);
        const DirectX::XMFLOAT3 b = ComputeWorldPosition(*volume);
        const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) +
                                  (a.z - b.z) * (a.z - b.z));
        Check(L"nace donde estaba la semilla, no en otro sitio", d < 0.01f,
              L"a " + Num(d) + L" m del centro del escudo");
    }

    void MedirConductor() {
        m_midio = true;

        // EL NACIMIENTO. Los numeros son los del guion de la fase 3: el
        // horizonte llega a 0,034 en el DROP y el disco a 0,42.
        Check(L"el horizonte crecio durante el nacimiento", m_radioMax > 0.03f,
              L"llego a " + Num(m_radioMax) + L" (el DROP pide 0,034)");
        Check(L"y el disco se formo", m_discoMax > 0.4f,
              L"llego a " + Num(m_discoMax) + L" (el DROP pide 0,42)");

        // EL DISCO GIRA DE VERDAD. Tener la velocidad puesta y estar girando
        // son dos cosas distintas: la fase es la que el shader usa, y si nadie
        // la integra el disco se queda quieto con su velocidad a tope.
        Check(L"y el disco gira de verdad, no solo tiene velocidad", m_faseMax > 1.0f,
              L"la fase del remolino llego a " + Num(m_faseMax) + L" radianes, con velocidad " +
                  Num(BlackHole::SwirlSpeed()));

        // Ver la nota larga en OnUpdate: esto mide SINCRONIZACION entre el
        // tamano del objeto en la escena y el estado del servicio, no que el
        // volumen sea lo bastante grande - eso ultimo es cierto por como se
        // calcula, y una comprobacion que no puede fallar no comprueba nada.
        Check(L"la esfera del trazado siguio al disco en todo momento", m_peorMargen >= 0.0f,
              L"peor desvio " + Num(m_peorMargen) +
                  L" m entre la escala de la escena y lo que el servicio pide");

        // EL CONDUCTOR. Se comprueba que el radio se haya MOVIDO desde donde lo
        // dejo la cinematica: el conductor lo lleva a lo que pide la masa del
        // nucleo, que no es 0,034. Si el `alive` se encendiera y el conductor no
        // corriera, el radio se quedaria clavado.
        const float ahora = BlackHole::SphereRadius();
        Check(L"y la simulacion tomo el mando de verdad",
              std::fabs(ahora - m_radioAlPasarElMando) > 0.0005f,
              L"el horizonte paso de " + Num(m_radioAlPasarElMando) + L" a " + Num(ahora) +
                  L" en los 3 s siguientes al relevo");

        // Y QUE TODO ESO LLEGUE AL MATERIAL. Como en R5Check: se lee de vuelta
        // en vez de creerle al servicio, porque lo que hay que saber es si el
        // renderer lo va a ver.
        MaterialCache* materials = SceneService::Materials();
        Material* m = materials ? materials->GetMutable(L"Assets/Materials/BlackHole.strmat")
                                : nullptr;
        const float enElMaterial = m ? m->userParams[0].y : -1.0f;
        Check(L"y lo que el juego calcula llega al material del agujero negro",
              m != nullptr && std::fabs(enElMaterial - ahora) < 0.0005f,
              m ? L"horizonte " + Num(ahora) + L" en el juego, " + Num(enElMaterial) +
                      L" en el material"
                : L"NO hay MaterialCache o el material no esta resuelto");
    }

    int m_frames = 0;
    float m_gameT = 0.0f;

    bool m_nacio = false;
    float m_tNacimiento = 0.0f;
    bool m_vivo = false;
    float m_tVivo = 0.0f;
    float m_radioAlPasarElMando = 0.0f;
    bool m_midio = false;

    float m_radioMax = 0.0f;
    float m_discoMax = 0.0f;
    float m_faseMax = 0.0f;
    float m_peorMargen = 999.0f;
};

AN0NALY_REGISTER_CHECK(R3Check)
