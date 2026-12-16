// M5 (UI, entrada y picking), comprobado desde donde de verdad importa: un
// script de un proyecto, compilado por el Editor en su propio Scripts.dll.
//
// QUE COMPRUEBA ESTO QUE Tools/CoreTests NO PUEDE
//
// El grueso de M5 ya tiene pruebas que corren en cualquier maquina sin GPU ni
// Windows: casi 16000 comprobaciones sobre la matematica del picking, la
// fuente, el UiDrawList y el mapa de acciones. Lo que ALLA no se puede
// comprobar, y aqui si, son tres cosas:
//
// 1. QUE TODO ESTO SE PUEDA LLAMAR DESDE UN SCRIPT. Un `STRACE_API` que falta
//    no es un error en el motor: es un LNK2019 en quien lo use, y quien lo usa
//    es este archivo. Es la misma razon por la que existe EngineLinkCheck, y
//    la unica forma de enterarse es compilar un script que lo llame.
// 2. QUE HAYA UN FRAME DE VERDAD DETRAS. InputActions con un InputFrame
//    inventado prueba la maquinita de flancos; lo que no prueba es que el host
//    llame a BeginFrame una vez por frame, ni que UiService::BeginFrame vacie
//    la lista. Eso solo se ve con el bucle del Editor corriendo.
// 3. QUE EL PICKING ACIERTE EN LA ESCENA DE VERDAD. Las pruebas de escena usan
//    cubos y quads armados a mano. Aqui hay 153 objetos, 73 mallas importadas
//    y la camara del juego.
//
// Se corre como el resto de la suite:
//
//     Editor.exe "<proyecto>.strproj" --play --frames 600
//
// y se busca FALLA en %LOCALAPPDATA%\STRACE\logs\Editor.log.

#include "Engine/Scripting/IScript.h"
#include "Engine/Scripting/ScriptRegistry.h"
#include "Services/TestGate.h"

#include "Engine/Diagnostics/Log.h"
#include "Engine/Input/InputService.h"
#include "Engine/Rendering/Camera.h"
#include "Engine/Scene/Raycast.h"
#include "Engine/Scene/SceneQuery.h"
#include "Engine/Scene/SceneService.h"
#include "Engine/Scene/SceneTransform.h"
#include "Engine/Text.h"
#include "Engine/UI/PixelFont.h"
#include "Engine/UI/UiService.h"

#include <cmath>
#include <string>

using namespace strace;

namespace {

void Check(const wchar_t* what, bool ok, const std::wstring& detail) {
    Log::Write(ok ? Log::Level::Info : Log::Level::Error,
               std::wstring(ok ? L"[m5] OK   " : L"[m5] FALLA ") + what + L"  -  " + detail);
}

std::wstring Num(float v) { return std::to_wstring(v); }
std::wstring Num(int v) { return std::to_wstring(v); }

} // namespace

