// g12gen: build the PM4 words of ONE flat triangle with hakios-metal's A6xx render encoder (render::encode, the
// encoder its render_test checks word by word), for the surya kernel's G12 step to replay on the Adreno 618.
//
// Built against a copy of hakios-metal (tools/g12gen/build.sh) whose FakeGpu hands out iovas from G12_TARGET_VA, so
// the render target's address in the stream is already the kernel's. The shader/table addresses are passed to
// encode() directly. Afterwards the A6xx "magic" registers that freedreno sets per chip are overwritten with the
// a618 values (the ones G10 wrote and read back), RB_CCU_CNTL gets the value G10/G11's sysmem blits used, and the
// encoder's own end-of-pass waits are left out: the kernel appends the flush + bit-31 CACHE_FLUSH_TS fence that this
// SQE is known to honour (0165).
//
// Three cases, each into its own 64x64 RGBA8 target (G12 flat triangle, G13 per-vertex colour quad, G14 a quad
// sampling a 4x4 texture of 16 distinct texels). Output: a C header for iokit/Kernel/arm (per case: stream, state
// table, VS, FS and their addresses; the texture's texels and address).
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "hakios-metal/a6xx.hpp"
#include "hakios-metal/fake_gpu.hpp"
#include "hakios-metal/gpu.hpp"
#include "hakios-metal/command.hpp"
#include "hakios-metal/pm4.hpp"
#include "hakios-metal/render.hpp"
#include "hakios-metal/texture.hpp"
#include "../tests/fixtures/tri_flat_vs_air.hpp"
#include "../tests/fixtures/tri_flat_fs_air.hpp"
#include "../tests/fixtures/tri_color_vs_air.hpp"
#include "../tests/fixtures/tri_color_fs_air.hpp"
#include "../tests/fixtures/tri_tex_fs_air.hpp"

using namespace hakios::metal;


static const std::map<uint32_t, uint32_t> kA618 = {
    // a618 per-chip values (freedreno_devices.py a618 magic; written and read back by G10)
    {0x9804, 0x0000001f}, {0x9805, 0x00000000}, {0xa0f8, 0x00000000}, {0xb600, 0x00108000},
    {0x8600, 0x00000880}, {0xae03, 0x00000430}, {0xae00, 0x00000000}, {0xbe04, 0x00080000},
    {0x9600, 0x00000000}, {0x0e12, 0x00000001}, {0x8e01, 0x00000001}, {0x8e04, 0x04100000},
    {0x8e07, 0x08000000},   // RB_CCU_CNTL: the sysmem value G10/G11's blits used on this chip
};

struct Case {
    const char* name;
    uint32_t kind;          // 0 flat, 1 colour, 2 texture
    uint64_t vs, fs, table;
    uint64_t target = 0;
    std::vector<uint32_t> stream, tableWords, vsWords, fsWords;
};

