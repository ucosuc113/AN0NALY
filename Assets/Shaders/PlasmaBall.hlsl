// La bola de plasma de la recamara de un emisor. Port de
// `Proyectos godot/AN0MALY/shaders/plasma_ball.gdshader`.
//
// Una esfera dentro del cristal de la recamara: superficie que hierve (ruido
// que gira en dos ejes), el centro mas caliente mirando a la camara, y un
// latido rapido. `energy` 0 = apagada (vidrio oscuro), 1 = encendida. En el
// encendido prende ANTES que el nucleo - la recamara esta antes sobre el eje -
// y por eso el emisor la lleva a `carga * 3`.
//
//   UserParams[0]  x energia (0..2)
//   UserParams[1]  rgb color apagado
//   UserParams[2]  rgb color profundo
//   UserParams[3]  rgb color caliente
//
// La direccion "local" es la del punto respecto del centro de la esfera, en el
// MUNDO. El original la toma del vertice en espacio del modelo, que gira con la
// bola; la bola no gira nunca, asi que es lo mismo y no hace falta reconstruir
// la inversa de `World`.

float BallHash(float3 p) {
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float BallNoise(float3 x) {
    float3 i = floor(x);
    float3 f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(BallHash(i), BallHash(i + float3(1, 0, 0)), f.x),
                     lerp(BallHash(i + float3(0, 1, 0)), BallHash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(BallHash(i + float3(0, 0, 1)), BallHash(i + float3(1, 0, 1)), f.x),
                     lerp(BallHash(i + float3(0, 1, 1)), BallHash(i + float3(1, 1, 1)), f.x), f.y),
                f.z);
}

float4 PSMain(PSInput input) : SV_TARGET {
    const float energy = UserParams[0].x;
    const float3 center = float3(World._41, World._42, World._43);
    const float3 d = normalize(input.worldPos - center);

    // Ruido sobre la esfera, girando: plasma hirviendo.
    const float t = Time.x;
    const float c = cos(t * 1.3);
    const float s = sin(t * 1.3);
    const float3 p1 = float3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    const float n = BallNoise(p1 * 3.0 + float3(0.0, t * 1.5, 0.0)) * 0.65 +
                    BallNoise(p1 * 7.0 - t * 2.0) * 0.35;

    // El centro, de frente a la camara, mas blanco; el borde mas azul.
    const float3 view = normalize(CameraWorldPosPad.xyz - input.worldPos);
    const float facing = saturate(dot(normalize(input.worldNormal), view));
    const float heat = saturate(n * 0.7 + facing * 0.6);
    const float pulse = 0.85 + 0.15 * sin(t * 19.0) * sin(t * 7.0);
    const float3 col = lerp(UserParams[2].rgb, UserParams[3].rgb, smoothstep(0.35, 0.95, heat)) * pulse;

    return float4(lerp(UserParams[1].rgb, col * (0.6 + 0.6 * energy), saturate(energy)), 1.0);
}
