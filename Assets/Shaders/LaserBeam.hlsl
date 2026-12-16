// El haz de un emisor. Port de `Proyectos godot/AN0MALY/shaders/laser_beam.gdshader`.
//
// Un cilindro estirado del cabezal al objetivo: nucleo blanco que mira a la
// camara, borde del color del laser, pulsos de energia que viajan hacia el
// objetivo y un parpadeo rapido. `reach` lo hace crecer desde el cabezal al
// disparar.
//
//   UserParams[0]  x intensidad   y alcance (0..1)   z largo en metros
//                  w velocidad de los pulsos
//   UserParams[1]  rgb color del borde
//   UserParams[2]  rgb color del nucleo
//
// DOS DIFERENCIAS CON EL ORIGINAL, y las dos son del cilindro de este motor:
//
//  - El recorrido sale de la posicion EN EL MODELO y no de la UV. El cilindro
//    del motor mide 1 de alto centrado en el origen (y de -0,5 a 0,5), asi que
//    `y + 0,5` es 0 en la base -donde el emisor pone el cabezal- y 1 en el
//    objetivo, sin depender de como reparte la UV cada primitiva.
//  - El cilindro del motor lleva TAPAS y el `CylinderMesh` del original no
//    (`cap_top = false`). Se descartan aqui, por la normal: una tapa mira a lo
//    largo del eje. Sin esto, cada haz terminaria en dos discos brillantes.
//
// La mezcla es la misma historia que PlasmaHalo.hlsl: se devuelve el color y su
// cobertura por separado, que sirve para la mezcla alfa de hoy y para la aditiva
// del original el dia que un material pueda pedirla.

float4 PSMain(PSInput input) : SV_TARGET {
    const float intensity = UserParams[0].x;
    const float reach = UserParams[0].y;
    const float lengthM = max(UserParams[0].z, 0.001);
    const float pulseSpeed = UserParams[0].w;

    const float3 origin = float3(World._41, World._42, World._43);
    const float3 ay = float3(World._21, World._22, World._23);
    const float along = dot(input.worldPos - origin, ay) / dot(ay, ay) + 0.5;

    const float3 n = normalize(input.worldNormal);
    if (abs(dot(n, normalize(ay))) > 0.9) discard; // las tapas
    if (along > reach) discard;                     // todavia no llego

    const float3 view = normalize(CameraWorldPosPad.xyz - input.worldPos);
    const float facing = abs(dot(n, view));
    const float core = pow(facing, 4.0);
    const float edge = pow(facing, 1.2);

    // Pulsos que viajan hacia el objetivo, de tamano fijo en METROS (cada ~0,25).
    const float t = Time.x;
    const float d = along * lengthM;
    const float pulses = 0.6 + 0.4 * pow(0.5 + 0.5 * sin(d * 25.0 - t * pulseSpeed * 4.0), 3.0);
    const float flicker = 0.85 + 0.15 * sin(t * 53.0) * sin(t * 31.0);
    // La punta brilla mientras crece.
    const float tip = exp(-pow((along - reach) / 0.04, 2.0)) * step(reach, 0.999);

    const float3 col = (UserParams[1].rgb * edge + UserParams[2].rgb * core * 1.4) * pulses * flicker +
                       UserParams[2].rgb * tip * 2.0;
    const float3 lit = col * intensity;

    // Color y cobertura por separado: la cobertura es el canal mas brillante, y
    // el color se normaliza por ella para que `color * a` devuelva lo pedido.
    const float a = saturate(max(lit.r, max(lit.g, lit.b)));
    return float4(a > 1e-4 ? lit / a : float3(0, 0, 0), a);
}
