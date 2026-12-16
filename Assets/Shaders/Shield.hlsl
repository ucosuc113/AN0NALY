// El escudo gravitatorio: una esfera de campo, no una superficie.
//
// REMASTER (16/12/2026). El port del original era una rejilla de latitud y
// longitud: lineas duras, amontonadas en los polos, y un destello que dejaba la
// esfera en blanco liso. Ahora es un panal: celdas grandes del mismo tamano en
// toda la esfera (el dibujo de una pelota geodesica), centro casi vacio para
// que se lea lo de dentro, borde suave, y la luz comprimida antes de salir para
// que ningun golpe queme la imagen. Los PARAMETROS no cambiaron: la direccion
// sigue pidiendo lo mismo que antes.
//
// LOS PARAMETROS LOS ESCRIBE EL JUEGO, Y ESO ES NUEVO
//
// Hasta R5 este shader solo se animaba a si mismo con `Time.x`, porque un
// script no tenia forma de llegar a un material: `SceneService` daba las
// raices y el `MeshCache`, no el `MaterialCache`. La reticula respiraba y no
// respondia a nada.
//
// Ahora `SceneService::Materials()` existe, y `Services/Shield.cpp` escribe
// estos `UserParams` una vez por frame. La diferencia se ve: la reticula se
// TEJE cuando los emisores diagonales disparan, el campo se carga con la
// densidad, cada bombo deja una onda que recorre la esfera, y el destello del
// climax es un destello.
//
//   UserParams[0]     x build (la reticula tejiendose 0..1)
//                     y density (el campo cargado 0..1)
//                     z flash (el destello, 0..2,5)
//                     w compression (0..1, tensa la reticula)
//   UserParams[1..4]  las cuatro ondas: xyz la direccion de donde vino el
//                     golpe, w su edad en segundos (negativa = apagada)
//
// Son cinco de los ocho float4 que el motor da, que es justo lo que
// `Engine/Rendering/Material.h` predijo que costaria un shader de este tamano.
//
// POR QUE NO USA `StraceLighting`
//
// Un campo de fuerza no es una superficie que refleje la luz de la sala: es
// luz. Con la iluminacion normal, el escudo se apagaria justo cuando la fase 3
// apaga el exterior - que es cuando mas tiene que verse. Es el mismo argumento
// que `Screen.hlsl`, y la misma razon por la que el motor no necesita una
// bandera "unlit".
//
// DE DONDE SALE CADA COLOR
//
//   AlbedoColor.rgb    el color del campo          (`color` del original)
//   AlbedoColor.a      cuanto se ve en total. Es TAMBIEN lo que decide que
//                      esto vaya a la cola de transparentes, asi que tiene que
//                      estar por debajo de 1 en el `.strmat` o el escudo se
//                      dibuja opaco y en el pase equivocado.
//   EmissiveColor.rgb  el color del borde          (`rim_color` del original)

// Cuanto dura una onda en cruzar la esfera, y cuanto tarda en apagarse. Los
// dos del original: `r.w > 1.4` la retira.
#define RIPPLE_LIFE 1.4
#define RIPPLE_SPEED 2.6

// El aporte de UNA onda en esta direccion. `ripple.xyz` es de donde vino el
// golpe y `ripple.w` su edad; el frente avanza en ANGULO desde ese punto. Es
// ancho a proposito: se mira celda por celda, y un anillo fino las encenderia
// salteadas.
float RippleAt(float4 ripple, float3 dir) {
    if (ripple.w < 0.0) return 0.0;
    float angle = acos(clamp(dot(dir, normalize(ripple.xyz)), -1.0, 1.0));
    float band = 1.0 - saturate(abs(angle - ripple.w * RIPPLE_SPEED) / 0.55);
    float fade = saturate(1.0 - ripple.w / RIPPLE_LIFE);
    return band * band * fade;
}

// EL PANAL SOBRE LA ESFERA.
//
// Una rejilla de hexagonos no se puede envolver en una esfera sin estirarse; se
// puede en las veinte caras de un icosaedro, proyectadas desde el centro. Las
// cuentas se ahorran con su simetria: con `abs` alcanza el primer octante, y
// ahi solo hay cuatro caras, tres de ellas la misma girando los ejes. Sin
// bucles ni texturas, que esto tambien tiene que correr en un telefono.
//
// Devuelve: x distancia al borde de la celda (0 en el borde, 0,5 en el centro)
// y `center` la direccion del centro de la celda, que es lo que hace que una
// celda entera se encienda a la vez.
float HexSphere(float3 d, out float3 center) {
    const float PHI = 1.6180339887;
    const float INV = 0.6180339887;
    // La arista de una cara en la proyeccion (1,3232) partida en tres (92 celdas: menos y desde la sala son puntos): asi los
    // vertices del icosaedro caen en el centro de una celda (un pentagono) y
    // el dibujo sigue de una cara a la otra sin costura.
    const float SPACING = 1.3232 / 3.0;

    float3 sg = float3(d.x < 0.0 ? -1.0 : 1.0, d.y < 0.0 ? -1.0 : 1.0, d.z < 0.0 ? -1.0 : 1.0);
    float3 a = abs(d);
    float d0 = dot(a, float3(1.0, 1.0, 1.0));
    float d1 = dot(a, float3(0.0, PHI, INV));
    float d2 = dot(a, float3(INV, 0.0, PHI));
    float d3 = dot(a, float3(PHI, INV, 0.0));
    float best = max(max(d0, d1), max(d2, d3));

    int turn = 0;
    float3 n = float3(1.0, 1.0, 1.0);
    float3 p = a;
    if (best != d0) {
        n = float3(0.0, PHI, INV);
        if (best == d2) { p = a.yzx; turn = 1; }
        else if (best == d3) { p = a.zxy; turn = 2; }
    }
    n *= 0.57735027;
    float3 vertex = float3(0.0, 1.0, PHI);
    float3 up = normalize(vertex - n * dot(vertex, n));
    float3 right = cross(up, n);
    float3 q = p / dot(p, n);
    float2 uv = float2(dot(q, right), dot(q, up)) / SPACING;

    const float2 r = float2(1.0, 1.7320508);
    const float2 h = r * 0.5;
    float2 ga = uv - r * floor(uv / r) - h;
    float2 gb = (uv - h) - r * floor((uv - h) / r) - h;
    float2 g = dot(ga, ga) < dot(gb, gb) ? ga : gb;
    float2 cell = (uv - g) * SPACING;

    float3 c = normalize(n + right * cell.x + up * cell.y);
    if (turn == 1) c = c.zxy;
    else if (turn == 2) c = c.yzx;
    center = c * sg;

    float2 ag = abs(g);
    return 0.5 - max(ag.x, dot(ag, float2(0.5, 0.8660254)));
}

