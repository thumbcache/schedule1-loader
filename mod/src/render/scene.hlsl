Texture2D t0 : register(t0);
Texture2D t1 : register(t1);
Texture2D rawDepth : register(t2);
Texture2D frontDepth : register(t3);
Texture2D halfDepth : register(t4);
Texture2D t5 : register(t5);
Texture2D t6 : register(t6);
Texture2D t7 : register(t7);
Texture2D t8 : register(t8);
SamplerState s : register(s0);

struct Lamp { float4 at; float4 color; float4 cone; };
cbuffer frame : register(b0) {
    float2 px; float2 halfPx;
    float bloom, sharpen, vignette, night;
    float contrast, saturation, warmth, exposure;
    float filmic, grain, aberration, seed;
    float haze, bounce, farBlur, flip;
    float4 lens;
    float slices, steps, taps, marches;
    float occlude, contact, glow, lampCount;
    float4 up;
    float4 sun;
    float4 tint;
    float4 shade;
    float linearIn, linearOut, deep, adapt;
    float hasFront; float2 handLens; float spare;
    Lamp lamps[16];
};
cbuffer step1 : register(b1) { float4 arg; };

struct V { float4 p : SV_Position; float2 uv : TEXCOORD; };
struct Two { float4 a : SV_Target0; float4 b : SV_Target1; };
static const float3 grey = float3(0.2126, 0.7152, 0.0722);
static const float PI = 3.14159265;

V vs(uint i : SV_VertexID) {
    V o;
    o.uv = float2((i << 1) & 2, i & 2);
    o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}

float3 toLinear(float3 c) { c = max(c, 0); return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878); }
float3 toScreen(float3 c) { c = max(c, 0); return max(1.055 * pow(c, 0.416666667) - 0.055, c * 12.92 * step(c, 0.0031308)); }
float peak(float3 c) { return max(c.r, max(c.g, c.b)); }
float3 unfold(float3 c) { return c / (1.12 - min(peak(c), 1)); }
float3 fold(float3 c) { return c * 1.12 / (1 + peak(c)); }
float ign(float2 p) { return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715)))); }

float distanceOf(float d, float2 range) { return range.x * range.y / (range.x + d * (range.y - range.x)); }
float far(float2 uv) {
    float w, h;
    rawDepth.GetDimensions(w, h);
    if (flip > 0.5) uv.y = 1 - uv.y;
    float z = distanceOf(rawDepth.Load(int3(saturate(uv) * float2(w, h) - 0.01, 0)).r, lens.xy);
    if (hasFront < 0.5) return z;
    frontDepth.GetDimensions(w, h);
    float d = frontDepth.Load(int3(saturate(uv) * float2(w, h) - 0.01, 0)).r;
    return d > 0 ? min(z, distanceOf(d, handLens)) : z;
}
float nearZ(float2 uv) { return halfDepth.Load(int3(min(uv, 0.99999) / halfPx, 0)).r; }
float nearZ(int2 p) { return halfDepth.Load(int3(p, 0)).r; }
float3 place(float2 uv, float z) { return float3((uv * 2 - 1) * float2(lens.w, -1) * lens.z, 1) * z; }
float2 onScreen(float3 p) { return p.xy / (p.z * lens.z) * float2(1 / lens.w, -1) * 0.5 + 0.5; }
bool isSky(float z) { return z > lens.y * 0.9; }

float4 deepen(V v) : SV_Target {
    return far(v.uv);
}

float2 slope(int2 p, float z) {
    float r = nearZ(p + int2(1, 0)) - z, l = z - nearZ(p - int2(1, 0));
    float d = nearZ(p + int2(0, 1)) - z, u = z - nearZ(p - int2(0, 1));
    return float2(abs(r) < abs(l) ? r : l, abs(d) < abs(u) ? d : u);
}

float3 facing(float2 uv, float z, float2 g) {
    float3 p = place(uv, z);
    float3 dx = place(uv + float2(halfPx.x, 0), z + g.x) - p, dy = place(uv + float2(0, halfPx.y), z + g.y) - p;
    float3 n = normalize(cross(dy, dx));
    return dot(n, p) > 0 ? -n : n;
}

