// La onda expansiva del agujero negro. Port de
// `Proyectos godot/AN0MALY/shaders/shockwave.gdshader`.
//
//   modo 0: el ANILLO, sobre la primitiva Plane (2x2, la misma medida que el
//           PlaneMesh del original) acostada en el plano del disco.
//   modo 1: el CASCARON, sobre una esfera: solo el borde (fresnel).
//
// Services/Hunger escala la malla con el radio del frente y baja la intensidad
// mientras se expande. Cada onda es su propio objeto con su copia de material
// (`SceneService::UniqueMaterial`), que es lo que el original hace con un
// `ShaderMaterial.new()` por onda.
//
//   UserParams[0]  x modo (0 anillo, 1 cascaron)  y intensidad
//                  z semilla                       w ancho del frente (fraccion del radio)
//   UserParams[1]  rgb color
//   UserParams[2]  rgb color del nucleo del frente
//
// Mezcla aditiva (el `blend_add` del original), asi que se devuelve el color y
// la cobertura por separado: ver la nota de PlasmaHalo.hlsl.

float ShockHash(float2 p, float seed) {
    return frac(sin(dot(p, float2(127.1, 311.7)) + seed) * 43758.5453);
}

float4 PSMain(PSInput input) : SV_TARGET {
    const float mode = UserParams[0].x;
    const float intensity = UserParams[0].y;
    const float seed = UserParams[0].z;
    const float width = UserParams[0].w > 0.0 ? UserParams[0].w : 0.08;
    const float3 color = UserParams[1].rgb;
    const float3 core = UserParams[2].rgb;

    float a = 0.0;
    float3 col = color;
    if (mode < 0.5) {
        const float2 p = input.uv * 2.0 - 1.0;
        const float d = length(p);
        const float ang = atan2(p.y, p.x);
        // Frente irregular: se rompe en jirones, no es un aro perfecto.
        const float wobble = 0.015 * sin(ang * 13.0 + seed) + 0.01 * sin(ang * 31.0 - seed * 2.0);
        const float edge = 1.0 - wobble;
        const float front = smoothstep(edge - width, edge, d) * (1.0 - smoothstep(edge, edge + 0.01, d));
        // La estela que queda detras del frente.
        const float wake = smoothstep(edge - width * 4.0, edge, d) * (1.0 - step(edge, d)) * 0.25;
        const float grain = 0.7 + 0.3 * ShockHash(floor(float2(ang * 40.0, d * 60.0)), seed);
        a = (front + wake) * grain;
        col = lerp(color, core, front * front);
    } else {
        const float3 view = normalize(CameraWorldPosPad.xyz - input.worldPos);
        const float rim = 1.0 - abs(dot(normalize(input.worldNormal), view));
        a = pow(rim, 4.0) * 0.6;
    }
    return float4(col, saturate(a * intensity));
}
