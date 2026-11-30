#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>           // value_ptr

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

// --- камера (9-я неделя) ---
glm::vec3 camPos   = glm::vec3(0.0f, 0.0f,  3.0f);
glm::vec3 camFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 camUp    = glm::vec3(0.0f, 1.0f,  0.0f);

// --- мышь (10-я неделя) ---
float yaw   = -90.0f;
float pitch =   0.0f;
float lastX = 400.0f;
float lastY = 300.0f;
bool  firstMouse = true;
float sensitivity = 0.1f;
float fov = 45.0f;

// WSL (WSLg) не умеет возвращать курсор в центр -> там CAPTURED вместо DISABLED (см. 10-ю неделю)
const bool wslMode = std::getenv("WSL_DISTRO_NAME") != nullptr;

int gWidth  = 800;
int gHeight = 600;

// --- 13-я неделя: освещение ---
// где стоит источник света (Space - следующий)
enum LightPreset { ORBIT, STATIC, FACE, BEHIND, SIDE, PRESET_N };
const char* PRESET_NAMES[PRESET_N] = {
    "orbit", "(1.2, 1, 2)", "(0.15, 0.1, 0.6) face", "(0, 0, -2) behind", "(3, 0.5, 1) side"};

int   lightPreset     = ORBIT;  // задание 1: по умолчанию свет ходит по кругу
float ambientStrength = 0.1f;   // задание 4: O / L
bool  useMax      = true;       // задание 2: N - убрать max(..., 0.0)
bool  stretched   = false;      // задание 3: T - первый куб scale * rotate
bool  wrongNormal = false;      // задание 3: V - mat3(model) вместо transpose(inverse)
bool  gouraud     = false;      // задание 5: G - свет в вершинном шейдере
bool  showLamp    = true;       // Қ1: 1 - белый кубик на месте источника
bool  directional = false;      // Қ2: 2 - направленный свет (солнце)
bool  colorLight  = false;      // Қ3: 3 - цвет света меняется со временем
bool  twoLights   = false;      // Қ4: 4 - красный + синий
bool  cubesSpin   = true;       // Z - остановить вращение кубов

// своё время у каждой анимации: можно остановить одну, не трогая другие,
// а в режиме --shots все три замораживаются на заданных значениях
float lightTime = 0.0f;         // угол на орбите
float cubeTime  = 0.0f;         // поворот кубов
float colorTime = 0.0f;         // Қ3

bool titleDirty    = true;
bool shotRequested = false;

void updateFront() {
    if (pitch >  89.0f) pitch =  89.0f;
    if (pitch < -89.0f) pitch = -89.0f;
    glm::vec3 dir;
    dir.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    dir.y = sin(glm::radians(pitch));
    dir.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    camFront = glm::normalize(dir);
}

// поставить камеру в pos и повернуть на target (yaw/pitch обратно из направления)
void aimCamera(glm::vec3 pos, glm::vec3 target, float f = 45.0f) {
    glm::vec3 d = glm::normalize(target - pos);
    camPos = pos;
    pitch = glm::degrees(asin(d.y));
    yaw   = glm::degrees(atan2(d.z, d.x));
    fov   = f;
    updateFront();
}

void resetState() {
    aimCamera({0.0f, 0.6f, 4.0f}, {0.0f, 0.0f, -0.5f});
    lightPreset = ORBIT;
    ambientStrength = 0.1f;
    useMax = true;
    stretched = wrongNormal = gouraud = false;
    showLamp = true;
    directional = colorLight = twoLights = false;
    cubesSpin = true;
    lightTime = cubeTime = colorTime = 0.0f;
    titleDirty = true;
}

glm::vec3 currentLightPos() {
    switch (lightPreset) {
    case ORBIT:  // задание 1: круг радиуса 1.5 вокруг первого куба
        return glm::vec3(1.5f * sin(lightTime), 1.0f, 1.5f * cos(lightTime));
    case STATIC: return glm::vec3(1.2f, 1.0f,  2.0f);   // базовая часть, шаг 5
    case FACE:   return glm::vec3(0.15f, 0.1f, 0.6f);   // задание 5: у центра грани (ближе, чем 1.2 - разница заметнее)
    case BEHIND: return glm::vec3(0.0f, 0.0f, -2.0f);   // задание 2: за кубом
    default:     return glm::vec3(3.0f, 0.5f,  1.0f);   // задание 3: справа
    }
}