uint sectors(float a, float b) {
    uint first = min(uint(a * 32), 31), count = min(uint((b - a) * 32 + 0.5), 32 - first);
    return count ? (0xFFFFFFFFu >> (32 - count)) << first : 0;
}

uint filled(uint v) {
    v = v - ((v >> 1) & 0x55555555u);
    v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
    return (((v + (v >> 4)) & 0x0F0F0F0Fu) * 0x01010101u) >> 24;
}

Two gather(V v) {
    Two o;
    o.a = float4(0, 0, 0, 1), o.b = 1;
    int2 at = int2(v.p.xy);
    float z = nearZ(at);
    if (isSky(z) || z < 0.25) return o;
    float2 fall = slope(at, z);
    float3 p = place(v.uv, z), n = facing(v.uv, z, fall), eye = normalize(-p);
    p += n * z * 0.0015;
    float noise = ign(v.p.xy), shift = ign(v.p.yx + 37.7);
    float reach = min(4 / (z * lens.z) * 0.5, 0.45), least = halfPx.y * 1.5;
    float3 light = 0;
    float open = 0;
    [loop] for (int i = 0; i < int(slices); i++) {
        float ang = (i + noise) / slices * PI;
        float3 side = float3(cos(ang), sin(ang), 0);
        float2 move = side.xy * float2(1 / lens.w, -1);
        float3 across = side - dot(side, eye) * eye, axis = normalize(cross(side, eye));
        float3 flat = n - axis * dot(n, axis);
        float lean = sign(dot(across, flat)) * acos(clamp(dot(flat, eye) / max(length(flat), 0.001), -1, 1));
        uint seen = 0, dark = 0;
        [loop] for (int k = 0; k < int(steps) * 2; k++) {
            float hand = (k & 1) ? -1 : 1, t = ((k >> 1) + shift) / steps;
            float2 q = v.uv + hand * move * (least + reach * t * t);
            if (any(q != saturate(q))) continue;
            float qz = nearZ(q);
            if (isSky(qz)) continue;
            float3 d = place(q, qz) - p;
            float len = length(d);
            float3 dir = d / max(len, 0.0001);
            float2 edge = acos(clamp(float2(dot(dir, eye), dot(normalize(d - eye * (0.45 + len * 0.3)), eye)), -1, 1));
            edge = saturate((hand * edge - lean + PI * 0.5) / PI * 1.09 - 0.045);
            uint bits = sectors(min(edge.x, edge.y), max(edge.x, edge.y));
            float fresh = filled(bits & ~seen) / 32.0;
            light += t1.SampleLevel(s, q, 0).rgb * fresh * saturate(dot(n, dir)) * saturate(1.2 - len * 0.12);
            seen |= bits;
            if (len < 1.5 + z * 0.02) dark |= bits;
        }
        open += 1 - filled(dark) / 32.0;
    }
    o.a = float4(min(light / slices, 4), saturate(open / slices));
    if (contact > 0 && sun.w > 0) {
        float away = dot(n, sun.xyz);
        if (away > 0.05 && z < 60) {
            float span = 0.12 + z * 0.022, lit = 1, margin = 0.004 + z * 0.0025 + (abs(fall.x) + abs(fall.y)) * 1.5;
            [loop] for (int m = 0; m < int(marches); m++) {
                float3 w = p + sun.xyz * span * (m + shift) / marches;
                float2 q = onScreen(w);
                if (w.z < 0.1 || any(q != saturate(q))) break;
                float gap = w.z - nearZ(q);
                if (gap > margin && gap < margin + 0.1 + z * 0.02) { lit = saturate((m + shift) / marches - 0.35); break; }
            }
            o.b.x = lerp(1, lit, saturate(away * 6) * sun.w * saturate((60 - z) / 20));
        }
    }
    return o;
}

