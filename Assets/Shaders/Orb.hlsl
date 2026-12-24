// El orbe de una luz que el agujero negro se traga: una bola sin sombreado del
// color de la luz (el `SHADING_MODE_UNSHADED` del original). Sin sombreado
// porque es una LUZ: en la sala a oscuras del climax, una bola iluminada por la
// sala se veria negra.
//
//   UserParams[1]  rgb color

float4 BeamHash(int3 cell, uint salt) {
    uint4 v = uint4(asuint(cell), salt) * 1664525u + 1013904223u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    v ^= v >> 16u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    return float4(v & 0xffffu) / 65535.0;
}

float3 BeamTrimPalette(float h, float family) {
    float3 a = float3(0.05, 0.80, 0.78);
    a = lerp(a, float3(0.10, 0.45, 1.0), step(0.36, h));
    a = lerp(a, float3(0.75, 1.0, 0.95), step(0.66, h));
    a = lerp(a, float3(0.20, 0.95, 0.35), step(0.86, h));
    float3 b = float3(0.85, 0.10, 1.0);
    b = lerp(b, float3(0.35, 0.18, 1.0), step(0.40, h));
    b = lerp(b, float3(1.0, 0.35, 0.80), step(0.75, h));
    float3 c = float3(1.0, 0.62, 0.05);
    c = lerp(c, float3(1.0, 0.30, 0.02), step(0.40, h));
    c = lerp(c, float3(1.0, 0.88, 0.35), step(0.75, h));
    return family < 1.5 ? a : (family < 2.5 ? b : c);
}

float BeamFamily() { return floor((UserParams[1].x - 2.0) * 10.0 + 0.5); }

float3 BeamTune(float3 color, float3 base) {
    float level = dot(color, float3(0.35, 0.45, 0.20));
    return lerp(base * (0.25 + 0.9 * level), color, UserParams[3].w);
}

float3 BeamPalette(float h, float side, float hot) {
    float family = BeamFamily();
    if (family > 0.5) {
        float3 tone = family < 1.5 ? float3(0.10, 0.75, 0.85) : (family < 2.5 ? float3(0.80, 0.08, 0.75) : float3(1.0, 0.34, 0.02));
        return BeamTune(BeamTrimPalette(h, family), tone);
    }
    float3 a = float3(1.0, 0.13, 0.03);
    a = lerp(a, float3(1.0, 0.33, 0.02), step(0.30, h));
    a = lerp(a, float3(1.0, 0.08, 0.30), step(0.58, h));
    a = lerp(a, float3(1.0, 0.58, 0.05), step(0.78, h));
    a = lerp(a, float3(0.90, 0.10, 0.72), step(0.92, h));
    float3 b = float3(0.42, 0.05, 1.0);
    b = lerp(b, float3(0.10, 0.20, 1.0), step(0.32, h));
    b = lerp(b, float3(1.0, 0.06, 0.70), step(0.60, h));
    b = lerp(b, float3(0.12, 0.62, 1.0), step(0.86, h));
    float3 c = lerp(a, b, side);
    float3 fire = lerp(float3(1.0, 0.48, 0.03), float3(1.0, 0.86, 0.22), step(0.5, frac(h * 7.0)));
    return lerp(BeamTune(c, lerp(float3(1.0, 0.04, 0.02), float3(0.62, 0.02, 0.55), side)), fire, hot);
}

float BeamLead(float x) {
    float ip = UserParams[0].z;
    bool right = x > ip;
    float reach = right ? UserParams[0].y : UserParams[0].x;
    if (reach >= 0.999) return 1000.0;
    float whole = right ? UserParams[2].y - ip : ip - UserParams[2].x;
    float gone = right ? UserParams[2].y - x : x - UserParams[2].x;
    return reach * (whole + 4.5) - gone - 0.01;
}

float BeamFail(float x) {
    return x < UserParams[0].z ? UserParams[6].x : UserParams[6].y;
}