// SOLO SUMA LUZ, como el original: sin tejer y sin densidad no se ve nada, asi
// que el escudo aparece porque el panal se arma, no porque se encienda una bola.
float4 PSMain(PSInput input) : SV_TARGET {
    float3 normal = normalize(input.worldNormal);
    float3 toEye = normalize(CameraWorldPosPad.xyz - input.worldPos);
    float build = saturate(UserParams[0].x);
    float density = saturate(UserParams[0].y);
    float flash = saturate(UserParams[0].z * 0.6);
    float compression = saturate(UserParams[0].w);

    // Un giro lento: quieto, un panal parece pintado sobre la pantalla.
    float spin = Time.x * 0.12;
    float cs = cos(spin), sn = sin(spin);
    float3 d = float3(normal.x * cs - normal.z * sn, normal.y, normal.x * sn + normal.z * cs);

    float3 center;
    float edge = HexSphere(d, center);
    // El centro de la celda devuelto al giro del mundo, para las ondas.
    float3 world = float3(center.x * cs + center.z * sn, center.y, -center.x * sn + center.z * cs);
    float rnd = frac(sin(dot(center, float3(12.9898, 78.233, 37.719))) * 43758.5453);

    // SE ARMA CELDA POR CELDA, del ecuador a los polos y un poco a destiempo:
    // cada una aparece con un chispazo que se apaga.
    float due = abs(center.y) * 0.82 + rnd * 0.18;
    float grown = build * 1.12 - due;
    float born = smoothstep(0.0, 0.04, grown);
    float spark = born * (1.0 - smoothstep(0.04, 0.16, grown)) * step(build, 0.985);

    // La junta: una linea nitida con un halo corto hacia dentro de la celda.
    float wire = 1.0 - smoothstep(0.018, 0.048, edge);
    float halo = 1.0 - smoothstep(0.0, 0.24, edge);

    float facing = abs(dot(normal, toEye));
    // La cara de atras se ve a traves; a plena fuerza eran dos panales
    // cruzados y no se leia ninguno.
    float back = dot(normal, toEye) < 0.0 ? 0.3 : 1.0;
    float fresnel = pow(1.0 - saturate(facing), 2.0);

    // Una banda de energia que sube despacio y enciende celdas enteras.
    float wave = pow(saturate(0.5 + 0.5 * sin(center.y * 4.0 - Time.x * 1.6)), 6.0);
    float breathe = smoothstep(0.75, 1.0, sin(Time.x * 1.1 + rnd * 6.2831));

    float rip = RippleAt(UserParams[1], world) + RippleAt(UserParams[2], world) +
                RippleAt(UserParams[3], world) + RippleAt(UserParams[4], world);
    rip = saturate(rip);

    float3 base = AlbedoColor.rgb;
    float3 hot = EmissiveSelected.rgb;

    // Las juntas casi desaparecen de frente y ganan hacia el borde: asi la
    // esfera tiene volumen y el centro queda limpio.
    float wireGain = (0.34 + 0.55 * fresnel) * (0.45 + 0.55 * density) * (1.0 + compression * 0.9);
    float cellFill = wave * 0.10 * density + breathe * 0.07 * density;

    float3 light = base * born * (wire * wireGain + halo * (0.05 + 0.10 * fresnel) * density + cellFill);
    light += hot * born * (wire * rip * 0.9 + (1.0 - wire) * rip * 0.22);
    light += hot * spark * (wire * 0.8 + 0.18);
    // El borde: un resplandor ancho y un filo fino, los dos suaves.
    float lit = max(density, build * 0.75);
    light += base * fresnel * 0.34 * lit + hot * pow(1.0 - saturate(facing), 6.0) * 0.55 * lit;
    light += lerp(base, hot, 0.6) * flash * (0.10 + 0.55 * fresnel + 0.35 * wire);

    // El alfa del material trae el brillo (0,22 es el brillo normal). Con algo
    // de raiz: la crisis lo sube al doble y en linea se quemaba todo.
    light *= back * pow(max(AlbedoColor.a / 0.22, 0.0), 0.7) * 1.25;
    // Y el hombro: por mucho que se sume, se acerca a 1 sin aplastar el dibujo.
    float peak = max(light.r, max(light.g, light.b));
    light *= 1.0 / (1.0 + peak * 0.45);

    float alpha = saturate(max(light.r, max(light.g, light.b)));
    if (EmissiveSelected.a > 0.5f) {
        return float4(StraceSelectionTint(input), max(alpha, 0.6));
    }
    return float4(light / max(alpha, 0.001), alpha);
}