Two clean(V v) {
    int2 at = int2(v.p.xy);
    float z = nearZ(at);
    float2 g = slope(at, z);
    float4 a = 0, b = 0;
    float total = 0;
    int gap = int(arg.x);
    [loop] for (int y = -2; y <= 2; y++)
        [loop] for (int x = -2; x <= 2; x++) {
            int2 o = int2(x, y) * gap, q = clamp(at + o, 0, int2(arg.yz) - 1);
            float qz = nearZ(q);
            float w = exp(-abs(qz - z - dot(g, float2(o))) / (z * 0.006 + 0.01) - (x * x + y * y) * 0.12);
            a += t5.Load(int3(q, 0)) * w, b += t6.Load(int3(q, 0)) * w, total += w;
        }
    Two r;
    if (total < 0.001) { r.a = t5.Load(int3(at, 0)), r.b = t6.Load(int3(at, 0)); return r; }
    r.a = a / total, r.b = b / total;
    return r;
}

float4 lampLight(V v) : SV_Target {
    int2 at = int2(v.p.xy);
    float z = nearZ(at);
    float3 end = place(v.uv, min(z, 150));
    float reach = length(end), noise = ign(v.p.xy);
    float3 dir = end / reach, sum = 0;
    [loop] for (int i = 0; i < int(lampCount); i++) {
        float3 c = lamps[i].at.xyz;
        float r = min(lamps[i].at.w, 10), b = dot(c, dir), d2 = max(dot(c, c) - b * b, 0), inner = r * r - d2;
        if (inner <= 0) continue;
        float h = sqrt(inner), from = max(b - h, 0), to = min(b + h, reach);
        if (to <= from) continue;
        float amount = 0;
        if (lamps[i].color.w < 0.5) {
            float d = sqrt(d2 + 0.04);
            amount = (atan((to - b) / d) - atan((from - b) / d)) / d - (to - from) / (r * r);
        } else {
            float len = to - from;
            [loop] for (int k = 0; k < int(marches); k++) {
                float3 l = dir * (from + len * (k + noise) / marches) - c;
                float q = dot(l, l) + 0.04;
                amount += max(1 / q - 1 / (r * r), 0) * smoothstep(lamps[i].cone.w, lerp(lamps[i].cone.w, 1, 0.6), dot(l / sqrt(q), lamps[i].cone.xyz));
            }
            amount *= len / marches;
        }
        amount = max(amount, 0);
        sum += lamps[i].color.rgb * (amount / (1 + amount * 0.5));
    }
    return float4(sum, 1);
}

float4 down(V v) : SV_Target {
    float2 o = arg.xy;
    float3 c = 0;
    float total = 0;
    static const float2 at[13] = { float2(0, 0), float2(-1, -1), float2(1, -1), float2(-1, 1), float2(1, 1), float2(-2, -2), float2(0, -2), float2(2, -2), float2(-2, 0), float2(2, 0), float2(-2, 2), float2(0, 2), float2(2, 2) };
    static const float w[13] = { 0.125, 0.125, 0.125, 0.125, 0.125, 0.03125, 0.0625, 0.03125, 0.0625, 0.0625, 0.03125, 0.0625, 0.03125 };
    [loop] for (int i = 0; i < 13; i++) {
        float3 r = t0.SampleLevel(s, v.uv + at[i] * o, 0).rgb;
        float k = w[i];
        if (arg.z > 0.5) {
            r = unfold(linearIn > 0.5 ? saturate(r) : toLinear(r));
            k /= 1 + peak(r) * 0.25;
        }
        c += r * k, total += k;
    }
    return float4(c / total, 1);
}

float3 tent(Texture2D t, float2 uv, float2 o) {
    float3 c = t.SampleLevel(s, uv, 0).rgb * 4;
    c += (t.SampleLevel(s, uv + float2(o.x, 0), 0).rgb + t.SampleLevel(s, uv - float2(o.x, 0), 0).rgb + t.SampleLevel(s, uv + float2(0, o.y), 0).rgb + t.SampleLevel(s, uv - float2(0, o.y), 0).rgb) * 2;
    c += t.SampleLevel(s, uv + o, 0).rgb + t.SampleLevel(s, uv - o, 0).rgb + t.SampleLevel(s, uv + float2(o.x, -o.y), 0).rgb + t.SampleLevel(s, uv + float2(-o.x, o.y), 0).rgb;
    return c / 16;
}
float4 rise(V v) : SV_Target { return float4(lerp(t0.SampleLevel(s, v.uv, 0).rgb, tent(t1, v.uv, arg.xy), arg.z), 1); }

