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
float HexHash(float2 cell, float seed) {
    return frac(sin(dot(cell + seed * 0.731, float2(12.9898, 78.233))) * 43758.5453);
}

float HexNoise(float3 p) {
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float4 n = float4(0.0, 1.0, 0.0, 1.0);
    float4 m = float4(0.0, 0.0, 1.0, 1.0);
    float4 at = dot(i, float3(127.1, 311.7, 74.7)) + n * 127.1 + m * 311.7;
    float4 low = frac(sin(at) * 43758.5453);
    float4 high = frac(sin(at + 74.7) * 43758.5453);
    float4 z = lerp(low, high, f.z);
    float2 y = lerp(z.xy, z.zw, f.y);
    return lerp(y.x, y.y, f.x);
}

float3 HexHeat(float t) {
    float3 ramp = float3(smoothstep(0.02, 0.55, t), 0.85 * smoothstep(0.30, 1.35, t), 0.75 * smoothstep(0.85, 2.2, t));
    return ramp * (0.35 + 0.95 * t);
}

float3 HexShow(float3 p, float2 cell) {
    float ax = abs(p.x);
    float side = step(0.0, p.x);
    float around = atan2(p.z - 26.0, p.y) / 6.2831853;
    float h = HexHash(cell, 0.0);
    float grit = HexHash(cell, 3.0);
    float2 sector = float2(floor(p.x / 7.0), floor(around * 10.0));
    float breaker = HexHash(sector, 5.0);

    float3 q = float3(ax + UserParams[3].x, p.y + 37.0 * side, p.z);
    float broad = HexNoise(q * float3(0.10, 0.16, 0.16) + float3(0.0, 0.0, UserParams[3].y));
    float fine = HexNoise(q * float3(0.34, 0.42, 0.42) + float3(0.0, UserParams[3].y * 1.7, 0.0));
    float rough = 0.65 * broad + 0.35 * fine;
    float near = exp(-pow((ax - 15.0) / 13.0, 2.0));

    float toSeed = distance(p, float3(0.0, -2.5, 53.0));
    float open = step(toSeed / 75.0 * 0.62 + 0.34 * breaker + 0.04 * h, UserParams[2].x);
    float held = step(abs(ax - 13.0) / 29.0 * 0.6 + 0.35 * rough + 0.05 * h, 1.0001 - UserParams[2].y);

    float load = lerp(UserParams[1].z, UserParams[1].w, side);
    float heat = load * (0.25 + 0.75 * near) * smoothstep(0.30, 0.80, rough) * 1.5;

    float ragged = 9.0 * (rough - 0.5);
    float pullGap = ax + ragged - UserParams[4].x;
    heat += (pullGap > 0.0 ? exp(-0.16 * pullGap) : exp(1.2 * pullGap)) * UserParams[4].y * (0.4 + rough);
    float shockGap = UserParams[4].z - ax - ragged;
    heat += shockGap > 0.0 ? exp(-0.05 * shockGap) * UserParams[4].w * (0.6 + 0.8 * rough) : 0.0;
    float waveGap = UserParams[6].w - distance(p, UserParams[6].xyz) - ragged;
    heat += (waveGap > 0.0 ? exp(-0.14 * waveGap) : exp(1.5 * waveGap)) * UserParams[7].x * (0.4 + rough);

    float wear = UserParams[3].z * (0.35 + 0.65 * near) * (0.5 + rough);
    float limit = 0.06 + 0.94 * (0.55 * grit + 0.45 * HexHash(floor(cell / 3.0), 9.0));
    float dead = step(limit, wear);
    float failing = exp(-pow((wear - limit) / 0.012, 2.0)) * step(0.001, UserParams[3].z);

    float shed = step(breaker, UserParams[3].w);
    float drop = 1.0 - UserParams[5].y * step(0.86, HexHash(cell, UserParams[5].x + 11.0)) * 0.8;
    float3 idle = float3(0.40, 0.52, 0.66) * UserParams[1].y * (0.75 + 0.5 * h) * (1.0 - shed) * drop * UserParams[5].z;

    float3 color = (idle + HexHeat(heat)) * (1.0 - dead) + HexHeat(min(heat, 0.45) * 0.7) * dead;
    color += HexHeat(1.5) * failing * (1.0 - UserParams[2].y);
    color *= open * held;

    float back = step(40.0, p.z);
    float offLine = abs(p.y + 8.6);
    float tip = lerp(24.4, 2.6, UserParams[2].w) + 2.5 * (h - 0.5) * (1.0 - UserParams[2].w);
    float drawn = back * step(tip, ax) * step(ax, 24.4) * step(0.001, UserParams[2].w);
    float dim = back * (1.0 - smoothstep(2.0, 4.5, offLine)) * step(ax, 26.0) * UserParams[2].w;
    color *= 1.0 - 0.85 * dim;
    float tipGlow = exp(-0.5 * abs(ax - tip));
    color = lerp(color, HexHeat(1.7 + 0.6 * tipGlow), drawn * step(offLine, 0.55));
    color += HexHeat(0.55) * drawn * step(0.55, offLine) * exp(-1.3 * offLine) * (0.5 + grit);
    color += float3(1.8, 1.7, 1.6) * step(toSeed, UserParams[2].z) * step(0.05, UserParams[2].z);
    return color;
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
    float3 glow = lit.xxx;
    if (UserParams[1].x > 0.5) {
        float2 cell = HexCell(input.uv);
        float2 cellUv = float2(cell.x + 0.5 * cell.y, 0.5 * cell.y);
        float3 cellPos = input.worldPos;
        if (abs(det) > 1e-12) {
            float2 delta = cellUv - input.uv;
            float ka = (delta.x * duvdy.y - duvdy.x * delta.y) / det;
            float kb = (duvdx.x * delta.y - duvdx.y * delta.x) / det;
            cellPos = input.worldPos + ka * dpx + kb * dpy;
        }
        glow = HexShow(cellPos, cell);
    }
    s.albedo *= lerp(1.0 - 0.75 * holes, 1.0, saturate(max(glow.r, max(glow.g, glow.b))));
    s.emission *= glow;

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