float BeamFlow(float x) {
    float fail = BeamFail(x);
    if (fail <= 0.001) return 1.0;
    float dir = x < UserParams[0].z ? -1.0 : 1.0;
    float period = 5.0 / UserParams[1].w;
    float phase = frac((x + dir * UserParams[2].z * 13.0) / period);
    float on = 1.0 - smoothstep(0.32, 1.0, fail);
    float inside = (0.5 * on - abs(phase - 0.5)) * period;
    float pulse = sqrt(saturate(inside / (0.22 * period)));
    return lerp(1.0, pulse, smoothstep(0.26, 0.44, fail));
}

float3 BeamSick(float h, float fail) {
    float3 fresh = lerp(float3(0.60, 1.0, 0.08), float3(1.0, 0.95, 0.40), step(0.45, h));
    fresh = lerp(fresh, float3(0.10, 1.0, 0.42), step(0.78, h));
    float3 ember = lerp(float3(0.85, 0.16, 0.03), float3(0.42, 0.05, 0.04), step(0.5, h));
    return lerp(fresh, ember, smoothstep(0.62, 0.95, fail));
}

float BeamRadius(float x) {
    float gap = abs(x - UserParams[0].z);
    float along = x > UserParams[0].z ? gap / max(UserParams[2].y - UserParams[0].z, 0.1)
                                      : gap / max(UserParams[0].z - UserParams[2].x, 0.1);
    float wave = 0.10 * sin(x * 1.1 + UserParams[2].z * 3.0) + 0.07 * sin(x * 2.3 - UserParams[2].z * 5.0);
    float taper = saturate(BeamLead(x) / 7.0);
    float point_ = 0.10 + 0.90 * sqrt(taper);
    return UserParams[1].y * UserParams[3].z * (0.72 + 0.34 * along + wave) * point_ * BeamFlow(x) + 1.0 * UserParams[2].w * exp(-gap * gap / 2.4);
}

bool BeamTrace(float3 ro, float3 rd, float t0, float t1, float size, float side, uint salt, inout float best, inout float3 color) {
    if (t1 <= t0) return false;
    float dir = side > 0.5 ? -1.0 : 1.0;
    float shift = dir * UserParams[2].z * (13.0 + 3.0 * (float)(salt & 1u));
    float turn = dir * UserParams[2].z * 0.9 + (float)salt;
    float cs = cos(turn);
    float sn = sin(turn);
    float3 o = float3(ro.x + shift, cs * ro.y - sn * ro.z, sn * ro.y + cs * ro.z) / size;
    float3 d = float3(rd.x, cs * rd.y - sn * rd.z, sn * rd.y + cs * rd.z);
    float start = t0 / size;
    float stop = min(t1, best) / size;
    float3 p = o + d * (start + 1e-3);
    int3 cell = (int3)floor(p);
    float3 inv = 1.0 / (abs(d) + 1e-5);
    float3 way = d < 0.0 ? -1.0 : 1.0;
    float3 next = ((d < 0.0 ? p - floor(p) : 1.0 - (p - floor(p))) * inv) + start;
    float now = start;
    [loop] for (int i = 0; i < 44; ++i) {
        if (now > stop) break;
        float4 h = BeamHash(cell, salt);
        float r = 0.24 + 0.22 * h.w;
        float3 center = (float3)cell + 0.5 + (h.xyz - 0.5) * (1.0 - 2.0 * r);
        float3 world = float3(center.x * size - shift, center.yz * size);
        float limit = BeamRadius(world.x);
        float rho = length(world.yz);
        float keep = 1.0 - smoothstep(0.55 * limit, 1.12 * limit, rho);
        if (limit > 0.04 && frac(h.w * 91.7 + h.x) < keep && BeamLead(world.x) > 4.0 * h.z * h.z - 1.2) {
            float3 to = center - o;
            float b = dot(to, d);
            float gap = dot(to, to) - b * b;
            if (gap < r * r) {
                float hit = (b - sqrt(r * r - gap)) * size;
                if (hit > t0 && hit < best) {
                    best = hit;
                    float hot = exp(-abs(world.x - UserParams[0].z) * 0.75) * UserParams[2].w;
                    float rim = gap / (r * r);
                    color = BeamPalette(frac(h.y * 13.1 + h.z), side, step(frac(h.x * 5.3 + h.z * 3.1), hot * 1.25));
                    float fail = BeamFail(world.x);
                    float bad = step(frac(h.y * 37.7 + h.w * 5.1), 1.02 * smoothstep(0.0, 0.55, fail) - 0.01);
                    color = lerp(color, BeamSick(frac(h.z * 9.7 + h.x), fail), bad);
                    color *= lerp(1.12, 0.80, step(0.62, rim)) * (0.85 + 0.4 * h.z);
                    return true;
                }
            }
        }
        if (next.x < next.y && next.x < next.z) {
            now = next.x;
            next.x += inv.x;
            cell.x += (int)way.x;
        } else if (next.y < next.z) {
            now = next.y;
            next.y += inv.y;
            cell.y += (int)way.y;
        } else {
            now = next.z;
            next.z += inv.z;
            cell.z += (int)way.z;
        }
    }
    return false;
}

