#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>           // value_ptr

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>                      // std::min / std::max (shininess)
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

// --- 14-я неделя: Блинн-Фонг ---
// Қ1: материалы. 0 - обычный ящик из базовой части
struct MaterialPreset { const char* name; glm::vec3 specular; float shininess; };
const MaterialPreset MATERIALS[] = {
    {"container", glm::vec3(1.0f),  32.0f},
    {"rubber",    glm::vec3(0.1f),   4.0f},   // F1
    {"plastic",   glm::vec3(0.6f),  32.0f},   // F2
    {"chrome",    glm::vec3(1.0f), 128.0f},   // F3
};

// задание 4: таблица из лекции, 0 - коэффициенты базовой части (шаг 5)
struct AttPreset { const char* name; float Kc, Kl, Kq; };
const AttPreset ATT[] = {
    {"50",  1.0f, 0.09f,  0.032f},
    {"7",   1.0f, 0.7f,   1.8f},
    {"20",  1.0f, 0.22f,  0.20f},
    {"100", 1.0f, 0.045f, 0.0075f},
};

const char* SPEC_NAMES[] = {"spec map", "no map (1.0)", "inverted map"};

bool  useBlinn   = true;     // задание 1: B
bool  bWas       = false;    //            прошлое состояние B (как в 10-й неделе)
float shininess  = 32.0f;    // задание 2: [ / ]
bool  lightMoving = true;    // задание 3: Space - остановить свет
int   attPreset  = 0;        // задание 4: 0 1 2 3
bool  rowScene   = false;    // задание 4: L - ряд кубов z = 0 ... -40
int   specMode   = 0;        // задание 5: M - карта / без карты / инвертированная
int   material   = 0;        // Қ1: F1 F2 F3
bool  colorLight = false;    // Қ2: C
bool  twoLights  = false;    // Қ3: T
bool  spotLight  = false;    // Қ4: F - фонарик из камеры
bool  cubesSpin  = true;     // Z

// только для --shots: поставить свет в конкретную точку (задание 1 - низко над полом)
bool      lightOverride = false;
glm::vec3 lightOverridePos(0.0f);

// своё время у каждой анимации: можно остановить одну, не трогая другие
float lightTime = 0.0f;
float cubeTime  = 0.0f;
float colorTime = 0.0f;

bool titleDirty    = true;
bool shotRequested = false;

const glm::vec3 LIGHT2_POS   = glm::vec3(-2.2f, 0.4f, 1.2f);   // Қ3: второй источник - слева спереди
const glm::vec3 LIGHT2_COLOR = glm::vec3(0.15f, 0.35f, 1.0f);  //      синий
const glm::vec3 ROW_LIGHT_POS = glm::vec3(0.0f, 0.3f, -1.25f); // задание 4: между первыми двумя кубами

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

void aimMainView() { aimCamera({0.0f, 1.6f, 5.5f}, {0.0f, -1.0f, -1.0f}); }
void aimRowView()  { aimCamera({0.0f, 1.3f, 4.0f}, {0.0f, -0.3f, -12.0f}); }

void resetState() {
    aimMainView();
    useBlinn = true;
    shininess = 32.0f;
    lightMoving = true;
    attPreset = 0;
    rowScene = false;
    specMode = 0;
    material = 0;
    colorLight = twoLights = spotLight = false;
    cubesSpin = true;
    lightOverride = false;
    lightTime = cubeTime = colorTime = 0.0f;
    titleDirty = true;
}

// задание 3: формула из задания, только вместо glfwGetTime() - своё время света,
// чтобы Space мог его остановить
glm::vec3 currentLightPos() {
    if (lightOverride) return lightOverridePos;
    if (rowScene)      return ROW_LIGHT_POS;
    float t = lightTime;
    return glm::vec3(2.0f * sin(t * 0.7f),
                     1.0f + 0.5f * sin(t * 0.4f),
                     2.0f * cos(t * 0.7f));
}

