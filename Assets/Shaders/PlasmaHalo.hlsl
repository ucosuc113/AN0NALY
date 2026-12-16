// El halo de la bola de plasma. Port de
// `Proyectos godot/AN0MALY/shaders/plasma_halo.gdshader`.
//
// Una esfera algo mas grande que la bola que SUMA luz: fuerte de frente, que se
// apaga hacia el borde y titila, con "brazos" que giran - los filamentos de una
// lampara de plasma, a la escala de unos pocos pixeles.
//
//   UserParams[0]  x energia (0..2)
//   UserParams[1]  rgb color
//
// LA MEZCLA, y por que se devuelve (color, a) y no (color * a, 1)
//
// El original es `blend_add`: suma, nunca oscurece lo de detras. Este motor
// sabe sumar (`BlendMode::Additive`, en el dispositivo), pero hoy un material
// no puede pedirlo - la cola de transparentes dibuja todo con `Alpha`.
//
// Devolver el color y la cobertura por separado sirve para las DOS mezclas:
//
//   aditiva   color * a + detras               lo del original
//   alfa      color * a + detras * (1 - a)     lo de hoy
//
// La diferencia es que hoy el halo oscurece un poco lo que tiene detras, en
// proporcion a su propio brillo. Dentro de una recamara de vidrio y con la sala
// en penumbra no se lee como un error. El dia que un material pueda pedir la
// mezcla aditiva, este shader no cambia.

float4 PSMain(PSInput input) : SV_TARGET {
    const float energy = UserParams[0].x;
    const float3 center = float3(World._41, World._42, World._43);
    const float3 d = normalize(input.worldPos - center);

    const float3 view = normalize(CameraWorldPosPad.xyz - input.worldPos);
    const float facing = saturate(dot(normalize(input.worldNormal), view));
    const float core = pow(facing, 2.5);

    // Los brazos: bandas angulares que giran y cambian de largo.
    const float t = Time.x;
    const float ang = atan2(d.z, d.x);
    const float arms = pow(max(0.0, sin(ang * 4.0 + t * 3.0 + sin(t * 5.0 + d.y * 6.0) * 1.5)), 6.0);
    const float flicker = 0.75 + 0.25 * sin(t * 31.0) * sin(t * 11.0);

    const float a = saturate((core * 0.8 + arms * (1.0 - core) * 0.6) * flicker * energy);
    return float4(UserParams[1].rgb, a);
}