float4 BeamVolume(PSInput input) {
    if (dot(input.worldNormal, CameraWorldPosPad.xyz - input.worldPos) <= 0.0) discard;
    float3x3 frame = float3x3(World._11_12_13, World._21_22_23, World._31_32_33);
    float3 ro = (mul(frame, CameraWorldPosPad.xyz - World._41_42_43) + float3(0.0, 0.0, UserParams[1].z)) / UserParams[1].w;
    float3 rd = mul(frame, normalize(input.worldPos - CameraWorldPosPad.xyz));
    float ip = UserParams[0].z;
    float bound = 3.6;

    float a = max(dot(rd.yz, rd.yz), 1e-6);
    float b = dot(ro.yz, rd.yz);
    float disc = b * b - a * (dot(ro.yz, ro.yz) - bound * bound);
    float3 color = float3(0.0, 0.0, 0.0);
    float alpha = 0.0;
    if (disc > 0.0) {
        float root = sqrt(disc);
        float t0 = max((-b - root) / a, 0.0);
        float t1 = (-b + root) / a;
        float dx = abs(rd.x) < 1e-5 ? 1e-5 : rd.x;
        float ta = (UserParams[2].x - ro.x) / dx;
        float tb = (UserParams[2].y - ro.x) / dx;
        float tm = (ip - ro.x) / dx;
        float best = 1e6;
        float3 dots = float3(0.0, 0.0, 0.0);
        float2 lspan = float2(max(t0, min(ta, tm)), min(t1, max(ta, tm)));
        float2 rspan = float2(max(t0, min(tb, tm)), min(t1, max(tb, tm)));
        bool any = BeamTrace(ro, rd, lspan.x, lspan.y, 1.25, 1.0, 2u, best, dots);
        any = BeamTrace(ro, rd, rspan.x, rspan.y, 1.25, 0.0, 4u, best, dots) || any;
        any = BeamTrace(ro, rd, lspan.x, lspan.y, 0.62, 1.0, 3u, best, dots) || any;
        any = BeamTrace(ro, rd, rspan.x, rspan.y, 0.62, 0.0, 5u, best, dots) || any;

        float tc = clamp(-b / a, max(t0, min(ta, tb)), min(t1, max(ta, tb)));
        float3 near = ro + rd * tc;
        float gap = length(near.yz);
        float limit = BeamRadius(near.x);
        float side = near.x < ip ? 1.0 : 0.0;
        float lit = BeamLead(near.x) > 0.0 && min(ta, tb) < t1 && max(ta, tb) > t0 ? 1.0 : 0.0;
        float family = BeamFamily();
        float3 deep = lerp(float3(1.0, 0.07, 0.06), float3(0.55, 0.05, 0.95), side);
        deep = family > 0.5 ? (family < 1.5 ? float3(0.02, 0.42, 0.55) : (family < 2.5 ? float3(0.55, 0.03, 0.62) : float3(0.9, 0.24, 0.0))) : deep;
        float fail = BeamFail(near.x);
        deep = lerp(deep, 0.45 * BeamSick(0.2, fail), smoothstep(0.25, 0.60, fail));
        lit *= smoothstep(0.04, 0.35, limit) * lerp(1.0, saturate(BeamFlow(near.x) * 1.6), step(0.001, fail));
        float body = lit * (1.0 - smoothstep(0.35 * limit, 0.95 * limit, gap));
        float halo = lit * 0.42 * exp(-max(gap - 0.7 * limit, 0.0) * 1.5) * (1.0 - smoothstep(2.6, 3.6, gap));
        color = deep;
        alpha = max(body * 0.92, halo);
        if (any) {
            color = dots;
            alpha = 1.0;
        }
        float lead = BeamLead(near.x);
        if (lead < 100.0 && min(ta, tb) < t1 && max(ta, tb) > t0) {
            float needle = smoothstep(0.17, 0.05, gap) * smoothstep(-4.5, -0.5, lead) * step(lead, 6.0);
            float hood = 0.8 * exp(-gap * 1.7) * exp(-abs(lead - 0.8) * 0.55);
            float heat = saturate(needle + hood) * step(0.001, max(UserParams[0].x, UserParams[0].y));
            color = lerp(color, lerp(deep * 1.6, float3(1.25, 1.2, 1.1), saturate(needle + 1.4 * hood - 0.35)), heat);
            alpha = max(alpha, heat);
        }
    }

    float charge = UserParams[3].y;
    if (charge > 0.001) {
        for (int m = 0; m < 2; ++m) {
            float3 mouth = float3(m == 0 ? UserParams[2].x + 0.25 : UserParams[2].y - 0.25, 0.0, 0.0) - ro;
            float dm = length(mouth - rd * max(dot(mouth, rd), 0.0));
            float jump = 0.86 + 0.28 * frac(sin(floor(UserParams[2].z * 24.0 + 7.0 * (float)m) * 12.9898) * 43758.5453) * UserParams[3].x;
            float ball = dm / max(1.25 * charge * jump, 0.05);
            float amount = saturate(1.1 * exp(-ball * 1.15)) * saturate(charge * 2.0) * (1.0 - smoothstep(2.4, 3.5, dm));
            float3 tint = m == 0 ? float3(0.45, 0.12, 1.0) : float3(1.0, 0.10, 0.05);
            tint = lerp(tint, float3(1.25, 1.2, 1.15), smoothstep(0.75, 0.25, ball) * saturate(charge));
            color = lerp(color, tint, amount);
            alpha = max(alpha, amount);
        }
    }

    float3 toIp = float3(ip, 0.0, 0.0) - ro;
    float along = max(dot(toIp, rd), 0.0);
    float3 miss = toIp - rd * along;
    float dc = length(miss);
    float tick = floor(UserParams[2].z * 12.0);
    float beat = 0.88 + 0.24 * frac(sin(tick * 12.9898) * 43758.5453) * UserParams[3].x;
    float core = dc / (0.95 * beat * max(UserParams[2].w, 0.001));
    float glow = 0.85 * exp(-core * 0.85) * (1.0 - smoothstep(2.4, 3.6, dc)) * saturate(UserParams[2].w * 1.6);
    float3 fire = lerp(float3(1.0, 0.30, 0.02), float3(1.0, 0.78, 0.16), smoothstep(1.7, 0.7, core));
    fire = lerp(fire, float3(1.3, 1.25, 1.0), smoothstep(0.85, 0.45, core));
    color = color * alpha * (1.0 - glow) + fire * glow;
    alpha = alpha + glow - alpha * glow;
    return float4(color / max(alpha, 1e-3), alpha * UserParams[0].w);
}