glm::vec3 currentLightColor() {
    if (colorLight)                                     // Қ2
        return glm::vec3(sin(colorTime * 2.0f) * 0.5f + 0.5f,
                         sin(colorTime * 0.7f) * 0.5f + 0.5f,
                         sin(colorTime * 1.3f) * 0.5f + 0.5f);
    if (twoLights) return glm::vec3(1.0f, 0.2f, 0.1f);  // Қ3: первый - красный
    return glm::vec3(1.0f);
}

void updateTitle(GLFWwindow* window) {
    char title[320];
    std::snprintf(title, sizeof(title), "Week 14 | %s | shininess %.1f | att %s | %s | %s%s%s%s%s%s",
        useBlinn ? "Blinn-Phong" : "Phong", shininess, ATT[attPreset].name,
        SPEC_NAMES[specMode], MATERIALS[material].name,
        rowScene ? " | row" : "",
        colorLight ? " | color" : "", twoLights ? " | 2 lights" : "",
        spotLight ? " | spotlight" : "",
        lightMoving ? "" : " | light stopped");
    glfwSetWindowTitle(window, title);
}

void framebuffer_size_callback(GLFWwindow*, int width, int height) {
    gWidth  = width;
    gHeight = height;
    glViewport(0, 0, width, height);
}

// Қ1: та же F-клавиша второй раз - обратно к обычному ящику
void selectMaterial(int m) {
    material = (material == m) ? 0 : m;
    shininess = MATERIALS[material].shininess;
}

// одиночные нажатия: переключатели (B - отдельно, в processInput)
void key_callback(GLFWwindow*, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    switch (key) {
    case GLFW_KEY_SPACE: lightMoving = !lightMoving; break;
    case GLFW_KEY_0: attPreset = 0; break;
    case GLFW_KEY_1: attPreset = 1; break;
    case GLFW_KEY_2: attPreset = 2; break;
    case GLFW_KEY_3: attPreset = 3; break;
    case GLFW_KEY_L:
        rowScene = !rowScene;
        if (rowScene) aimRowView(); else aimMainView();
        break;
    case GLFW_KEY_M:  specMode = (specMode + 1) % 3; break;
    case GLFW_KEY_F1: selectMaterial(1); break;
    case GLFW_KEY_F2: selectMaterial(2); break;
    case GLFW_KEY_F3: selectMaterial(3); break;
    case GLFW_KEY_C:  colorLight = !colorLight; break;
    case GLFW_KEY_T:  twoLights  = !twoLights;  break;
    case GLFW_KEY_F:  spotLight  = !spotLight;  break;
    case GLFW_KEY_Z:
        cubesSpin = !cubesSpin;
        if (!cubesSpin) cubeTime = 0.0f;
        break;
    case GLFW_KEY_P: shotRequested = true; break;
    case GLFW_KEY_R: resetState();         break;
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

    // задание 1: переключатель по фронту нажатия - иначе мигает каждый кадр, пока держим
    bool bNow = glfwGetKey(window, GLFW_KEY_B) == GLFW_PRESS;
    if (bNow && !bWas) { useBlinn = !useBlinn; titleDirty = true; }
    bWas = bNow;

    // задание 2: умножаем, а не прибавляем - от 2 до 256 одинаково быстро (~2.5 с на удвоение)
    float old = shininess;
    if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS)
        shininess = std::min(256.0f, shininess * (1.0f + 1.5f * dt));
    if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS)
        shininess = std::max(2.0f, shininess / (1.0f + 1.5f * dt));
    if (shininess != old) titleDirty = true;

    float speed = (rowScene ? 6.0f : 2.5f) * dt;   // ряд длинный - 40 единиц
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

const char* LIT_VS = R"(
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
uniform vec2 uvScale;          // пол: текстура повторяется, а не растягивается

