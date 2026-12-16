#pragma once

// La sala de apagado de emergencia en numeros y nombres. Hermano de
// `PanelLayout.h`: los nombres de nodo que todos comparten, y los `@export` de
// `emergency_room.gd` / `emergency_button.gd` / `screen_panel.gd` tal cual.
//
// LOS NOMBRES SON EL CABLEADO. En Godot cada pieza recibia sus nodos por
// NodePath; aqui un script no lleva campos, asi que la sala se encuentra por el
// nombre de sus hijos y cada boton sabe que es por el suyo. Un renombre en la
// escena lo dice el log (la sala avisa de cada pieza que no encuentra) y
// `R6bCheck` lo marca en rojo - no se apaga en silencio.
//
// LAS DIRECCIONES ESTAN ESPEJADAS. El convertidor de Godot invierte Z (alla el
// motor es diestro), asi que el `Vector3.FORWARD` del original, (0,0,-1), aqui
// es (0,0,+1). Las que no tienen Z pasan igual. Los giros alrededor de Z (los
// switches y la escotilla) NO cambian de signo: espejar Z conmuta con una
// rotacion en el plano XY, y la convencion de `XMMatrixRotationZ` del motor
// gira en el mismo sentido que la de Godot.
//
// Sin un solo include del motor: los colores van como tres floats.

