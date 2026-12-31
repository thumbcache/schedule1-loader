Texture2D scene : register(t0);
Texture2D soft : register(t1);
Texture2D past : register(t2);
Texture2D rawDepth : register(t3);
Texture2D handDepth : register(t4);
SamplerState mirror : register(s0);
SamplerState border : register(s1);

cbuffer frame : register(b0) {
    float roll, sway, blur, warm;
    float sharp, tunnel, pulse, harsh;
    float glow, lift, breathe, pattern;
    float hue, trails, melt, fold;
    float dim, away, twin, black;
    float ache, richer, flood, calm;
    float time, keep, aspect, hasPast;
    float2 px; float nearPlane, farPlane;
    float tangent, hasDepth, hasHands, flip;
    float4 eye, right, above, ahead;
    float2 handLens, stepBy;
};

struct V { float4 p : SV_Position; float2 uv : TEXCOORD; };
struct Two { float4 shown : SV_Target0; float4 kept : SV_Target1; };
static const float3 grey = float3(0.2126, 0.7152, 0.0722);
static const float TAU = 6.2831853;

V vs(uint i : SV_VertexID) {
    V o;
    o.uv = float2((i << 1) & 2, i & 2);
    o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}

float4 shrink(V v) : SV_Target {
    float3 c = 0;
    [loop] for (int i = 0; i < 4; i++) c += scene.SampleLevel(mirror, v.uv + (float2(i & 1, i >> 1) * 2 - 1) * px, 0).rgb;
    return float4(c / 4, 1);
}

float4 spread(V v) : SV_Target {
    static const float w[5] = { 0.2042, 0.1802, 0.1238, 0.0663, 0.0276 };
    float3 c = scene.SampleLevel(mirror, v.uv, 0).rgb * w[0];
    [loop] for (int i = 1; i < 5; i++) c += (scene.SampleLevel(mirror, v.uv + stepBy * i * 1.4, 0).rgb + scene.SampleLevel(mirror, v.uv - stepBy * i * 1.4, 0).rgb) * w[i];
    return float4(c, 1);
}

float load(Texture2D t, float2 uv) {
    float w, h;
    t.GetDimensions(w, h);
    if (flip > 0.5) uv.y = 1 - uv.y;
    return t.Load(int3(saturate(uv) * float2(w, h) - 0.01, 0)).r;
}
float away_(float d, float2 range) { return range.x * range.y / (range.x + d * (range.y - range.x)); }

float3 turned(float3 c, float a) {
    float3 axis = 0.57735;
    float s, k;
    sincos(a, s, k);
    return c * k + cross(axis, c) * s + axis * dot(axis, c) * (1 - k);
}
float3 rainbow(float t) { return 0.5 + 0.5 * cos(TAU * (t + float3(0, 0.33, 0.67))); }
float gyroid(float3 p) { return dot(sin(p), cos(p.yzx)); }

float web(float3 p, float grow) {
    p += 0.45 * sin(p.zxy * 1.7 + time * 0.13);
    float a = abs(gyroid(p * 3.1 + time * 0.05)), b = abs(gyroid(p.yzx * 6.7 - time * 0.07));
    float wide = lerp(0.03, 0.2, grow);
    return max(1 - smoothstep(wide * 0.35, wide, a), 0.6 * (1 - smoothstep(wide * 0.3, wide * 0.8, b)));
}

float2 folded(float2 p, float parts) {
    float r = length(p), a = atan2(p.y, p.x) + time * 0.06, w = TAU / parts;
    a = abs(frac(a / w) - 0.5) * w;
    float s, c;
    sincos(a + time * 0.045, s, c);
    return float2(c, s) * (r * 0.8 + 0.1);
}

float2 toUv(float2 p) { return p / float2(aspect, 1) + 0.5; }

float3 mosaic(float2 p) {
    float r = length(p) + 0.08, a = atan2(p.y, p.x), l = log(r) * 2.2 - time * 0.22;
    float petals = sin(a * 8 + 2 * sin(l * 2)) * cos(l * 5), rings = sin(l * 9 + 3 * cos(a * 4));
    float lines = smoothstep(0.12, 0, abs(petals)) + smoothstep(0.16, 0, abs(rings)) * 0.6;
    return rainbow(l * 0.18 + petals * 0.12) * (0.32 + 0.3 * saturate(petals * rings + 0.5)) + rainbow(l * 0.1 + 0.4) * lines * 0.45;
}

