// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the production fragment kernel on a GPU without Xbox assets.
#include "qemu/osdep.h"
#include <SDL3/SDL.h>
#include <epoxy/gl.h>
#include <cmath>
#include <string>
#include <vector>

static GLuint compile(GLenum stage, const char *source)
{
    GLuint shader = glCreateShader(stage);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        g_error("shader: %s", log);
    }
    return shader;
}

static void replace(std::string &source, const char *from, const char *to)
{
    size_t at = source.find(from);
    g_assert_true(at != std::string::npos);
    source.replace(at, strlen(from), to);
}

static void check(int scale, int eyes, int method, int pattern, bool tab)
{
    const int w = 8 * (tab ? 1 : eyes), h = 6 * (tab ? eyes : 1);
    const int sw = w * scale, sh = h * scale;
    std::vector<uint8_t> input(sw * sh * 4), output(w * h * 4);
    for (int y = 0; y < sh; y++) {
        for (int x = 0; x < sw; x++) {
            for (int c = 0; c < 4; c++) {
                int value = pattern == 0 ? ((x + y) % 2) * 255 :
                            pattern == 1 ? (x > y ? 255 : 0) :
                            pattern == 2 ? ((tab ? y < sh / eyes : x < sw / eyes) ? 23 : 231) :
                                           (x * 31 + y * 17 + c * 53) % 256;
                input[(y * sw + x) * 4 + c] = c == 3 ? 255 : value;
            }
        }
    }
    GLuint textures[2], framebuffer, buffer;
    glGenTextures(2, textures);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sw, sh, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, input.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, textures[1]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 nullptr);
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           textures[1], 0);
    g_assert_cmpuint(glCheckFramebufferStatus(GL_FRAMEBUFFER), ==,
                     GL_FRAMEBUFFER_COMPLETE);
    int params[] = { w, h, method, eyes, tab, 0, 0, 0 };
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_UNIFORM_BUFFER, buffer);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(params), params, GL_STATIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, buffer);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glViewport(0, 0, w, h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, output.data());
    g_assert_cmpuint(glGetError(), ==, GL_NO_ERROR);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            for (int c = 0; c < 4; c++) {
                double expected = 0;
                if (method == 1) {
                    for (int dy = 0; dy < scale; dy++) {
                        for (int dx = 0; dx < scale; dx++) {
                            expected +=
                                input[((y * scale + dy) * sw + x * scale + dx) *
                                          4 +
                                      c];
                        }
                    }
                    expected /= scale * scale;
                } else if (method == 2 || scale % 2) {
                    expected = input[((y * scale + scale / 2) * sw + x * scale +
                                      scale / 2) *
                                         4 +
                                     c];
                } else {
                    for (int dy = -1; dy <= 0; dy++) {
                        for (int dx = -1; dx <= 0; dx++) {
                            expected +=
                                input[((y * scale + scale / 2 + dy) * sw +
                                       x * scale + scale / 2 + dx) *
                                          4 +
                                      c] /
                                4.0;
                        }
                    }
                }
                if (std::fabs(output[(y * w + x) * 4 + c] - expected) > 1.0) {
                    g_error("scale=%d eyes=%d method=%d pattern=%d (%d,%d,%d): "
                            "got %d expected %.2f",
                            scale, eyes, method, pattern, x, y, c,
                            output[(y * w + x) * 4 + c], expected);
                }
            }
        }
    }
    glDeleteBuffers(1, &buffer);
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteTextures(2, textures);
}

int main(int argc, char **argv)
{
    if (!g_getenv("XEMU_TEST_GPU")) {
        g_print("Set XEMU_TEST_GPU=1 to run GPU downsampling checks\n");
        return 77;
    }
    g_assert_cmpint(argc, ==, 2);
    g_assert_true(SDL_Init(SDL_INIT_VIDEO));
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window *window = SDL_CreateWindow(
        "downsampling test", 32, 32, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    g_assert_nonnull(window);
    SDL_GLContext context = SDL_GL_CreateContext(window);
    g_assert_nonnull(context);
    char *text;
    g_assert_true(g_file_get_contents(argv[1], &text, nullptr, nullptr));
    std::string fragment(text);
    g_free(text);
    // Only translate the Vulkan interface; keep the production sampling code.
    replace(fragment, "#version 450", "#version 410 core");
    replace(fragment, "layout(binding = 0)", "");
    replace(fragment, "layout(push_constant, std430)", "layout(std140)");
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment.c_str());
    GLuint vs = compile(
        GL_VERTEX_SHADER,
        "#version 410 core\n"
        "void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);"
        "gl_Position = vec4(p * 2.0 - 1.0, 0, 1); }");
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    GLint linked;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    g_assert_true(linked);
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "tex"), 0);
    glUniformBlockBinding(program,
                          glGetUniformBlockIndex(program, "PushConstants"), 0);
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    for (int scale = 2; scale <= 4; scale++) {
        for (int eyes = 1; eyes <= 2; eyes++) {
            for (int method = 1; method <= 3; method++) {
                for (int pattern = 0; pattern < 4; pattern++) {
                    check(scale, eyes, method, pattern, false);
                    if (eyes == 2) {
                        check(scale, eyes, method, pattern, true);
                    }
                }
            }
        }
    }
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    g_print("108 GPU reductions match CPU references (2x/3x/4x, mono/SBS/TAB)\n");
}
