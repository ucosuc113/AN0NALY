float DustShadow(GpuLight light, float3 at, float3 toLight, float3 view, float jitter)
{
    float sum = 0.0;

    for (int i = 0; i < 2; i++)
    {
        const float step_ = ((float)i + jitter) * 0.5 - 0.5;
        sum += StraceShadow(light, at + view * step_ * 0.9, toLight, 1.0);
    }

    return 0.25 + 0.375 * sum;
}

float3 DustLight(float3 at, float jitter)
{
    const float3 up = float3(0.0, 1.0, 0.0);
    const float3 view = normalize(at - CameraWorldPosPad.xyz);
    float3 sum = StraceAmbient(up) * 0.6;
    uint first;
    uint count;
    StraceClusterRange(at, first, count);

    for (uint j = 0; j < count; j++)
    {
        const int i = StraceClusterLight(first, j);
        const GpuLight light = Lights[i];
        float3 toLight;
        float reach = StraceLightAtten(light, at, toLight);

        if (reach <= 0.0)
        {
            continue;
        }

        const float ahead = saturate(dot(view, toLight));
        const float scatter = 0.42 + 1.10 * pow(ahead, 5.0);
        reach *= DustShadow(light, at, toLight, view, jitter);
        sum += light.ColorIntensity.rgb * light.ColorIntensity.a * reach * scatter;
    }

    return sum;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 cloud = AlbedoTex.Sample(AlbedoSampler, input.uv);
    const float close = distance(CameraWorldPosPad.xyz, input.worldPos);
    const float floorFade = saturate((input.worldPos.y + 0.79) / 0.16);
    const float alpha = cloud.a * UserParams[0].x * saturate((close - 0.25) / 0.7) * floorFade;
    const float jitter = frac(52.9829189 * frac(dot(input.position.xy, float2(0.06711056, 0.00583715))));
    const float3 lit = cloud.rgb * float3(1.10, 0.86, 1.0) * DustLight(input.worldPos, jitter);
    return float4(StraceTonemap(lit * AmbientColorPad.a), alpha);
}