float BeamDots(float2 at, float fill, uint salt, out float seed) {
    float2 id = floor(at);
    float4 h = BeamHash(int3((int)id.x, (int)id.y, 1), salt);
    float r = 0.22 + 0.26 * h.z;
    float2 to = frac(at) - 0.5 - (h.xy - 0.5) * (1.0 - 2.0 * r);
    seed = h.w;
    return step(dot(to, to), r * r) * step(frac(h.x * 17.3 + h.y * 5.1), fill);
}

float3 BeamFire(float h) {
    float3 a = float3(1.0, 0.92, 0.55);
    a = lerp(a, float3(1.0, 0.52, 0.04), step(0.28, h));
    a = lerp(a, float3(1.0, 0.08, 0.28), step(0.52, h));
    a = lerp(a, float3(0.70, 0.10, 1.0), step(0.70, h));
    return lerp(a, float3(0.08, 0.85, 0.95), step(0.86, h));
}

void BeamRing(float3 ro, float3 rd, float3 normal, float radius, float thick, float fade, uint salt, inout float3 color, inout float alpha) {
    float slope = dot(rd, normal);
    if (abs(slope) < 1e-4) return;
    float t = -dot(ro, normal) / slope;
    if (t < 0.0) return;
    float3 at = ro + rd * t;
    float r = length(at);
    float3 u = normalize(cross(normal, float3(0.31, 0.92, 0.23)));
    float3 v = cross(normal, u);
    float turn = atan2(dot(at, v), dot(at, u)) / 6.2831853;
    float behind = radius - r;
    float inside = step(0.0, behind) * (1.0 - smoothstep(0.30 * thick, thick, behind));
    float seed;
    float spots = BeamDots(float2(turn * 46.0, behind * 1.35 + 40.0), inside * 1.1, salt, seed);
    float edge = exp(-behind * behind / 0.16);
    float streak = step(0.80, frac(sin(floor(turn * 90.0) * 12.9898) * 43758.5453)) * inside * 0.8;
    float amount = saturate(max(spots, max(edge, streak))) * saturate(1.5 * fade) * (1.0 - smoothstep(13.5, 15.6, r));
    float3 tint = lerp(BeamFire(seed), float3(1.3, 1.25, 1.1), saturate(edge + 0.6 * streak));
    color = lerp(color, tint, amount);
    alpha = alpha + amount - alpha * amount;
}