glm::vec3 currentLightColor() {
    if (colorLight)                                     // Қ3
        return glm::vec3(sin(colorTime * 2.0f) * 0.5f + 0.5f,
                         sin(colorTime * 0.7f) * 0.5f + 0.5f,
                         sin(colorTime * 1.3f) * 0.5f + 0.5f);
    if (twoLights) return glm::vec3(1.0f, 0.15f, 0.1f); // Қ4: первый - красный
    return glm::vec3(1.0f);
}

const glm::vec3 LIGHT2_POS   = glm::vec3(-1.5f, 0.5f, 1.5f);   // Қ4: второй - слева спереди
const glm::vec3 LIGHT2_COLOR = glm::vec3(0.1f, 0.35f, 1.0f);   //      синий
const glm::vec3 SUN_DIR      = glm::vec3(-0.2f, -1.0f, -0.3f); // Қ2

void updateTitle(GLFWwindow* window) {
    char title[320];
    std::snprintf(title, sizeof(title), "Week 13 | %s | light %s | ambient %.2f%s%s%s%s%s%s",
        gouraud ? "Gouraud" : "Phong",
        directional ? "directional" : PRESET_NAMES[lightPreset], ambientStrength,
        useMax ? "" : " | NO max (!)",
        stretched ? (wrongNormal ? " | stretched: mat3(model) (!)" : " | stretched: transpose(inverse)") : "",
        wrongNormal && !stretched ? " | mat3(model)" : "",
        colorLight ? " | color" : "", twoLights ? " | 2 lights" : "",
        cubesSpin ? "" : " | frozen");
    glfwSetWindowTitle(window, title);
}

void framebuffer_size_callback(GLFWwindow*, int width, int height) {
    gWidth  = width;
    gHeight = height;
    glViewport(0, 0, width, height);
}

// одиночные нажатия: переключатели
void key_callback(GLFWwindow*, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    switch (key) {
    case GLFW_KEY_SPACE: lightPreset = (lightPreset + 1) % PRESET_N; break;
    case GLFW_KEY_N: useMax      = !useMax;      break;
    case GLFW_KEY_T: stretched   = !stretched;   break;
    case GLFW_KEY_V: wrongNormal = !wrongNormal; break;
    case GLFW_KEY_G: gouraud     = !gouraud;     break;
    case GLFW_KEY_1: showLamp    = !showLamp;    break;
    case GLFW_KEY_2: directional = !directional; break;
    case GLFW_KEY_3: colorLight  = !colorLight;  break;
    case GLFW_KEY_4: twoLights   = !twoLights;   break;
    case GLFW_KEY_Z:             // стоп + исходный поворот: грани смотрят ровно по осям (задания 2, 5)
        cubesSpin = !cubesSpin;
        if (!cubesSpin) cubeTime = 0.0f;
        break;
    case GLFW_KEY_P: shotRequested = true;       break;
    case GLFW_KEY_R: resetState();               break;
    }
    titleDirty = true;
}

void cursor_enter_callback(GLFWwindow*, int) { firstMouse = true; }

void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    if (firstMouse) {
        lastX = (float)xpos;
        lastY = (float)ypos;
        firstMouse = false;
    }
    float xoffset = (float)xpos - lastX;
    float yoffset = lastY - (float)ypos;
    lastX = (float)xpos;
    lastY = (float)ypos;

    yaw   += xoffset * sensitivity;
    pitch += yoffset * sensitivity;
    updateFront();

    if (wslMode) {
        int w, h;
        glfwGetWindowSize(window, &w, &h);
        if (xpos <= 1.0 || xpos >= w - 2.0 || ypos <= 1.0 || ypos >= h - 2.0) {
            glfwSetCursorPos(window, w / 2.0, h / 2.0);
            firstMouse = true;
        }
    }
}

