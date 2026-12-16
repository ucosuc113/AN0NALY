// El agujero negro: lente gravitatoria y disco de acrecion, por raymarching.
//
// Port de `Proyectos godot/AN0MALY/shaders/black_hole_lensing.gdshader`.
//
// La malla NO es el agujero negro: es el VOLUMEN donde corre el trazado. Cada
// pixel de esa esfera lanza un rayo, lo va doblando segun la curvatura, y
// acumula el disco que atraviesa. Lo que se ve -el horizonte negro, el disco
// por delante y por detras, el anillo de luz que rodea la esfera- sale de esa
// integral, no de geometria.
//
// TRES CAMBIOS RESPECTO DEL ORIGINAL, Y LOS TRES SON DE ESTE MOTOR
//
// 1. **Se traza en espacio de MUNDO, no local.** El original trabaja en el
//    espacio del nodo, que es mas elegante -los radios son invariantes a la
//    escala- pero necesita `inverse(MODEL_MATRIX)` para meter la camara ahi. El
//    contrato de este motor da `World` y no su inversa, y el vertex shader por
//    defecto ya entrega `worldPos`; invertir una matriz por vertice para
//    recuperar algo que ya esta a mano seria trabajo de mas.
//
//    Asi que el centro sale de la traslacion de `World` y todos los radios van
//    en metros. No se pierde nada: el juego los escribe uno por uno de todas
//    formas (ver `Services/BlackHole.h`), y el original tambien redimensiona su
//    malla envolvente a mano.
//
// 2. **Se dibujan las caras de DELANTE, no las de atras.** El original usa
//    `cull_front` para que el efecto siga ahi si la camara entra en el volumen.
//    El motor tiene `faceCulling` como un si/no, no como "cual de las dos
//    caras". Con la camara siempre en la sala y el agujero afuera, la de
//    delante alcanza - y la entrada al volumen se calcula igual, analitica.
//
//    Lo que esto cuesta: si algun dia la camara entra en la esfera envolvente,
//    el efecto desaparece de golpe. Es visible y no silencioso, que es lo que
//    importa.
//
// 3. **No se lee la profundidad de la escena.** El original puede cortar cada
//    rayo contra la geometria opaca (`MANUAL_DEPTH`), y lo enciende solo cuando
//    el agujero crece mas que la sala. Aqui basta la prueba de profundidad
//    normal con `DepthMode::TestNoWrite`: lo que este delante lo tapa. El dia
//    que el agujero se trague la sala, esto hara falta.
//
// LOS PARAMETROS LOS ESCRIBE EL JUEGO
//
//   AlbedoColor.rgb       disc_color_cold (el borde exterior del disco)
//   AlbedoColor.a         solo para la cola de transparentes: por debajo de 1
//   EmissiveColor.rgb     disc_color_hot (el interior)
//   UserParams[0]  x bound_radius   y event_horizon_radius
//                  z disc_inner     w disc_outer
//   UserParams[1]  xyz disc_normal (en MUNDO)   w bend_strength
//   UserParams[2]  x disc_thickness  y disc_brightness
//                  z doppler_strength  w disc_falloff
//   UserParams[3]  x turbulence  y noise_scale  z spiral_tightness
//                  w swirl_phase
//   UserParams[4]  x ring_contrast  y ring_frequency
//                  z filament_flatten  w filament_width
//   UserParams[5]  x filament_contrast  y disc_opacity
//
// Seis de los ocho float4. `Engine/Rendering/Material.h` estimo que "un
// agujero negro raymarcheado necesita del orden de veinte escalares, que son
// cinco de estos"; salieron veintitres y seis.

// Pasos del trazado. Constante y no parametro: es calidad, no contenido, y un
// bucle con tope constante es lo que el compilador puede desenrollar.
#define MARCH_STEPS 140
#define NOISE_OCTAVES 3
#define TAU 6.28318530718

// Rodrigues: gira p alrededor de axis (unitario) un angulo ang.
float3 RotateAxis(float3 p, float3 axis, float ang) {
    float c = cos(ang);
    float s = sin(ang);
    return p * c + cross(axis, p) * s + axis * dot(axis, p) * (1.0 - c);
}

