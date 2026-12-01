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
// Output: a C header for iokit/Kernel/arm (stream, state table, VS, FS, addresses, the colour the FS writes).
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

using namespace hakios::metal;

static const uint64_t kVsVa = 0x40030000ull, kFsVa = 0x40031000ull, kTableVa = 0x40032000ull;

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : "SweetG12Stream.h";
    auto f = std::make_unique<FakeGpu>();
    Gpu gpu(std::move(f));
    std::string why;
    auto queue = CommandQueue::make(gpu, &why);
    TextureDesc td;
    td.format = PixelFormat::kRGBA8Unorm;
    td.width = 64;
    td.height = 64;
    td.usage = kTextureUsageRenderTarget | kTextureUsageRead;
    auto target = Texture::make(gpu, td, &why);
    if (!target) { fprintf(stderr, "texture: %s\n", why.c_str()); return 1; }
    const uint64_t targetVa = target->gpuAddress();
    fprintf(stderr, "target va 0x%llx\n", (unsigned long long)targetVa);
    if (targetVa != G12_TARGET_VA) { fprintf(stderr, "target va is not G12_TARGET_VA 0x%llx\n", (unsigned long long)G12_TARGET_VA); return 1; }

    Program p{kernels::tri_flat_vs_air, kernels::tri_flat_fs_air, Linkage{}, "tri_flat"};
    RenderPass pass;
    pass.color0 = target.get();
    Draw d;
    d.vertexCount = 3;
    d.viewport = Viewport{0, 0, 64.0, 64.0, 0, 1};
    render::Options o;
    o.gmem = false;            // sysmem: one pass straight into the target
    o.tailCcuFlush = false;    // the kernel appends its own flush + fence (0165's bit-31 form)
    o.tailDepthFlush = false;
    o.tailCacheFlush = false;
    std::vector<uint8_t> table(render::kTableBytes, 0xee);
    pm4::Stream stream;
    if (!render::encode(stream, p, pass, d, Bindings{}, Bindings{}, kVsVa, kFsVa, kTableVa, table.data(), &why, o)) {
        fprintf(stderr, "encode: %s\n", why.c_str());
        return 1;
    }
    std::vector<uint32_t> w = stream.words();

    // a618 per-chip values (freedreno_devices.py a618 magic; written and read back by G10)
    const std::map<uint32_t, uint32_t> a618 = {
        {0x9804, 0x0000001f}, {0x9805, 0x00000000}, {0xa0f8, 0x00000000}, {0xb600, 0x00108000},
        {0x8600, 0x00000880}, {0xae03, 0x00000430}, {0xae00, 0x00000000}, {0xbe04, 0x00080000},
        {0x9600, 0x00000000}, {0x0e12, 0x00000001}, {0x8e01, 0x00000001}, {0x8e04, 0x04100000},
        {0x8e07, 0x08000000},   // RB_CCU_CNTL: the sysmem value G10/G11's blits used on this chip
    };
    unsigned patched = 0, regs = 0, cmds = 0;
    std::vector<std::pair<uint32_t, uint32_t>> addrs;   // (word index, value) of words inside our GPU window
    for (size_t i = 0; i < w.size();) {
        pm4::Header h = pm4::decode(w[i]);
        if (h.kind == pm4::Header::kRegisters) {
            regs++;
            for (uint32_t k = 0; k < h.count; k++) {
                auto it = a618.find(h.reg + k);
                if (it != a618.end() && w[i + 1 + k] != it->second) {
                    fprintf(stderr, "a618: reg 0x%04x 0x%08x -> 0x%08x\n", h.reg + k, w[i + 1 + k], it->second);
                    w[i + 1 + k] = it->second;
                    patched++;
                }
            }
        } else if (h.kind == pm4::Header::kCommand) {
            cmds++;
        } else {
            fprintf(stderr, "word %zu 0x%08x: not a pkt4/pkt7 header\n", i, w[i]);
            return 1;
        }
        for (uint32_t k = 0; k < h.count; k++) {
            uint32_t v = w[i + 1 + k];
            if (v >= 0x40000000u && v < 0x40200000u) addrs.push_back({uint32_t(i + 1 + k), v});
            if (k + 1 < h.count && v != 0 && w[i + 2 + k] >= 1 && w[i + 2 + k] <= 0xff && (v & 0xfff) == 0 && v < 0x40000000u && v >= 0x10000u) {
                // a 64-bit address outside the window would show up as lo + small hi: report it
            }
        }
        i += 1 + h.count;
    }
    fprintf(stderr, "%zu words, %u register packets, %u commands, %u a618 values patched, %zu window addresses\n",
            w.size(), regs, cmds, patched, addrs.size());
    for (auto& a : addrs) fprintf(stderr, "  word %u = 0x%08x\n", a.first, a.second);

    FILE* o2 = fopen(out, "w");
    if (!o2) return 1;
    fprintf(o2, "/* Generated by tools/g12gen (hakios-metal render::encode, tri_flat VS/FS fixtures for gen 6, a618 magic\n"
                " * values substituted). One flat triangle into a 64x64 linear RGBA8Unorm target, sysmem. Do not edit. */\n");
    fprintf(o2, "#pragma once\n#define G12_VS_VA 0x%08llxu\n#define G12_FS_VA 0x%08llxu\n#define G12_TABLE_VA 0x%08llxu\n"
                "#define G12_TARGET_VA 0x%08llxu\n#define G12_TARGET_W 64u\n#define G12_TARGET_H 64u\n#define G12_TARGET_PITCH %uu\n",
            (unsigned long long)kVsVa, (unsigned long long)kFsVa, (unsigned long long)kTableVa, (unsigned long long)targetVa,
            unsigned(target->bytesPerRow()));
    auto arr = [&](const char* name, const uint32_t* v, size_t n) {
        fprintf(o2, "static const uint32_t %s[%zu] = {", name, n);
        for (size_t i = 0; i < n; i++) fprintf(o2, "%s0x%08x,", i % 8 ? " " : "\n\t", v[i]);
        fprintf(o2, "\n};\n");
    };
    arr("g12_stream", w.data(), w.size());
    arr("g12_table", reinterpret_cast<const uint32_t*>(table.data()), table.size() / 4);
    arr("g12_vs", p.vs.k.words, p.vs.k.numWords);
    arr("g12_fs", p.fs.k.words, p.fs.k.numWords);
    fclose(o2);
    fprintf(stderr, "wrote %s\n", out);
    return 0;
}