void scroll_callback(GLFWwindow*, double, double yoffset) {
    fov -= (float)yoffset;
    if (fov <  1.0f) fov =  1.0f;
    if (fov > 45.0f) fov = 45.0f;
}

// непрерывные действия - каждый кадр, поэтому умножаем на dt
void processInput(GLFWwindow* window, float dt) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    // задание 4: 0.3 единицы в секунду - не зависит от FPS (4-я неделя)
    float old = ambientStrength;
    if (glfwGetKey(window, GLFW_KEY_O) == GLFW_PRESS) ambientStrength += 0.3f * dt;
    if (glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS) ambientStrength -= 0.3f * dt;
    if (ambientStrength < 0.0f) ambientStrength = 0.0f;
    if (ambientStrength > 0.5f) ambientStrength = 0.5f;
    if (ambientStrength != old) titleDirty = true;

    float speed = 2.5f * dt;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) camPos += speed * camFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) camPos -= speed * camFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) camPos -= glm::normalize(glm::cross(camFront, camUp)) * speed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) camPos += glm::normalize(glm::cross(camFront, camUp)) * speed;
}

unsigned int makeShader(const char* vsSrc, const char* fsSrc) {
    int ok;
    char log[1024];

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vsSrc, nullptr);
    glCompileShader(vs);
    glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (!ok) { glGetShaderInfoLog(vs, 1024, nullptr, log); std::cerr << "VS: " << log << "\n"; }

    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fsSrc, nullptr);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (!ok) { glGetShaderInfoLog(fs, 1024, nullptr, log); std::cerr << "FS: " << log << "\n"; }

    unsigned int prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { glGetProgramInfoLog(prog, 1024, nullptr, log); std::cerr << "LINK: " << log << "\n"; }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

// Расчёт света - общий для Фонга (во фрагментном шейдере) и Гуро (в вершинном, задание 5).
// Одна и та же функция, поэтому разница на скриншотах 08/09 - только в том, ГДЕ она считается.
const char* LIGHTING_GLSL = R"(
uniform vec3  lightPos;
uniform vec3  lightColor;
uniform float ambientStrength;  // задание 4 (было 0.1 константой)
uniform bool  useMax;           // задание 2
uniform bool  directional;      // Қ2
uniform vec3  lightDirection;   // Қ2: куда светит солнце
uniform bool  twoLights;        // Қ4
uniform vec3  light2Pos;
uniform vec3  light2Color;

// закон Ламберта: яркость = cos угла между нормалью и направлением на свет
float lambert(vec3 norm, vec3 lightDir) {
    float d = dot(norm, lightDir);
    return useMax ? max(d, 0.0) : d;     // задание 2: без max отрицательный dot "съедает" ambient
}

vec3 lighting(vec3 fragPos, vec3 norm) {
    vec3 lightDir = directional ? normalize(-lightDirection)       // Қ2: одно направление для всех
                                : normalize(lightPos - fragPos);   // точечный: своё для каждой точки

    vec3 ambient = ambientStrength * lightColor;
    vec3 diffuse = lambert(norm, lightDir) * lightColor;
    vec3 result  = ambient + diffuse;

    if (twoLights)                                                 // Қ4: вклады просто складываются
        result += lambert(norm, normalize(light2Pos - fragPos)) * light2Color;
    return result;
}
)";

// --- Фонг: свет на каждый фрагмент (базовая часть, шаги 3-4) ---
const char* PHONG_VS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in vec3 aNormal;

out vec3 FragPos;
out vec3 Normal;
out vec2 vTexCoord;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat3 normalMatrix;

void main() {
    FragPos     = vec3(model * vec4(aPos, 1.0));  // мировые координаты (ошибка 3: без model свет "прилипает" к кубу)
    Normal      = normalMatrix * aNormal;         // задание 3: mat3(model) или transpose(inverse) - выбирается на CPU
    vTexCoord   = aTexCoord;
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

const std::string PHONG_FS = std::string("#version 330 core\n") + LIGHTING_GLSL + R"(
in vec3 FragPos;
in vec3 Normal;
in vec2 vTexCoord;

out vec4 FragColor;

uniform sampler2D ourTexture;

void main() {
    vec3 norm = normalize(Normal);   // ошибка 4: после интерполяции длина < 1
    FragColor = vec4(lighting(FragPos, norm), 1.0) * texture(ourTexture, vTexCoord);
}
)";

