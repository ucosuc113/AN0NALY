// El nucleo de plasma de un emisor. Port de
// `Proyectos godot/AN0MALY/shaders/plasma_core.gdshader`.
//
// Va en UNA submalla del cuerpo del emisor (`Material.001` de LaserInferior),
// por override de `submeshMaterials`: el resto del cuerpo es metal pintado y
// sigue con su color de origen. Antes de los materiales por submalla esto no
// tenia donde ponerse - asignarlo al objeto habria vuelto plasma el emisor
// entero.
//
// Plasma que fluye a lo largo del eje, con filamentos helicoidales que giran y
// laten. `charge` lo llena desde la base hacia la punta con un frente blanco;
// sin carga queda como vidrio azul oscuro. Es la mitad visible del encendido de
// la fase 1: los siete se llenan escalonados, cada uno a su ritmo.
//
//   UserParams[0]  x carga (0..1)   y intensidad   z velocidad del flujo
//                  w eje del cilindro en espacio del modelo (0=x 1=y 2=z)
//   UserParams[1]  x inicio del cilindro sobre ese eje   y final
//   UserParams[2]  rgb color apagado
//   UserParams[3]  rgb color profundo
//   UserParams[4]  rgb color medio
//   UserParams[5]  rgb color caliente
//
// EL ESPACIO DEL MODELO SE RECONSTRUYE, porque el contrato da `World` y no su
// inversa (la misma razon que BlackHole.hlsl). Con una matriz de rotacion y
// escala uniforme, la coordenada local sobre un eje es la proyeccion sobre la
// fila de ese eje dividida por su largo AL CUADRADO: una division por el largo
// quita la escala del vector, la otra la de la proyeccion. Un emisor escalado
// sigue llenandose de la base a la punta.
//
// Sin sombrear, como el original (`unshaded`): el plasma es una fuente de luz,
// y la sala a oscuras en la fase 3 no puede apagarlo.

float PlasmaHash(float3 p) {
    p = frac(p * 0.3183099 + 0.1);
    p *= 17.0;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float PlasmaNoise(float3 x) {
    float3 i = floor(x);
    float3 f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(PlasmaHash(i + float3(0, 0, 0)), PlasmaHash(i + float3(1, 0, 0)), f.x),
                     lerp(PlasmaHash(i + float3(0, 1, 0)), PlasmaHash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(PlasmaHash(i + float3(0, 0, 1)), PlasmaHash(i + float3(1, 0, 1)), f.x),
                     lerp(PlasmaHash(i + float3(0, 1, 1)), PlasmaHash(i + float3(1, 1, 1)), f.x), f.y),
                f.z);
}

float4 PSMain(PSInput input) : SV_TARGET {
    const float charge = UserParams[0].x;
    const float intensity = UserParams[0].y;
    const float flowSpeed = UserParams[0].z;
    const int axis = (int)round(UserParams[0].w);
    const float axisMin = UserParams[1].x;
    const float axisMax = UserParams[1].y;

    // Del mundo al modelo.
    const float3 origin = float3(World._41, World._42, World._43);
    const float3 ax = float3(World._11, World._12, World._13);
    const float3 ay = float3(World._21, World._22, World._23);
    const float3 az = float3(World._31, World._32, World._33);
    const float3 p = input.worldPos - origin;
    const float3 local = float3(dot(p, ax) / dot(ax, ax), dot(p, ay) / dot(ay, ay), dot(p, az) / dot(az, az));

    const float along = axis == 0 ? local.x : (axis == 1 ? local.y : local.z);
    const float a = saturate((along - axisMin) / max(axisMax - axisMin, 1e-6));

    // El angulo alrededor del eje. Los otros dos ejes estan centrados en cero en
    // el modelo, que es lo que el original tambien supone.
    const float2 radial = axis == 0 ? local.yz : (axis == 1 ? local.xz : local.xy);
    const float ang = atan2(radial.y, radial.x);
    const float2 ring = float2(cos(ang), sin(ang));

    const float time = Time.x;
    const float t = time * flowSpeed;
    // Turbulencia que sube por el tubo.
    float n = PlasmaNoise(float3(ring * 1.6, a * 5.0 - t)) +
              0.5 * PlasmaNoise(float3(ring * 3.2, a * 11.0 - t * 1.7 + 7.0));
    n /= 1.5;
    // Filamentos: bandas helicoidales que giran y se deforman con el ruido.
    const float helix = sin(ang * 3.0 + a * 14.0 - time * 6.0 + n * 5.0);
    const float filaments = pow(1.0 - abs(helix), 10.0);
    const float heat = saturate(n * 0.85 + filaments * 0.9);

    float3 col = lerp(UserParams[3].rgb, UserParams[4].rgb, smoothstep(0.2, 0.7, heat));
    col = lerp(col, UserParams[5].rgb, smoothstep(0.75, 1.0, heat));
    const float flicker = 0.9 + 0.06 * sin(time * 37.0) + 0.04 * sin(time * 23.0 + a * 9.0);
    col *= intensity * flicker;

    // El llenado: por debajo del frente hay plasma, y el frente es blanco. El
    // 1,08 es del original y hace que con carga 1 el frente salga del tubo en
    // vez de quedarse pintado en la punta.
    const float front = charge * 1.08;
    const float lit = 1.0 - smoothstep(front - 0.06, front, a);
    const float edge = (charge > 0.001 && charge < 0.999) ? exp(-pow((a - front) / 0.035, 2.0)) : 0.0;

    return float4(lerp(UserParams[2].rgb, col, lit) + UserParams[5].rgb * edge * 1.5, 1.0);
}
