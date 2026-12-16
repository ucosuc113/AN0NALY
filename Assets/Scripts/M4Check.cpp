// M4-a (pantallas: una UI 2D que termina siendo una textura del mundo),
// comprobado desde donde importa: un script del proyecto.
//
// QUE COMPRUEBA, Y POR QUE NO ALCANZA CON QUE COMPILE
//
// Que `Engine/UI/Screens.h` compile y enlace ya lo dice el build. Lo que no
// dice es si la cadena entera funciona, y la cadena tiene cuatro eslabones que
// fallan en silencio:
//
//   1. Que un script pueda PEDIR una pantalla y le den un id.
//   2. Que el host cree el destino en la GPU. Si `CreateRenderTarget` fallara,
//      `Screens` lo avisa al log y sigue - y la pantalla quedaria negra sin que
//      nada mas se entere.
//   3. Que la atadura llegue a la tabla que lee el renderer. Es el eslabon que
//      se rompe si el host se olvida de llamar a `RenderAll`, y el sintoma
//      seria un monitor con su textura del frame anterior, o sin ninguna.
//   4. Que la pantalla vaya a la SUBMALLA del cristal y no a la malla entera.
//      Esto no se puede ver en el log: se ve mirando la captura, y por eso este
//      archivo deja dibujado algo reconocible a proposito.
//
// Lo que sigue sin comprobarse aqui son los pixeles. Para eso hay que mirar:
//
//     Editor.exe "<proyecto>.strproj" --play --frames 1000 --shot-game out.png
//
// y ver la carta de ajuste en el monitor izquierdo de la sala.

#include "Services/MeshPoints.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/Text.h"
#include "Engine/UI/Screens.h"

#include <iterator>
#include <string>

using namespace strace;
using namespace anomaly;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[m4] OK   " : L"[m4] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(int v) { return std::to_wstring(v); }

// DONDE CUELGA LA CARTA DE AJUSTE, Y POR QUE NO ES UN NOMBRE FIJO
//
// Un objeto solo puede llevar UNA pantalla, asi que la carta de ajuste le
// pisaria la telemetria a cualquier monitor que ya tenga la suya. Esto estaba
// clavado en `MonitorCentral` con una nota que decia "cuando R2 porte tambien
// el central, hay que mover esto". R2 lo porto, y la nota no sirvio de nada:
// la prueba siguio pasando -la caneria funcionaba igual- mientras el monitor
// central de la sala mostraba una cuadricula de prueba en vez del reactor. O
// sea que el aviso estaba escrito en el unico lugar donde nadie lo iba a leer.
//
// Ahora se ELIGE: de esta lista, el primero sin script y con quad de cristal
// (ver `Colgar`). Eso se corrige solo a medida que R2 porta los que faltan, y
// cuando no quede ninguno libre lo dice en vez de robarle uno al juego.
//
// La lista va de menos a mas util para el juego: primero los de la sala de
// emergencia, que todavia no hace nadie, y solo al final los tres de la sala.
// Asi el que se sacrifique sea siempre el que menos se nota.
constexpr const char* kMonitorCandidates[] = {
    "MapAnomalyPlayerRoom/EmergencyRoom/MonitorUp",
    "MapAnomalyPlayerRoom/EmergencyRoom/MonitorIzq",
    "MapAnomalyPlayerRoom/EmergencyRoom/MonitorDer",
    "MapAnomalyPlayerRoom/MonitorCentral",
    "MapAnomalyPlayerRoom/MonitorIzq",
    "MapAnomalyPlayerRoom/MonitorDer",
};

constexpr int kScreenWidth = 128;
constexpr int kScreenHeight = 96;

} // namespace

