// La semilla de energia del escudo: la bola de plasma del centro.
//
// Port de `plasma_ball.gdshader`, el MISMO shader que la recamara de cada
// emisor (`PlasmaBall.hlsl`): en el original `gravity_shield.gd` le pone
// `BALL_SHADER` a la semilla, con el azul del campo oscurecido de profundo y
// casi blanco de caliente, y le escribe `energy = seed_energy` cada vez que
// la semilla cambia. O sea que la pieza que se ve durante TODA la fase 2 y la
// 3 tenia exactamente el detalle de las bolitas de los emisores.
//
// La primera version de este archivo era un Fresnel invertido con un latido:
// un gradiente liso del centro al borde. Bastaba para que no fuera un recorte
// de cartulina (el emisivo plano del motor suma el mismo color en todos los
// pixeles, y eso es una silueta), pero al lado de la recamara de un emisor se
// leia como un placeholder - que es lo que era. Lo que le faltaba no era un
// color, era la superficie que HIERVE: dos octavas de ruido que giran. Por eso
// las cuentas son las de `PlasmaBall.hlsl` linea por linea; si una de las dos
// cambia, la otra tambien.
//
// No se incluye `PlasmaBall.hlsl` porque el contrato es un archivo por
// shader, sin `#include` entre ellos: el preludio lo antepone el motor, y un
// include relativo dependeria de desde donde lo compile cada host (Editor,
// Build de Android, `strace shader check`).
//
//   UserParams[0]  x energia (0..2+). La escribe `Shield` cada frame desde
//                  `seed_energy`; el `.strmat` trae 1 para que en el Editor,
//                  sin scripts, se vea encendida como en reposo.
//   UserParams[1]  rgb color apagado
//   UserParams[2]  rgb color profundo (el azul del campo, oscurecido un 30%)
//   UserParams[3]  rgb color caliente
//
// NO ES TRANSPARENTE, Y ES UNA DECISION
//
// En el original va acompanada de un halo (`plasma_halo`, una esfera 2,2 veces
// mayor y aditiva). Aqui no: la semilla vive DENTRO del casco del escudo, que
// ya es transparente, y dos transparentes con el mismo centro empatan al
// ordenarse por distancia (`TransparentQueue` ordena por objeto, de atras
// hacia adelante); el resultado dependeria de cual quedo antes en el arbol.
// Opaca, se dibuja en el pase opaco y el casco se mezcla ENCIMA, que es el
// orden correcto y el unico que no depende de nada. El halo lo hace la luz
// `Glow` sobre la sala y el bloom del SubViewport.
//
// La direccion "local" es la del punto respecto del centro de la esfera, en el
// MUNDO, como en `PlasmaBall.hlsl`: la semilla escala pero no gira, asi que es
// la misma direccion que el `normalize(VERTEX)` del original.

float SeedHash(float3 p) {
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float SeedNoise(float3 x) {
    float3 i = floor(x);
    float3 f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(SeedHash(i), SeedHash(i + float3(1, 0, 0)), f.x),
                     lerp(SeedHash(i + float3(0, 1, 0)), SeedHash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(SeedHash(i + float3(0, 0, 1)), SeedHash(i + float3(1, 0, 1)), f.x),
                     lerp(SeedHash(i + float3(0, 1, 1)), SeedHash(i + float3(1, 1, 1)), f.x), f.y),
                f.z);
}

float4 PSMain(PSInput input) : SV_TARGET {
    if (EmissiveSelected.a > 0.5f) {
        return float4(StraceSelectionTint(input), 1.0);
    }

    const float energy = UserParams[0].x;
    const float3 center = float3(World._41, World._42, World._43);
    const float3 d = normalize(input.worldPos - center);

    // Ruido sobre la esfera, girando: plasma hirviendo.
    const float t = Time.x;
    const float c = cos(t * 1.3);
    const float s = sin(t * 1.3);
    const float3 p1 = float3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    const float n = SeedNoise(p1 * 3.0 + float3(0.0, t * 1.5, 0.0)) * 0.65 +
                    SeedNoise(p1 * 7.0 - t * 2.0) * 0.35;

    // El centro, de frente a la camara, mas blanco; el borde mas azul.
    const float3 view = normalize(CameraWorldPosPad.xyz - input.worldPos);
    const float facing = saturate(dot(normalize(input.worldNormal), view));
    const float heat = saturate(n * 0.7 + facing * 0.6);
    const float pulse = 0.85 + 0.15 * sin(t * 19.0) * sin(t * 7.0);
    const float3 col = lerp(UserParams[2].rgb, UserParams[3].rgb, smoothstep(0.35, 0.95, heat)) * pulse;

    return float4(lerp(UserParams[1].rgb, col * (0.6 + 0.6 * energy), saturate(energy)), 1.0);
}