float4 meter(V v) : SV_Target {
    float total = 0, weight = 0;
    [loop] for (int y = 0; y < 9; y++)
        [loop] for (int x = 0; x < 16; x++) {
            float2 q = float2((x + 0.5) / 16, (y + 0.5) / 9), c = q - 0.5;
            float w = exp(-dot(c, c) * 4);
            total += log2(dot(fold(t0.SampleLevel(s, q, 0).rgb), grey) + 0.002) * w, weight += w;
        }
    float want = clamp(pow(0.16 / exp2(total / weight), 0.28), 0.8, 1.35);
    float had = t1.Load(int3(0, 0, 0)).r;
    return had > 0.1 ? lerp(had, want, arg.x) : want;
}

float4 smooth(V v) : SV_Target {
    float3 c = t0.SampleLevel(s, v.uv, 0).rgb;
    #define L(x, y) dot(t0.SampleLevel(s, v.uv + float2(x, y) * px, 0).rgb, float3(0.299, 0.587, 0.114))
    float m = dot(c, float3(0.299, 0.587, 0.114)), n = L(0, -1), d = L(0, 1), w = L(-1, 0), e = L(1, 0);
    float lo = min(m, min(min(n, d), min(w, e))), hi = max(m, max(max(n, d), max(w, e))), range = hi - lo;
    if (range < max(0.015, hi * 0.08)) return float4(c, 1);
    float nw = L(-1, -1), ne = L(1, -1), sw = L(-1, 1), se = L(1, 1);
    bool flat = abs(nw + sw - 2 * w) + 2 * abs(n + d - 2 * m) + abs(ne + se - 2 * e) >= abs(nw + ne - 2 * n) + 2 * abs(w + e - 2 * m) + abs(sw + se - 2 * d);
    float a = flat ? n : w, b = flat ? d : e, ga = abs(a - m), gb = abs(b - m);
    float2 across = flat ? float2(0, px.y) : float2(px.x, 0), along = flat ? float2(px.x, 0) : float2(0, px.y);
    if (ga >= gb) across = -across;
    float mean = (m + (ga >= gb ? a : b)) * 0.5, limit = max(ga, gb) * 0.25;
    float2 mid = v.uv + across * 0.5, p1 = mid, p2 = mid;
    float e1 = 0, e2 = 0;
    bool done1 = false, done2 = false;
    static const float hop[12] = { 1, 1, 1, 1, 1, 1.5, 2, 2, 2, 2, 4, 8 };
    [loop] for (int i = 0; i < 12; i++) {
        if (!done1) { p1 -= along * hop[i]; e1 = dot(t0.SampleLevel(s, p1, 0).rgb, float3(0.299, 0.587, 0.114)) - mean; done1 = abs(e1) >= limit; }
        if (!done2) { p2 += along * hop[i]; e2 = dot(t0.SampleLevel(s, p2, 0).rgb, float3(0.299, 0.587, 0.114)) - mean; done2 = abs(e2) >= limit; }
        if (done1 && done2) break;
    }
    float d1 = flat ? v.uv.x - p1.x : v.uv.y - p1.y, d2 = flat ? p2.x - v.uv.x : p2.y - v.uv.y;
    bool first = d1 < d2, right = ((first ? e1 : e2) < 0) != (m < mean);
    float move = right ? 0.5 - min(d1, d2) / (d1 + d2) : 0;
    float sub = saturate(abs((2 * (n + d + w + e) + nw + ne + sw + se) / 12 - m) / range);
    sub = (3 - 2 * sub) * sub * sub;
    move = max(move, sub * sub * 0.6);
    return float4(t0.SampleLevel(s, v.uv + across * move, 0).rgb, 1);
}