// --- задание 5: Гуро - свет на каждую вершину, дальше только интерполяция ---
const std::string GOURAUD_VS = std::string("#version 330 core\n") + LIGHTING_GLSL + R"(
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in vec3 aNormal;

out vec3 LightResult;
out vec2 vTexCoord;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform mat3 normalMatrix;

void main() {
    vec3 FragPos = vec3(model * vec4(aPos, 1.0));
    vec3 norm    = normalize(normalMatrix * aNormal);
    LightResult  = lighting(FragPos, norm);       // 3 вершины на треугольник - 3 значения
    vTexCoord    = aTexCoord;
    gl_Position  = projection * view * vec4(FragPos, 1.0);
}
)";

const char* GOURAUD_FS = R"(
#version 330 core
in vec3 LightResult;
in vec2 vTexCoord;
out vec4 FragColor;
uniform sampler2D ourTexture;

void main() {
    FragColor = vec4(LightResult, 1.0) * texture(ourTexture, vTexCoord);
}
)";

// --- Қ1: сам источник - маленький куб без освещения ---
const char* LAMP_VS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
void main() { gl_Position = projection * view * model * vec4(aPos, 1.0); }
)";

const char* LAMP_FS = R"(
#version 330 core
out vec4 FragColor;
uniform vec3 lampColor;          // белый, а в Қ3/Қ4 - цвет своего света
void main() { FragColor = vec4(lampColor, 1.0); }
)";

// 36 вершин: x y z | u v | nx ny nz  -> stride 8 (шаг 1).
// Нормаль одинакова у всех шести вершин грани.
const float cubeVertices[] = {
    // перед (z = +0.5), нормаль (0, 0, 1)
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  0.0f,  1.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,   0.0f,  0.0f,  1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   0.0f,  0.0f,  1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  0.0f,  1.0f,
    // зад (z = -0.5), нормаль (0, 0, -1) - минус! (ошибка 1)
    -0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   0.0f,  0.0f, -1.0f,
    -0.5f,  0.5f, -0.5f,   1.0f, 1.0f,   0.0f,  0.0f, -1.0f,
     0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  0.0f, -1.0f,
     0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  0.0f, -1.0f,
     0.5f, -0.5f, -0.5f,   0.0f, 0.0f,   0.0f,  0.0f, -1.0f,
    -0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   0.0f,  0.0f, -1.0f,
    // лево (x = -0.5), нормаль (-1, 0, 0)
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f,  0.5f,   1.0f, 0.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   1.0f, 1.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   1.0f, 1.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,  -1.0f,  0.0f,  0.0f,
    // право (x = +0.5), нормаль (1, 0, 0)
     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   1.0f,  0.0f,  0.0f,
    // низ (y = -0.5), нормаль (0, -1, 0)
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 1.0f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 1.0f,   0.0f, -1.0f,  0.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 1.0f,   0.0f, -1.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,   0.0f, -1.0f,  0.0f,
    // верх (y = +0.5), нормаль (0, 1, 0)
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  1.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,   0.0f,  1.0f,  0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  1.0f,  0.0f,
};

const glm::vec3 cubePositions[] = {
    { 0.0f,  0.0f,  0.0f},
    { 2.0f,  0.5f, -2.0f},
    {-1.8f, -0.3f, -1.0f},
    { 1.2f, -0.8f, -3.5f},
    {-2.2f,  1.0f, -4.0f},
};
const int CUBE_N = sizeof(cubePositions) / sizeof(cubePositions[0]);

// без изменений с 11-й недели
unsigned int loadTexture(const char* path) {
    unsigned int id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_set_flip_vertically_on_load(true);   // у картинки y=0 сверху, у UV v=0 снизу

    int w, h, n;
    unsigned char* data = stbi_load(path, &w, &h, &n, 0);
    if (data) {
        GLenum fmt = (n == 4) ? GL_RGBA : GL_RGB;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
        std::cout << path << "  " << w << "x" << h << "  арна: " << n << std::endl;
    } else {
        std::cerr << "Сурет жүктелмеді: " << path << std::endl;
    }
    stbi_image_free(data);
    return id;
}