void main() {
    FragPos     = vec3(model * vec4(aPos, 1.0));
    Normal      = normalMatrix * aNormal;
    vTexCoord   = aTexCoord * uvScale;
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

const char* LIT_FS = R"(
#version 330 core
// шаг 2: структуры ВЫШЕ uniform'ов (ошибка 2: иначе undeclared identifier)
struct Material {
    vec3  ambient;
    vec3  diffuse;
    vec3  specular;
    float shininess;
};

struct Light {
    vec3  position;
    vec3  ambient;
    vec3  diffuse;
    vec3  specular;
    float Kc, Kl, Kq;
};

in vec3 FragPos;
in vec3 Normal;
in vec2 vTexCoord;

out vec4 FragColor;

uniform Material material;
uniform Light    light;
uniform Light    light2;           // Қ3
uniform bool     twoLights;

uniform vec3 viewPos;              // шаг 1: камера - обновляется каждый кадр
uniform sampler2D diffuseMap;      // блок 0
uniform sampler2D specularMap;     // блок 1 (шаг 4)

uniform bool  useBlinn;            // задание 1
uniform int   specMode;            // задание 5: 0 карта, 1 без карты, 2 инвертированная

uniform bool  spotOn;              // Қ4
uniform vec3  spotDir;
uniform float cutOff;              // косинусы, не углы
uniform float outerCutOff;

vec3 calcLight(Light L, vec3 norm, vec3 viewDir, vec3 texColor, vec3 specMap, bool spot) {
    vec3 lightDir = normalize(L.position - FragPos);

    vec3 ambient = L.ambient * material.ambient * texColor;

    float diff   = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = L.diffuse * (diff * material.diffuse) * texColor;

    float spec;
    if (useBlinn) {
        // шаг 3: середина между "на свет" и "на камеру" - СУММА (ошибка 3)
        vec3 halfway = normalize(lightDir + viewDir);
        spec = pow(max(dot(norm, halfway), 0.0), material.shininess);
    } else {
        // задание 1: классический Фонг - отражённый луч против направления на камеру
        vec3 reflectDir = reflect(-lightDir, norm);
        spec = pow(max(dot(reflectDir, viewDir), 0.0), material.shininess);
    }
    vec3 specular = L.specular * spec * material.specular * specMap;

    if (spot) {                    // Қ4: вне конуса остаётся только ambient, край - плавный
        float theta     = dot(lightDir, normalize(-spotDir));
        float intensity = smoothstep(outerCutOff, cutOff, theta);
        diffuse  *= intensity;
        specular *= intensity;
    }

    // шаг 5: ослабление - на ВСЕ три составляющие (ошибка 5)
    float d   = length(L.position - FragPos);
    float att = 1.0 / (L.Kc + L.Kl * d + L.Kq * d * d);
    ambient  *= att;
    diffuse  *= att;
    specular *= att;

    return ambient + diffuse + specular;
}

void main() {
    vec3 norm    = normalize(Normal);
    vec3 viewDir = normalize(viewPos - FragPos);

    vec3 texColor = texture(diffuseMap, vTexCoord).rgb;
    vec3 specMap  = texture(specularMap, vTexCoord).rgb;     // шаг 4: сколько блестит эта точка
    if (specMode == 1)      specMap = vec3(1.0);              // задание 5а: карта выключена
    else if (specMode == 2) specMap = vec3(1.0) - specMap;    // задание 5ә: инверсия

    vec3 result = calcLight(light, norm, viewDir, texColor, specMap, spotOn);
    if (twoLights)                                            // Қ3: вклады просто складываются
        result += calcLight(light2, norm, viewDir, texColor, specMap, false);

    FragColor = vec4(result, 1.0);
}
)";

// задание 3: сам источник - маленький куб без освещения (свой простейший шейдер)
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
uniform vec3 lampColor;          // белый, а в Қ2/Қ3 - цвет своего света
void main() { FragColor = vec4(lampColor, 1.0); }
)";