float4 compose(V v) : SV_Target {
    float3 r = t0.SampleLevel(s, v.uv, 0).rgb;
    r = unfold(linearIn > 0.5 ? saturate(r) : toLinear(r));
    if (deep < 0.5) return float4(r, 1);
    float z = far(v.uv);
    bool sky = isSky(z);
    float2 size = arg.xy, at = v.uv * size - 0.5, base = floor(at), part = at - base;
    float4 g = 0, m = 0;
    float total = 0;
    float4 fogged = 0;
    [loop] for (int i = 0; i < 4; i++) {
        int2 o = int2(i & 1, i >> 1), q = clamp(int2(base) + o, 0, int2(size) - 1);
        float w = (o.x ? part.x : 1 - part.x) * (o.y ? part.y : 1 - part.y) + 0.001;
        w /= 0.002 + abs(nearZ(q) - z) / z;
        g += t5.Load(int3(q, 0)) * w, m += t6.Load(int3(q, 0)) * w, fogged += t7.Load(int3(q, 0)) * w, total += w;
    }
    g /= total, m /= total, fogged /= total;
    if (!sky && z > 0.25) {
        float3 body = r / (peak(r) + 0.12);
        float soak = 1 - smoothstep(0.55, 2.5, peak(r));
        float ao = lerp(1, g.a, saturate(occlude) * (0.65 + 0.35 * soak));
        ao = pow(max(ao, 0.02), 1 + occlude * 1.6);
        r *= ao / (1 - body * 0.45 * (1 - ao));
        r *= lerp(1, m.x, saturate(contact) * 0.62);
        r += g.rgb * body * bounce * 0.65 / (1 + peak(r) * 0.8);
    }
    if (haze > 0) {
        float3 ray = normalize(place(v.uv, 1));
        float rise = dot(ray, up.xyz), len = min(z, lens.y) * length(place(v.uv, 1)), fall = 0.035;
        float k = max(rise * fall * len, -4), thick = abs(k) < 0.001 ? len : len * (1 - exp(-k)) / k;
        float amount = 1 - exp(-pow(thick * haze * 0.009, 1.2));
        float3 tone = tent(t8, v.uv, float2(0.02, 0.035));
        float l = dot(tone, grey);
        tone = lerp(tone, l * float3(0.92, 1.0, 1.1), 0.35) * 1.05 * l / (l + 0.08);
        r = lerp(r, tone, sky ? saturate(haze * 0.35) * exp(-max(rise, 0) * 5) : amount * 0.9);
    }
    r += fogged.rgb * glow;
    return float4(min(r, 60), 1);
}

float4 defocus(V v) : SV_Target {
    float3 r = t0.SampleLevel(s, v.uv, 0).rgb;
    float z = far(v.uv), soft = farBlur * smoothstep(18, 140, z) * 5.5 / 1080 / px.y;
    if (soft < 0.35) return float4(r, 1);
    float3 total = r / (1 + peak(r) * 0.3);
    float weight = 1 / (1 + peak(r) * 0.3), turn = ign(v.p.xy) * 6.2831853;
    [loop] for (int i = 0; i < int(taps); i++) {
        float ang = turn + i * 2.3999632, rad = sqrt((i + 0.5) / taps) * soft;
        float2 q = v.uv + float2(cos(ang), sin(ang)) * rad * px;
        float qz = far(q);
        float w = saturate(farBlur * smoothstep(18, 140, qz) * 5.5 / 1080 / px.y - rad + 1) * (qz > z * 0.75 ? 1 : 0);
        float3 c = t0.SampleLevel(s, q, 0).rgb;
        w /= 1 + peak(c) * 0.3;
        total += c * w, weight += w;
    }
    return float4(total / weight, 1);
}