void saveScreenshot(const std::string& path) {
    std::vector<unsigned char> px((size_t)gWidth * gHeight * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, gWidth, gHeight, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);   // у OpenGL первая строка - нижняя
    if (stbi_write_png(path.c_str(), gWidth, gHeight, 3, px.data(), gWidth * 3))
        std::cout << "скриншот: " << path << std::endl;
    else
        std::cerr << "не удалось сохранить " << path << std::endl;
}

// --- режим --shots: все скриншоты для сдачи с заданной камерой и замороженным временем ---
struct Shot { const char* file; std::function<void()> setup; };

std::vector<Shot> makeShots() {
    // кубы немного повёрнуты: видно три грани с разной яркостью
    auto turned = [] { cubesSpin = false; cubeTime = 0.7f; };
    // задание 3: смотрим справа-сверху на вытянутый куб, свет справа
    auto stretchView = [=] {
        turned(); stretched = true; lightPreset = SIDE; showLamp = false;
        aimCamera({2.6f, 1.2f, 4.2f}, {0.0f, 0.0f, 0.0f});
    };
    // задание 4: смотрим слева - видны грани, отвёрнутые от света (1.2, 1, 2)
    auto ambientView = [=](float a) {
        turned(); lightPreset = STATIC; ambientStrength = a;
        aimCamera({-2.6f, 0.8f, 2.6f}, {0.0f, 0.0f, -0.6f});
    };
    // задание 5: свет напротив центра передней грани, куб не повёрнут, лампу не рисуем (закроет центр)
    auto faceView = [] {
        cubesSpin = false; cubeTime = 0.0f; lightPreset = FACE; showLamp = false;
        aimCamera({0.0f, 0.0f, 2.4f}, {0.0f, 0.0f, 0.0f});
    };
    // задание 2: свет за кубом, смотрим спереди-сбоку - все видимые грани отвёрнуты от света
    auto behindView = [](bool m) {
        cubesSpin = false; cubeTime = 0.0f; lightPreset = BEHIND; ambientStrength = 0.4f; useMax = m;
        aimCamera({1.6f, 0.9f, 2.6f}, {0.0f, 0.0f, 0.0f});
    };
    return {
        {"01-basic.png",         [=] { turned(); lightPreset = STATIC; showLamp = false; }},
        {"02-light-moving.png",  [=] { turned(); lightTime = 2.3f; aimCamera({0.0f, 2.4f, 4.2f}, {0.0f, 0.0f, -0.8f}); }},
        {"03-no-max.png",        [=] { behindView(false); }},
        {"03b-with-max.png",     [=] { behindView(true); }},
        {"04-wrong-normal.png",  [=] { stretchView(); wrongNormal = true; }},
        {"05-right-normal.png",  [=] { stretchView(); wrongNormal = false; }},
        {"06-ambient-0.png",     [=] { ambientView(0.0f); }},
        {"06b-ambient-01.png",   [=] { ambientView(0.1f); }},
        {"07-ambient-05.png",    [=] { ambientView(0.5f); }},
        {"08-gouraud.png",       [=] { faceView(); gouraud = true; }},
        {"09-phong.png",         [=] { faceView(); gouraud = false; }},
        {"10-directional.png",   [=] { turned(); directional = true; showLamp = false;
                                       aimCamera({0.0f, 1.0f, 4.5f}, {0.0f, 0.0f, -1.8f}); }},
        {"11-color-light.png",   [=] { turned(); lightTime = 0.6f; colorLight = true; colorTime = 2.0f; }},
        {"12-two-lights.png",    [=] { turned(); lightPreset = STATIC; twoLights = true;
                                       aimCamera({0.0f, 0.8f, 3.6f}, {0.0f, 0.0f, -0.3f}); }},
    };
}

