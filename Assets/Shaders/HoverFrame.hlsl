// El marco de "esto se puede usar", dibujado por la GRAFICA sobre una caja
// fantasma (Services/GhostFrame.cpp), como hover_edges.gdshader: aristas finas
// y esquinas naranjas que crecen y laten. Lo que queda detras de algo lo quita
// el bufer de profundidad, sin preguntarle nada a la escena.
//
//   UserParams[0]     xyz centro de la caja en el mundo, w intensidad (0..1)
//   UserParams[1..3]  xyz cada eje de la caja, w su media medida en metros
float4 PSMain(PSInput input) : SV_TARGET {
    float intensity = UserParams[0].w;
    float3 p = input.worldPos - UserParams[0].xyz;
    float3 q = float3(dot(p, UserParams[1].xyz), dot(p, UserParams[2].xyz), dot(p, UserParams[3].xyz));
    float3 halfSize = float3(UserParams[1].w, UserParams[2].w, UserParams[3].w);

    // Distancia a cada par de caras. Una arista es estar pegado a dos, con un
    // grosor de UN pixel del juego sea cual sea la distancia (fwidth).
    float3 d = max(halfSize - abs(q), 0.0);
    float3 onFace = step(d, fwidth(q) + 0.0012);
    if (intensity <= 0.0 || onFace.x + onFace.y + onFace.z < 2.0) discard;

    float3 arm = clamp(halfSize * 0.44, 0.025, 0.11) * intensity;
    float3 nearEnd = step(d, arm);
    bool corner = nearEnd.x + nearEnd.y + nearEnd.z >= 3.0;
    float pulse = 0.8 + 0.2 * sin(Time.x * 5.0);

    float3 color = AlbedoColor.rgb * (corner ? pulse : 1.0);
    return float4(color, (corner ? 1.0 : 0.22) * saturate(intensity));
}
