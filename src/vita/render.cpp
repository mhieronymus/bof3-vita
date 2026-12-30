#include "render/render_backend.h"
#include "render/render_common.h"
#include "render/fb_grab.h"
#include "render/live_look.h"
#include "game/widescreen.h"
#include "game/cheats.h"
#include "game/config_pages.h"
#include "audio/sound_sdl.h"
#include "hook/log.h"
#include "os/os.h"
#include "os/own_stack.h"
#include "vita/options.h"
#include "vita/texture.h"
#include <vitaGL.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/power.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace render {
namespace {
// The shim supplies pre-transformed vertices. Undo the perspective divide
// for interpolation, and compensate for D3D's integer pixel centres.
constexpr char vertex[] = R"(
void main(float4 pos : POSITION, float4 diffuse : COLOR0, float4 specular : COLOR1,
          float2 uv : TEXCOORD0, uniform float4 view, uniform float snapStep,
          out float4 clip : POSITION, out float4 color : COLOR0,
          out float4 extra : COLOR1, out float2 coord : TEXCOORD0) {
    float w = pos.w > 0 ? 1.0 / pos.w : 1.0;
    float2 xy = pos.xy;
    if (snapStep > 0) xy = floor(xy * 0.5 + 0.5) * 2;
    clip = float4((xy + view.zw + 0.5) * view.xy + float2(-1,1), 0, 1) * w;
    color = diffuse.bgra;
    extra = specular.bgra;
    coord = uv;
})";
constexpr char fragment[] = R"(
float4 main(float4 color : COLOR0, float4 extra : COLOR1, float2 uv : TEXCOORD0,
            uniform sampler2D page : TEXUNIT0, uniform sampler2D grabA : TEXUNIT1,
            uniform sampler2D grabB : TEXUNIT2, uniform sampler2D plane : TEXUNIT3,
            uniform float4 flags, uniform float4 test, uniform float4 first,
            uniform float4 second, uniform float2 tile) : COLOR {
    float4 t = tex2D(page, uv);
    if (test.z > 0) {
        float2 p = fmod(uv * 256, tile);
        float2 a = p + first.xy;
        float2 b = p + second.xy;
        if (first.z > 0 && all(a >= -0.5) && all(a < first.zw + 0.5)) {
            t = tex2D(grabA, a / first.zw);
            t.a = any(t.rgb > 0) ? 1 : 0;
        } else if (second.z > 0 && all(b >= -0.5) && all(b < second.zw + 0.5)) {
            t = tex2D(grabB, b / second.zw);
            t.a = any(t.rgb > 0) ? 1 : 0;
        }
    }
    if (flags.x > 0 && t.a < 0.5) discard;
    color.rgb *= t.rgb;
    if (flags.y > 0) color.a *= t.a;
    if (flags.z > 0) color.rgb += extra.rgb;
    if (test.x < 8) {
        float a = floor(saturate(color.a) * 255 + 0.5);
        float r = test.y;
        if (test.x == 1 || (test.x == 2 && a >= r) || (test.x == 3 && a != r) ||
            (test.x == 4 && a > r) || (test.x == 5 && a <= r) ||
            (test.x == 6 && a == r) || (test.x == 7 && a < r)) discard;
    }
    if (flags.w != 0) {
        bool blend = tex2D(plane, uv).a > 0.5 || t.a < 0.5;
        if ((flags.w > 0 && !blend) || (flags.w < 0 && blend)) discard;
        if (!blend) color.a = flags.y > 0 ? t.a : 1;
    }
    return color;
})";