// uniform'ы света - одинаковые имена в Фонге и Гуро, поэтому одна функция на обе программы
void setLightUniforms(unsigned int prog, glm::vec3 lightPos, glm::vec3 lightColor) {
    glUniform3fv(glGetUniformLocation(prog, "lightPos"),   1, glm::value_ptr(lightPos));
    glUniform3fv(glGetUniformLocation(prog, "lightColor"), 1, glm::value_ptr(lightColor));
    glUniform1f (glGetUniformLocation(prog, "ambientStrength"), ambientStrength);
    glUniform1i (glGetUniformLocation(prog, "useMax"),      useMax);
    glUniform1i (glGetUniformLocation(prog, "directional"), directional);
    glUniform3fv(glGetUniformLocation(prog, "lightDirection"), 1, glm::value_ptr(SUN_DIR));
    glUniform1i (glGetUniformLocation(prog, "twoLights"),   twoLights);
    glUniform3fv(glGetUniformLocation(prog, "light2Pos"),   1, glm::value_ptr(LIGHT2_POS));
    glUniform3fv(glGetUniformLocation(prog, "light2Color"), 1, glm::value_ptr(LIGHT2_COLOR));
}

int main(int argc, char** argv) {
    const bool shotMode = argc > 1 && std::strcmp(argv[1], "--shots") == 0;

    if (!glfwInit()) {
        std::cerr << "GLFW init failed\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    if (shotMode) glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(gWidth, gHeight, "Week 13 - Lighting", nullptr, nullptr);
    if (!window) {
        std::cerr << "Window creation failed\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSwapInterval(1);

    if (!shotMode) {   // в --shots мышь не трогает камеру
        glfwSetInputMode(window, GLFW_CURSOR, wslMode ? GLFW_CURSOR_CAPTURED : GLFW_CURSOR_DISABLED);
        glfwSetCursorPosCallback(window, mouse_callback);
        glfwSetCursorEnterCallback(window, cursor_enter_callback);
        glfwSetScrollCallback(window, scroll_callback);
        glfwSetKeyCallback(window, key_callback);
        if (glfwRawMouseMotionSupported())
            glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }

    if (gladLoadGL(glfwGetProcAddress) == 0) {
        std::cerr << "GLAD load failed\n";
        glfwTerminate();
        return -1;
    }

    glfwGetFramebufferSize(window, &gWidth, &gHeight);
    glViewport(0, 0, gWidth, gHeight);

    unsigned int phong   = makeShader(PHONG_VS, PHONG_FS.c_str());
    unsigned int gouraudProg = makeShader(GOURAUD_VS.c_str(), GOURAUD_FS);
    unsigned int lamp    = makeShader(LAMP_VS, LAMP_FS);

    unsigned int vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVertices), cubeVertices, GL_STATIC_DRAW);

    // шаг 2: stride 8 во всех трёх местах
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(5 * sizeof(float)));
    glEnableVertexAttribArray(2);                 // ошибка 2: без этой строки куб чёрный

    std::string texPath = std::string(ASSET_DIR) + "/container.png";
    unsigned int tex = loadTexture(texPath.c_str());

    for (unsigned int prog : {phong, gouraudProg}) {
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "ourTexture"), 0);
    }

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_DEPTH_TEST);

    resetState();

    std::vector<Shot> shots;
    size_t shotIdx = 0;
    int shotFrame = 0, manualShot = 0;
    if (shotMode) shots = makeShots();
    else
        std::cout << "Space свет: орбита / (1.2,1,2) / у грани (0.15,0.1,0.6) / за кубом / справа\n"
                     "O / L ambient | N без max | T вытянутый куб | V mat3(model) <-> transpose(inverse)\n"
                     "G Гуро <-> Фонг | 1 лампа | 2 солнце | 3 цветной свет | 4 два источника\n"
                     "Z стоп кубы (в исходном положении) | P скриншот | R сброс | мышь, колесо, WASD - камера | Esc выход" << std::endl;

    float lastFrame = (float)glfwGetTime();
    float lastTitleTime = -1.0f;

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = (float)glfwGetTime();
        float dt = currentFrame - lastFrame;
        lastFrame = currentFrame;

        if (shotMode) {
            if (shotFrame == 0) { resetState(); shots[shotIdx].setup(); }
        } else {
            processInput(window, dt);
            if (lightPreset == ORBIT) lightTime += dt;   // задание 1: позиция меняется каждый кадр
            if (cubesSpin) cubeTime += dt;
            colorTime += dt;
        }

        if (titleDirty && currentFrame - lastTitleTime > 0.25f) {
            updateTitle(window);
            titleDirty = false;
            lastTitleTime = currentFrame;
        }

        glClearColor(0.05f, 0.05f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        float aspect = (float)gWidth / (float)gHeight;
        glm::mat4 projection = glm::perspective(glm::radians(fov), aspect, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(camPos, camPos + camFront, camUp);

        glm::vec3 lightPos   = currentLightPos();
        glm::vec3 lightColor = currentLightColor();

        unsigned int shader = gouraud ? gouraudProg : phong;
        glUseProgram(shader);
        // шаг 5 + задание 1: lightPos меняется каждый кадр -> uniform внутри цикла
        setLightUniforms(shader, lightPos, lightColor);
        glUniformMatrix4fv(glGetUniformLocation(shader, "view"),       1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glBindVertexArray(vao);

        int locModel  = glGetUniformLocation(shader, "model");
        int locNormal = glGetUniformLocation(shader, "normalMatrix");
        for (int i = 0; i < CUBE_N; i++) {
            glm::mat4 model = glm::mat4(1.0f);
            if (i == 0 && stretched) {
                // задание 3: читается снизу вверх - сначала поворот на 45°, потом растяжение по y
                model = glm::scale (model, glm::vec3(1.0f, 2.5f, 1.0f));
                model = glm::rotate(model, glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f));
            } else {
                model = glm::translate(model, cubePositions[i]);
                model = glm::rotate(model, cubeTime * (0.5f + (i % 5) * 0.3f), glm::vec3(0.3f, 1.0f, 0.0f));
            }

            // шаг 5: у каждого куба своя model -> своя normalMatrix (ошибка 5)
            // mat3, не mat4: нормали перенос не нужен
            glm::mat3 normalMatrix = wrongNormal
                ? glm::mat3(model)                                     // задание 3, вариант А - неверно
                : glm::transpose(glm::inverse(glm::mat3(model)));      // вариант Б - верно

            glUniformMatrix4fv(locModel,  1, GL_FALSE, glm::value_ptr(model));
            glUniformMatrix3fv(locNormal, 1, GL_FALSE, glm::value_ptr(normalMatrix));
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }

        // Қ1: источник света - тот же VAO, другая model и простейший шейдер
        if (showLamp && !directional) {
            glUseProgram(lamp);
            glUniformMatrix4fv(glGetUniformLocation(lamp, "view"),       1, GL_FALSE, glm::value_ptr(view));
            glUniformMatrix4fv(glGetUniformLocation(lamp, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
            auto drawLamp = [&](glm::vec3 pos, glm::vec3 color) {
                glm::mat4 lampModel = glm::translate(glm::mat4(1.0f), pos);
                lampModel = glm::scale(lampModel, glm::vec3(0.1f));
                glUniformMatrix4fv(glGetUniformLocation(lamp, "model"), 1, GL_FALSE, glm::value_ptr(lampModel));
                glUniform3fv(glGetUniformLocation(lamp, "lampColor"), 1, glm::value_ptr(color));
                glDrawArrays(GL_TRIANGLES, 0, 36);
            };
            drawLamp(lightPos, lightColor);
            if (twoLights) drawLamp(LIGHT2_POS, LIGHT2_COLOR);
        }

        if (shotMode) {
            if (++shotFrame >= 3) {   // пара кадров, чтобы всё точно применилось
                saveScreenshot(std::string(SHOT_DIR) + "/" + shots[shotIdx].file);
                shotFrame = 0;
                if (++shotIdx == shots.size()) glfwSetWindowShouldClose(window, true);
            }
        } else if (shotRequested) {
            char name[64];
            std::snprintf(name, sizeof(name), "/shot-%02d.png", ++manualShot);
            saveScreenshot(std::string(SHOT_DIR) + name);
            shotRequested = false;
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteTextures(1, &tex);
    glDeleteProgram(phong);
    glDeleteProgram(gouraudProg);
    glDeleteProgram(lamp);

    glfwTerminate();
    return 0;
}