float Hash31(float3 p) {
    p = frac(p * 0.3183099 + float3(0.71, 0.113, 0.419));
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

// Value noise trilineal con suavizado smoothstep.
float VNoise(float3 p) {
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(
        lerp(lerp(Hash31(i + float3(0.0, 0.0, 0.0)), Hash31(i + float3(1.0, 0.0, 0.0)), f.x),
             lerp(Hash31(i + float3(0.0, 1.0, 0.0)), Hash31(i + float3(1.0, 1.0, 0.0)), f.x), f.y),
        lerp(lerp(Hash31(i + float3(0.0, 0.0, 1.0)), Hash31(i + float3(1.0, 0.0, 1.0)), f.x),
             lerp(Hash31(i + float3(0.0, 1.0, 1.0)), Hash31(i + float3(1.0, 1.0, 1.0)), f.x), f.y),
        f.z);
}

float Fbm(float3 p) {
    float amp = 0.5;
    float sum = 0.0;
    float norm = 0.0;
    for (int i = 0; i < NOISE_OCTAVES; ++i) {
        sum += amp * VNoise(p);
        norm += amp;
        p *= 2.03;
        amp *= 0.5;
    }
    return sum / max(norm, 0.0001);
}

float4 PSMain(PSInput input) : SV_TARGET {
    const float boundRadius = UserParams[0].x;
    const float horizon = UserParams[0].y;
    const float discInner = UserParams[0].z;
    const float discOuter = UserParams[0].w;
    const float3 discNormal = normalize(UserParams[1].xyz);
    const float bend = UserParams[1].w;
    const float discThickness = max(UserParams[2].x, 0.0001);
    const float discBrightness = UserParams[2].y;
    const float doppler = UserParams[2].z;
    const float discFalloff = UserParams[2].w;
    const float turbulence = UserParams[3].x;
    const float noiseScale = UserParams[3].y;
    const float spiral = UserParams[3].z;
    const float swirlPhase = UserParams[3].w;
    const float ringContrast = UserParams[4].x;
    const float ringFrequency = UserParams[4].y;
    const float filamentFlatten = UserParams[4].z;
    const float filamentWidth = UserParams[4].w;
    const float filamentContrast = UserParams[5].x;
    const float discOpacity = UserParams[5].y;

    // Un volumen de radio cero es un agujero negro que todavia no nacio. Se
    // descarta antes de nada: sin esto, los radios en cero dan divisiones por
    // cero dentro del bucle y el resultado es un cuadrado de NaN.
    if (boundRadius <= 0.0001) discard;

    // El centro, de la traslacion de la matriz de mundo. Es lo que hace que
    // esto siga al nodo sin que el juego tenga que decirle donde esta.
    const float3 center = float3(World._41, World._42, World._43);

    float3 ro = CameraWorldPosPad.xyz - center;
    float3 rd = normalize(input.worldPos - CameraWorldPosPad.xyz);

    // Entrada analitica al volumen: no se gastan pasos del trazado en llegar
    // hasta aqui. El max(..., 0) cubre el caso de la camara dentro de la esfera.
    float b = dot(ro, rd);
    float c = dot(ro, ro) - boundRadius * boundRadius;
    float h = b * b - c;
    if (h < 0.0) discard;
    h = sqrt(h);

    // Desplazamiento aleatorio del punto de entrada. Sin esto todos los rayos
    // muestrean en las mismas "conchas" concentricas y el disco sale a anillos.
    // Tiene que valer UN paso, no mas: si supera el grosor del disco deja de
    // romper las conchas y se vuelve ruido por pixel que tapa la textura.
    float jitter = Hash31(float3(input.position.xy, 0.0)) *
                   min(boundRadius * 0.06, discThickness * 0.5);
    float t = max(-b - h, 0.0) + jitter;
    float3 pos = ro + rd * t;
    float3 dir = rd;

    float3 accum = float3(0.0, 0.0, 0.0);
    float alpha = 0.0;

    for (int step = 0; step < MARCH_STEPS; ++step) {
        float r = length(pos);
        if (r > boundRadius * 1.001) break;
        if (r < horizon) {
            // El rayo cayo dentro. Negro opaco: eso ES el horizonte de sucesos.
            alpha = 1.0;
            break;
        }

        // Paso adaptativo, en fraccion del volumen: fino donde la curvatura
        // importa, grueso lejos. Relativo, para que no dependa de la escala.
        float dt = clamp((r - horizon) * 0.30, boundRadius * 0.004, boundRadius * 0.06);

        // Cerca del plano del disco el paso no puede superar su grosor, o el
        // rayo lo cruza de un salto y aparecen anillos de muestreo.
        float planeGap = abs(dot(pos, discNormal));
        float nearDisc = 1.0 - smoothstep(discThickness * 1.5, discThickness * 5.0, planeGap);
        dt = lerp(dt, max(min(dt, discThickness * 0.5), boundRadius * 0.002), nearDisc);

        // Deflexion ~ Rs/r^2 por unidad de arco. El factor del horizonte es lo
        // que la hace INVARIANTE A ESCALA: sin el, achicar el agujero dispara
        // 1/r^2 y el horizonte se traga la pantalla entera.
        dir = normalize(dir - (pos / r) * (bend * horizon / (r * r)) * dt);

        float y = dot(pos, discNormal);
        float3 radialVec = pos - y * discNormal;
        float radial = length(radialVec);

        float vertical = exp(-(y * y) / (discThickness * discThickness));
        float inner = smoothstep(discInner, discInner * 1.3, radial);
        float outer = 1.0 - smoothstep(discOuter * 0.75, discOuter, radial);
        float density = vertical * inner * outer;

        if (density > 0.001) {
            // Rotacion diferencial kepleriana (omega ~ r^-1.5) mas un warp
            // logaritmico. Se rota el PUNTO antes de muestrear el ruido 3D, asi
            // que no hay costura en phi = 0 y la espiral sale de la cizalla.
            float phase = swirlPhase * pow(clamp(discInner / radial, 0.0001, 1.0), 1.5);
            float ang = -phase + spiral * log(max(radial / max(discInner, 0.0001), 1.0001));

            float3 samplePos = RotateAxis(pos, discNormal, ang) * noiseScale;
            // Aplasta el eje normal: filamentos tumbados en el plano, no bolas.
            samplePos -= discNormal * dot(samplePos, discNormal) * filamentFlatten;

            float n = Fbm(samplePos);
            // Remapeo: desplazar el umbral ensancha los brazos, y el contraste
            // los convierte en placas solidas en vez de humo.
            float shaped = clamp((n - (1.0 - filamentWidth)) * filamentContrast + 0.5, 0.0, 1.0);
            float rings = 1.0 + ringContrast * sin(radial * ringFrequency * TAU - phase);
            density *= max(lerp(1.0, shaped * 2.0 * rings, turbulence), 0.0);

            if (density > 0.001) {
                float tNorm = clamp((radial - discInner) / max(discOuter - discInner, 0.0001),
                                    0.0, 1.0);
                float3 col = lerp(EmissiveSelected.rgb, AlbedoColor.rgb, tNorm);
                // Los grumos densos tambien queman mas.
                col *= lerp(1.0, 0.55 + shaped, turbulence * 0.8);

                // Doppler beaming: el lado que viene hacia la camara brilla mas.
                float3 tangential = cross(discNormal, radialVec / max(radial, 0.0001));
                float boost = 1.0 + doppler * dot(tangential, -dir);
                col *= discBrightness * boost * boost;

                // Mas caliente y brillante hacia dentro.
                col *= pow(discInner / max(radial, 0.0001), discFalloff);

                // Acumulacion volumetrica: bordes suaves en vez de corte binario.
                float a = clamp(density * discOpacity * (dt / discThickness), 0.0, 1.0);
                accum += col * a * (1.0 - alpha);
                alpha += a * (1.0 - alpha);
                if (alpha > 0.995) break;
            }
        }

        pos += dir * dt;
        t += dt;
    }

    if (alpha < 0.002) discard;

    float3 color = accum / max(alpha, 0.0001);

    if (EmissiveSelected.a > 0.5f) {
        return float4(StraceSelectionTint(input), max(alpha, 0.6));
    }
    return float4(color, alpha);
}