// Keep framebuffer feedback, the STP mask, and general D3D comparisons out
// of the hot path. The SGX pays for texture reads in both arms of a branch.
constexpr char ordinary[] = R"(
half4 main(half4 color : COLOR0, half4 extra : COLOR1, float2 uv : TEXCOORD0,
           uniform sampler2D page : TEXUNIT0, uniform float4 flags) : COLOR {
    half4 texel = tex2D(page, uv);
    half alpha = color.a * lerp(1.0h, texel.a, (half)flags.y);
    if (texel.a < flags.x || alpha < flags.w) discard;
    return half4(color.rgb * texel.rgb + extra.rgb * (half)flags.z, alpha);
})";
// Like the SDL GPU backend's SRCALPHA path, use coverage in place of
// primitive alpha for non-blending texels. The mask is point-sampled.
constexpr char masked[] = R"(
half4 main(half4 color : COLOR0, half4 extra : COLOR1, float2 uv : TEXCOORD0,
           uniform sampler2D page : TEXUNIT0, uniform sampler2D plane : TEXUNIT1,
           uniform float4 flags, uniform float mode) : COLOR {
    half4 t = tex2D(page, uv);
    half cover = lerp(1.0h, t.a, (half)flags.y);
    half alpha = color.a * cover;
    bool blend = tex2D(plane, uv).a > 0.5h;
    if (t.a < flags.x || alpha < flags.w) discard;
    half3 rgb = color.rgb * t.rgb + extra.rgb * (half)flags.z;
    if (mode == 0) return half4(rgb, blend ? alpha : cover);
    // Additive pairs use ONE, INVSRCALPHA. The source supplies the
    // covered colour and the complement of the destination factor.
    half scale = blend ? (mode == 1 ? 1.0h : alpha) : cover;
    return half4(saturate(rgb) * scale, blend ? 0.0h : cover);
})";
constexpr char blit[] = R"(
half4 main(half4 color : COLOR0, half4 extra : COLOR1, float2 uv : TEXCOORD0,
           uniform sampler2D page : TEXUNIT0) : COLOR {
    return tex2D(page, uv) * color;
})";
constexpr char antialias[] = R"(
half4 main(half4 color : COLOR0, half4 extra : COLOR1, float2 uv : TEXCOORD0,
           uniform sampler2D page : TEXUNIT0) : COLOR {
    float2 d = float2(0.25/960, 0.25/544);
    return (tex2D(page, uv + d) + tex2D(page, uv - d)) * 0.5h;
})";

struct Texture {
    GLuint id = 0, plane = 0;
    U w = 0, h = 0;
};
Texture white, movie, grabs[fb_grab::kSlots];
Texture scene, font;
struct Shader {
    GLuint id;
    GLint view, snap, flags, test, first, second, tile, mode;
};
Shader full, basic, mask, copy, aaCopy;
GLuint program, framebuffer;
float transform[4];
bool quantize;
vita::OutputClock pacing;
struct Stats {
    std::uint64_t start = 0;
    unsigned logic = 0, game = 0, out = 0;
    unsigned gameFps = 0, outFps = 0, percent = 0;
    unsigned draws = 0, uploads = 0, renderUs = 0, slow = 0, masks = 0, swapUs = 0;
    void tick() {
        auto now = bof3::os::Counter();
        if (!start) start = now;
        if (now - start >= 1000000) {
            double hz = 1000000.0 / (now - start);
            gameFps = std::lround(game * hz);
            outFps = std::lround(out * hz);
            percent = std::lround(logic * hz * 100 / 30);
            if (out) bof3::Log("Vita: game %u out %u speed %u%%; renderer %u us, %u draws, %u uploads, %u full, %u masks, swap %u us",
                               gameFps, outFps, percent, renderUs/out, draws/out, uploads/out, slow/out, masks/out, swapUs/out);
            slow = masks = swapUs = 0;
            draws = uploads = renderUs = 0;
            logic = game = out = 0;
            start = now;
        }
        ++logic;
    }
} stats;
U pad, pending = ~0u;
void (*rescale)(U);
PictureRect rect;
bof3::os::OwnStack stack{{256 * 1024, 1024 * 1024, false, false}};

template<class Fn> void OnStack(Fn fn) {
    auto result = stack.Run([](void* p) {
        FpuGuard guard;
        (*static_cast<Fn*>(p))();
    }, &fn);
    if (result != bof3::os::OwnStackResult::Done)
        bof3::Fatal("Vita renderer: %s", bof3::os::OwnStackFailure(result));
}

