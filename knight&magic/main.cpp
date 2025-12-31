#include <glew.h>
#include <SDL.h>
#include <SDL_opengl.h>
#include <SDL_ttf.h>

#include <iostream>
#include <string>
#include <vector>
#include <ctime>
#include <cmath>
#include <sstream> 
#include <fstream>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

// 屏幕分辨率
const int SCREEN_WIDTH = 800;
const int SCREEN_HEIGHT = 600;

float g_CurveVal = 2.5f;       // 弯曲度
float g_ScanIntensity = 0.08f; // 扫描线强度

// 读取文件
std::string LoadShaderFile(const char* filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        std::cerr << "ERROR: 无法打开: " << filename << std::endl;
        return "";
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint gShaderProgram = 0;
GLuint gFbo = 0;
GLuint gFboTexture = 0;

GLuint CompileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetShaderInfoLog(shader, 512, NULL, infoLog);
        std::cerr << "Shader Error: " << infoLog << std::endl;
    }
    return shader;
}

void InitShaders() {
    std::string vertCode = LoadShaderFile("crt.vert");
    std::string fragCode = LoadShaderFile("crt.frag");
    if (vertCode.empty() || fragCode.empty()) return;

    const char* vsSource = vertCode.c_str();
    const char* fsSource = fragCode.c_str();

    GLuint vs = CompileShader(GL_VERTEX_SHADER, vsSource);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fsSource);

    gShaderProgram = glCreateProgram();
    glAttachShader(gShaderProgram, vs);
    glAttachShader(gShaderProgram, fs);
    glLinkProgram(gShaderProgram);
    glDeleteShader(vs);
    glDeleteShader(fs);
}

bool InitFBO(int w, int h) {
    glGenFramebuffers(1, &gFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
    glGenTextures(1, &gFboTexture);
    glBindTexture(GL_TEXTURE_2D, gFboTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gFboTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

GLuint SurfaceToGLTexture(SDL_Surface* surf) {
    if (!surf) return 0;
    SDL_Surface* convertedSurf = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0);
    GLuint texID;
    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, convertedSurf->w, convertedSurf->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, convertedSurf->pixels);
    SDL_FreeSurface(convertedSurf);
    return texID;
}

GLuint CreateTextTextureGL(TTF_Font* font, const std::string& text, int& totalW, int& totalH) {
    if (text.empty()) { totalW = 0; totalH = 0; return 0; }
    std::stringstream ss(text);
    std::string line;
    std::vector<std::string> lines;
    while (std::getline(ss, line, '\n')) lines.push_back(line);
    if (!text.empty() && text.back() == '\n') lines.push_back("");

    int lineHeight = TTF_FontLineSkip(font);
    int maxWidth = 0;
    for (const auto& l : lines) {
        int w = 0, h = 0;
        if (!l.empty()) TTF_SizeUTF8(font, l.c_str(), &w, &h);
        if (w > maxWidth) maxWidth = w;
    }
    totalW = maxWidth;
    totalH = lines.size() * lineHeight;

    SDL_Surface* finalSurf = SDL_CreateRGBSurfaceWithFormat(0, totalW > 0 ? totalW : 1, totalH, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_FillRect(finalSurf, NULL, SDL_MapRGBA(finalSurf->format, 0, 0, 0, 0));
    SDL_Color white = { 255, 255, 255, 255 };
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!lines[i].empty()) {
            SDL_Surface* lineSurf = TTF_RenderUTF8_Blended(font, lines[i].c_str(), white);
            if (lineSurf) {
                SDL_Rect destRect = { 0, (int)i * lineHeight, lineSurf->w, lineSurf->h };
                SDL_BlitSurface(lineSurf, NULL, finalSurf, &destRect);
                SDL_FreeSurface(lineSurf);
            }
        }
    }
    GLuint texID = SurfaceToGLTexture(finalSurf);
    SDL_FreeSurface(finalSurf);
    return texID;
}