float4 BeamBlast(PSInput input) {
    if (dot(input.worldNormal, CameraWorldPosPad.xyz - input.worldPos) > 0.0) discard;
    float3x3 frame = float3x3(World._11_12_13, World._21_22_23, World._31_32_33);
    float3 ro = mul(frame, CameraWorldPosPad.xyz - World._41_42_43) + float3(0.0, 0.0, UserParams[1].z);
    float3 rd = mul(frame, normalize(input.worldPos - CameraWorldPosPad.xyz));
    float s = UserParams[0].x;
    float3 color = float3(0.0, 0.0, 0.0);
    float alpha = 0.0;

    float along = max(-dot(ro, rd), 0.0);
    float miss = length(ro + rd * along);
    for (int i = 0; i < 2; ++i) {
        float age = s - 0.16 * (float)i;
        if (age <= 0.0) continue;
        float shell = (i == 0 ? 13.0 : 9.0) * (1.0 - exp(-2.6 * age));
        float k = miss / max(shell, 0.01);
        float rim = step(k, 1.0) * pow(saturate(k), 14.0);
        float amount = saturate(rim * 1.5 + 0.12 * step(k, 1.0)) * exp(-1.7 * age) * (1.0 - smoothstep(13.5, 15.6, miss));
        float3 tint = lerp(float3(1.0, 0.25, 0.75), float3(0.75, 1.0, 1.2), rim);
        color = lerp(color, tint, amount);
        alpha = alpha + amount - alpha * amount;
    }

    BeamRing(ro, rd, float3(1.0, 0.0, 0.0), 17.0 * (1.0 - exp(-1.5 * s)), 5.5, exp(-0.55 * s), 21u, color, alpha);
    BeamRing(ro, rd, normalize(float3(0.30, 0.62, -0.72)), 16.0 * (1.0 - exp(-1.2 * max(s - 0.10, 0.0))), 4.6, step(0.10, s) * exp(-0.60 * s), 22u, color, alpha);
    BeamRing(ro, rd, normalize(float3(-0.42, 0.50, -0.76)), 15.0 * (1.0 - exp(-1.0 * max(s - 0.45, 0.0))), 3.8, step(0.45, s) * exp(-0.55 * s), 23u, color, alpha);
    return float4(color, alpha * UserParams[0].w);
}