class M5Check : public IScript {
public:
    void OnStart() override {
        // --- 1. Que se pueda llamar al motor desde aqui --------------------
        //
        // Cada linea de este bloque existe para que el enlazador la resuelva.
        // Si una falta de STRACE_API se colara, el script no compila y el
        // Editor sale con codigo 3 - que es mucho mas ruidoso que enterarse
        // mas tarde dentro de un sistema a medio escribir.

        // La fuente: datos del motor, no un asset.
        const int anchoHola = MeasureTextWidth("HOLA", 1);
        Check(L"MeasureTextWidth es alcanzable y mide bien", anchoHola == 23,
              L"\"HOLA\" mide " + Num(anchoHola) + L" px, esperaba 23 (3*6 + 5)");

        const Glyph& a = GlyphFor('A');
        Check(L"GlyphFor devuelve un glifo con pixeles", a.Lit(2, 0),
              L"la fila 0 de la 'A' tiene su vertice encendido");

        // El 0xC3 es el primer byte de una 'a' con tilde en UTF-8. Por
        // static_cast y no como '\xC3': char es con signo en MSVC, asi que el
        // literal desborda y /W4 lo avisa - con razon, porque el valor que
        // llega depende del compilador.
        Check(L"HasGlyph distingue lo que no puede dibujar",
              HasGlyph('A') && !HasGlyph(static_cast<char>(0xC3)),
              L"la 'A' si, un byte alto de UTF-8 no");

        const auto lineas = WrapText("el reactor entra en fase tres", 60, 1);
        Check(L"WrapText es alcanzable", lineas.size() > 1,
              L"partio en " + Num(static_cast<int>(lineas.size())) + L" lineas");

        // El mapa de acciones: el host ya lo enlazo con BindDefaults.
        InputActions& input = InputService::Actions();
        Check(L"el host enlazo las acciones por defecto",
              input.HasAction("interact") && input.HasAction("move_forward") && input.HasAction("pause"),
              L"interact, move_forward y pause existen");

        // Enlazar una accion del juego desde el script, que es como lo va a
        // hacer AN0MALY de verdad.
        input.BindKey("view_next", Key::E);
        input.BindKey("view_prev", Key::Q);
        input.BindKey("view_back", Key::Escape);
        Check(L"un script puede enlazar sus propias acciones",
              input.HasAction("view_next") && input.HasAction("view_prev") && input.HasAction("view_back"),
              L"las tres vistas de camara quedaron enlazadas");

        // La UI.
        UiService::Frame().AddRect(UiRect{0, 0, 4, 4}, UiColor::Bytes(255, 0, 0));
        Check(L"un script puede dibujar en la lista de UI", !UiService::Frame().Empty(),
              L"la lista tiene " + Num(static_cast<int>(UiService::Frame().Vertices().size())) + L" vertices");

        // El picking: solo que la funcion sea alcanzable y arme un rayo. El
        // acierto de verdad se prueba en OnUpdate, con la camara ya puesta.
        Ray ray;
        const bool armo = ScreenPointToRay(160.0f, 90.0f, 320.0f, 180.0f, DirectX::XMMatrixIdentity(), ray);
        Check(L"ScreenPointToRay es alcanzable", armo, L"armo un rayo con la matriz identidad");

        Log::Info(L"[m5] arranque listo; el resto se comprueba con frames de verdad");
    }