void Bind(GLuint id, unsigned unit, bool point) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, point ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, point ? GL_NEAREST : GL_LINEAR);
}
void Upload(Texture& t, U w, U h, const void* bgra, const unsigned char* plane = nullptr) {
    ++stats.uploads;
    auto put = [&](GLuint& id, GLenum format, const void* pixels) {
        if (!id) glGenTextures(1, &id);
        Bind(id, 0, true);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, pixels);
    };
    put(t.id, GL_BGRA, bgra);
    if (plane) put(t.plane, GL_ALPHA, plane);
    else if (t.plane) { glDeleteTextures(1, &t.plane); t.plane = 0; }
    t.w = w;
    t.h = h;
}
void Compile(Shader& p, const char* source) {
    program = p.id = glCreateProgram();
    auto attach = [&](GLenum type, const char* text) {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &text, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char msg[512]{};
            glGetShaderInfoLog(shader, sizeof msg, nullptr, msg);
            bof3::Fatal("Vita shader failed. Check libshacccg.suprx. %s", msg);
        }
        glAttachShader(program, shader);
    };
    attach(GL_CG_VERTEX_SHADER_EXT, vertex);
    attach(GL_CG_FRAGMENT_SHADER_EXT, source);
    const char* names[] = {"pos", "diffuse", "specular", "uv"};
    for (U i = 0; i < 4; ++i) glBindAttribLocation(program, i, names[i]);
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) bof3::Fatal("Cannot link Vita graphics shaders");
    glUseProgram(program);
    // TEXUNIT semantics assign GXM resources. vitaGL's sampler uniforms
    // independently select which GL texture unit feeds each resource.
    const char* samplers[] = {"page", "grabA", "grabB", "plane"};
    for (U i = 0; i < (&p == &full ? std::size(samplers) : 1); ++i) {
        const auto loc = glGetUniformLocation(program, samplers[i]);
        if (loc == -1) bof3::Fatal("Missing Vita shader sampler %s", samplers[i]);
        glUniform1i(loc, i);
    }
    p.view = glGetUniformLocation(program, "view");
    p.snap = glGetUniformLocation(program, "snapStep");
    p.flags = glGetUniformLocation(program, "flags");
    if (&p == &mask) {
        p.mode = glGetUniformLocation(program, "mode");
        glUniform1i(glGetUniformLocation(program, "plane"), 1);
    }
    if (&p == &full) {
        p.test = glGetUniformLocation(program, "test");
        p.first = glGetUniformLocation(program, "first");
        p.second = glGetUniformLocation(program, "second");
        p.tile = glGetUniformLocation(program, "tile");
    }
}
void Init() {
    if (full.id) return;
    bof3::Log("Vita: starting vitaGL at %llu us", (unsigned long long)bof3::os::Counter());
    vglSetCircularPoolSize(12 << 20);
    vglInitWithCustomSizes(0, 960, 544, 24 << 20, 64 << 20, 0, 0, SCE_GXM_MULTISAMPLE_NONE);
    vglWaitVblankStart(GL_FALSE);
    Compile(full, fragment);
    Compile(basic, ordinary);
    Compile(mask, masked);
    Compile(aaCopy, antialias);
    Compile(copy, blit);
    for (U i = 0; i < 4; ++i) glEnableVertexAttribArray(i);
    U pixel = ~0u;
    Upload(white, 1, 1, &pixel);
    Upload(scene, 960, 544, nullptr);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene.id, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        bof3::Fatal("Cannot create the Vita render target");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    bof3::Log("Vita: graphics ready; CPU %d bus %d GPU %d crossbar %d MHz",
              scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
              scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
}
void Begin(PictureRect r, float width, float height, float dx, float dy) {
    rect = r;
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(r.x, 544 - r.y - r.h, r.w, r.h);
    if (r.w != 960 || r.h != 544) {
        glScissor(r.x, 544 - r.y - r.h, r.w, r.h);
        glEnable(GL_SCISSOR_TEST);
    }
    transform[0] = 2 / width;
    transform[1] = -2 / height;
    transform[2] = dx;
    transform[3] = dy;
    quantize = false;
    // Invalidate the cached transform even when the shader stays bound.
    program = 0;
}
void UploadSurface(Texture& t, const Surface* s, const unsigned char* pixels, bool keyed, U key) {
    if (s->bpp == 16 && s->pf_rmask == 0x7c00 && s->pf_gmask == 0x3e0 && s->pf_bmask == 31 &&
        (!s->pf_amask || s->pf_amask == 0x8000)) {
        static std::vector<std::uint32_t> bgra;
        static std::vector<unsigned char> bits;
        const bool stp = s->pf_amask && StpTexels();
        const U size = s->width * s->height;
        if (bgra.size() < size) bgra.resize(size);
        if (stp && bits.size() < size) bits.resize(size);
        using namespace vita;
        const auto row = stp ? (keyed ? expand555<true,true,true> : expand555<true,true,false>) :
            s->pf_amask ? (keyed ? expand555<true,false,true> : expand555<true,false,false>) :
                          (keyed ? expand555<false,false,true> : expand555<false,false,false>);
        for (U y = 0; y < s->height; ++y)
            row(pixels + y*s->pitch, s->width, key, bgra.data() + y*s->width,
                stp ? bits.data() + y*s->width : nullptr);
        Upload(t, s->width, s->height, bgra.data(), stp ? bits.data() : nullptr);
        return;
    }
    auto c = Convert(s, pixels, keyed, key);
    if (c.stp) {
        static std::vector<unsigned char> bits;
        bits.resize(s->width * s->height);
        for (U i = 0; i < bits.size(); ++i)
            bits[i] = c.stp[i] || !c.bgra[i*4+3] ? 255 : 0;
        Upload(t, s->width, s->height, c.bgra, bits.data());
    } else Upload(t, s->width, s->height, c.bgra);
}
Texture& Resolve(TexVersion* v) {
    if (!v) return white;
    auto* s = v->surface;
    if (!s->gpu) s->gpu = new Texture;
    auto& t = *static_cast<Texture*>(s->gpu);
    if (!t.id || t.w != s->width || t.h != s->height ||
        (v->pixels ? s->gpu_serial != v->serial : s->dirty)) {
        UploadSurface(t, s, v->pixels ? v->pixels : s->pixels,
                      v->pixels ? v->has_color_key : s->has_color_key,
                      v->pixels ? v->color_key : s->color_key);
        s->gpu_serial = v->serial;
        s->dirty = v->pixels && s->pixels;
    }
    return t;
}
GLenum Factor(U v) {
    constexpr GLenum factors[] = {0, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR,
        GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA,
        GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE};
    if (!v || v >= std::size(factors)) bof3::Fatal("Unknown blend factor %u", v);
    return factors[v];
}
void Draw(const Vertex* v, U count, const PipeState& s, Texture& t, bool smooth = false) {
    bool split = t.plane && StpBlend() && s.blend_enable && !s.grab_slot && !s.grab_slot2 &&
                 StpFactors(s.src_blend, s.dst_blend);
    // Fully opaque SRCALPHA draws produce the same result on either
    // side of the mask. Submit those triangles only once.
    const unsigned compare = s.alpha_test ? s.alpha_func : 8;
    const bool simple = !s.grab_slot && !s.grab_slot2 && (compare == 5 || compare == 8);
    const bool over = s.src_blend == 5 && s.dst_blend == 6;
    if (split && simple && over &&
        std::all_of(v, v+count, [](const Vertex& a){ return (a.diffuse >> 24) == 255; })) split = false;
    const bool additive = s.dst_blend == 2 && (s.src_blend == 2 || s.src_blend == 5);
    const bool single = simple && split && (over || additive);
    if (single) split = false;
    Shader& p = smooth ? aaCopy : (&t == &scene || &t == &movie || &t == &font) ? copy :
                single ? mask : simple && !split ? basic : full;
    if (program != p.id) {
        program = p.id;
        glUseProgram(program);
        glUniform4f(p.view,transform[0],transform[1],transform[2],transform[3]);
    }
    glUniform1f(p.snap,quantize);
    if (&p == &full) {
        auto grab = [&](U slot, U unit, GLint param, const float* off, const float* size) {
            bool valid = slot && slot <= std::size(grabs) && grabs[slot - 1].id;
            Bind(valid ? grabs[slot - 1].id : white.id, unit, s.point_filter);
            glUniform4f(param, off[0], off[1], valid ? size[0] : 0, valid ? size[1] : 0);
            return valid;
        };
        bool grabbed = grab(s.grab_slot, 1, p.first, s.grab_off, s.grab_size);
        grabbed |= grab(s.grab_slot2, 2, p.second, s.grab_off2, s.grab_size2);
        glUniform2f(p.tile, grabbed ? s.grab_tile[0] : 1, grabbed ? s.grab_tile[1] : 1);
        Bind(t.plane ? t.plane : white.id, 3, true);
        glUniform4f(p.test, compare, s.alpha_ref, grabbed, 0);
    } else if (&p == &basic || single) {
        if (single) {
            Bind(t.plane, 1, true);
            glUniform1f(p.mode, over ? 0 : s.src_blend == 2 ? 1 : 2);
        }
        glUniform4f(p.flags, s.color_key ? 0.5f : 0, s.alpha_modulate, s.specular,
                    compare == 5 ? (s.alpha_ref + 0.5f)/255 : 0);
    }
    Bind(t.id, 0, s.point_filter);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), &v->x);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), &v->diffuse);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), &v->specular);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), &v->u);
    const GLenum mode = s.topology == 0 ? GL_TRIANGLES : s.topology == 1 ? GL_LINES : GL_POINTS;
    auto issue = [&](int pass) {
        ++stats.draws;
        stats.slow += &p == &full;
        stats.masks += single;
        if (&p == &full) glUniform4f(p.flags, s.color_key, s.alpha_modulate, s.specular, pass);
        glDrawArrays(mode, 0, count);
    };
    if (split) {
        glDisable(GL_BLEND);
        issue(-1);
    }
    if (s.blend_enable) {
        glEnable(GL_BLEND);
        if (single && additive) glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
        else glBlendFuncSeparate(Factor(s.src_blend), Factor(s.dst_blend), GL_ONE, GL_ZERO);
    } else glDisable(GL_BLEND);
    issue(split ? 1 : 0);
}
std::vector<U> Read(int x, int y, int w, int h) {
    std::vector<U> pixels(w * h);
    int l = std::max(x, 0), r = std::min(x + w, 960);
    int top = std::max(y, 0), bottom = std::min(y + h, 544);
    if (r > l && bottom > top) {
        std::vector<U> tmp((r - l) * (bottom - top));
        glReadPixels(l, 544 - bottom, r - l, bottom - top, GL_BGRA, GL_UNSIGNED_BYTE, tmp.data());
        for (int i = top; i < bottom; ++i)
            std::copy_n(tmp.data() + (bottom - 1 - i) * (r - l), r - l, pixels.data() + (i - y) * w + l - x);
    }
    return pixels;
}
void Capture(const Command& c) {
    if (c.grab_slot >= std::size(grabs)) bof3::Fatal("Invalid grab slot");
    float sx = float(rect.w) * 2 / TargetWidth(), sy = float(rect.h) * 2 / TargetHeight();
    int w = std::max(1, int(std::round(c.grab_w * sx))), h = std::max(1, int(std::round(c.grab_h * sy)));
    auto pixels = Read(int(rect.x) + std::lround((c.grab_x + int(pad)) * sx),
                       int(rect.y) + std::lround((c.grab_y + int(vita::rows(pad))) * sy), w, h);
    Upload(grabs[c.grab_slot], w, h, pixels.data());
}
void Quad(std::vector<Vertex>& list, float x, float y, float w, float h, U color,
          float u = 0, float v = 0, float du = 1, float dv = 1) {
    Vertex a{x,y,0,1,color,0,u,v}, b{x+w,y,0,1,color,0,u+du,v};
    Vertex c{x+w,y+h,0,1,color,0,u+du,v+dv}, d{x,y+h,0,1,color,0,u,v+dv};
    list.insert(list.end(), {a,b,c,a,c,d});
}