Two trip(V v) {
    Two o;
    float2 p = (v.uv - 0.5) * float2(aspect, 1);
    float slow = calm > 0.5 ? 0.35 : 1, r0 = length(p);
    float beat = pulse * pow(0.5 + 0.5 * sin(time * 1.7 * TAU), 3);

    float s, k;
    sincos(roll, s, k);
    p = float2(p.x * k - p.y * s, p.x * s + p.y * k);
    p *= 1 - abs(roll) * 0.9 - sway * 0.02 - beat * 0.012 * r0;
    p += sway * 0.011 * float2(sin(time * 0.71), sin(time * 0.53 + 1));
    float2 rim = saturate(1 - pow(p / float2(aspect, 1) * 2, 2));
    p *= 1 + away * 0.48 * rim.x * rim.y;

    float z = 40;
    bool hands = false;
    [branch] if (hasDepth > 0.5) {
        z = away_(load(rawDepth, saturate(toUv(p))), float2(nearPlane, farPlane));
        [branch] if (hasHands > 0.5) hands = load(handDepth, saturate(toUv(p))) > 0;
    }
    float reach = min(z, 60);
    float2 lens = p * 2 * tangent;
    float3 ray = ahead.xyz + right.xyz * lens.x - above.xyz * lens.y, facing = normalize(ray), place = eye.xyz + ray * reach;
    float onWorld = hands ? 0.15 : 1, sky = z > farPlane * 0.9 ? 1 : 0;

    [branch] if (breathe > 0) {
        float3 q = facing * 5;
        float swell = sin(time * 0.95);
        float2 push = float2(sin(q.y * 1.9 + q.z * 1.1 + time * 0.55), sin(q.x * 1.6 - q.z * 1.3 + time * 0.47));
        p += breathe * onWorld * (push * (0.011 + 0.008 * swell) + p * 0.018 * swell);
    }
    [branch] if (melt > 0) {
        float2 a = p * 7 + time * float2(0.31, -0.23) * slow;
        float2 b = float2(sin(a.y + 1.6 * sin(a.x * 0.7)), cos(a.x + 1.6 * sin(a.y * 0.8 + 1)));
        p += melt * onWorld * b * (0.006 + 0.012 * smoothstep(0.1, 0.9, r0));
    }

    float2 uv = toUv(p);
    float3 c = scene.SampleLevel(mirror, uv, 0).rgb;
    [branch] if (hue + flood > 0) {
        float2 part = p * (hue + flood) * 0.007 * (0.3 + r0);
        c.r = scene.SampleLevel(mirror, toUv(p + part), 0).r;
        c.b = scene.SampleLevel(mirror, toUv(p - part), 0).b;
    }
    [branch] if (twin > 0) {
        float a = time * 0.21, gap = twin * (0.02 + 0.016 * sin(time * 0.43 * slow));
        float2 q = float2(cos(a * 0.6) * gap, sin(a) * gap * 0.35);
        float3 left = scene.SampleLevel(mirror, toUv(p - q), 0).rgb, other = scene.SampleLevel(mirror, toUv(p + q), 0).rgb;
        c = lerp(c, lerp(left, other, 0.45), saturate(twin * 3));
    }
    [branch] if (fold > 0) {
        float3 f = scene.SampleLevel(mirror, toUv(folded(p, flood > 0.3 ? 8 : 6)), 0).rgb;
        c = lerp(c, f, fold * smoothstep(0.1, 0.62, r0 + flood * 0.12));
    }
    [branch] if (sharp > 0) {
        float3 n = scene.SampleLevel(mirror, uv + float2(0, px.y), 0).rgb + scene.SampleLevel(mirror, uv - float2(0, px.y), 0).rgb + scene.SampleLevel(mirror, uv + float2(px.x, 0), 0).rgb + scene.SampleLevel(mirror, uv - float2(px.x, 0), 0).rgb;
        c = max(c + clamp((c - n / 4) * sharp * 1.3, -0.12, 0.12), 0);
    }

    float3 mild = soft.SampleLevel(mirror, uv, 0).rgb;
    float edge = smoothstep(0.35, 1, r0), lost = blur * saturate(0.2 + 0.9 * edge + 0.7 * smoothstep(5, 32, z));
    lost = max(lost, max(tunnel * edge * 0.75, max(ache * (0.25 + 0.4 * edge), black)));
    c = lerp(c, mild, saturate(lost));

    [branch] if (warm > 0) {
        c = lerp(c, c * float3(1.1, 1.01, 0.84) + float3(0.06, 0.038, 0.006), warm);
        c = 1 - (1 - saturate(c)) * (1 - mild * float3(1, 0.82, 0.55) * 0.34 * warm);
    }
    [branch] if (sharp > 0) {
        c = lerp(c, saturate(c * 1.14 + 0.015), sharp);
        c = lerp(c, c * c * (3 - 2 * c), sharp * 0.45);
        float l = dot(c, grey);
        c = lerp(c, lerp(l, c, 0.55) * float3(0.95, 1.04, 0.98), harsh);
        c *= lerp(1, float3(0.97, 1, 1.05), sharp * (1 - harsh));
    }
    [branch] if (glow > 0) {
        float3 shine = saturate(mild * mild * 1.5) * lerp(1, float3(1.05, 0.82, 1.12), lift);
        c = 1 - (1 - saturate(c)) * (1 - saturate(shine * glow * 0.75));
    }
    [branch] if (lift > 0) {
        float l = dot(c, grey);
        c = max(l + (c - l) * (1 + 0.5 * lift), 0);
        float drift = 0.5 + 0.5 * sin(time * 0.3 + p.x * 1.6 + p.y);
        c = lerp(c, c + lerp(float3(0.1, 0.02, 0.09), float3(0.02, 0.07, 0.12), drift) * (1 - c), lift);
    }
    [branch] if (richer > 0) {
        float l = dot(c, grey);
        float3 deepened = max(l + (c - l) * 1.55, 0);
        c = lerp(c, pow(deepened, 1.12) * float3(1.04, 1, 1.03), richer);
    }
    [branch] if (pattern > 0) {
        float3 q = sky > 0.5 ? ray * 3 : place * (0.9 / (1 + reach * 0.04));
        float l = dot(c, grey), veins = web(q, pattern) * (sky > 0.5 ? 0.45 : 1) * onWorld * smoothstep(0.1, 0.5, pattern + 0.25);
        float3 tone = lerp(rainbow(dot(q, 0.11) + time * 0.02), float3(0.45, 0.85, 0.5), 0.3);
        c = lerp(c, saturate(tone * (0.2 + l * 1.25)), veins * pattern * 0.6);
    }
    [branch] if (hue > 0) {
        float l = dot(c, grey);
        float wave = sin(gyroid((sky > 0.5 ? facing * 3.2 : eye.xyz * 0.35 + ray * min(reach, 18) * 0.35) + time * 0.06 * slow) * 1.4 + time * 0.32 * slow);
        float3 t = turned(c, wave * 1.5 * hue);
        t = max(l + (t - l) * (1 + 0.6 * hue), 0);
        t = lerp(t, t + (rainbow(l * 1.2 + dot(p, float2(0.5, 0.3)) + time * 0.04 * slow) - 0.5) * 0.28 * (0.25 + l), hue);
        c = lerp(c, max(t, 0), saturate(hue * 1.2));
    }
    [branch] if (flood > 0) {
        float3 m = mosaic(p);
        float cover = flood * lerp(0.35, 0.85, smoothstep(0.05, 0.7, r0));
        c = lerp(c, m * (0.65 + 0.7 * dot(mild, grey)), cover);
    }
    [branch] if (dim > 0) {
        float l = dot(c, grey);
        c = lerp(c, lerp(l, c, 0.35) * float3(0.55, 0.64, 0.82), dim);
        c *= 1 - dim * (0.25 * smoothstep(5, 50, z) + 0.92 * smoothstep(0.3, 0.92, r0));
    }
    [branch] if (ache > 0) {
        float l = dot(c, grey);
        c = lerp(c, lerp(l, c, 0.5) * float3(1.02, 1, 0.9), ache);
        c = 1 - (1 - saturate(c)) * (1 - saturate(mild * mild * ache * 0.95));
        c *= 1 - ache * 0.3 * smoothstep(0.35, 1, r0) * (0.8 + 0.2 * sin(time * 1.1));
    }
    c *= 1 - tunnel * smoothstep(0.42, 1.02, r0 + beat * 0.05) * 0.85;
    c = saturate(c);

    if (hasPast > 0.5 && trails > 0) {
        float2 back = (v.uv - 0.5) * (1 - 0.006 * (hue + flood) * saturate(keep)) + 0.5;
        float3 was = past.SampleLevel(border, back, 0).rgb;
        float3 held = lerp(was, max(was * 0.985, c), 0.35 * hue);
        c = lerp(c, held, keep);
    }
    o.kept = float4(c, 1);
    float lid = black * 1.25, shut = smoothstep(0.62 - lid * 0.62, 0.95 - lid * 0.62, abs(v.uv.y - 0.5) * 1.15 + 0.12 * r0);
    c *= 1 - saturate(max(shut * saturate(black * 4), smoothstep(0.75, 1, black)));
    c += (frac(52.9829189 * frac(dot(v.p.xy, float2(0.06711056, 0.00583715)))) - 0.5) / 255;
    o.shown = float4(saturate(c), 1);
    return o;
}