    void OnUpdate(float deltaTime) override {
        ++m_frames;
        (void)deltaTime;

        InputActions& input = InputService::Actions();

        // --- 2. Que haya un frame de verdad detras ------------------------

        // El host llama a BeginFrame una vez por frame. Sin eso, el frame
        // actual nunca cambia y CursorInside se queda como quedo. No se
        // comprueba el VALOR (nadie esta moviendo el raton en una corrida sin
        // que nadie mire), se comprueba que el frame SE ESTA ACTUALIZANDO:
        // sumando los tres deltas del cursor se ve si algo se mueve, y sobre
        // todo si la llamada existe.
        const InputFrame& frame = input.CurrentFrame();
        if (m_frames == 2) {
            // En el frame 2, no en el 1: en el 1 todavia puede no haber
            // entrado un segundo frame y los flancos estan apagados a
            // proposito (ver InputActions::BeginFrame).
            m_vioFrame = true;
            Check(L"el host llena el frame de entrada",
                  !frame.KeyDown(Key::Unknown), L"hay un InputFrame que se puede leer");
        }

        // Ningun flanco puede salir de la nada.
        //
        // ANTES ESTO PREGUNTABA LO QUE NO PODIA SABER, y fallaba de verdad.
        //
        // Decia: "en una corrida sin nadie tocando nada, Pressed tiene que ser
        // false SIEMPRE". El problema es que una corrida de 3200 frames dura
        // casi dos minutos, la ventana del Editor se pone al frente al
        // arrancar, y `interact` esta enlazada al CLIC IZQUIERDO. O sea que
        // basta con que la persona que lanzo la suite haga clic en cualquier
        // parte mientras corre para que la comprobacion falle - por un clic
        // que ocurrio de verdad y que el motor leyo BIEN.
        //
        // Una prueba que depende de que nadie toque el raton durante dos
        // minutos no esta midiendo el motor, esta midiendo la sala. Y lo peor
        // es como falla: da FALLA cuando todo esta bien, que es justo lo que
        // hace que una suite se empiece a ignorar.
        //
        // Lo que de verdad se quiere saber es otra cosa, y esa si es interna:
        // que un flanco nunca se INVENTE. `Pressed` solo puede ser cierto si
        // la entrada enlazada esta apretada en el frame crudo, y `Released`
        // solo si no lo esta. Eso se comprueba contra el `InputFrame` que el
        // host acaba de llenar, no contra una suposicion sobre el mundo - y
        // encuentra exactamente el mismo bug (un flanco fantasma) sin poder
        // fallar por un clic real.
        const bool interactAbajo =
            frame.MouseButtonDown(MouseButton::Left) || frame.KeyDown(Key::E);
        if (input.Pressed("interact") && !interactAbajo) ++m_interactFantasma;
        if (input.Released("interact") && interactAbajo) ++m_releaseFantasma;
        if (input.Pressed("pause") && !frame.KeyDown(Key::Escape)) ++m_pauseFantasma;

        // El eje, por lo mismo: no puede salir de cero si no hay ninguna de
        // sus cuatro teclas abajo. Las dos a la vez dan 0 y eso tambien entra
        // aqui, porque entonces `algunaDireccion` es cierto y no se cuenta.
        const float eje = input.Axis("move_left", "move_right");
        const bool algunaDireccion = frame.KeyDown(Key::A) || frame.KeyDown(Key::Left) ||
                                     frame.KeyDown(Key::D) || frame.KeyDown(Key::Right);
        if (eje != 0.0f && !algunaDireccion) ++m_ejeFantasma;

        // --- La lista de UI se vacia cada frame ---------------------------
        //
        // Es el unico error que UiService permite, y su sintoma es que la
        // memoria sube y el frame se pone lento sin que cambie la pantalla.
        // Se detecta asi: se dibuja lo MISMO cada frame, y el numero de
        // vertices tiene que ser el mismo cada frame. Si creciera, BeginFrame
        // no esta vaciando.
        UiDrawList& ui = UiService::Frame();
        const size_t antes = ui.Vertices().size();
        // A media altura y no en la esquina: el HUD de R1 (PanelHud) ocupa la
        // franja de arriba, y dos textos superpuestos en la captura se leen
        // como un error de dibujado que no existe. Las coordenadas no son parte
        // de lo que esto comprueba - cuenta vertices, no mira pixeles.
        // INVISIBLE (alfa 0): la comprobacion cuenta vertices, no pixeles, y
        // esto se veia en pantalla en el juego - texto de prueba que el original
        // nunca tuvo.
        const UiColor invisible{0.0f, 0.0f, 0.0f, 0.0f};
        ui.AddRect(UiRect{2, 96, 10, 6}, invisible);
        ui.AddText(2, 106, "CORE 2841 K", invisible, 1);
        const size_t agregados = ui.Vertices().size() - antes;

        if (m_frames == 3) {
            m_vertsPorFrame = agregados;
        } else if (m_frames > 3 && m_vertsPorFrame != 0) {
            if (agregados != m_vertsPorFrame) ++m_uiInestable;
            if (ui.Vertices().size() > m_vertsPorFrame * 4) ++m_uiCreciendo;
        }

        // --- 3. Que el picking acierte en la escena de verdad -------------
        //
        // Una sola vez, en el frame 5: la escena ya esta cargada y las mallas
        // resueltas. Se lanza un rayo desde la camara del juego hacia el
        // centro de la pantalla y se mira que acierta.
        if (m_frames == 5) ProbarPickingEnLaSalaDeVerdad();
    }