// Five columns per glyph, low bit at the top. One atlas and one draw for
// the whole overlay, so the cost doesn't grow with the number of labels.
constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%:-<>/";
constexpr unsigned char columns[][5] = {
    {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
    {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
    {65,65,127,65,65},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
    {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
    {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
    {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
    {3,4,120,4,3},{97,81,73,69,67},{62,81,73,69,62},{0,66,127,64,0},
    {98,81,73,73,70},{34,65,73,73,54},{24,20,18,127,16},{39,69,69,69,57},
    {62,73,73,73,50},{1,113,9,5,3},{54,73,73,73,54},{38,73,73,73,62},
    {35,19,8,100,98},{0,0,54,0,0},{8,8,8,8,8},{8,20,34,65,0},{0,65,34,20,8},{32,16,8,4,2}
};
static_assert(sizeof alphabet == std::size(columns) + 1);
vita::Option* const rows[] = {nullptr, &vita::resolution, &vita::output, &vita::fps,
    &vita::steady, &vita::aa, &vita::fast, &vita::battle, &vita::encounters, nullptr, nullptr};
void Overlay(bool menu, unsigned row = 0, unsigned mode = 0, unsigned exp = 0, unsigned zenny = 0) {
    if (!font.id) {
        U pixels[256 * 8]{};
        for (U i=0; i<std::size(columns); ++i)
            for (U x=0; x<5; ++x)
                for (U y=0; y<7; ++y)
                    if (columns[i][x] & (1u<<y)) pixels[y*256+i*6+x] = ~0u;
        pixels[255] = ~0u;
        Upload(font, 256, 8, pixels);
    }
    static std::vector<Vertex> letters;
    letters.clear();
    auto panel = [&](int x, int y, int w, int h, U color) {
        Quad(letters,x,y,w,h,color,255.5f/256,0.5f/8,0,0);
    };
    auto text = [&](int x, int y, const char* s, U color = 0xffeffbff, int scale = 2) {
        for (; *s; ++s, x += 6*scale) {
            const char* p = std::strchr(alphabet, *s >= 'a' && *s <= 'z' ? *s-32 : *s);
            if (p) Quad(letters,x,y,5*scale,7*scale,color,(p-alphabet)*6.f/256,0,5.f/256,7.f/8);
        }
    };
    char line[96];
    constexpr U gold = 0xffffce72, teal = 0xff63e5df;
    if (menu) {
        panel(108,20,744,504,0xff10263d);
        panel(108,20,744,4,teal);
        text(146,46,"BREATH OF FIRE III",gold,3);
        text(671,51,"VITA OPTIONS",teal);
        const char* shapes[] = {"4:3", "16:9", "VITA"};
        for (unsigned i=0; i<std::size(rows); ++i) {
            int y = 96 + 32*i;
            if (i == row) panel(132,y-8,696,30,0xff205e74);
            auto* o = rows[i];
            text(150,y,o ? o->label : !i ? "SCREEN" : i==9 ? "EXP" : "ZENNY",i==row ? gold : ~0u);
            if (o || !i) std::snprintf(line,sizeof line,"< %s >", o ? o->choices[o->index] : shapes[mode]);
            else std::snprintf(line,sizeof line,"< %uX >", i==9 ? exp : zenny);
            text(810-12*std::strlen(line),y,line,teal);
        }
        text(150,454,rows[row] ? rows[row]->help : row ? "SET THE REWARD PER BATTLE" : "CHOOSE HOW MUCH OF THE MAP TO SHOW",gold);
        text(150,488,"TRIANGLE: DEFAULTS      CROSS / CIRCLE: SAVE AND PLAY");
    } else {
        bool detail = vita::fps.value() == 2;
        std::snprintf(line,sizeof line,"GAME %u  OUT %u  %u%%  %uX",stats.gameFps,stats.outFps,stats.percent,vita::activeSpeed);
        panel(6,6,detail ? 460 : 354,detail ? 50 : 28,0xd8091726);
        text(14,13,line,teal);
        if (detail) {
            std::snprintf(line,sizeof line,"%uX  %uX%u  AUDIO QUEUE %u MS",vita::resolution.value(),
                          TargetWidth()*vita::resolution.value()/2,TargetHeight()*vita::resolution.value()/2,bof3::VitaAudioQueueMs());
            text(14,35,line);
        }
    }
    PipeState state{};
    state.point_filter = state.alpha_modulate = state.blend_enable = true;
    state.src_blend = 5;
    state.dst_blend = 6;
    Draw(letters.data(), letters.size(), state, font);
}

void Show(Frame& frame, bool mid) {
    OnStack([&] {
        // Keep the 30 Hz display workload during fast forward. Logic, input
        // and audio still run every tick. Grabs must survive into later frames.
        static unsigned skip;
        if (!mid) ++stats.game;
        const unsigned rate = vita::activeSpeed > 1 ? 0 : vita::output.value();
        // Interpolated modes are already scheduled by the 30 Hz game loop.
        // A second time gate can drop the next real frame after a late midpoint.
        bool due = pacing.present(bof3::os::Counter(), rate > 30 ? 0 : rate);
        if (skip && vita::activeSpeed > 1 && pending == ~0u) {
            --skip;
            due = false;
        } else skip = vita::activeSpeed - 1;
        if (!due && pending == ~0u) {
            if (mid) return;
            bool capture = false;
            for (U i = 0; i < frame.n_commands; ++i)
                if (frame.commands[i].kind == Cmd::kGrab) { capture = true; break; }
            if (!capture) {
                SweepReleased();
                return;
            }
        }
        // The game records coordinates at 2x in every mode. Only the raster
        // grid changes. The FBO has a bottom-left origin, like GL readback.
        const auto start = bof3::os::Counter();
        const U divisor = 2 / vita::resolution.value();
        const U w = TargetWidth() / divisor, h = TargetHeight() / divisor;
        auto box = PresentRect(960, 544, TargetWidth(), TargetHeight(), false);
        // Native resolution with no final filter can go straight to the
        // display surface. Avoid writing and sampling another full screen.
        const bool direct = due && w == 960 && h == 544 && !vita::aa.value();
        glBindFramebuffer(GL_FRAMEBUFFER, direct ? 0 : framebuffer);
        Begin({0,544-h,w,h}, TargetWidth(), TargetHeight(), pad * 2, vita::rows(pad) * 2);
        for (U i = 0; i < frame.n_commands; ++i) {
            const auto& c = frame.commands[i];
            if (c.kind == Cmd::kClear) {
                glClearColor(((c.color >> 16) & 255) / 255.f, ((c.color >> 8) & 255) / 255.f,
                             (c.color & 255) / 255.f, 1);
                glClear(GL_COLOR_BUFFER_BIT);
            } else if (c.kind == Cmd::kGrab) Capture(c);
            else if (c.count) {
                U count = c.count;
                while (i + 1 < frame.n_commands) {
                    const auto& next = frame.commands[i+1];
                    if (next.kind != Cmd::kDraw || next.first != c.first + count ||
                        count + next.count > 65532 || !SameState(c.state, next.state)) break;
                    count += next.count;
                    ++i;
                }
                // GTE projection already retains the fractions on PC. Only
                // quantize perspective geometry in the PS1-style mode.
                const auto* v = frame.vertices + c.first;
                quantize = !vita::steady.value() && c.state.texture && v->rhw != 0.1f && v->rhw != 1.f;
                Draw(v, count, c.state, Resolve(c.state.texture));
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (due && !direct) {
            Begin({0,0,960,544}, 960, 544, -0.5f, -0.5f);
            static std::vector<Vertex> image;
            image.clear();
            Quad(image, box.x, box.y, box.w, box.h, ~0u, 0, h/544.f, w/960.f, -float(h)/544);
            PipeState state{};
            state.point_filter = !vita::aa.value();
            Draw(image.data(), 6, state, scene, vita::aa.value());
        }
        if (due) {
            if (direct) {
                transform[2] = transform[3] = -0.5f;
                quantize = false;
                program = 0;
            }
            ++stats.out;
            if (vita::fps.value()) Overlay(false);
            const auto swap = bof3::os::Counter();
            vglSwapBuffers(GL_FALSE);
            stats.swapUs += bof3::os::Counter() - swap;
        }
        stats.renderUs += bof3::os::Counter() - start;
        if (mid) return;
        SweepReleased();
        if (pending != ~0u) {
            pad = pending;
            pending = ~0u;
            if (rescale) rescale(2);
        }
    });
}
} // namespace

Api ApiWanted() { return Api::kVitaGl; }
const char* ApiName(Api) { return "vitaGL"; }
Present PresentAsked() { return Present::kImmediate; }
const char* PresentName(Present) { return "immediate"; }
U TargetScale() { return 2; }
U TargetWidth() { return (320 + pad * 2) * 2; }
U TargetHeight() { return (240 + vita::rows(pad) * 2) * 2; }
void RequestScale(U k) {
    if (k != 2) bof3::Log("Vita: fixed 2x scale (requested %u)", k);
}
void RequestPad(U p) { pending = p; }
void SetRescaleHook(void (*fn)(U)) { rescale = fn; }
void InitBackend(const Options& opt) {
    pad = opt.pad_x;
    OnStack(Init);
    live::Started(opt.point_filter, false);
    SetPresentHook([](Frame& frame) { Show(frame, false); });
    SetInBetweenHook([](Frame& frame) { Show(frame, true); });
}
void SweepReleased() {
    U n;
    auto all = AllSurfaces(&n);
    for (U i = 0; i < n; ++i) {
        auto* s = all[i];
        if (s->refs || !s->gpu) continue;
        auto* t = static_cast<Texture*>(s->gpu);
        glDeleteTextures(1, &t->id);
        if (t->plane) glDeleteTextures(1, &t->plane);
        delete t;
        s->gpu = nullptr;
    }
}
bool SaveFrame(const wchar_t* path) {
    if (!full.id) return false;
    bool ok = false;
    OnStack([&] {
        auto p = Read(0, 0, 960, 544);
        ok = WriteBmp(path, reinterpret_cast<unsigned char*>(p.data()), 960, 544, 3840);
    });
    return ok;
}
bool MoviesByRenderer() { return true; }
void InitMovieRenderer() {
    OnStack([] {
        Init();
        // Starting the first scene also waits for the vitaGL splash.
        Begin({0,0,960,544}, 960, 544, -0.5f, -0.5f);
        vglSwapBuffers(GL_FALSE);
    });
}
bool PresentMovie(const MoviePicture& m) {
    bool ok = true;
    static unsigned frames;
    if (!frames++) bof3::Log("Vita: first decoded movie frame, %u x %u", m.width, m.height);
    OnStack([&] {
        Init();
        Begin({0,0,960,544}, 960, 544, -0.5f, -0.5f);
        Upload(movie, m.width, m.height, m.pixels);
        float l = m.left, r = l + m.dest_w, t = m.top, b = t + m.dest_h;
        const Vertex v[] = {{l,t,0,1,~0u,0,0,0},{r,t,0,1,~0u,0,1,0},{r,b,0,1,~0u,0,1,1},
                            {l,t,0,1,~0u,0,0,0},{r,b,0,1,~0u,0,1,1},{l,b,0,1,~0u,0,0,1}};
        PipeState s{};
        s.point_filter = m.whole;
        Draw(v, 6, s, movie);
        if (m.shot) {
            auto p = Read(0,0,960,544);
            ok = WriteBmp(m.shot, reinterpret_cast<unsigned char*>(p.data()), 960, 544, 3840);
        }
        vglSwapBuffers(GL_FALSE);
    });
    return ok;
}
} // namespace render

void vita::Tick(unsigned speed) {
    activeSpeed = speed;
    render::stats.tick();
}

bool vita::PauseMenu() {
    using namespace render;
    constexpr unsigned chord = SCE_CTRL_START | SCE_CTRL_SELECT;
    SceCtrlData padState{};
    auto pressed = [&] {
        return padState.ry < 48 || (padState.buttons & chord) == chord;
    };
    if (!full.id || sceCtrlPeekBufferPositive(0,&padState,1) <= 0 || !pressed() || Widescreen_SetRefused()) return false;
    bof3::VitaPauseAudio(true);
    unsigned row = 0, mode = Widescreen_Mode();
    unsigned exp = Cheats_Value(Cheat::Exp), zenny = Cheats_Value(Cheat::Zenny);
    unsigned last = padState.buttons;
    bool leaving = false, draw = true;
    constexpr unsigned n = std::size(render::rows);
    while (true) {
        if (draw) OnStack([&] {
            Begin({0,0,960,544},960,544,-0.5f,-0.5f);
            Overlay(true,row,mode,exp,zenny);
            vglSwapBuffers(GL_FALSE);
        });
        draw = false;
        sceDisplayWaitVblankStart();
        SDL_PumpEvents();
        if (sceCtrlPeekBufferPositive(0,&padState,1) <= 0) continue;
        unsigned b = padState.buttons & ~last;
        last = padState.buttons;
        if (b & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE)) leaving = true;
        if (leaving) {
            if (!pressed() && !(last & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | chord))) break;
            continue;
        }
        if (!b) continue;
        draw = true;
        if (b & SCE_CTRL_TRIANGLE) {
            for (auto* opt : settings) opt->index = opt->initial;
            mode = 2;
            if (!Cheats_Refused(Cheat::Exp)) exp = 1;
            if (!Cheats_Refused(Cheat::Zenny)) zenny = 1;
        } else if (b & SCE_CTRL_UP) row = (row+n-1)%n;
        else if (b & SCE_CTRL_DOWN) row = (row+1)%n;
        else if (b & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) {
            int dir = b & SCE_CTRL_LEFT ? -1 : 1;
            if (auto* opt = render::rows[row]) opt->step(dir);
            else if (!row) mode = (mode+3+dir)%3;
            else if (!Cheats_Refused(row==9 ? Cheat::Exp : Cheat::Zenny)) {
                unsigned& reward = row==9 ? exp : zenny;
                reward = (reward+11+dir)%11;
            }
        }
    }
    config_pages::SaveVitaOptions(mode, exp, zenny);
    pacing = {};
    stats = {};
    bof3::VitaPauseAudio(false);
    return true;
}