float4 BeamWreck(float id, float along) {
    float s = UserParams[0].x;
    if (s < 0.0 || s > 5.0) discard;
    float4 h = BeamHash(int3((int)id, 9, 2), 31u);
    float3 color;
    if (id < 2500.0) {
        float tick = floor(s * 15.0);
        float4 k = BeamHash(int3((int)id, (int)tick, 4), 33u);
        if (k.x > 0.85 * exp(-0.75 * s) || along > s * 9.0) discard;
        color = lerp(float3(1.25, 1.3, 1.35), h.y < 0.5 ? float3(0.25, 0.75, 1.0) : float3(0.95, 0.35, 1.0), step(0.45, k.y));
    } else if (id < 3500.0) {
        float late = 0.16 * h.x;
        float grown = (s - late) * 11.0;
        float gone = (s - late - 0.30 - 0.35 * h.y) * 1.9;
        if (along > grown || along < gone) discard;
        color = float3(1.0, 0.84, 0.10);
        color = lerp(color, float3(1.25, 1.2, 1.05), step(0.30, h.z));
        color = lerp(color, float3(1.0, 0.30, 0.02), step(0.52, h.z));
        color = lerp(color, float3(1.0, 0.05, 0.38), step(0.72, h.z));
        color = lerp(color, float3(0.05, 0.85, 0.80), step(0.88, h.z));
    } else {
        float head = s / (1.6 + 2.0 * h.x);
        if (along > head || along < head - 0.05 - 0.05 * h.y || head > 1.05) discard;
        color = lerp(float3(1.2, 0.95, 0.45), float3(1.0, 0.12, 0.05), saturate(head * 1.2));
        color = lerp(color, float3(0.35, 0.65, 1.2), step(0.82, h.z));
    }
    return float4(color * 1.15, UserParams[0].w);
}

