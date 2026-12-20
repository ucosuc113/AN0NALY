float2 HexCell(float2 uv) {
    float2 a = round(uv);
    float2 b = floor(uv) + 0.5;
    float2 da = (uv - a) * float2(1.0, 1.7320508);
    float2 db = (uv - b) * float2(1.0, 1.7320508);
    float2 c = dot(da, da) <= dot(db, db) ? a : b;
    float r = round(c.y * 2.0);
    float q = round(c.x - 0.5 * r);
    return float2(q, r);
}

float2 HexCluster(float2 cell) {
    float a = (3.0 * cell.x + cell.y) / 7.0;
    float b = (-cell.x + 2.0 * cell.y) / 7.0;
    float2 best = float2(0.0, 0.0);
    float bestDist = 1e9;
    for (int i = 0; i < 4; i++) {
        float ca = (i & 1) ? ceil(a) : floor(a);
        float cb = (i & 2) ? ceil(b) : floor(b);
        float2 center = float2(2.0 * ca - cb, ca + 3.0 * cb);
        float2 d = cell - center;
        float dist = max(abs(d.x), max(abs(d.y), abs(d.x + d.y)));
        if (dist < bestDist) {
            bestDist = dist;
            best = center;
        }
    }
    return best;
}

float4 PSMain(PSInput input) : SV_TARGET {
    StraceSurface s = StraceLitSurface(input);

    float2 cluster = HexCluster(HexCell(input.uv));
    float2 centerUv = float2(cluster.x + 0.5 * cluster.y, 0.5 * cluster.y);

    float2 duvdx = ddx(input.uv);
    float2 duvdy = ddy(input.uv);
    float3 dpx = ddx(input.worldPos);
    float3 dpy = ddy(input.worldPos);
    float det = duvdx.x * duvdy.y - duvdy.x * duvdx.y;
    float3 centerPos = input.worldPos;
    if (abs(det) > 1e-12) {
        float2 delta = centerUv - input.uv;
        float ka = (delta.x * duvdy.y - duvdy.x * delta.y) / det;
        float kb = (duvdx.x * delta.y - duvdx.y * delta.x) / det;
        centerPos = input.worldPos + ka * dpx + kb * dpy;
    }

    float progress = UserParams[0].x;
    float yMin = UserParams[0].y;
    float yMax = UserParams[0].z;
    float jitter = UserParams[0].w;
    float height = saturate((centerPos.y - yMin) / max(yMax - yMin, 1e-3));
    float h = frac(sin(dot(cluster, float2(12.9898, 78.233))) * 43758.5453);
    float key = height * (1.0 - jitter) + jitter * h;
    float lit = (progress >= 1.0 || key < progress) ? 1.0 : 0.0;

    float holes = smoothstep(0.6, 0.9, StraceEmissionMap.Sample(AlbedoSampler, input.uv).r);
    s.albedo *= lerp(1.0 - 0.75 * holes, 1.0, lit);
    s.emission *= lit;

    float alpha = 1.0;
    if (StraceLightingHard()) {
        PSInput shaded = input;
        shaded.worldNormal = s.N;
        StracePaint paint = StracePaintAt(shaded);
        float3 c = StraceLightingPainted(s.albedo * lerp(1.0f, 0.6f, s.metallic), shaded, paint);
        return float4(StraceFog(c + (s.emission - EmissiveSelected.rgb), input.worldPos), alpha);
    }
    return float4(StraceFog(StraceLightingLit(s, input), input.worldPos), alpha);
}
