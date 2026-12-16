// Una pantalla encendida: devuelve su textura tal cual, sin iluminar.
//
// POR QUE ESTO ES DEL JUEGO Y NO DEL MOTOR
//
// El motor no tiene un modo "sin sombreado", y no hace falta que lo tenga. Una
// pantalla no es una superficie que refleje la luz de la sala: es una fuente de
// luz, y lo que emite ya esta en su textura. El shader integrado hace
//
//     albedo * ambiente + albedo * horneado + emisivo
//
// asi que un monitor en un rincon oscuro sale negro aunque este encendido - que
// es exactamente lo que pasaba antes de este archivo.
//
// Meter una bandera "unlit" en el renderer seria inventar un concepto que el
// resto del motor no tiene, para ahorrarse estas cuatro lineas. Y ademas es
// aqui donde el juego va a querer meterse: la curvatura del CRT, las lineas de
// barrido y el brillo del fosforo son de AN0MALY, no del motor.
//
// `AlbedoTex` es la textura del material... o la de la pantalla en vivo que
// Engine/UI/Screens.h haya atado a esta submalla. El shader no sabe la
// diferencia, y ese es justo el punto.
//
// `StraceScreenUv` es lo que hace falta para que la imagen no salga girada: el
// cristal de estos monitores usa un parche del atlas del modelo (el 23% x 24%
// de la textura) y encima con los ejes cambiados. El motor mide ese mapa de la
// geometria del quad al colgar la pantalla; aqui solo se aplica. Sin pantalla
// atada devuelve la UV tal cual, asi que esto sigue sirviendo para una textura
// normal.

// EL TEXEL EXACTO, PORQUE EL SAMPLER DEL MOTOR ES BILINEAL.
//
// `AlbedoSampler` filtra lineal (D3D11Device.cpp), y eso a una pantalla de
// pixel art le pasa lo peor que le puede pasar: la fuente de 5x7 sale con los
// bordes lavados. No es un defecto del dibujo - la `UiDrawList` pinta
// rectangulos de pixeles enteros - es el muestreo.
//
// La UI 2D del motor ya lo habia resuelto atando el sampler de PUNTO (ver el
// comentario de `SetShadowTexture` en UiRenderer.cpp), pero una pantalla del
// MUNDO no pasa por ahi: la dibuja el renderer de escena con la textura del
// objeto, en el s0 lineal.
//
// Muestrear en el CENTRO del texel da el mismo resultado que un sampler de
// punto: con bilineal, en el centro exacto los pesos son 1 y 0. Cuesta un
// `GetDimensions` y no necesita tocar el motor.
//
// La alternativa era un sampler de punto en el contrato de shaders, y sigue
// siendo lo correcto el dia que haya mas de una pantalla queriendolo - pero es
// un cambio de motor por algo que cuatro lineas del juego resuelven.
float2 ScreenTexelUv(float2 uv) {
    float width, height;
    AlbedoTex.GetDimensions(width, height);
    float2 size = float2(width, height);
    return (floor(uv * size) + 0.5) / size;
}

// EL CRT, ADEMAS, SE ENCIENDE Y SE APAGA (port de `crt_screen.gdshader`).
//
//   UserParams[0].x  apagado: 0 imagen normal, 1 apagada. La imagen se aplasta
//                    a una linea (0-0,45), la linea se encoge a un punto
//                    (0,45-0,8) y el punto se desvanece. Al reves, enciende.
//   UserParams[0].y  1 = tubo de CRT (vidrio y vineta). Los monitores dejan los
//                    dos a cero y salen igual que siempre.
//   UserParams[1]    color de la linea del apagado.
//   UserParams[2..4] el plano de referencia del vidrio en el MUNDO: centro, eje
//                    derecho (w = medio ancho) y eje arriba (w = medio alto).
//
// EL VIDRIO ES CURVO, asi que la UV de la malla ondula el texto. El punto se
// proyecta, a lo largo del rayo de la camara, sobre ese plano: desde la camara
// la imagen se ve plana, con 1 texel = 1 pixel. `CrtTerminal` hace la misma
// cuenta para el clic.
float2 CrtUv(float3 worldPos) {
    const float3 cam = CameraWorldPosPad.xyz;
    const float3 right = UserParams[3].xyz;
    const float3 up = UserParams[4].xyz;
    const float3 normal = cross(right, up);
    const float3 ray = worldPos - cam;
    const float t = dot(UserParams[2].xyz - cam, normal) / dot(ray, normal);
    const float3 local = cam + ray * t - UserParams[2].xyz;
    return float2(dot(local, right) / (2.0 * UserParams[3].w) + 0.5,
                  0.5 - dot(local, up) / (2.0 * UserParams[4].w));
}
float3 CrtImage(float2 uv) {
    const float collapse = UserParams[0].x;
    float width, height;
    AlbedoTex.GetDimensions(width, height);
    const float2 c = uv - 0.5;

    // Nunca mas fina que ~1,5 texeles: una linea menor desaparece entre pixeles.
    const float2 minScale = 1.5 / float2(width, height);
    const float2 s = float2(lerp(1.0, minScale.x, smoothstep(0.45, 0.8, collapse)),
                            lerp(1.0, minScale.y, smoothstep(0.0, 0.45, collapse)));
    const float2 q = c / s;

    float3 image = 0.0;
    if (abs(q.x) <= 0.5 && abs(q.y) <= 0.5) {
        image = AlbedoTex.SampleLevel(AlbedoSampler, ScreenTexelUv(q + 0.5), 0).rgb * 1.15;
        image = lerp(image, UserParams[1].rgb * 1.4, smoothstep(0.1, 0.4, collapse));
        image *= 1.0 - smoothstep(0.8, 1.0, collapse);
    }
    const float2 e = c * float2(1.1, 1.25);
    image *= saturate(1.0 - dot(e, e) * 0.9);

    float3 glass = float3(0.035, 0.04, 0.038);
    glass += 0.05 * smoothstep(0.45, 0.0, length(c - float2(-0.28, -0.3)));
    return glass + image;
}

float4 PSMain(PSInput input) : SV_TARGET {
    float3 screen = AlbedoTex.Sample(AlbedoSampler, ScreenTexelUv(StraceScreenUv(input.uv))).rgb;
    if (UserParams[0].y > 0.5) screen = CrtImage(CrtUv(input.worldPos));

    // El color del material sigue valiendo: es el tinte del fosforo, y con el
    // se apaga una pantalla sin tocar lo que el juego dibuja en ella.
    return float4(screen * AlbedoColor.rgb, 1.0);
}