float4 BeamDebris(PSInput input) {
    if (input.uv.y > 1999.5) return BeamWreck(floor(input.uv.y + 0.5), input.uv.x);
    float id = floor(input.uv.y + 0.5);
    float s = input.uv.x;
    float4 h = BeamHash(int3((int)id, 7, 3), 11u);
    float time = UserParams[2].z;
    bool spike = id >= 1000.0;
    float period = spike ? 0.42 + 0.45 * h.x : 1.3 + 2.4 * h.x;
    float beat = time / period + h.y * 7.0;
    float4 k = BeamHash(int3((int)id, (int)floor(beat), 5), 13u);
    float u = frac(beat);
    if (k.x > (spike ? 0.60 * UserParams[2].w : 0.50 * UserParams[3].z)) discard;
    float3 color;
    if (spike) {
        float grown = floor(u * period * 12.0) / (period * 12.0);
        if (s > saturate(0.35 + 3.0 * grown) || s < 1.5 * grown - 0.55) discard;
        float pick = h.z;
        color = float3(1.0, 0.40, 0.02);
        color = lerp(color, float3(1.0, 0.82, 0.10), step(0.34, pick));
        color = lerp(color, float3(1.0, 0.07, 0.32), step(0.62, pick));
        color = lerp(color, float3(0.05, 0.72, 0.66), step(0.80, pick));
        color = lerp(color, float3(0.30, 0.85, 0.12), step(0.93, pick));
        color = lerp(color, float3(1.0, 0.80, 0.14), smoothstep(0.42, 0.22, s));
        color = lerp(color, float3(1.2, 1.15, 0.95), smoothstep(0.24, 0.10, s));
    } else {
        float head = u * 1.75;
        float tail = head - 0.95;
        if (s > head || s < tail) discard;
        float pick = h.z;
        color = float3(1.0, 0.07, 0.24);
        color = lerp(color, float3(1.0, 0.30, 0.04), step(0.42, pick));
        color = lerp(color, float3(1.0, 0.16, 0.62), step(0.62, pick));
        color = lerp(color, float3(1.0, 0.72, 0.12), step(0.80, pick));
        color = lerp(color, float3(0.25, 0.45, 1.0), step(0.92, pick));
        color = lerp(color, float3(1.0, 0.92, 0.85), 0.85 * exp(-(head - s) * 14.0) * step(head, 1.0));
    }
    return float4(color * 1.15, UserParams[0].w);
}

