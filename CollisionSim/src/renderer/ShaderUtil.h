#pragma once
#include <glad/glad.h>
#include <string>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstdlib>

// ── Shader 유틸 ──────────────────────────────────────────
// Renderer.h와 ShadowMap.h가 공통으로 사용 (object/line/text/shadow_depth 모두
// 동일한 컴파일+링크 절차를 거치므로 한 곳에 둠).
// 설명: 정점/프래그먼트 셰이더 파일을 읽어 컴파일 후 링크한 GL 프로그램을 반환
// input: vertPath, fragPath(각각 정점/프래그먼트 셰이더 소스 파일 경로)
// output: 링크된 GL 프로그램 핸들 (파일이 비었거나 컴파일/링크 실패 시 프로세스 종료)
inline GLuint compileShader(const std::string& vertPath,
                             const std::string& fragPath) {
    auto load = [](const std::string& path) -> std::string {
        std::ifstream f(path);
        if (!f) {
            fprintf(stderr, "[Shader] 파일을 열 수 없음: %s\n", path.c_str());
            return {};
        }
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    };
    auto checkCompile = [](GLuint shader, const char* stage) -> bool {
        GLint ok = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            fprintf(stderr, "[Shader] %s 컴파일 실패:\n%s\n", stage, log);
        }
        return ok == GL_TRUE;
    };

    std::string vs = load(vertPath);
    std::string fs = load(fragPath);
    if (vs.empty() || fs.empty()) {
        fprintf(stderr, "[Shader] 셰이더 소스가 비어있음 - 경로 확인 필요 (vert=%s, frag=%s)\n",
                vertPath.c_str(), fragPath.c_str());
        std::exit(1);
    }
    const char* vsp = vs.c_str();
    const char* fsp = fs.c_str();

    GLuint v = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(v, 1, &vsp, nullptr);
    glCompileShader(v);
    bool vOk = checkCompile(v, "vertex");

    GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(f, 1, &fsp, nullptr);
    glCompileShader(f);
    bool fOk = checkCompile(f, "fragment");

    GLuint prog = glCreateProgram();
    glAttachShader(prog, v);
    glAttachShader(prog, f);
    glLinkProgram(prog);

    GLint linked = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        fprintf(stderr, "[Shader] 프로그램 링크 실패:\n%s\n", log);
    }

    glDeleteShader(v);
    glDeleteShader(f);

    if (!vOk || !fOk || !linked) std::exit(1);
    return prog;
}
