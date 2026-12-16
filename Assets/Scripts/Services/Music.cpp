#include "Music.h"

#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioService.h"
#include "Engine/Audio/AudioStream.h"
#include "Engine/Diagnostics/Log.h"
#include "Engine/Gameplay/Scheduler.h"
#include "Engine/Scene/SceneService.h"

#include <cmath>
#include <string>

using namespace strace;

namespace anomaly {

namespace {

// La musica de fondo. La ruta va relativa a la carpeta del proyecto, como
// todo lo demas del juego.
constexpr const wchar_t* kBackgroundPath = L"Assets/Audio/BackgroundMusic.mp3";

// Los niveles de MEZCLA de cada voz, que no son los del fundido.
//
// El archivo de fondo esta masterizado bajo (~-17 dBFS RMS), asi que -8 lo deja
// de fondo sin taparlo. Una pista de fase entra a -6 porque esta masterizada
// mas fuerte y porque en ese momento es lo que se quiere oir. Son los mismos
// numeros del original.
constexpr float kBackgroundDb = -8.0f;

// El BUS es la envolvente: 0 dB es "puesto del todo", -60 es silencio. Como el
// motor solo deja sonar una pista a la vez, no hay nada mas en este bus con lo
// que un fundido pueda interferir - y asi los fundidos son una sola linea en
// vez de un tween por voz.
constexpr float kBusIn = 0.0f;
constexpr float kBusOut = -60.0f;

constexpr float kBackgroundFadeIn = 3.0f;
constexpr float kBackgroundFadeOut = 1.8f;

struct State {
    AudioStreamPtr background;
    int holds = 0;
    bool backgroundWanted = false; // el fondo tiene que volver cuando pueda
    bool backgroundPlaying = false;
    bool trackLive = false;        // hay una pista de FASE, aunque este en pausa
    double clockShift = 0.0;
    // Cambia con cada salto: un relevo o una parada que venian esperando su
    // fundido no pueden pisar la pista nueva.
    int generation = 0;
    // El nivel de "puesto": el ajuste de volumen de musica (Settings).
    float inDb = kBusIn;
    ScopedConnection finished;
    GameObject* owner = nullptr;
    bool installed = false;
};

State& Get() {
    static State state;
    return state;
}

std::wstring FullPath(const std::wstring& relative) {
    std::wstring root = SceneService::ProjectRoot();
    if (!root.empty() && root.back() != L'/' && root.back() != L'\\') root += L'/';
    return root + relative;
}

// La pista de fase termino SOLA. No se llama al pararla a mano, igual que el
// `finished` de Godot no salta en un `stop()`: quien para una pista ya sabe que
// la paro, y confundir las dos cosas convierte "cambiar de cancion" en "la
// cancion termino", que dispara cosas distintas.
void OnTrackFinished() {
    State& state = Get();
    if (!state.trackLive) return; // fue el fondo, que ni siquiera deberia acabar
    state.trackLive = false;
    // El fondo NO se relanza desde aqui: `backgroundWanted` sigue puesto y de
    // eso se encarga `Music::Update` en el frame siguiente. Esto lo emite el
    // Update del audio, o sea en mitad del frame de otro, y arrancar una
    // corrutina desde ahi es pedirle al planificador que se entere despues -
    // exactamente el desfase que ya costo un fundido a medias.
}


// PONER LA PISTA ES SINCRONO; SOLO EL FUNDIDO ES CORRUTINA.
//
// El cuerpo de una corrutina no corre en la llamada a `StartCoroutine`: empieza
// suspendida y la arranca el planificador. Si el estado -"ya hay fondo"- se
// actualizara dentro del cuerpo, `Music::Update` podria no verlo todavia al
// frame siguiente y pedir el fondo otra vez: dos pistas y dos fundidos sobre el
// mismo bus, cada uno reponiendolo a -60.
//
// Un `Update` que se llama cada frame no puede depender de cuando el
// planificador decida arrancar lo que pidio. Asi que lo que decide "ya esta
// pedido" pasa aqui, en la llamada.
bool BeginBackgroundNow(State& state) {
    if (state.holds > 0) return false;
    if (state.trackLive || !state.background) return false;
    if (state.backgroundPlaying) return false;

    state.backgroundPlaying = true;
    AudioService::SetBusVolumeDb(AudioBus::Music, kBusOut);
    AudioService::PlayTrackStream(state.background, kBackgroundDb);
    return true;
}

} // namespace

void Music::Install(GameObject* owner) {
    State& state = Get();
    // El dueno se refresca siempre: en un segundo Play el nodo es otro, y el
    // de la corrida anterior ya no existe.
    state.owner = owner;
    if (state.installed) return;
    state.installed = true;

    // En bucle: el fondo no se acaba nunca, y sin esto emitiria TrackFinished
    // a los cinco minutos y el relevo se dispararia solo.
    state.background = AudioService::OpenStream(FullPath(kBackgroundPath), true);
    if (!state.background) {
        // No es fatal y el motor ya lo dice en el log: el juego corre en
        // silencio, que es mucho mejor que no arrancar.
        Log::Warn(L"[r4] sin musica de fondo: no se pudo abrir " + std::wstring(kBackgroundPath));
    }

    state.finished = AudioService::TrackFinished().Connect([] { OnTrackFinished(); });
}

void Music::Reset() {
    State& state = Get();

    // SOLO SE PARA LO QUE ESTA MUSICA PUSO.
    //
    // Antes esto llamaba a StopTrack() siempre, y se llevaba por delante la
    // pista de `AudioCheck`: la prueba la pone en su OnStart y la direccion
    // llama a este Reset en el suyo, unas lineas despues. Lo grave es como se
    // escondio - el fondo entraba a continuacion y ocupaba el hueco, asi que la
    // prueba del reloj media el avance del FONDO y pasaba. Una comprobacion en
    // verde sobre la pista equivocada.
    //
    // El motor tiene un solo hueco de pista, y eso obliga a una cortesia:
    // nadie para una pista que no puso.
    if (state.backgroundPlaying || state.trackLive) {
        AudioService::StopTrack();
        AudioService::SetBusVolumeDb(AudioBus::Music, kBusOut);
    }
    // `holds` NO se toca aqui, y costo una corrida entenderlo: la suite pide el
    // audio en su OnStart y la direccion llama a este Reset en el suyo, en el
    // mismo frame y despues. Borrar la retencion aqui la anulaba, la musica
    // arrancaba encima de la prueba, y el fallo decia "el fondo no suena"
    // cuando lo que pasaba era lo contrario - sonaba cuando no debia y la
    // prueba se lo llevo por delante.
    //
    // Una retencion la suelta quien la pidio. Quien empieza una partida no sabe
    // quien esta usando el audio ni por que.
    state.backgroundWanted = false;
    state.backgroundPlaying = false;
    state.trackLive = false;
    state.clockShift = 0.0;
}

void Music::Shutdown() {
    State& state = Get();

    // Primero la pista, porque parar despues de soltar el stream dejaria al
    // mezclador con una voz sobre memoria que se acaba de liberar.
    if (state.backgroundPlaying || state.trackLive) {
        AudioService::StopTrack();
        AudioService::SetBusVolumeDb(AudioBus::Music, kBusOut);
    }
    state.backgroundWanted = false;
    state.backgroundPlaying = false;
    state.trackLive = false;

    // La suscripcion, antes que el stream: tambien vive en un estatico de este
    // DLL y apunta a una senal del motor, que sobrevive al DLL. Soltarla al
    // descargar seria escribir en el motor desde dentro del candado del
    // cargador.
    state.finished = {};

    // Y AQUI ESTA EL PUNTO DE TODA LA FUNCION: esto es lo que hace el join del
    // hilo decodificador, y lo hace desde el hilo del juego.
    state.background.reset();

    state.owner = nullptr;
    // `installed` vuelve a false para que el siguiente Play reabra el fondo.
    // Sin esto, la segunda partida dentro del mismo Editor correria en silencio
    // y sin una sola linea que lo explique.
    state.installed = false;
}

void Music::Update() {
    State& state = Get();
    if (!state.backgroundWanted) return;
    // La pista se pone YA (ver BeginBackgroundNow); solo el fundido espera al
    // planificador. Asi este Update no puede pedirla dos veces.
    if (!BeginBackgroundNow(state)) return;
    StartCoroutine(AudioService::FadeBus(AudioBus::Music, Get().inDb, kBackgroundFadeIn,
                                         Transition::Sine, Easing::Out),
                   state.owner);
}

void Music::Hold() { ++Get().holds; }

bool Music::Held() { return Get().holds > 0; }

void Music::Release() {
    State& state = Get();
    if (state.holds > 0) --state.holds;
    // Lo que se pidio mientras estaba prestado lo atiende `Update`, no esto:
    // soltar puede pasar con la escena desmontandose (ver la cabecera).
}

Co Music::StartBackground() {
    State& state = Get();
    state.backgroundWanted = true;
    // Con una pista de fase sonando, el fondo no se cuela: queda anotado que lo
    // queremos y vuelve cuando la pista termine. Con el audio prestado, igual.
    if (!BeginBackgroundNow(state)) co_return;

    co_await AudioService::FadeBus(AudioBus::Music, Get().inDb, kBackgroundFadeIn, Transition::Sine,
                                   Easing::Out);
}

Co Music::StopBackground(float seconds) {
    State& state = Get();
    state.backgroundWanted = false;
    if (!state.backgroundPlaying) co_return;

    co_await AudioService::FadeBus(AudioBus::Music, kBusOut, seconds, Transition::Sine, Easing::In);
    // Se comprueba OTRA VEZ antes de parar: durante esos dos segundos alguien
    // pudo pedir el fondo de vuelta, y pararlo entonces dejaria el bus subido
    // sobre el silencio.
    if (!state.backgroundWanted) {
        AudioService::StopTrack();
        state.backgroundPlaying = false;
    }
}

Co Music::PlayTrack(std::wstring relativePath, float volumeDb) {
    State& state = Get();
    const int generation = state.generation;

    // El relevo, que en el original era un solape (ver la cabecera). El fondo
    // se va primero porque no hay dos huecos.
    if (state.backgroundPlaying) {
        co_await AudioService::FadeBus(AudioBus::Music, kBusOut, kBackgroundFadeOut,
                                       Transition::Sine, Easing::In);
        if (generation != state.generation) co_return;
        AudioService::StopTrack();
        state.backgroundPlaying = false;
    }

    // Se para explicitamente antes de poner la siguiente. Empezar otra pista
    // encima tambien sirve, pero entonces el final de la anterior queda a
    // merced de lo que el motor decida llamar "final natural", y de eso cuelga
    // el relevo de vuelta al fondo.
    AudioService::StopTrack();

    const VoiceId voice = AudioService::PlayTrackFile(FullPath(relativePath), volumeDb);
    if (voice == kInvalidVoice) {
        Log::Warn(L"[r4] no se pudo poner la pista " + relativePath + L"; vuelve el fondo");
        state.trackLive = false;
        if (state.backgroundWanted) co_await StartBackground();
        co_return;
    }

    state.trackLive = true;
    state.clockShift = 0.0;
    AudioService::SetBusVolumeDb(AudioBus::Music, Get().inDb);
}

Co Music::StopTrack(float seconds) {
    State& state = Get();
    if (!state.trackLive) co_return;

    const int generation = state.generation;
    co_await AudioService::FadeBus(AudioBus::Music, kBusOut, seconds, Transition::Sine, Easing::In);
    if (generation != state.generation) co_return;
    AudioService::StopTrack();
    state.trackLive = false;

    // A mano, asi que el motor no emite TrackFinished - y el fondo tiene que
    // volver igual. Es la misma rama que `stop_track` cierra a mano en el
    // original, por la misma razon.
    if (state.backgroundWanted) co_await StartBackground();
}

void Music::Jump(const std::wstring& relativePath, double fromSeconds, float volumeDb) {
    State& state = Get();
    ++state.generation;
    AudioService::StopTrack();
    state.backgroundPlaying = false;
    const VoiceId voice = AudioService::PlayTrackFile(FullPath(relativePath), volumeDb);
    state.trackLive = voice != kInvalidVoice;
    if (!state.trackLive) {
        Log::Warn(L"[r4] no se pudo poner la pista " + relativePath);
        return;
    }
    state.clockShift = fromSeconds;
    AudioService::SetBusVolumeDb(AudioBus::Music, state.inDb);
    Log::Info(L"[r4] pista " + relativePath + L" desde el segundo " + std::to_wstring(static_cast<int>(fromSeconds)));
}

void Music::SkipDecoded(const std::wstring& relativePath, double toSeconds, float volumeDb) {
    State& state = Get();
    const auto decoder = OpenAudioDecoder(FullPath(relativePath));
    if (!decoder || !decoder->Seek(static_cast<int64_t>(toSeconds * decoder->SampleRate()))) {
        Log::Warn(L"[r4] no se pudo adelantar " + relativePath);
        return;
    }
    const size_t channels = static_cast<size_t>(decoder->Channels());
    std::vector<float> source;
    std::vector<float> block(4096 * channels);
    for (int read = 0; (read = decoder->Read(block.data(), 4096)) > 0;) {
        source.insert(source.end(), block.begin(), block.begin() + static_cast<size_t>(read) * channels);
    }
    // El mezclador no remuestrea un clip, y la cancion viene a 48 kHz: se
    // convierte aqui, interpolando entre cuadros.
    auto clip = std::make_shared<AudioClip>();
    clip->channels = decoder->Channels();
    clip->sampleRate = AudioService::SampleRate();
    const size_t frames = source.size() / channels;
    const double step = static_cast<double>(decoder->SampleRate()) / clip->sampleRate;
    const size_t outFrames = frames > 1 ? static_cast<size_t>((frames - 1) / step) : 0;
    clip->samples.resize(outFrames * channels);
    for (size_t i = 0; i < outFrames; ++i) {
        const double at = static_cast<double>(i) * step;
        const size_t k = static_cast<size_t>(at);
        const float f = static_cast<float>(at - static_cast<double>(k));
        for (size_t c = 0; c < channels; ++c) {
            const float here = source[k * channels + c];
            clip->samples[i * channels + c] = here + (source[(k + 1) * channels + c] - here) * f;
        }
    }
    ++state.generation;
    AudioService::StopTrack();
    state.backgroundPlaying = false;
    state.trackLive = AudioService::PlayTrack(clip, volumeDb) != kInvalidVoice;
    state.clockShift = toSeconds;
    AudioService::SetBusVolumeDb(AudioBus::Music, state.inDb);
}

Co Music::Duck(float volumeDb, float seconds) {
    if (!Get().trackLive) co_return;
    co_await AudioService::FadeBus(AudioBus::Music, volumeDb, seconds, Transition::Sine,
                                   Easing::InOut);
}

bool Music::TrackLive() { return Get().trackLive; }

double Music::TrackTime() {
    // -1 sin pista de FASE, aunque el fondo este sonando y el motor tenga un
    // segundo perfectamente valido que contestar. Ver la cabecera: es la
    // diferencia entre "que suena" y "con que hay que sincronizarse".
    if (!Get().trackLive) return -1.0;
    const double t = AudioService::TrackTime();
    return t < 0.0 ? t : t + Get().clockShift;
}

void Music::SetLevelDb(float db) {
    State& state = Get();
    const float old = state.inDb;
    state.inDb = db;
    // Si la musica esta puesta (el bus en el nivel viejo, sin fundido en
    // curso), el cambio se oye ya. Si hay un fundido a medias, el fundido
    // termina en el nivel viejo y el siguiente ya usa el nuevo: pisar el bus
    // en mitad de un fundido seria un salto.
    if (std::fabs(AudioService::BusVolumeDb(AudioBus::Music) - old) < 0.5f) {
        AudioService::SetBusVolumeDb(AudioBus::Music, db);
    }
}

float Music::LevelDb() { return Get().inDb; }

void Music::ShiftTrackClock(double seconds) { Get().clockShift = seconds; }
double Music::TrackClockShift() { return Get().clockShift; }

bool Music::BackgroundPlaying() { return Get().backgroundPlaying; }

} // namespace anomaly