float4 BeamLens(PSInput input) {
    float strength = UserParams[5].w;
    float3 plain = AlbedoTex.Sample(AlbedoSampler, input.uv).rgb;
    if (strength < 0.001) return float4(plain, 1.0);
    float width, height;
    AlbedoTex.GetDimensions(width, height);
    float2 texel = 1.0 / float2(width, height);
    float aspect = width / height;
    float2 shape = float2(1.0 / aspect, 1.0);

    float since = UserParams[4].x;
    bool soft = since > 500.0;
    since = soft ? since - 1000.0 : since;
    float force = soft ? 0.45 : 1.0;
    float after = max(since, 0.0);
    float live = since >= 0.0 && since < 6.0 ? 1.0 : 0.0;
    float draw = since < 0.0 && since > -1.2 ? smoothstep(-1.2, 0.0, since) : 0.0;

    float2 uv = input.uv;
    float slice = floor(uv.y * 34.0);
    float beat = floor(after * 22.0);
    float tear = frac(sin(slice * 78.233 + beat * 37.719) * 43758.5453);
    if (!soft) uv.x += live * exp(-5.0 * after) * 0.16 * (tear - 0.5) * step(0.45, frac(tear * 13.7));

    float2 away = (uv - UserParams[7].yz) * float2(aspect, 1.0);
    float reach = length(away);
    float2 dir = away / max(reach, 1e-4);

    float pull = draw * draw * 0.34 * force * exp(-2.2 * reach);
    float bend = pull * reach;
    float glass = 0.0;
    for (int w = 0; w < 3; ++w) {
        float age = after - 0.13 * (float)w;
        if (age <= 0.0 || live < 0.5) continue;
        float front = 1.75 * pow(age, 0.72);
        float gap = (reach - front) / (0.085 + 0.05 * age);
        float ring = exp(-gap * gap) * exp(-1.5 * age) * force * (1.0 - 0.25 * (float)w);
        bend -= 0.15 * ring * gap * 1.6;
        glass += ring;
    }
    bend -= live * force * 0.30 * exp(-6.0 * after) * reach * (1.0 - reach * 0.6);
    float swirl = live * force * 0.9 * exp(-3.6 * after) * exp(-2.6 * reach) + draw * draw * force * 0.5 * exp(-3.0 * reach);
    float cs = cos(swirl);
    float sn = sin(swirl);
    dir = float2(cs * dir.x - sn * dir.y, sn * dir.x + cs * dir.y);
    uv = UserParams[7].yz + dir * max(reach + bend, 0.0) * shape;

    float fringe = strength + force * (live * 4.5 * exp(-2.4 * after) + 5.0 * glass + 1.6 * draw);
    float2 ray = dir * reach * shape;
    float2 spread = ray * fringe * 0.018 * smoothstep(0.05, 0.9, reach + 0.35 * glass) + dir * shape * glass * 0.018;
    float2 slip = texel * float2(1.0, 0.35) * min(fringe, 3.0);
    float streak = force * (live * 0.22 * exp(-3.4 * after) + 0.05 * draw);
    float3 col = float3(0.0, 0.0, 0.0);
    [unroll] for (int i = 0; i < 6; ++i) {
        float k = 0.55 + 0.18 * (float)i;
        float2 at = uv - ray * streak * ((float)i / 5.0);
        col.r += AlbedoTex.SampleLevel(AlbedoSampler, saturate(at - spread * k - slip), 0).r;
        col.g += AlbedoTex.SampleLevel(AlbedoSampler, saturate(at + spread * (k - 1.0) * 0.4), 0).g;
        col.b += AlbedoTex.SampleLevel(AlbedoSampler, saturate(at + spread * k + slip), 0).b;
    }
    col /= 6.0;
    float flash = UserParams[7].w;
    col += flash * float3(1.0, 0.62, 0.48) * exp(-1.6 * reach);
    col += glass * float3(0.10, 0.16, 0.22);
    col *= 1.0 - 0.75 * draw * draw * smoothstep(0.25, 1.1, reach);

    if (live > 0.5 && !soft) {
        float turn = atan2(away.y, away.x) / 6.2831853 + 0.5;
        float frame12 = floor(after * 14.0);
        float ray01 = frac(sin(floor(turn * 120.0) * 12.9898 + frame12 * 4.1414) * 43758.5453);
        float line_ = step(0.80, ray01) * smoothstep(0.34 + 0.5 * frac(ray01 * 9.1), 0.95, reach) * exp(-1.5 * after);
        float level = dot(col, float3(0.35, 0.45, 0.20));
        float2 cell = frac(mul(float2x2(0.7071, -0.7071, 0.7071, 0.7071), input.uv * float2(width, height)) / 5.0) - 0.5;
        float ink = step(length(cell), 0.62 * sqrt(saturate(1.0 - level)));
        float print_ = 0.62 * exp(-1.9 * after) * smoothstep(0.08, 0.30, after) * smoothstep(0.15, 0.55, reach);
        col = lerp(col, col * (1.0 - 0.85 * ink) + 0.18 * (1.0 - ink), print_);
        col = lerp(col, step(0.5, frac(ray01 * 31.7)) > 0.5 ? float3(1.0, 0.97, 0.85) : float3(0.02, 0.0, 0.05), line_);
        float cutLine = step(0.17, max(level, 0.6 * max(col.r, max(col.g, col.b))));
        if (after < 0.075) col = lerp(float3(1.0, 0.98, 0.94), float3(0.02, 0.0, 0.05), cutLine);
        else if (after < 0.15) col = lerp(float3(0.10, 0.0, 0.22), float3(1.0, 0.90, 0.10), cutLine);
        else if (after < 0.21) col = lerp(float3(0.85, 0.02, 0.30), float3(0.65, 1.0, 1.0), cutLine);
    }
    return float4(saturate(col), 1.0);
}

float4 PSMain(PSInput input) : SV_TARGET {
    if (ViewProj._11 == 1.0 && ViewProj._22 == 1.0 && ViewProj._44 == 1.0) return BeamLens(input);
    if (AlbedoColor.a < 0.995) {
        if (UserParams[1].x > 3.5) return BeamBlast(input);
        if (UserParams[1].x > 2.5) return BeamDebris(input);
        return BeamVolume(input);
    }
    return float4(UserParams[1].rgb, 1.0);
}