namespace anomaly::emergency {

// --- Las vistas -----------------------------------------------------------

inline constexpr const char* kViewRoom = "Emergency";         // la sala entera
inline constexpr const char* kViewButton = "EmergencyButton"; // el boton de apertura
inline constexpr const char* kViewPanel = "EmergencyPanel";   // la consola de cerca
inline constexpr const char* kViewCooling = "EmergencyCooling";
inline constexpr const char* kViewCore = "EmergencyCore";
inline constexpr const char* kViewEnvelope = "EmergencyEnvelope";

// --- Las piezas (hijos del nodo EmergencyRoom) ----------------------------

inline constexpr const char* kDoor = "PuertaEmergency";
inline constexpr const char* kTable = "TableEmergency";
inline constexpr const char* kOpenButton = "BotonAbrirEmergency";
inline constexpr const char* kPurgeButton = "BotonCriogenico";
inline constexpr const char* kCover = "CristalDesplegableBotonCriogenico";
inline constexpr const char* kKeySlot = "LlaveModelo";
inline constexpr const char* kKeyLights = "LucesLlaves";
inline constexpr const char* kMonitorRight = "MonitorDer";
inline constexpr const char* kMonitorLeft = "MonitorIzq";
inline constexpr const char* kMonitorUp = "MonitorUp";
// En ORDEN DE USO: el [0] es el de seguridad y solo habilita al [1].
inline constexpr const char* kSwitches[2] = {"PalancaIzq", "PalancaDer"};
inline constexpr const char* kSwitchLights[2] = {"LuzIzq", "LuzDer"};
inline constexpr const char* kLights[2] = {"SpotLightEmergency", "SpotLightEmergency2"};

// --- Materiales, por el nombre con que los creo el artista ----------------

// La lente de las cinco luces de estado.
inline constexpr const char* kLampMaterial = "Material.032";
// El boton rojo de apertura (late cuando ya se puede apretar).
inline constexpr const char* kOpenButtonMaterial = "Material.030";
// La pantalla de los tres monitores de la sala.
inline constexpr const char* kScreenMaterial = "Material.028";

// --- La puerta y la luz ---------------------------------------------------

// Cuanto tarda en subir. Sube su propia altura (medida de la malla) y un 2% mas,
// para que el borde de abajo no quede asomando en el marco.
inline constexpr float kDoorSeconds = 2.4f;
inline constexpr float kDoorLiftMargin = 1.02f;

// El naranja rojizo de la emergencia, y los tirones con que entra: cinco
// escalones de 0,06 s con 0,05 s entre medio, como los tubos de la sala.
inline constexpr float kLightColor[3] = {1.0f, 0.34f, 0.16f};
// x2 desde el 9/10/2026, con todas las luces de la escena: el 1,2 era el
// numero del original, y la sala entera se subio al doble a la vez para que la
// emergencia siga pesando lo mismo contra el resto.
inline constexpr float kLightEnergy = 2.4f;
inline constexpr float kLightSteps[5] = {0.3f, 0.05f, 0.8f, 0.1f, 1.0f};
inline constexpr float kLightStepSeconds = 0.06f;
inline constexpr float kLightStepGap = 0.05f;

// --- Los encuadres --------------------------------------------------------
//
// Hacia donde mira cada vista (de la camara al objeto) y cuanto margen deja
// alrededor (1 = justo).

// La sala se mira desde la puerta hacia adentro.
inline constexpr float kRoomForward[3] = {1.0f, 0.0f, 0.0f};
inline constexpr float kRoomMargin = 1.25f;
// El boton de apertura esta en la pared del fondo: de frente. Es chiquito, y
// encuadrado justo la camara queda pegada a la pared.
inline constexpr float kButtonForward[3] = {0.0f, 0.0f, 1.0f};
inline constexpr float kButtonMargin = 3.2f;
// La consola, de frente y un poco desde arriba: los controles sobresalen de la
// mesa y de canto no se leen.
inline constexpr float kPanelForward[3] = {1.0f, -0.7f, 0.0f};
inline constexpr float kPanelMargin = 1.55f;

// --- Switches, escotilla y botones ----------------------------------------

// Los switches giran como la rueda de un raton: eje horizontal y cruzado a la
// vista (Z), no vertical - con Y giraban de plano, como una perilla.
inline constexpr float kSwitchDegrees = 70.0f;
inline constexpr float kSwitchSeconds = 0.35f;

// La escotilla se LEVANTA sobre una bisagra en su borde -X; no se desliza como
// las tapas del panel.
inline constexpr float kCoverDegrees = -100.0f;
inline constexpr float kCoverSeconds = 0.7f;

// Cuanto se hunde un boton al apretarlo, y en cuanto tiempo baja y vuelve.
inline constexpr float kPressDepth = 0.004f;
inline constexpr float kPressDown = 0.06f;
inline constexpr float kPressHold = 0.08f;
inline constexpr float kPressUp = 0.22f;

// --- Las luces de estado --------------------------------------------------
//
// Saturadas a proposito: la sala esta banada en rojo de emergencia, y con un
// color tibio el azul y el verde se lavan hasta volverse el mismo cian palido.
// El color de la lente tiene que GANARLE al ambiente.
inline constexpr float kLampBlocked[3] = {1.0f, 0.03f, 0.0f};
inline constexpr float kLampReady[3] = {0.0f, 0.25f, 1.0f};
inline constexpr float kLampActive[3] = {0.0f, 1.0f, 0.1f};

// --- Las pantallas --------------------------------------------------------

// Ancho del contenido en pixeles. El ALTO sale de la forma de la superficie:
// ponerlo a mano es como se deforma el texto (la de arriba es ancha y baja).
inline constexpr int kScreenWidth = 200;
inline constexpr int kScreenWidthUp = 240;
// La vista de cada monitor sube la pantalla esto en el encuadre, para que no
// quede debajo del boton BACK.
inline constexpr int kScreenRaisePx = 10;
// Filas internas del juego: la vista 1:1 se calcula contra esto.
inline constexpr float kInternalRows = 180.0f;

// Techo de la escala termica de la pantalla de arriba (K). El derretimiento
// llega a ~39K en el punto de no retorno; los rangos de los botones terminan
// antes, asi que a la derecha queda un tramo "fuera de rango" que se ve venir.
inline constexpr float kEnvelopeTop = 40000.0f;

} // namespace anomaly::emergency
