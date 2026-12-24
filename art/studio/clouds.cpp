#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>
#include <vector>

struct V { float x, y, z; };
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float clamp(float v) { return std::clamp(v, 0.f, 1.f); }
static float remap(float v, float a, float b, float c, float d) { return c + (v - a) / (b - a) * (d - c); }
static float ease(float a, float b, float t) { t = clamp((t - a) / (b - a)); return t * t * (3 - 2 * t); }
static uint32_t hash(uint32_t a, uint32_t b, uint32_t c, uint32_t s) {
    uint32_t h = a * 0x8da6b343u ^ b * 0xd8163841u ^ c * 0xcb1ab31fu ^ s * 0x9e3779b9u;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; return h ^ h >> 15;
}
static float unit(uint32_t h) { return float(h >> 8) / 16777216.f; }

struct Cube {
    int n; std::vector<float> d;
    Cube(int n) : n(n), d(size_t(n) * n * n) {}
    float at(float x, float y, float z) const {
        x -= std::floor(x); y -= std::floor(y); z -= std::floor(z);
        x *= n; y *= n; z *= n;
        int i = int(x), j = int(y), k = int(z); float u = x - i, v = y - j, w = z - k;
        i %= n; j %= n; k %= n; int i1 = (i + 1) % n, j1 = (j + 1) % n, k1 = (k + 1) % n;
        auto g = [&](int a, int b, int c) { return d[(size_t(c) * n + b) * n + a]; };
        float a = g(i, j, k) + (g(i1, j, k) - g(i, j, k)) * u, b = g(i, j1, k) + (g(i1, j1, k) - g(i, j1, k)) * u;
        float c = g(i, j, k1) + (g(i1, j, k1) - g(i, j, k1)) * u, e = g(i, j1, k1) + (g(i1, j1, k1) - g(i, j1, k1)) * u;
        a += (b - a) * v; c += (e - c) * v; return a + (c - a) * w;
    }
};

static float worley(float x, float y, float z, int f, uint32_t s) {
    x *= f; y *= f; z *= f; int i = int(x), j = int(y), k = int(z); float m = 9;
    for (int c = -1; c < 2; ++c) for (int b = -1; b < 2; ++b) for (int a = -1; a < 2; ++a) {
        int p = i + a, q = j + b, r = k + c; uint32_t h = hash(uint32_t((p + f) % f), uint32_t((q + f) % f), uint32_t((r + f) % f), s);
        float dx = p + unit(h) - x, dy = q + unit(h * 7919u + 1) - y, dz = r + unit(h * 104729u + 2) - z;
        m = std::min(m, dx * dx + dy * dy + dz * dz);
    }
    return 1 - std::min(1.f, std::sqrt(m));
}

static float grad(int i, int j, int k, float x, float y, float z, uint32_t s) {
    uint32_t h = hash(uint32_t(i), uint32_t(j), uint32_t(k), s); float a = unit(h) * 6.2831853f, c = unit(h * 7919u + 1) * 2 - 1, r = std::sqrt(1 - c * c);
    return r * std::cos(a) * x + r * std::sin(a) * y + c * z;
}

static float perlin(float x, float y, float z, int f, uint32_t s) {
    x *= f; y *= f; z *= f; int i = int(x), j = int(y), k = int(z); float u = x - i, v = y - j, w = z - k;
    auto q = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    auto g = [&](int a, int b, int c) { return grad((i + a) % f, (j + b) % f, (k + c) % f, u - a, v - b, w - c, s); };
    float U = q(u), W = q(v), Z = q(w);
    auto l = [](float a, float b, float t) { return a + (b - a) * t; };
    return l(l(l(g(0, 0, 0), g(1, 0, 0), U), l(g(0, 1, 0), g(1, 1, 0), U), W), l(l(g(0, 0, 1), g(1, 0, 1), U), l(g(0, 1, 1), g(1, 1, 1), U), W), Z);
}

template <class F> static void spread(int n, F f) {
    std::vector<std::thread> t; int c = 5;
    for (int q = 0; q < c; ++q) t.emplace_back([=] { for (int i = q; i < n; i += c) f(i); });
    for (auto &x : t) x.join();
}