float3 shown(float2 uv) { return toScreen(fold(t0.SampleLevel(s, uv, 0).rgb)); }
float hash(float2 p) { float3 q = frac(p.xyx * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }

float4 finish(V v) : SV_Target {
    float2 c = v.uv - 0.5;
    float3 r = t0.SampleLevel(s, v.uv, 0).rgb;
    if (aberration > 0) {
        float2 o = c * dot(c, c) * aberration * 0.012;
        r.r = t0.SampleLevel(s, v.uv + o, 0).r, r.b = t0.SampleLevel(s, v.uv - o, 0).b;
    }
    if (sharpen > 0) {
        float3 m = toScreen(fold(r)), n = shown(v.uv - float2(0, px.y)), d = shown(v.uv + float2(0, px.y)), w = shown(v.uv - float2(px.x, 0)), e = shown(v.uv + float2(px.x, 0));
        float3 lo = min(m, min(min(n, d), min(w, e))), hi = max(m, max(max(n, d), max(w, e)));
        float k = -0.2 * sharpen * sqrt(saturate(min(peak(lo) + 0.02, 1 - peak(hi) * 0.98) / max(peak(hi), 0.02)));
        m = clamp((m + (n + d + w + e) * k) / (1 + 4 * k), lo * 0.75, min(hi * 1.12 + 0.005, 1));
        r = unfold(toLinear(m));
    }
    if (bloom > 0) r = lerp(r, tent(t1, v.uv, px * 2), saturate(bloom * 0.11));
    float level = exposure * exposure * exposure;
    if (adapt > 0) level *= lerp(1, t7.Load(int3(0, 0, 0)).r, adapt);
    r *= level;
    r *= tint.rgb;
    float l = dot(r, grey);
    r += r * night * 2.2 * exp(-l * 14) * smoothstep(0, 0.004, l) * shade.w;
    r = fold(r);
    l = dot(r, grey);
    r = lerp(r, l * shade.rgb, tint.w * exp(-l * 30));
    r = toScreen(r);
    float3 x = r * r * 1.1, film = sqrt(saturate(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14)));
    r = lerp(r, film, filmic);
    float3 curve = r * r * (3 - 2 * r);
    r = contrast > 1 ? lerp(r, curve, saturate(contrast - 1)) : lerp(0.35, r, contrast);
    l = dot(r, grey);
    float muted = max(r.r, max(r.g, r.b)) - min(r.r, min(r.g, r.b));
    r = l + (r - l) * (saturation > 1 ? 1 + (saturation - 1) * (1 - muted * 0.6) : saturation);
    r *= float3(1 + warmth, 1 + warmth * 0.15, 1 - warmth);
    r *= 1 - vignette * smoothstep(0.12, 0.62, dot(c, c) * 1.35);
    float n1 = hash(v.p.xy + seed * 61.7), n2 = hash(v.p.yx + seed * 17.3 + 91.1), noise = n1 + n2 - 1;
    if (grain > 0) r += noise * grain * 0.06 * (0.35 + sqrt(saturate(l)) * (1 - saturate(l)));
    r = saturate(r + noise / 255);
    return float4(linearOut > 0.5 ? toLinear(r) : r, 1);
}

float4 ballot(V v) : SV_Target {
    float score = 0;
    bool turned = v.p.x > 1;
    float w, h;
    rawDepth.GetDimensions(w, h);
    float2 m = float2(w - 1, h - 1);
    [loop] for (int y = 1; y < 28; y++)
        [loop] for (int x = 1; x < 44; x++) {
            float2 q = float2(x / 44.0, y / 28.0), o = float2(0.006, 0.01);
            float2 e = turned ? float2(q.x, 1 - q.y) : q, k = turned ? float2(o.x, -o.y) : o;
            float d0 = rawDepth.Load(int3(e * m, 0)).r, d1 = rawDepth.Load(int3((e + float2(k.x, 0)) * m, 0)).r, d2 = rawDepth.Load(int3((e + float2(0, k.y)) * m, 0)).r;
            float3 c0 = t0.SampleLevel(s, q, 0).rgb, c1 = t0.SampleLevel(s, q + float2(o.x, 0), 0).rgb, c2 = t0.SampleLevel(s, q + float2(0, o.y), 0).rgb;
            float2 dg = saturate(abs(float2(d1 - d0, d2 - d0)) / (d0 + 0.00001) * 4), cg = float2(length(c1 - c0), length(c2 - c0));
            score += dot(dg, saturate(cg * 8));
        }
    return float4(score, 0, 0, 1);
}

float4 soften(V v) : SV_Target {
    static const float w[7] = { 0.1329, 0.1258, 0.1067, 0.0811, 0.0552, 0.0337, 0.0184 };
    float3 r = t0.SampleLevel(s, v.uv, 0).rgb * w[0];
    float sum = w[0];
    [loop] for (int i = 1; i < 7; i++) {
        r += (t0.SampleLevel(s, v.uv + arg.xy * i * 1.5, 0).rgb + t0.SampleLevel(s, v.uv - arg.xy * i * 1.5, 0).rgb) * w[i];
        sum += w[i] * 2;
    }
    return float4(r / sum, 1);
}