static bool patchA618(std::vector<uint32_t>& w, const char* name) {
    unsigned patched = 0, regs = 0, cmds = 0, addrs = 0;
    for (size_t i = 0; i < w.size();) {
        pm4::Header h = pm4::decode(w[i]);
        if (h.kind == pm4::Header::kRegisters) {
            regs++;
            for (uint32_t k = 0; k < h.count; k++) {
                auto it = kA618.find(h.reg + k);
                if (it != kA618.end() && w[i + 1 + k] != it->second) { w[i + 1 + k] = it->second; patched++; }
            }
        } else if (h.kind == pm4::Header::kCommand) {
            cmds++;
        } else {
            fprintf(stderr, "%s: word %zu 0x%08x: not a pkt4/pkt7 header\n", name, i, w[i]);
            return false;
        }
        for (uint32_t k = 0; k < h.count; k++) {
            uint32_t v = w[i + 1 + k];
            if (v >= 0x40000000u && v < 0x40200000u) { addrs++; fprintf(stderr, "  %s word %u = 0x%08x\n", name, unsigned(i + 1 + k), v); }
        }
        i += 1 + h.count;
    }
    fprintf(stderr, "%s: %zu words, %u register packets, %u commands, %u a618 values patched, %u window addresses\n",
            name, w.size(), regs, cmds, patched, addrs);
    return true;
}

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : "SweetG12Stream.h";
    auto f = std::make_unique<FakeGpu>();
    Gpu gpu(std::move(f));
    std::string why;
    auto queue = CommandQueue::make(gpu, &why);
    auto makeTex = [&](uint32_t w, uint32_t h, uint32_t usage) {
        TextureDesc td;
        td.format = PixelFormat::kRGBA8Unorm;
        td.width = w;
        td.height = h;
        td.usage = usage;
        auto t = Texture::make(gpu, td, &why);
        if (!t) { fprintf(stderr, "texture: %s\n", why.c_str()); exit(1); }
        return t;
    };
    // the fake hands out iovas from G12_TARGET_VA in 64 KiB steps, in this order
    auto t0 = makeTex(64, 64, kTextureUsageRenderTarget | kTextureUsageRead);
    auto t1 = makeTex(64, 64, kTextureUsageRenderTarget | kTextureUsageRead);
    auto t2 = makeTex(64, 64, kTextureUsageRenderTarget | kTextureUsageRead);
    auto src = makeTex(4, 4, kTextureUsageRead);
    // 16 distinct texels (RGBA8 bytes): R = 0x40 * column + 0x20, G = 0x40 * row + 0x20, B = 0x80 + 8 * (row * 4 + column), A = 255
    std::vector<uint32_t> texels(16);
    for (uint32_t y = 0; y < 4; y++)
        for (uint32_t x = 0; x < 4; x++)
            texels[y * 4 + x] = 0xff000000u | ((0x80u + 0x08u * (y * 4 + x)) << 16) | ((0x40u * y + 0x20u) << 8) | (0x40u * x + 0x20u);
    if (!src->replace(0, 0, 4, 4, texels.data(), 16, &why)) { fprintf(stderr, "replace: %s\n", why.c_str()); return 1; }
    Sampler smp;
    if (!makeSampler(SamplerDesc{}, &smp, &why)) { fprintf(stderr, "sampler: %s\n", why.c_str()); return 1; }

    Case cases[3] = {
        {"flat", 0, 0x40030000ull, 0x40031000ull, 0x40032000ull},
        {"colour", 1, 0x40034000ull, 0x40035000ull, 0x40036000ull},
        {"texture", 2, 0x40038000ull, 0x40039000ull, 0x4003a000ull},
    };
    Texture* targets[3] = {t0.get(), t1.get(), t2.get()};
    const Program programs[3] = {
        Program{kernels::tri_flat_vs_air, kernels::tri_flat_fs_air, Linkage{}, "tri_flat"},
        Program{kernels::tri_color_vs_air, kernels::tri_color_fs_air, Linkage{}, "tri_color"},
        Program{kernels::tri_color_vs_air, kernels::tri_tex_fs_air, Linkage{}, "tri_tex"},
    };
    for (int c = 0; c < 3; c++) {
        Case& k = cases[c];
        k.target = targets[c]->gpuAddress();
        if (k.target != G12_TARGET_VA + 0x10000ull * c) { fprintf(stderr, "%s: target va 0x%llx\n", k.name, (unsigned long long)k.target); return 1; }
        RenderPass pass;
        pass.color0 = targets[c];
        Draw d;
        d.vertexCount = c == 0 ? 3 : 6;
        d.viewport = Viewport{0, 0, 64.0, 64.0, 0, 1};
        Bindings fsb;
        if (k.kind == 2) { fsb.textures = {src.get()}; fsb.samplers = {&smp}; }
        render::Options o;
        o.gmem = false;            // sysmem: one pass straight into the target
        o.tailCcuFlush = false;    // the kernel appends its own flush + fence (0165's bit-31 form)
        o.tailDepthFlush = false;
        o.tailCacheFlush = false;
        std::vector<uint8_t> table(render::kTableBytes, 0xee);
        pm4::Stream stream;
        if (!render::encode(stream, programs[c], pass, d, Bindings{}, fsb, k.vs, k.fs, k.table, table.data(), &why, o)) {
            fprintf(stderr, "%s: encode: %s\n", k.name, why.c_str());
            return 1;
        }
        k.stream = stream.words();
        if (!patchA618(k.stream, k.name)) return 1;
        k.tableWords.assign(reinterpret_cast<const uint32_t*>(table.data()), reinterpret_cast<const uint32_t*>(table.data() + table.size()));
        k.vsWords.assign(programs[c].vs.k.words, programs[c].vs.k.words + programs[c].vs.k.numWords);
        k.fsWords.assign(programs[c].fs.k.words, programs[c].fs.k.words + programs[c].fs.k.numWords);
        for (uint32_t i = 0; i < k.tableWords.size(); i++)
            if (k.tableWords[i] >= 0x40000000u && k.tableWords[i] < 0x40200000u)
                fprintf(stderr, "  %s table word %u = 0x%08x\n", k.name, i, k.tableWords[i]);
    }
    const uint64_t srcVa = src->gpuAddress();
    const uint32_t srcPitch = uint32_t(src->bytesPerRow());
    std::vector<uint32_t> srcWords(4 * srcPitch / 4, 0);
    for (uint32_t y = 0; y < 4; y++) memcpy(&srcWords[y * srcPitch / 4], &texels[y * 4], 16);
    fprintf(stderr, "texture va 0x%llx pitch %u\n", (unsigned long long)srcVa, srcPitch);

    FILE* o2 = fopen(out, "w");
    if (!o2) return 1;
    fprintf(o2, "/* Generated by tools/g12gen (hakios-metal render::encode with its tri_flat / tri_color / tri_tex fixtures,\n"
                " * gen 6 ir3, a618 magic values substituted). Three 64x64 linear RGBA8Unorm targets, sysmem. Do not edit. */\n"
                "#pragma once\n#define G12_TARGET_W 64u\n#define G12_TARGET_H 64u\n#define G12_TARGET_PITCH %uu\n"
                "#define G12_TEX_VA 0x%08llxu\n#define G12_TEX_PITCH %uu\n#define G12_NCASES 3u\n",
            unsigned(t0->bytesPerRow()), (unsigned long long)srcVa, srcPitch);
    auto arr = [&](const std::string& name, const std::vector<uint32_t>& v) {
        fprintf(o2, "static const uint32_t %s[%zu] = {", name.c_str(), v.size());
        for (size_t i = 0; i < v.size(); i++) fprintf(o2, "%s0x%08x,", i % 8 ? " " : "\n\t", v[i]);
        fprintf(o2, "\n};\n");
    };
    for (int c = 0; c < 3; c++) {
        arr("g12_stream" + std::to_string(c), cases[c].stream);
        arr("g12_table" + std::to_string(c), cases[c].tableWords);
        arr("g12_vs" + std::to_string(c), cases[c].vsWords);
        arr("g12_fs" + std::to_string(c), cases[c].fsWords);
    }
    arr("g12_texwords", srcWords);
    arr("g12_texels", texels);
    fprintf(o2, "struct g12_case {\n\tconst char *name;\n\tuint32_t kind;\n\tconst uint32_t *stream; uint32_t nstream;\n"
                "\tconst uint32_t *table; uint32_t ntable;\n\tconst uint32_t *vs; uint32_t nvs;\n\tconst uint32_t *fs; uint32_t nfs;\n"
                "\tuint32_t vs_va, fs_va, table_va, target_va;\n};\n");
    fprintf(o2, "static const struct g12_case g12_cases[G12_NCASES] = {\n");
    for (int c = 0; c < 3; c++) {
        const Case& k = cases[c];
        fprintf(o2, "\t{ \"%s\", %u, g12_stream%d, %zuu, g12_table%d, %zuu, g12_vs%d, %zuu, g12_fs%d, %zuu, 0x%08llxu, 0x%08llxu, 0x%08llxu, 0x%08llxu },\n",
                k.name, k.kind, c, k.stream.size(), c, k.tableWords.size(), c, k.vsWords.size(), c, k.fsWords.size(),
                (unsigned long long)k.vs, (unsigned long long)k.fs, (unsigned long long)k.table, (unsigned long long)k.target);
    }
    fprintf(o2, "};\n");
    fclose(o2);
    fprintf(stderr, "wrote %s\n", out);
    return 0;
}