int main(int argc, char **argv) {
    const char *out = argv[1]; int W = atoi(argv[2]), H = atoi(argv[3]); uint32_t seed = uint32_t(atoi(argv[4]));
    float cover = atof(argv[5]), high = atof(argv[6]) * M_PI / 180, side = atof(argv[7]) * M_PI / 180, wide = atof(argv[8]), low = atof(argv[9]), top = atof(argv[10]), scale = argc > 11 ? atof(argv[11]) : 1; int aa = argc > 12 ? atoi(argv[12]) : 2;
    Cube shape(160), fine(64);
    spread(shape.n, [&](int k) {
        for (int j = 0; j < shape.n; ++j) for (int i = 0; i < shape.n; ++i) {
            float x = (i + .5f) / shape.n, y = (j + .5f) / shape.n, z = (k + .5f) / shape.n, p = 0, a = 1, t = 0;
            for (int o = 0, f = 4; o < 6; ++o, f *= 2, a *= .55f) { p += a * perlin(x, y, z, f, seed + o); t += a; }
            p = clamp(p / t * 1.35f + .5f);
            float w = worley(x, y, z, 6, seed + 20) * .60f + worley(x, y, z, 13, seed + 21) * .27f + worley(x, y, z, 27, seed + 22) * .13f;
            shape.d[(size_t(k) * shape.n + j) * shape.n + i] = clamp(remap(p, (1 - w) * .62f, 1, 0, 1));
        }
    });
    spread(fine.n, [&](int k) {
        for (int j = 0; j < fine.n; ++j) for (int i = 0; i < fine.n; ++i) {
            float x = (i + .5f) / fine.n, y = (j + .5f) / fine.n, z = (k + .5f) / fine.n;
            fine.d[(size_t(k) * fine.n + j) * fine.n + i] = worley(x, y, z, 4, seed + 30) * .60f + worley(x, y, z, 9, seed + 31) * .28f + worley(x, y, z, 18, seed + 32) * .12f;
        }
    });
    const float R = 6.371e6f, Z0 = 1250, Z1 = 4100;
    const V sun{std::sin(side) * std::cos(high), std::cos(side) * std::cos(high), std::sin(high)};
    auto alt = [&](V p) { return p.z + (p.x * p.x + p.y * p.y) / (2 * R); };
    auto weather = [&](float x, float y) {
        float s = 1 / (15500.f * scale), v = 0, a = 1, t = 0;
        x = x * s + 40 + seed * .37f; y = y * s + 40;
        for (int o = 0; o < 4; ++o, a *= .5f) { float f = float(1 << o) / 64; v += a * perlin(x * f - std::floor(x * f), y * f - std::floor(y * f), .37f, 64, seed + 50 + o); t += a; }
        return v / t;
    };
    auto density = [&](V p, bool full) {
        float h = (alt(p) - Z0) / (Z1 - Z0);
        if (h <= 0 || h >= 1) return 0.f;
        float w = weather(p.x, p.y), c = std::min(clamp(cover + w * 1.25f), .70f);
        if (c <= .01f) return 0.f;
        float tall = .22f + .78f * ease(.30f, .95f, c);
        float g = ease(0, .035f, h) * (1 - ease(tall * .55f, tall, h));
        if (g <= 0) return 0.f;
        float s = 1 / (6400.f * scale), b = shape.at(p.x * s, p.y * s, alt(p) * s * 1.05f) * g;
        float d = remap(b, 1 - c * .92f + .30f * std::pow(h / tall, 1.35f), 1, 0, 1);
        if (d <= 0) return 0.f;
        d = std::min(d, .74f);
        if (full) {
            float t = 1 / (930.f * scale), e = fine.at(p.x * t, p.y * t, alt(p) * t), m = h < .18f ? 1 - e + (e * 2 - 1) * h / .18f : e;
            d = remap(d, (1 - m) * .34f, 1, 0, 1);
            float q = 1 / (240.f * scale), r = fine.at(p.x * q + .3f, p.y * q, alt(p) * q);
            d = remap(d, (1 - r) * .11f, 1, 0, 1);
        }
        return std::max(0.f, d) * .075f;
    };
    auto hg = [](float c, float g) { return (1 - g * g) / (4 * float(M_PI) * std::pow(1 + g * g - 2 * g * c, 1.5f)); };
    std::vector<float> img(size_t(W) * H * 5);
    spread(H, [&](int j) {
        std::mt19937 rnd(uint32_t(j) * 977 + 5); std::uniform_real_distribution<float> U(0, 1);
        for (int i = 0; i < W; ++i) {
            float acc[5] = {0, 0, 0, 0, 0};
            for (int s = 0; s < aa * aa; ++s) {
                float lon = ((i + (s % aa + U(rnd)) / aa) / W - .5f) * wide * M_PI / 180, la = (top - (j + (s / aa + U(rnd)) / aa) / H * (top - low)) * M_PI / 180;
                if (la < .0012f) { acc[3] += 1; continue; }
                V d{std::sin(lon) * std::cos(la), std::cos(lon) * std::cos(la), std::sin(la)};
                auto hit = [&](float z) { float A = d.z * R; return -A + std::sqrt(A * A + 2 * R * z); };
                float t0 = hit(Z0), t1 = std::min(hit(Z1), 160000.f);
                if (t0 > 150000) { acc[3] += 1; continue; }
                float T = 1, L = 0, Amb = 0, dist = 0, wsum = 0, t = t0;
                float c = dot(d, sun), base = 45 * scale;
                t += base * U(rnd);
                while (t < t1 && T > .004f) {
                    float step = std::clamp(t * .0024f, base, 170.f); V p = d * t;
                    float q = density(p, false);
                    if (q <= 0) { t += step * 2.2f; continue; }
                    q = density(p, true);
                    if (q > 0) {
                        float tau = 0, u = 32 * scale, at = 0;
                        for (int k = 0; k < 9; ++k) { V z = p + sun * (at + u * .5f); tau += density(z, k < 5) * u; at += u; u *= 1.62f; }
                        float light = 0, a = 1, b = 1, g = 1;
                        for (int k = 0; k < 6; ++k) { light += b * (hg(c, .78f * g) * .72f + hg(c, -.22f * g) * .28f) * std::exp(-tau * a); a *= .42f; b *= .62f; g *= .55f; }
                        float h = clamp((alt(p) - Z0) / (Z1 - Z0)), up = 0;
                        for (int k = 1; k < 4; ++k) up += density(p + V{0, 0, 110.f * k * scale}, false) * 110 * scale;
                        float amb = std::exp(-up * .16f) * (.50f + .50f * h) + .16f * (1 - h);
                        float e = std::exp(-q * step), k = T * (1 - e);
                        L += k * light; Amb += k * amb; dist += k * t; wsum += k; T *= e;
                    }
                    t += step;
                }
                acc[0] += L; acc[1] += Amb; acc[2] += wsum > 0 ? dist : 0; acc[3] += T; acc[4] += wsum;
            }
            for (int k = 0; k < 5; ++k) img[(size_t(j) * W + i) * 5 + k] = acc[k] / (aa * aa);
        }
    });
    FILE *f = fopen(out, "wb"); fwrite(img.data(), 4, img.size(), f); fclose(f);
}