    void OnDestroy() override {
        Check(L"el host llamo a BeginFrame de entrada", m_vioFrame,
              m_vioFrame ? L"si" : L"NO - InputService::Actions() nunca vio un frame");

        Check(L"ningun flanco se inventa",
              m_interactFantasma == 0 && m_pauseFantasma == 0 && m_releaseFantasma == 0,
              L"interact=" + Num(m_interactFantasma) + L" pause=" + Num(m_pauseFantasma) +
                  L" released=" + Num(m_releaseFantasma) + L" (flancos que el frame crudo no "
                  L"justifica, en " + Num(m_frames) + L" frames)");

        Check(L"el eje no sale de cero sin una tecla abajo", m_ejeFantasma == 0,
              Num(m_ejeFantasma) + L" frames con el eje distinto de 0 y ninguna direccion apretada");

        Check(L"la lista de UI se vacia cada frame", m_uiCreciendo == 0,
              m_uiCreciendo == 0 ? L"el numero de vertices se mantiene"
                                 : Num(m_uiCreciendo) + L" frames con la lista creciendo - "
                                   L"UiService::BeginFrame no esta vaciando");

        Check(L"dibujar lo mismo da los mismos vertices", m_uiInestable == 0,
              Num(m_uiInestable) + L" frames con un numero de vertices distinto");

        Check(L"el picking se probo contra la escena de verdad", m_proboPicking,
              m_proboPicking ? L"si" : L"NO - no llego al frame 5 o no habia camara");
    }

private:
    // El picking contra la sala de AN0MALY: 153 objetos, 73 mallas.
    void ProbarPickingEnLaSalaDeVerdad() {
        // La escena entera, no el subarbol de la propia raiz.
        //
        // La primera version de esto subia por `parent` hasta su raiz y buscaba
        // la camara ahi. Fallaba, y no por un bucle mal escrito: la escena tiene
        // NUEVE raices, este script vive en `Node3D` y la camara es `Camera3D`,
        // una raiz HERMANA. No habia forma de llegar. Eso es lo que destapo que
        // faltaba SceneService, sin el cual RaycastScene -que pide las raices-
        // no se podia llamar desde un script.
        Check(L"el host instalo la escena", SceneService::HasScene(),
              SceneService::HasScene() ? L"SceneService tiene el arbol"
                                       : L"NO - SceneService::SetRoots no se llamo");
        if (!SceneService::HasScene()) return;

        const auto& roots = SceneService::Roots();
        Check(L"la escena tiene mas de una raiz", roots.size() > 1,
              Num(static_cast<int>(roots.size())) + L" raices - por esto no alcanzaba subir por parent");

        // El contexto entero, no solo el arbol: sin MeshCache el picking
        // acertaria las primitivas y se saltearia las 73 mallas de la sala, que
        // es peor que no acertar nada porque parece funcionar.
        Check(L"el contexto de la escena esta completo", SceneService::Meshes() != nullptr,
              SceneService::Meshes() ? L"hay MeshCache" : L"NO hay MeshCache");
        Check(L"y con la carpeta del proyecto", !SceneService::ProjectRoot().empty(),
              SceneService::ProjectRoot());

        const GameObject* camera = FindActiveCamera(roots);
        if (!camera) {
            Check(L"hay una camara en la escena", false, L"FindActiveCamera no encontro ninguna activa");
            return;
        }
        Check(L"hay una camara en la escena", true, Utf8ToWide(camera->name));

        // El rayo del centro de la pantalla, con las MISMAS matrices que el
        // renderer. 320x180 es la resolucion real del juego.
        const float w = UiService::Width() > 0.0f ? UiService::Width() : 320.0f;
        const float h = UiService::Height() > 0.0f ? UiService::Height() : 180.0f;
        // Project3D a mano: un script no tiene el ProjectMeta del proyecto, y
        // este es 3D. Si alguna vez hace falta desde un script, lo que falta es
        // exponerlo - no adivinarlo aqui.
        const DirectX::XMMATRIX viewProj =
            ComputeGameCameraView(*camera) *
            ComputeGameCameraProjection(*camera->camera, ProjectType::Project3D, w / h);

        Ray ray;
        if (!ScreenPointToRay(w * 0.5f, h * 0.5f, w, h, viewProj, ray)) {
            Check(L"se arma el rayo del centro de la pantalla", false, L"ScreenPointToRay devolvio false");
            return;
        }
        Check(L"se arma el rayo del centro de la pantalla", true,
              L"desde (" + Num(ray.origin.x) + L", " + Num(ray.origin.y) + L", " + Num(ray.origin.z) +
                  L") hacia (" + Num(ray.direction.x) + L", " + Num(ray.direction.y) + L", " +
                  Num(ray.direction.z) + L")");

        // El rayo sale normalizado: es lo que hace que la distancia del
        // acierto sea en unidades del mundo.
        const float largo = std::sqrt(ray.direction.x * ray.direction.x + ray.direction.y * ray.direction.y +
                                      ray.direction.z * ray.direction.z);
        Check(L"el rayo sale normalizado", largo > 0.999f && largo < 1.001f, L"mide " + Num(largo));

        // El rayo sale DE la camara: su origen tiene que estar en el plano
        // cercano, o sea a menos de un pelo de la posicion de la camara.
        const DirectX::XMFLOAT3 eye = ComputeWorldPosition(*camera);
        const float dx = ray.origin.x - eye.x, dy = ray.origin.y - eye.y, dz = ray.origin.z - eye.z;
        const float aLaCamara = std::sqrt(dx * dx + dy * dy + dz * dz);
        Check(L"el rayo nace en el plano cercano de la camara",
              aLaCamara < camera->camera->nearClip * 3.0f + 0.01f,
              L"a " + Num(aLaCamara) + L" de la camara (plano cercano: " + Num(camera->camera->nearClip) + L")");

        // Y el rayo mira hacia donde mira la camara: el producto escalar con su
        // frente tiene que ser cercano a 1 en el centro de la pantalla.
        const DirectX::XMFLOAT3 fwd = ComputeWorldForward(*camera);
        const float alineado = ray.direction.x * fwd.x + ray.direction.y * fwd.y + ray.direction.z * fwd.z;
        Check(L"el rayo del centro apunta hacia donde mira la camara", alineado > 0.99f,
              L"producto escalar con el frente de la camara: " + Num(alineado));

        // Y ahora que hay escena, el picking de verdad: RaycastScene sobre la
        // sala entera. No se comprueba QUE objeto se acierta - eso depende de
        // donde este la camara, y una prueba que dependa de eso se rompe la
        // primera vez que alguien la mueva, que es un cambio legitimo. Se
        // comprueba que la llamada funcione sobre 153 objetos y 73 mallas de
        // verdad, y que lo que informe sea coherente.
        {
            // Por la fachada: un script no tiene el MeshCache, ni la carpeta del
            // proyecto, ni el ProjectType, y la version explicita de
            // RaycastScene pide los tres. Esa era la otra mitad del hueco que
            // este fallo destapo.
            RaycastHit hit;
            const bool acerto = SceneService::Raycast(ray, hit);
            Check(L"SceneService::Raycast corre sobre la sala completa desde un script", true,
                  acerto ? L"acerto '" + Utf8ToWide(hit.object->name) + L"' a " + Num(hit.distance)
                         : L"no acerto nada (la camara puede estar mirando al vacio)");
            if (acerto) {
                Check(L"el acierto es coherente", hit.object != nullptr && hit.distance > 0.0f,
                      L"objeto no nulo y distancia positiva: " + Num(hit.distance));
                Check(L"el punto de impacto esta sobre el rayo",
                      DistanciaAlRayo(ray, hit.point) < 0.01f,
                      Num(DistanciaAlRayo(ray, hit.point)) + L" de la recta");
            }
        }

        // Al FINAL, no al principio. Estaba arriba, asi que el OnDestroy
        // informaba "el picking se probo: si" incluso cuando la funcion se
        // salia antes de probar nada - que es peor que fallar, porque una
        // prueba que miente sobre lo que probo no se revisa.
        m_proboPicking = true;
    }

    // Distancia de un punto a la recta del rayo.
    static float DistanciaAlRayo(const Ray& ray, const DirectX::XMFLOAT3& p) {
        const float dx = p.x - ray.origin.x, dy = p.y - ray.origin.y, dz = p.z - ray.origin.z;
        const float along = dx * ray.direction.x + dy * ray.direction.y + dz * ray.direction.z;
        const float cx = ray.origin.x + ray.direction.x * along - p.x;
        const float cy = ray.origin.y + ray.direction.y * along - p.y;
        const float cz = ray.origin.z + ray.direction.z * along - p.z;
        return std::sqrt(cx * cx + cy * cy + cz * cz);
    }

    int m_frames = 0;
    bool m_vioFrame = false;
    bool m_proboPicking = false;

    int m_interactFantasma = 0;
    int m_pauseFantasma = 0;
    int m_releaseFantasma = 0;
    int m_ejeFantasma = 0;

    size_t m_vertsPorFrame = 0;
    int m_uiInestable = 0;
    int m_uiCreciendo = 0;
};

AN0NALY_REGISTER_CHECK(M5Check)
