#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <queue>
#include <vector>

int main(int, char **v) {
    const int n = std::atoi(v[3]), steps = std::atoi(v[5]);
    const float cell = float(std::atof(v[4])), dt = float(std::atof(v[6])), creep = float(std::atof(v[7])) * dt / (cell * cell);
    const std::size_t N = std::size_t(n) * n;
    std::vector<float> h(N), was(N), up(N), hard(N), talus(N), area(N), fill(N);
    std::ifstream in(v[1], std::ios::binary);
    for (auto *a : {&h, &up, &hard, &talus}) in.read(reinterpret_cast<char *>(a->data()), std::streamsize(N * 4));
    std::vector<int> to(N), order(N);
    std::vector<char> seen(N);
    const int dx[] = {1, 1, 0, -1, -1, -1, 0, 1}, dy[] = {0, 1, 1, 1, 0, -1, -1, -1};
    using Cell = std::pair<float, int>;
    for (int s = 0; s < steps; ++s) {
        std::priority_queue<Cell, std::vector<Cell>, std::greater<>> q;
        std::fill(seen.begin(), seen.end(), 0);
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            const int i = y * n + x;
            if (up[i] >= 0 && x && y && x < n - 1 && y < n - 1) continue;
            seen[i] = 2, to[i] = i, fill[i] = h[i], q.push({h[i], i});
        }
        std::size_t k = 0;
        while (!q.empty()) {
            const auto [e, i] = q.top();
            q.pop(), order[k++] = i;
            const int x = i % n, y = i / n;
            for (int d = 0; d < 8; ++d) {
                const int a = x + dx[d], b = y + dy[d];
                if (a < 0 || b < 0 || a >= n || b >= n) continue;
                const int j = b * n + a;
                if (seen[j]) continue;
                seen[j] = 1, fill[j] = std::max(h[j], e + 1e-3f), to[j] = i, q.push({fill[j], j});
            }
        }
        for (std::size_t j = 0; j < k; ++j) {
            const int i = order[j], x = i % n, y = i / n;
            area[i] = cell * cell;
            if (seen[i] == 2) continue;
            float best = 0;
            for (int d = 0; d < 8; ++d) {
                const int a = x + dx[d], b = y + dy[d];
                if (a < 0 || b < 0 || a >= n || b >= n) continue;
                const float g = (fill[i] - fill[b * n + a]) / (d & 1 ? 1.41421f : 1.f);
                if (g > best) best = g, to[i] = b * n + a;
            }
        }
        for (std::size_t j = k; j-- > 0;) if (to[order[j]] != order[j]) area[to[order[j]]] += area[order[j]];
        for (std::size_t j = 0; j < k; ++j) {
            const int i = order[j], r = to[i];
            if (r == i) continue;
            const float d = cell * ((i % n != r % n) && (i / n != r / n) ? 1.41421f : 1.f), f = hard[i] * dt * std::sqrt(area[i]) / d;
            h[i] = std::min((h[i] + up[i] * dt + f * h[r]) / (1 + f), h[r] + talus[i] * d);
        }
        const int turns = int(std::ceil(creep / .18f));
        for (int t = 0; t < turns; ++t) {
            was = h;
            for (int y = 1; y < n - 1; ++y) for (int x = 1; x < n - 1; ++x) {
                const int i = y * n + x;
                if (up[i] < 0) continue;
                h[i] += creep / turns * ((was[i - 1] + was[i + 1] + was[i - n] + was[i + n]) * .6667f + (was[i - n - 1] + was[i - n + 1] + was[i + n - 1] + was[i + n + 1]) * .1667f - was[i] * 3.3333f);
            }
        }
    }
    std::ofstream out(v[2], std::ios::binary);
    for (auto *a : {&h, &area}) out.write(reinterpret_cast<const char *>(a->data()), std::streamsize(N * 4));
}