class M4Check : public IScript {
public:
    void OnStart() override {
        m_screen = Screens::Create("M4TestCard", kScreenWidth, kScreenHeight);
        Check(L"un script puede crear una pantalla", m_screen != kNoScreen,
              L"id " + Num(static_cast<int>(m_screen)) + L", " + Num(Screens::Width(m_screen)) + L"x" +
                  Num(Screens::Height(m_screen)));

        // Pedir la MISMA por nombre tiene que devolver la misma, no una nueva:
        // es lo que hace que volver a dar a Play no deje una textura huerfana
        // en la GPU por partida.
        const int antes = Screens::Count();
        const ScreenId otraVez = Screens::Create("M4TestCard", kScreenWidth, kScreenHeight);
        Check(L"pedirla dos veces por nombre devuelve la misma",
              otraVez == m_screen && Screens::Count() == antes,
              L"id " + Num(static_cast<int>(otraVez)) + L", " + Num(Screens::Count()) + L" pantallas");

        Screens::SetClearColor(m_screen, UiColor::Bytes(18, 14, 34));
    }

    void OnUpdate(float) override {
        ++m_frames;
        if (m_screen == kNoScreen) return;

        // Una carta de ajuste: bordes, una cruz y texto. Reconocible de un
        // vistazo en la captura, y sobre todo asimetrica - una imagen simetrica
        // no distingue una UV volteada, que es exactamente el error que una
        // textura de destino puede tener.
        UiDrawList& ui = Screens::Frame(m_screen);
        const float w = static_cast<float>(kScreenWidth);
        const float h = static_cast<float>(kScreenHeight);
        const UiColor ink = UiColor::Bytes(184, 174, 242);
        const UiColor accent = UiColor::Bytes(255, 133, 36);

        ui.AddRectOutline(UiRect{0.0f, 0.0f, w, h}, ink, 1.0f);
        ui.AddRect(UiRect{0.0f, 0.0f, w, 11.0f}, UiColor::Bytes(40, 34, 72));
        ui.AddText(3.0f, 2.0f, "M4 SCREENS", ink, 1);
        // La esquina de arriba a la izquierda marcada: si la textura sale
        // volteada, este cuadrado aparece en otra esquina y se ve enseguida.
        ui.AddRect(UiRect{2.0f, 13.0f, 8.0f, 8.0f}, accent);
        ui.AddLine(0.0f, h * 0.5f, w, h * 0.5f, ink, 1.0f);
        ui.AddLine(w * 0.5f, 11.0f, w * 0.5f, h, ink, 1.0f);
        ui.AddText(3.0f, h - 9.0f, std::to_string(m_frames), accent, 1);

        if (m_frames == 2) Colgar();

        // En el frame 6: el host ya corrio RenderAll al menos una vez con la
        // atadura puesta, asi que la tabla tiene que tener la textura.
        if (m_frames == 6) ComprobarAtadura();
    }

