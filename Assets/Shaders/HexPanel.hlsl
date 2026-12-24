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

float HexBand(float gap, float width) {
    return exp(-pow(gap / width, 2.0));
}

float3 HexTopple(float fall, float height) {
    float moving = step(0.0, fall) * step(fall, 1.0);
    float standing = step(height, 1.0 - fall * fall);
    return HexHeat(lerp(2.3, 0.35, saturate(fall))) * moving * standing * UserParams[1].z;
}

float HexLifted(float fall) {
    return 1.0 - smoothstep(0.0, 0.05, fall) * (1.0 - smoothstep(1.2, 3.2, fall));
}

float3 HexDominoes(float3 p, float2 cell) {
    float around = atan2(p.z - 26.0, p.y) / 6.2831853 + 0.5;
    float2 grid = float2((p.x + 44.0) / 4.4, around * 22.0);
    float2 tile = floor(grid);
    float2 inner = frac(grid);
    float seed = HexHash(tile, 2.0);
    float body = step(0.14, inner.x) * step(inner.x, 0.90) * step(0.10, inner.y) * step(inner.y, 0.94);
    float middle = (tile.x + 0.5) * 4.4 - 44.0;

    float first = (UserParams[2].y - abs(middle - UserParams[2].x) * 0.026 - 0.10 * seed) / 0.65;
    float second = (UserParams[2].w - abs(middle - UserParams[2].z) * 0.026 - 0.10 * seed) / 0.65;
    float3 color = float3(0.34, 0.41, 0.55) * (0.65 + 0.7 * seed) * HexLifted(first) * HexLifted(second);
    color += HexTopple(first, inner.y) + HexTopple(second, inner.y);

    if (UserParams[3].x >= 0.0) {
        float order = (middle + 44.0) / 88.0 * 2.6 + frac(around + 0.25) * 1.5 + 0.18 * seed;
        float last = (UserParams[3].x - order) / 0.6;
        float ember = step(0.965, HexHash(cell, 7.0)) * (0.6 + 0.4 * sin(UserParams[1].w * 3.0 + 40.0 * HexHash(cell, 8.0)));
        color = lerp(color, HexTopple(last, inner.y), step(0.0, last));
        color += HexHeat(0.55) * ember * step(1.0, last) * exp(-0.12 * max(UserParams[3].x - order, 0.0));
    }

    return color * body * UserParams[1].y;
}

float3 HexLung(float3 p, float2 cell) {
    float2 at = p.xy - float2(0.0, -1.5);
    float back = smoothstep(34.0, 44.0, p.z);
    float grain = 2.2 * (HexHash(cell, 0.0) - 0.5);
    float reach = length(at);
    float own = lerp(8.0, 27.0, UserParams[2].x);
    float guide = lerp(8.0, 27.0, UserParams[2].y);
    float match = UserParams[2].z;
    float faint = UserParams[2].w;

    float3 tone = lerp(float3(1.15, 0.24, 0.07), float3(0.26, 0.66, 1.15), match);
    float veins = pow(1.0 - abs(2.0 * HexNoise(float3(at * 0.24, UserParams[1].w * 0.45)) - 1.0), 5.0);
    float inside = step(reach + grain, own);
    float skin = saturate((reach + grain) / own);
    float3 color = float3(0.13, 0.17, 0.24) * (0.7 + 0.6 * HexHash(cell, 1.0)) * (1.0 - 0.5 * faint);
    color = lerp(color, tone * (0.30 + 0.75 * skin * skin + 1.6 * veins), inside * back);
    color += tone * 2.2 * HexBand(reach + 0.4 * grain - own, 1.4) * back;
    color += float3(1.5, 0.98, 0.34) * HexBand(reach - guide, 0.9) * back * UserParams[3].y;

    float death = UserParams[3].x;

    if (death > 0.0) {
        float limit = 0.04 + 0.96 * HexHash(cell, 4.0);
        float nerve = step(0.982, HexHash(cell, 20.0 + floor(UserParams[1].w * 7.0)));
        float dying = HexBand(death - limit, 0.018);
        float alive = step(death, limit);
        color = color * alive + float3(0.95, 1.15, 1.5) * (dying + 0.8 * nerve * alive) * UserParams[1].z;
    }

    return color * UserParams[1].y;
}

float3 HexBoard(float3 p, float2 cell) {
    float ax = abs(p.x);
    float right = step(0.0, p.x);
    float low = step(p.y, -1.5);
    float trap = step(ax, 6.0);
    float grit = HexHash(cell, 3.0);
    float now = UserParams[1].w;

    float left = lerp(UserParams[2].x, UserParams[2].y, low);
    float other = lerp(UserParams[2].z, UserParams[2].w, low);
    float level = lerp(lerp(left, other, right), UserParams[3].x, trap);
    float3 tone = lerp(float3(0.72, 0.16, 1.20), float3(1.30, 0.46, 0.05), right);
    tone = lerp(tone, float3(0.10, 0.95, 1.15), trap);

    float slope = abs(p.y + 1.5);
    float across = frac(ax / 8.0 + slope * 0.05 + now * 0.45);
    float up = frac(slope / 8.0 + now * 0.45);
    float arrow = step(0.58, lerp(across, up, trap));
    float seam = step(0.5, abs(ax - 6.0)) * lerp(step(0.5, slope), 1.0, trap);
    float alive = step(0.55 * grit + 0.45 * saturate(1.0 - ax / 42.0), level);

    float wanted = UserParams[3].z;
    float mine = (1.0 - trap) * step(0.5, wanted * (2.0 * right - 1.0));
    float focus = abs(wanted) < 0.5 ? 1.0 : lerp(0.35, 1.25 + 0.55 * sin(now * 10.0), mine);
    float3 color = tone * (0.10 + 0.52 * arrow) * seam * alive * focus;
    color += float3(0.05, 0.06, 0.09) * (1.0 - alive);

    float reach = length(p.xy - float2(UserParams[3].w, -12.0));
    float radius = lerp(0.8, 36.0, UserParams[3].y);
    float ring = HexBand(reach - radius, 1.5) + 0.35 * HexBand(reach - radius - 3.0, 3.0);
    float3 closing = HexHeat(1.0 + 1.1 * (1.0 - UserParams[3].y)) * ring + HexHeat(0.30) * step(reach, radius) * (0.4 + 0.8 * grit);
    closing *= smoothstep(30.0, 40.0, p.z);
    return lerp(color, closing, UserParams[4].x) * UserParams[1].y;
}

float3 HexFinale(float3 p, float2 cell) {
    float mode = UserParams[1].x;

    if (mode < 2.5) {
        return HexDominoes(p, cell);
    }

    if (mode < 3.5) {
        return HexLung(p, cell);
    }

    return HexBoard(p, cell);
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
        glow = UserParams[1].x > 1.5 ? HexFinale(cellPos, cell) : HexShow(cellPos, cell);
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