void DrawTextureSlice(GLuint texID, int lineIndex, int x, int y, int w, int texW, int texH) {
    float u0 = 0.0f;
    float v0 = (float)lineIndex / texH;
    float u1 = 1.0f;
    float v1 = (float)(lineIndex + 1) / texH;
    glBegin(GL_QUADS);
    glTexCoord2f(u0, v0); glVertex2f(x, y);
    glTexCoord2f(u1, v0); glVertex2f(x + texW, y);
    glTexCoord2f(u1, v1); glVertex2f(x + texW, y + 1);
    glTexCoord2f(u0, v1); glVertex2f(x, y + 1);
    glEnd();
}

void DrawRect(const SDL_Rect& rect) {
    glBegin(GL_QUADS);
    glVertex2f(rect.x, rect.y);
    glVertex2f(rect.x + rect.w, rect.y);
    glVertex2f(rect.x + rect.w, rect.y + rect.h);
    glVertex2f(rect.x, rect.y + rect.h);
    glEnd();
}

struct LineProps {
    int offsetX;
    SDL_Color color;
};

int main(int argc, char* argv[]) {
    srand((unsigned int)time(NULL));
    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);

    SDL_Window* window = SDL_CreateWindow("CRT Terminal", 100, 100, SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL);
    SDL_GLContext glContext = SDL_GL_CreateContext(window);
    SDL_GL_SetSwapInterval(1);

    glewExperimental = GL_TRUE;
    glewInit();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();

    ImGui_ImplSDL2_InitForOpenGL(window, glContext);
    ImGui_ImplOpenGL3_Init("#version 120");

    InitFBO(SCREEN_WIDTH, SCREEN_HEIGHT);
    InitShaders();

    glViewport(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, SCREEN_WIDTH, SCREEN_HEIGHT, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    TTF_Font* font = TTF_OpenFont("IPix.ttf", 50);
    if (!font) { std::cout << "Font missing!" << std::endl; return -1; }

    std::string inputText = "LineCat";
    int texW = 0, texH = 0;
    GLuint textTexGL = CreateTextTextureGL(font, inputText, texW, texH);

    int posX = 130;
    int posY = 60;

    float scanY = -100;
    float scanSpeed = 20.0f;
    bool isTypingEffect = false;
    Uint32 lastTypeTime = 0;

    std::vector<LineProps> lineData;

    SDL_StartTextInput();
    bool quit = false;
    SDL_Event e;

    while (!quit) {
        bool textChanged = false;
        while (SDL_PollEvent(&e)) {
            // ImGui
            ImGui_ImplSDL2_ProcessEvent(&e);

            if (e.type == SDL_QUIT) quit = true;

            // ImGui键盘冲突处理
            if (!io.WantCaptureKeyboard) {
                if (e.type == SDL_TEXTINPUT) {
                    inputText += e.text.text;
                    textChanged = true;
                    lastTypeTime = SDL_GetTicks();
                }
                else if (e.type == SDL_KEYDOWN) {
                    if (e.key.keysym.sym == SDLK_BACKSPACE && !inputText.empty()) {
                        if ((inputText.back() & 0x80) == 0) inputText.pop_back();
                        else {
                            while (!inputText.empty() && (inputText.back() & 0xC0) == 0x80) inputText.pop_back();
                            if (!inputText.empty()) inputText.pop_back();
                        }
                        textChanged = true; lastTypeTime = SDL_GetTicks();
                    }
                    else if (e.key.keysym.sym == SDLK_RETURN) {
                        inputText += '\n';
                        textChanged = true;
                        lastTypeTime = SDL_GetTicks();
                    }
                }
            }
        }

        // ImGui构建 UI
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // 窗口标题
        ImGui::Begin("CRT Settings");
        ImGui::Text("Adjust CRT Parameters:");

        // 滑块
        ImGui::SliderFloat("Scan Intensity", &g_ScanIntensity, 0.0f, 0.5f);
        ImGui::SliderFloat("Curvature", &g_CurveVal, 1.0f, 10.0f);

        ImGui::End();

        // 逻辑更新
        if (SDL_GetTicks() - lastTypeTime < 600) isTypingEffect = true;
        else { isTypingEffect = false; scanY = -200; }

        //重置扫描线
        if (textChanged) {
            if (textTexGL) glDeleteTextures(1, &textTexGL);
            textTexGL = CreateTextTextureGL(font, inputText, texW, texH);
            scanY = -50;
        }

        if (isTypingEffect && scanY < texH + 150) scanY += scanSpeed;
        else if (isTypingEffect) scanY = -50;

        //随机x和color偏移
        if (lineData.size() != texH) lineData.resize(texH > 0 ? texH : 1);
        for (int i = 0; i < texH; i++) {
            float dist = std::abs(i - scanY);
            lineData[i].offsetX = 0;
            lineData[i].color = { 255, 255, 255, 255 };
            if (isTypingEffect && dist < 30) {
                lineData[i].offsetX = rand() % 40 - 12;
                lineData[i].color = { (Uint8)(rand() % 255), (Uint8)(rand() % 255), (Uint8)(rand() % 255), 255 };
            }
            int glitchChance = isTypingEffect ? 20 : 2;
            if (rand() % 1000 < glitchChance) {
                lineData[i].offsetX += rand() % 40 - 20;
                lineData[i].color = { 0, 255, 0, 255 };
            }
        }

        // 渲染 FBO
        glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
        glViewport(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        if (textTexGL != 0 && texH > 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, textTexGL);
            for (int i = 0; i < texH; i++) {
                glColor4ub(lineData[i].color.r, lineData[i].color.g, lineData[i].color.b, 255);
                DrawTextureSlice(textTexGL, i, posX + lineData[i].offsetX, posY + i, texW, texW, texH);
            }
            glDisable(GL_TEXTURE_2D);
        }

        int cursorX = posX;
        int cursorY = posY;
        if (!inputText.empty()) {
            size_t lastNewLine = inputText.find_last_of('\n');
            std::string lastLineStr;
            if (lastNewLine == std::string::npos) lastLineStr = inputText;
            else lastLineStr = inputText.substr(lastNewLine + 1);

            int lw = 0, lh = 0;
            TTF_SizeUTF8(font, lastLineStr.c_str(), &lw, &lh);
            cursorX = posX + lw + 2;
            int lineHeight = TTF_FontLineSkip(font);
            cursorY = posY + (texH > 0 ? texH : lineHeight) - lineHeight;
        }

        if ((SDL_GetTicks() / 300) % 2 == 0) {
            glColor3ub(0, 255, 0);
            SDL_Rect r = { cursorX, cursorY + 5, 20, TTF_FontLineSkip(font) - 10 };
            DrawRect(r);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // 屏幕渲染 
        glViewport(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
        glClearColor(0.02f, 0.02f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glUseProgram(gShaderProgram);

        // 传递参数
        glUniform1f(glGetUniformLocation(gShaderProgram, "time"), SDL_GetTicks() / 1000.0f);
        glUniform1i(glGetUniformLocation(gShaderProgram, "tex"), 0);
        glUniform1f(glGetUniformLocation(gShaderProgram, "scanIntensity"), g_ScanIntensity);
        glUniform1f(glGetUniformLocation(gShaderProgram, "curveVal"), g_CurveVal);

        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, gFboTexture);

        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 1.0f); glVertex2f(0, 0);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(SCREEN_WIDTH, 0);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0, SCREEN_HEIGHT);
        glEnd();

        glUseProgram(0);
        glDisable(GL_TEXTURE_2D);

        // ImGui渲染 
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        SDL_GL_SwapWindow(window);
    }

    // 清理
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    if (gShaderProgram) glDeleteProgram(gShaderProgram);
    SDL_StopTextInput();
    if (textTexGL) glDeleteTextures(1, &textTexGL);
    glDeleteFramebuffers(1, &gFbo);
    glDeleteTextures(1, &gFboTexture);
    SDL_GL_DeleteContext(glContext);
    SDL_DestroyWindow(window);
    TTF_CloseFont(font);
    TTF_Quit();
    SDL_Quit();

    return 0;
}