    void OnDestroy() override {
        Check(L"se llego a comprobar la atadura", m_comprobo,
              m_comprobo ? L"si" : L"NO - no se llego al frame 6");
    }

private:
    void Colgar() {
        if (!SceneService::HasScene()) return;
        // El primero que cumpla las DOS condiciones:
        //
        //  - Sin script. Uno con script es un monitor del juego, y colgarle la
        //    carta de ajuste le apaga la telemetria en silencio.
        //  - Con quad de cristal. No todos los monitores de la escena lo
        //    tienen: los de la sala de emergencia son otra malla, sin el quad
        //    de dos triangulos que `ScreenQuadSubmesh` busca. Colgarse de uno
        //    de esos pintaria la carcasa entera, que es justo el error que
        //    esta prueba existe para detectar - y lo detectaria sobre si misma,
        //    que no sirve de nada.
        //
        // Buscar las dos juntas y no una y despues la otra: separadas, la
        // segunda seria una comprobacion que falla por la ELECCION de la
        // primera, o sea un rojo que no dice nada de lo que se queria probar.
        std::string elegido;
        GameObject* prestado = nullptr;
        int prestadoSubmesh = -1;
        std::string prestadoNombre;

        for (const char* candidate : kMonitorCandidates) {
            GameObject* node = FindByPath(SceneService::MutableRoots(), candidate);
            if (!node) continue;
            const int submesh = ScreenQuadSubmesh(*node);
            if (submesh < 0) continue; // sin cristal no sirve para nada de esto

            if (node->scripts.empty()) {
                m_monitor = node;
                m_submesh = submesh;
                elegido = candidate;
                break;
            }
            // Ocupado por un monitor del juego. Se anota el primero por si no
            // aparece ninguno libre.
            if (!prestado) {
                prestado = node;
                prestadoSubmesh = submesh;
                prestadoNombre = candidate;
            }
        }

        if (!m_monitor && prestado) {
            // HOY NO HAY NINGUNO LIBRE, y no es un descuido de la escena: los
            // tres monitores de la sala ya son de R2, y los de la sala de
            // emergencia -que si estan libres- son otra malla, sin el quad de
            // dos triangulos que hace falta.
            //
            // Asi que se PRESTA uno: la carta de ajuste se cuelga cuatro frames,
            // comprueba lo que tiene que comprobar y lo suelta. Quien lo
            // recupera es el propio monitor, que revisa cada frame que su
            // cristal siga siendo suyo (ver MonitorScreen::OnUpdate) - y esa
            // vigilancia no esta puesta para esta prueba: es lo que hace que un
            // monitor no se quede apagado para siempre porque algo le piso la
            // atadura un frame.
            //
            // El prestamo es al principio de la partida, con los monitores
            // todavia apagados, asi que no se ve.
            m_monitor = prestado;
            m_submesh = prestadoSubmesh;
            elegido = prestadoNombre + " (prestado)";
            m_devolver = true;
        }

        Check(L"hay un monitor con quad de cristal donde colgar la carta", m_monitor != nullptr,
              m_monitor ? Utf8ToWide(elegido) + L", submalla " + Num(m_submesh)
                        : L"NO - ninguno de los " +
                              Num(static_cast<int>(std::size(kMonitorCandidates))) +
                              L" candidatos tiene quad: agregar uno a la lista");
        if (!m_monitor) return;

        Screens::Show(m_screen, m_monitor, m_submesh);
    }

    void ComprobarAtadura() {
        m_comprobo = true;
        if (!m_monitor) return;

        const ScreenBindings& bindings = Screens::Bindings();
        const ScreenBinding binding = bindings.For(*m_monitor);

        Check(L"el host dibujo la pantalla y ato su textura al monitor",
              binding.texture != TextureHandle::None,
              binding.texture != TextureHandle::None
                  ? L"textura " + Num(static_cast<int>(binding.texture))
                  : L"NO hay textura - RenderAll no corrio, o el destino no se pudo crear");

        Check(L"y la ato a la submalla del cristal, no a la malla entera",
              binding.submesh == m_submesh && binding.submesh >= 0,
              L"submalla " + Num(binding.submesh) + L", esperaba " + Num(m_submesh));

        // Y que se pueda DESCOLGAR. Antes aqui se afirmaba que la tabla tenia
        // exactamente una atadura, y fue una mala prueba: media cuantos
        // monitores habia portados en vez de medir esta pantalla, asi que
        // empezo a fallar en cuanto R2 encendio el monitor izquierdo. Una
        // prueba que se rompe porque el juego avanzo no prueba nada.
        Screens::Hide(m_monitor);
        Check(L"descolgar una pantalla la quita de la tabla en el acto",
              Screens::Bindings().For(*m_monitor).texture == TextureHandle::None,
              L"quedaron " + Num(Screens::Bindings().Count()) + L" ataduras, ninguna de este monitor");

        // Si era prestado, aqui se acaba: el monitor lo reclama solo en su
        // proximo frame. Volver a colgarse seria pelearse con el por el mismo
        // cristal todos los frames, y eso se ve como un parpadeo que nadie
        // sabria de donde sale.
        if (!m_devolver) Screens::Show(m_screen, m_monitor, m_submesh);
    }

    ScreenId m_screen = kNoScreen;
    GameObject* m_monitor = nullptr;
    int m_submesh = -1;
    int m_frames = 0;
    bool m_comprobo = false;
    bool m_devolver = false;
};

AN0NALY_REGISTER_CHECK(M4Check)