// 36 вершин: x y z | u v | nx ny nz  -> stride 8 (без изменений с 13-й недели)
const float cubeVertices[] = {
    // перед (z = +0.5), нормаль (0, 0, 1)
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  0.0f,  1.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,   0.0f,  0.0f,  1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   0.0f,  0.0f,  1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  0.0f,  1.0f,
    // зад (z = -0.5), нормаль (0, 0, -1)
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

// кубы стоят дальше орбиты света (радиус 2), чтобы лампа сквозь них не проходила
const glm::vec3 cubePositions[] = {
    { 0.0f,  0.0f,  0.0f},
    { 2.6f,  0.3f, -2.6f},
    {-2.6f, -0.4f, -1.8f},
    { 1.0f, -0.8f, -4.2f},
    {-1.8f,  0.8f, -4.6f},
};
const int CUBE_N = sizeof(cubePositions) / sizeof(cubePositions[0]);

// задание 4: >= 8 кубов от z = 0 до z = -40. Шаг 2.5: при "дистанции 7" свет у первых двух
// кубов уже слабый (1 / (1 + 0.7 + 1.8) = 0.29 на расстоянии 1), а третий на ~4 - почти чёрный
const int   ROW_N     = 17;
const float FLOOR_TOP = -1.6f;   // поверхность пола в основной сцене

glm::vec3 rowCubePos(int i) {
    float z = -40.0f * i / (ROW_N - 1);
    return glm::vec3((i % 2 == 0) ? -0.8f : 0.8f, 0.0f, z);   // змейкой - не закрывают друг друга
}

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

// кадр из заднего буфера (до swap), строки снизу вверх
std::vector<unsigned char> grabFrame() {
    std::vector<unsigned char> px((size_t)gWidth * gHeight * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, gWidth, gHeight, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    return px;
}

// несколько кадров рядом в одной картинке (задание 3: три положения света в одном файле)
void savePanels(const std::string& path, const std::vector<std::vector<unsigned char>>& frames) {
    const int k = (int)frames.size(), W = gWidth * k, row = gWidth * 3;
    std::vector<unsigned char> out((size_t)W * gHeight * 3);
    for (int y = 0; y < gHeight; y++)
        for (int p = 0; p < k; p++)
            std::memcpy(&out[((size_t)y * W + (size_t)p * gWidth) * 3], &frames[p][(size_t)y * row], row);
    stbi_flip_vertically_on_write(1);   // у OpenGL первая строка - нижняя
    if (stbi_write_png(path.c_str(), W, gHeight, 3, out.data(), W * 3))
        std::cout << "скриншот: " << path << std::endl;
    else
        std::cerr << "не удалось сохранить " << path << std::endl;
}

// --- режим --shots: все скриншоты для сдачи с заданной камерой и замороженным временем ---
// у одного файла может быть несколько панелей - они кладутся рядом слева направо
struct Shot { const char* file; std::vector<std::function<void()>> panels; };

std::vector<Shot> makeShots() {
    // Блик виден, только если камера стоит около "зеркального" направления света.
    // Поэтому в статичных кадрах свет ставится вручную: чуть левее камеры, на уровне куба -
    // отражение от передней грани первого куба попадает в камеру около центральной стойки рамки.
    auto still = [] {
        cubesSpin = false; cubeTime = 0.0f; lightMoving = false;
        lightOverride = true; lightOverridePos = glm::vec3(-0.5f, 0.25f, 2.0f);
        aimCamera({0.0f, 0.8f, 5.0f}, {0.0f, -0.1f, -0.8f});
    };
    // ближе к кубу - видно, какие части рамки блестят, а какие нет
    auto closeView = [=] { still(); aimCamera({0.6f, 0.35f, 2.6f}, {0.0f, -0.05f, 0.0f}); };
    // задание 1: весь пол блестит одинаково (карта выключена) - видна форма пятна целиком;
    // свет низко над полом, камера смотрит вдоль пола
    auto grazing = [](bool blinn, float s) {
        cubesSpin = false; lightMoving = false; specMode = 1;
        lightOverride = true; lightOverridePos = glm::vec3(0.0f, FLOOR_TOP + 0.25f, 1.6f);
        shininess = s; useBlinn = blinn;
        aimCamera({0.0f, FLOOR_TOP + 1.1f, 5.0f}, {0.0f, FLOOR_TOP, 0.6f});
    };
    // задание 3: свет ходит по своей орбите (формула из задания), блик скользит по полу и кубам
    auto moving = [](float t) {
        cubesSpin = false; lightMoving = false; lightTime = t;
        aimCamera({0.0f, 1.6f, 5.5f}, {0.0f, -1.0f, -1.0f});
    };
    auto row = [](int a) {
        rowScene = true; attPreset = a; cubesSpin = false; cubeTime = 0.7f; lightMoving = false;
        aimRowView();
    };
    return {
        {"01-basic.png",            {[=] { still(); }}},
        {"02-phong.png",            {[=] { grazing(false, 8.0f); }}},
        {"03-blinn.png",            {[=] { grazing(true,  8.0f); }}},
        {"04-shin-2.png",           {[=] { closeView(); shininess = 2.0f; }}},
        {"05-shin-32.png",          {[=] { closeView(); shininess = 32.0f; }}},
        {"06-shin-256.png",         {[=] { closeView(); shininess = 256.0f; }}},
        {"07-light-moving.png",     {[=] { moving(3.4f); },
                                     [=] { moving(4.5f); },
                                     [=] { moving(5.6f); }}},
        {"08-att-7.png",            {[=] { row(1); }}},
        {"08b-att-20.png",          {[=] { row(2); }}},
        {"09-att-100.png",          {[=] { row(3); }}},
        {"10-no-specmap.png",       {[=] { closeView(); specMode = 1; }}},
        {"11-inverted-specmap.png", {[=] { closeView(); specMode = 2; }}},
        // дополнительные
        // без карты: блеск задаёт только материал, на всей грани
        {"12-materials.png",        {[=] { closeView(); specMode = 1; selectMaterial(1); },
                                     [=] { closeView(); specMode = 1; selectMaterial(2); },
                                     [=] { closeView(); specMode = 1; selectMaterial(3); }}},
        {"13-color-light.png",      {[=] { still(); colorLight = true; colorTime = 0.4f; },
                                     [=] { still(); colorLight = true; colorTime = 2.0f; },
                                     [=] { still(); colorLight = true; colorTime = 3.6f; }}},
        {"14-two-lights.png",       {[=] { still(); twoLights = true; lightOverridePos = glm::vec3(1.6f, 0.5f, 1.6f);
                                           aimCamera({0.0f, 1.0f, 4.2f}, {0.0f, -0.2f, -0.4f}); }}},
        {"15-spotlight.png",        {[=] { still(); spotLight = true;
                                           aimCamera({0.4f, 0.9f, 3.4f}, {-0.5f, -1.0f, 0.6f}); }}},
    };
}

void setVec3 (unsigned int p, const char* name, glm::vec3 v) { glUniform3fv(glGetUniformLocation(p, name), 1, glm::value_ptr(v)); }
void setFloat(unsigned int p, const char* name, float v)     { glUniform1f (glGetUniformLocation(p, name), v); }
void setInt  (unsigned int p, const char* name, int v)       { glUniform1i (glGetUniformLocation(p, name), v); }

// шаг 2: поля структуры - через точку: "light.ambient", "light2.Kq" ...
void setLight(unsigned int p, const std::string& name, glm::vec3 pos, glm::vec3 color) {
    const AttPreset& a = ATT[attPreset];
    setVec3 (p, (name + ".position").c_str(), pos);
    setVec3 (p, (name + ".ambient").c_str(),  0.2f * color);
    setVec3 (p, (name + ".diffuse").c_str(),  0.8f * color);
    setVec3 (p, (name + ".specular").c_str(), 1.0f * color);
    setFloat(p, (name + ".Kc").c_str(), a.Kc);
    setFloat(p, (name + ".Kl").c_str(), a.Kl);
    setFloat(p, (name + ".Kq").c_str(), a.Kq);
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

    GLFWwindow* window = glfwCreateWindow(gWidth, gHeight, "Week 14 - Blinn-Phong", nullptr, nullptr);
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

    unsigned int shader = makeShader(LIT_VS, LIT_FS);
    unsigned int lamp   = makeShader(LAMP_VS, LAMP_FS);

    // новых атрибутов нет - VAO тот же, что в 13-й неделе
    unsigned int vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVertices), cubeVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(5 * sizeof(float)));
    glEnableVertexAttribArray(2);

    unsigned int diffuseTex  = loadTexture((std::string(ASSET_DIR) + "/container.png").c_str());
    unsigned int specularTex = loadTexture((std::string(ASSET_DIR) + "/container_specular.png").c_str());

    // шаг 4: номера блоков задаются один раз
    glUseProgram(shader);
    setInt(shader, "diffuseMap",  0);
    setInt(shader, "specularMap", 1);
    // ambient/diffuse материала - белые: цвет даёт текстура
    setVec3(shader, "material.ambient", glm::vec3(1.0f));
    setVec3(shader, "material.diffuse", glm::vec3(1.0f));

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_DEPTH_TEST);

    resetState();

    std::vector<Shot> shots;
    std::vector<std::vector<unsigned char>> panels;
    size_t shotIdx = 0, panelIdx = 0;
    int shotFrame = 0, manualShot = 0;
    if (shotMode) shots = makeShots();
    else
        std::cout << "B Фонг <-> Блинн-Фонг | [ / ] shininess | Space стоп свет\n"
                     "L ряд кубов | 0 1 2 3 ослабление 50 / 7 / 20 / 100 | M карта бликов: есть / нет / инверсия\n"
                     "F1 F2 F3 резина / пластик / хром | C цветной свет | T два источника | F фонарик\n"
                     "Z стоп кубы | P скриншот | R сброс | мышь, колесо, WASD - камера | Esc выход" << std::endl;

    float lastFrame = (float)glfwGetTime();
    float lastTitleTime = -1.0f;

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = (float)glfwGetTime();
        float dt = currentFrame - lastFrame;
        lastFrame = currentFrame;

        if (shotMode) {
            if (shotFrame == 0) { resetState(); shots[shotIdx].panels[panelIdx](); }
        } else {
            processInput(window, dt);
            if (lightMoving) lightTime += dt;   // задание 3: позиция меняется каждый кадр
            if (cubesSpin)   cubeTime  += dt;
            colorTime += dt;
        }

        if (titleDirty && currentFrame - lastTitleTime > 0.25f) {
            updateTitle(window);
            titleDirty = false;
            lastTitleTime = currentFrame;
        }

        glClearColor(0.02f, 0.02f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        float aspect = (float)gWidth / (float)gHeight;
        glm::mat4 projection = glm::perspective(glm::radians(fov), aspect, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(camPos, camPos + camFront, camUp);

        glm::vec3 lightColor = currentLightColor();
        glm::vec3 lightPos   = spotLight ? camPos : currentLightPos();   // Қ4: фонарик в руке камеры

        glUseProgram(shader);
        // шаг 1: камера двигается -> viewPos в цикле, а не один раз до него (ошибка 1)
        setVec3(shader, "viewPos", camPos);
        setVec3 (shader, "material.specular",  MATERIALS[material].specular);
        setFloat(shader, "material.shininess", shininess);              // задание 2
        setLight(shader, "light", lightPos, lightColor);
        setInt  (shader, "twoLights", twoLights);
        if (twoLights) setLight(shader, "light2", LIGHT2_POS, LIGHT2_COLOR);
        setInt  (shader, "useBlinn", useBlinn);
        setInt  (shader, "specMode", specMode);
        setInt  (shader, "spotOn", spotLight);
        setVec3 (shader, "spotDir", camFront);
        setFloat(shader, "cutOff",      cos(glm::radians(12.5f)));
        setFloat(shader, "outerCutOff", cos(glm::radians(17.5f)));
        glUniformMatrix4fv(glGetUniformLocation(shader, "view"),       1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));

        // шаг 4: каждая текстура - в свой блок (ошибка 4: без glActiveTexture обе попадут в 0)
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, diffuseTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, specularTex);
        glBindVertexArray(vao);

        int locModel  = glGetUniformLocation(shader, "model");
        int locNormal = glGetUniformLocation(shader, "normalMatrix");
        int locUV     = glGetUniformLocation(shader, "uvScale");
        auto drawLit = [&](const glm::mat4& model, glm::vec2 uv) {
            glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));   // 13-я неделя
            glUniformMatrix4fv(locModel,  1, GL_FALSE, glm::value_ptr(model));
            glUniformMatrix3fv(locNormal, 1, GL_FALSE, glm::value_ptr(normalMatrix));
            glUniform2fv(locUV, 1, glm::value_ptr(uv));
            glDrawArrays(GL_TRIANGLES, 0, 36);
        };

        const int n = rowScene ? ROW_N : CUBE_N;
        for (int i = 0; i < n; i++) {
            glm::mat4 model = glm::translate(glm::mat4(1.0f), rowScene ? rowCubePos(i) : cubePositions[i]);
            model = glm::rotate(model, cubeTime * (0.5f + (i % 5) * 0.3f), glm::vec3(0.3f, 1.0f, 0.0f));
            drawLit(model, glm::vec2(1.0f));
        }

        // пол - тот же куб, сплющенный; на нём лучше всего видна форма блика (задание 1)
        {
            glm::vec3 size   = rowScene ? glm::vec3(8.0f, 0.1f, 52.0f) : glm::vec3(14.0f, 0.1f, 14.0f);
            glm::vec3 center = rowScene ? glm::vec3(0.0f, -0.9f - 0.05f, -20.0f)
                                        : glm::vec3(0.0f, FLOOR_TOP - 0.05f, -1.0f);
            glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), center), size);
            drawLit(model, glm::vec2(size.x, size.z) / 2.0f);   // одна плитка текстуры = 2x2
        }

        // задание 3: источник света - тот же VAO, другая model и простейший шейдер
        if (!spotLight) {
            glUseProgram(lamp);
            glUniformMatrix4fv(glGetUniformLocation(lamp, "view"),       1, GL_FALSE, glm::value_ptr(view));
            glUniformMatrix4fv(glGetUniformLocation(lamp, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
            auto drawLamp = [&](glm::vec3 pos, glm::vec3 color) {
                glm::mat4 lampModel = glm::translate(glm::mat4(1.0f), pos);
                lampModel = glm::scale(lampModel, glm::vec3(0.12f));
                glUniformMatrix4fv(glGetUniformLocation(lamp, "model"), 1, GL_FALSE, glm::value_ptr(lampModel));
                setVec3(lamp, "lampColor", color);
                glDrawArrays(GL_TRIANGLES, 0, 36);
            };
            drawLamp(lightPos, lightColor);
            if (twoLights) drawLamp(LIGHT2_POS, LIGHT2_COLOR);
        }

        if (shotMode) {
            if (++shotFrame >= 3) {   // пара кадров, чтобы всё точно применилось
                panels.push_back(grabFrame());
                shotFrame = 0;
                if (++panelIdx == shots[shotIdx].panels.size()) {
                    savePanels(std::string(SHOT_DIR) + "/" + shots[shotIdx].file, panels);
                    panels.clear();
                    panelIdx = 0;
                    if (++shotIdx == shots.size()) glfwSetWindowShouldClose(window, true);
                }
            }
        } else if (shotRequested) {
            char name[64];
            std::snprintf(name, sizeof(name), "/shot-%02d.png", ++manualShot);
            savePanels(std::string(SHOT_DIR) + name, {grabFrame()});
            shotRequested = false;
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteTextures(1, &diffuseTex);
    glDeleteTextures(1, &specularTex);
    glDeleteProgram(shader);
    glDeleteProgram(lamp);

    glfwTerminate();
    return 0;
}
