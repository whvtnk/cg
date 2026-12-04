// СРС 14-й недели: "Материалдар стенді"
// Ряд 1 - пять материалов (shininess 4 ... 256), ряд 2 - один материал на разном расстоянии.
// B Фонг/Блинн-Фонг, M карта бликов, N ослабление, P точечный свет/прожектор.
#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

// --- камера (9-я и 10-я недели) ---
glm::vec3 camPos   = glm::vec3(0.0f, 0.0f,  3.0f);
glm::vec3 camFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 camUp    = glm::vec3(0.0f, 1.0f,  0.0f);
float yaw = -90.0f, pitch = 0.0f, fov = 45.0f;
float lastX = 400.0f, lastY = 300.0f;
bool  firstMouse = true;
const float sensitivity = 0.1f;
const bool wslMode = std::getenv("WSL_DISTRO_NAME") != nullptr;   // WSLg: CAPTURED вместо DISABLED

int gWidth  = 800;
int gHeight = 600;

// --- стенд ---
// ряд 1: материал. Одна геометрия, меняются только shininess и material.specular
struct MatPreset { float shininess; glm::vec3 spec; const char* name; };
const MatPreset row1[5] = {
    {  4.0f, glm::vec3(0.1f), "rubber"  },   // A резеңке
    { 16.0f, glm::vec3(0.3f), "wood"    },   // B ағаш, лакталған
    { 32.0f, glm::vec3(0.6f), "plastic" },   // C пластик
    {128.0f, glm::vec3(0.9f), "metal"   },   // D жылтыратылған металл
    {256.0f, glm::vec3(1.0f), "chrome"  },   // E хром
};
const float ROW1_X[5] = {-4.0f, -2.0f, 0.0f, 2.0f, 4.0f};
const float ROW1_Y = 0.75f;

// ряд 2: расстояние. Материал C у всех, z - как в задании; ряд ниже первого, чтобы его не заслонять
const float ROW2_X[5] = {-4.0f, -2.0f,   0.0f,   2.0f,   4.0f};
const float ROW2_Z[5] = {-2.0f, -6.0f, -10.0f, -16.0f, -24.0f};
const float ROW2_Y = -1.0f;

// коэффициенты ослабления из задания
const float KC = 1.0f, KL = 0.09f, KQ = 0.032f;

// прожектор смотрит из источника в середину стенда
const glm::vec3 SCENE_CENTER = glm::vec3(0.0f, -0.3f, -6.0f);
const float CUT_OFF       = 12.5f;   // градусы, в шейдер идут косинусы
const float OUTER_CUT_OFF = 17.5f;

// свет ходит вдоль ряда 1: x от -5 до 5, один полный проход туда-обратно за 20 с
const float LIGHT_PERIOD = 20.0f;
const float LIGHT_Y = 0.7f, LIGHT_Z = 1.5f;

// --- четыре переключателя (видны в заголовке окна) ---
bool  useBlinn = true;    // B
bool  useMap   = true;    // M
bool  useAtt   = true;    // N
bool  spotOn   = false;   // P
float shinScale = 1.0f;   // [ ]  x0.5 ... x4, общий для всего стенда
bool  lightMoving = true; // Space (дополнительно: остановить свет)

float lightTime = 0.0f;
bool  titleDirty = true;
bool  shotRequested = false;

void updateFront() {
    pitch = std::max(-89.0f, std::min(89.0f, pitch));
    glm::vec3 dir;
    dir.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    dir.y = sin(glm::radians(pitch));
    dir.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    camFront = glm::normalize(dir);
}

void aimCamera(glm::vec3 pos, glm::vec3 target, float f = 45.0f) {
    glm::vec3 d = glm::normalize(target - pos);
    camPos = pos;
    pitch = glm::degrees(asin(d.y));
    yaw   = glm::degrees(atan2(d.z, d.x));
    fov   = f;
    updateFront();
}

void aimStand() { aimCamera({0.0f, 4.0f, 8.5f}, {0.0f, -0.4f, -5.0f}); }

void resetState() {
    aimStand();
    useBlinn = useMap = useAtt = true;
    spotOn = false;
    shinScale = 1.0f;
    lightMoving = true;
    lightTime = 0.0f;
    titleDirty = true;
}

glm::vec3 currentLightPos() {
    float w = 2.0f * 3.14159265f / LIGHT_PERIOD;
    return glm::vec3(5.0f * sin(w * lightTime), LIGHT_Y, LIGHT_Z);
}

void updateTitle(GLFWwindow* window) {
    char title[256];
    std::snprintf(title, sizeof(title),
        "SRS 14 | [B] %s | [M] map %s | [N] attenuation %s | [P] %s | [ ] shininess x%.2f%s",
        useBlinn ? "Blinn-Phong" : "Phong", useMap ? "ON" : "OFF", useAtt ? "ON" : "OFF",
        spotOn ? "spotlight" : "point", shinScale, lightMoving ? "" : " | light stopped");
    glfwSetWindowTitle(window, title);
}

void framebuffer_size_callback(GLFWwindow*, int w, int h) { gWidth = w; gHeight = h; glViewport(0, 0, w, h); }

void key_callback(GLFWwindow*, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    switch (key) {
    case GLFW_KEY_B: useBlinn = !useBlinn; break;
    case GLFW_KEY_M: useMap   = !useMap;   break;
    case GLFW_KEY_N: useAtt   = !useAtt;   break;
    case GLFW_KEY_P: spotOn   = !spotOn;   break;
    case GLFW_KEY_SPACE: lightMoving = !lightMoving; break;
    case GLFW_KEY_F12: shotRequested = true; break;
    case GLFW_KEY_R: resetState(); break;
    }
    titleDirty = true;
}

void cursor_enter_callback(GLFWwindow*, int) { firstMouse = true; }

void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    if (firstMouse) { lastX = (float)xpos; lastY = (float)ypos; firstMouse = false; }
    yaw   += ((float)xpos - lastX) * sensitivity;
    pitch += (lastY - (float)ypos) * sensitivity;
    lastX = (float)xpos;
    lastY = (float)ypos;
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
    fov = std::max(1.0f, std::min(45.0f, fov - (float)yoffset));
}

void processInput(GLFWwindow* window, float dt) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);

    // [ ] - один множитель на весь стенд: разница между кубами A..E сохраняется
    float old = shinScale;
    if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS) shinScale = std::min(4.0f, shinScale * (1.0f + 1.0f * dt));
    if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET)  == GLFW_PRESS) shinScale = std::max(0.5f, shinScale / (1.0f + 1.0f * dt));
    if (shinScale != old) titleDirty = true;

    float speed = 4.0f * dt;
    glm::vec3 right = glm::normalize(glm::cross(camFront, camUp));
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) camPos += speed * camFront;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) camPos -= speed * camFront;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) camPos -= speed * right;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) camPos += speed * right;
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

void main() {
    FragPos     = vec3(model * vec4(aPos, 1.0));
    Normal      = normalMatrix * aNormal;
    vTexCoord   = aTexCoord;
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

const char* LIT_FS = R"(
#version 330 core
// структуры - выше uniform'ов
struct Material {
    vec3  ambient;
    vec3  diffuse;
    vec3  specular;
    float shininess;
};

// точечный свет и прожектор - одна структура, у прожектора добавлены direction и два конуса
struct Light {
    vec3  position;
    vec3  direction;
    float cutOff;        // косинус внутреннего угла
    float outerCutOff;   // косинус внешнего угла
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
uniform vec3     viewPos;          // обновляется каждый кадр
uniform sampler2D diffuseMap;      // блок 0
uniform sampler2D specularMap;     // блок 1

uniform bool useBlinn;             // B
uniform bool useMap;               // M
uniform bool useAtt;               // N
uniform bool spotOn;               // P

void main() {
    vec3 norm     = normalize(Normal);
    vec3 lightDir = normalize(light.position - FragPos);
    vec3 viewDir  = normalize(viewPos - FragPos);
    vec3 texColor = texture(diffuseMap, vTexCoord).rgb;

    // M: без карты блестит вся грань одинаково
    vec3 specMap = useMap ? texture(specularMap, vTexCoord).rgb : vec3(1.0);

    vec3 ambient = light.ambient * material.ambient * texColor;

    float diff   = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = light.diffuse * (diff * material.diffuse) * texColor;

    float spec;
    if (useBlinn) {
        vec3 halfway = normalize(lightDir + viewDir);          // сумма, не разность
        spec = pow(max(dot(norm, halfway), 0.0), material.shininess);
    } else {
        vec3 reflectDir = reflect(-lightDir, norm);
        spec = pow(max(dot(reflectDir, viewDir), 0.0), material.shininess);
    }
    vec3 specular = light.specular * spec * material.specular * specMap;

    // P: мягкий край конуса. ambient не трогаем - иначе вне конуса всё станет чёрным
    if (spotOn) {
        float theta     = dot(lightDir, normalize(-light.direction));
        float epsilon   = light.cutOff - light.outerCutOff;
        float intensity = clamp((theta - light.outerCutOff) / epsilon, 0.0, 1.0);
        diffuse  *= intensity;
        specular *= intensity;
    }

    // N: ослабление на все три составляющие
    if (useAtt) {
        float d   = length(light.position - FragPos);
        float att = 1.0 / (light.Kc + light.Kl * d + light.Kq * d * d);
        ambient  *= att;
        diffuse  *= att;
        specular *= att;
    }

    FragColor = vec4(ambient + diffuse + specular, 1.0);
}
)";

// лампа - отдельный простейший шейдер, иначе она сама освещается и выходит серой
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
void main() { FragColor = vec4(1.0); }
)";

// 36 вершин: x y z | u v | nx ny nz
const float cubeVertices[] = {
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  0.0f,  1.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,   0.0f,  0.0f,  1.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 1.0f,   0.0f,  0.0f,  1.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   0.0f,  0.0f,  1.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  0.0f,  1.0f,

    -0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   0.0f,  0.0f, -1.0f,
    -0.5f,  0.5f, -0.5f,   1.0f, 1.0f,   0.0f,  0.0f, -1.0f,
     0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  0.0f, -1.0f,
     0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  0.0f, -1.0f,
     0.5f, -0.5f, -0.5f,   0.0f, 0.0f,   0.0f,  0.0f, -1.0f,
    -0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   0.0f,  0.0f, -1.0f,

    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f,  0.5f,   1.0f, 0.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   1.0f, 1.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   1.0f, 1.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,  -1.0f,  0.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,  -1.0f,  0.0f,  0.0f,

     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   1.0f,  0.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   0.0f, 1.0f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   0.0f, 0.0f,   1.0f,  0.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   1.0f,  0.0f,  0.0f,

    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f, -0.5f,   1.0f, 0.0f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 1.0f,   0.0f, -1.0f,  0.0f,
     0.5f, -0.5f,  0.5f,   1.0f, 1.0f,   0.0f, -1.0f,  0.0f,
    -0.5f, -0.5f,  0.5f,   0.0f, 1.0f,   0.0f, -1.0f,  0.0f,
    -0.5f, -0.5f, -0.5f,   0.0f, 0.0f,   0.0f, -1.0f,  0.0f,

    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  1.0f,  0.0f,
    -0.5f,  0.5f,  0.5f,   0.0f, 0.0f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f,  0.5f,   1.0f, 0.0f,   0.0f,  1.0f,  0.0f,
     0.5f,  0.5f, -0.5f,   1.0f, 1.0f,   0.0f,  1.0f,  0.0f,
    -0.5f,  0.5f, -0.5f,   0.0f, 1.0f,   0.0f,  1.0f,  0.0f,
};

unsigned int loadTexture(const char* path) {
    unsigned int id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    stbi_set_flip_vertically_on_load(true);
    int w, h, n;
    unsigned char* data = stbi_load(path, &w, &h, &n, 0);
    if (data) {
        GLenum fmt = (n == 4) ? GL_RGBA : GL_RGB;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
        std::cerr << path << "  " << w << "x" << h << "  арна: " << n << std::endl;
    } else {
        std::cerr << "Сурет жүктелмеді: " << path << std::endl;
    }
    stbi_image_free(data);
    return id;
}

std::vector<unsigned char> grabFrame() {
    std::vector<unsigned char> px((size_t)gWidth * gHeight * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, gWidth, gHeight, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    return px;
}

void savePng(const std::string& path, const std::vector<unsigned char>& px) {
    stbi_flip_vertically_on_write(1);
    if (stbi_write_png(path.c_str(), gWidth, gHeight, 3, px.data(), gWidth * 3))
        std::cerr << "скриншот: " << path << std::endl;
    else
        std::cerr << "не удалось сохранить " << path << std::endl;
}

// --report: те же формулы, что в шейдере, посчитанные на CPU - для сверки с ручным решением в README
void printReport() {
    std::printf("1) cos = 0.9, spec = 0.9^n\n");
    for (const MatPreset& m : row1) std::printf("   %-8s n = %3.0f   %.4g\n", m.name, m.shininess, std::pow(0.9, m.shininess));

    std::printf("\n2) att = 1 / (%.1f + %.2f d + %.3f d^2)\n", KC, KL, KQ);
    double first = 0.0, last = 0.0;
    for (int i = 0; i < 5; i++) {
        double d = -ROW2_Z[i], den = KC + KL * d + KQ * d * d, att = 1.0 / den;
        std::printf("   d = %4.0f   den = %7.3f   att = %.4f\n", d, den, att);
        if (i == 0) first = att;
        last = att;
    }
    std::printf("   first / last = %.2f\n", first / last);
    // фактические расстояния в сцене: свет в середине (x = 0), до центра каждого куба ряда 2
    std::printf("   в сцене (свет в (0, %.1f, %.1f)):", LIGHT_Y, LIGHT_Z);
    for (int i = 0; i < 5; i++) {
        glm::vec3 c(ROW2_X[i], ROW2_Y, ROW2_Z[i]);
        float d = glm::length(c - glm::vec3(0.0f, LIGHT_Y, LIGHT_Z));
        std::printf("  d=%.2f att=%.4f", d, 1.0f / (KC + KL * d + KQ * d * d));
    }
    std::printf("\n");

    glm::vec3 N(0, 1, 0), L(-0.707f, 0.707f, 0), V(0.966f, 0.259f, 0);
    glm::vec3 R = glm::reflect(-L, N), H = glm::normalize(L + V);
    float rv = glm::dot(R, V), nh = glm::dot(N, H);
    std::printf("\n3) R = (%.3f, %.3f, %.3f)  H = (%.3f, %.3f, %.3f)\n", R.x, R.y, R.z, H.x, H.y, H.z);
    std::printf("   R.V = %.4f (%.1f deg)   N.H = %.4f (%.1f deg)\n",
                rv, glm::degrees(std::acos(rv)), nh, glm::degrees(std::acos(nh)));
    std::printf("   n = 32: Phong %.4f   Blinn %.4f   Blinn n for equal spec = %.1f\n",
                std::pow(rv, 32.0f), std::pow(nh, 32.0f), 32.0f * std::log(rv) / std::log(nh));

    float co = std::cos(glm::radians(CUT_OFF)), oc = std::cos(glm::radians(OUTER_CUT_OFF)), eps = co - oc;
    std::printf("\n5) cutOff = %.5f  outerCutOff = %.5f  epsilon = %.5f\n", co, oc, eps);
    for (float a : {10.0f, 15.0f, 20.0f}) {
        float t = std::cos(glm::radians(a));
        std::printf("   %2.0f deg  cos = %.5f  (cos - outer) / eps = %+.4f  intensity = %.4f\n",
                    a, t, (t - oc) / eps, std::max(0.0f, std::min(1.0f, (t - oc) / eps)));
    }
}

// --shots: семь скриншотов задания с фиксированной камерой и временем
struct Shot { const char* file; std::function<void()> setup; };

float lightTimeAtX(float x) {   // когда свет проходит через x (на пути вправо)
    return std::asin(x / 5.0f) * LIGHT_PERIOD / (2.0f * 3.14159265f);
}

std::vector<Shot> makeShots() {
    auto still = [](float x) { lightMoving = false; lightTime = lightTimeAtX(x); };
    // свет перед B, камера справа: на грань C оба смотрят под ~60° - при таком скользящем
    // угле Фонг и Блинн-Фонг расходятся сильнее всего, отражение попадает в камеру
    // отражение попадает на центр грани C - там скрещиваются металлические планки
    auto closeC = [=] { still(-1.67f); aimCamera({2.5f, 1.0f, 2.0f}, {0.0f, 0.8f, 0.5f}, 16.0f); };
    return {
        {"01-stand.png",          [=] { still(0.0f); }},
        {"02-phong.png",          [=] { closeC(); useBlinn = false; }},
        {"03-blinn.png",          [=] { closeC(); useBlinn = true; }},
        {"04-no-specmap.png",     [=] { closeC(); useMap = false; }},
        {"05-no-attenuation.png", [=] { still(0.0f); useAtt = false; }},
        // ось конуса пересекает переднюю грань C (x ~ 0.5, y ~ 0.57) и уходит к ряду 2
        {"06-spotlight.png",      [=] { still(0.6f); spotOn = true;
                                        aimCamera({-1.2f, 2.4f, 5.5f}, {0.3f, 0.2f, -1.5f}); }},
        // свет чуть левее E, камера справа - лампа вне кадра, отражение в центре грани E
        {"07-closeup-E.png",      [=] { still(3.6f); aimCamera({4.6f, 1.0f, 2.4f}, {3.95f, 0.78f, 0.5f}, 35.0f); }},
    };
}

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "--report") { printReport(); return 0; }
    const bool shotMode  = mode == "--shots";
    const bool videoMode = mode == "--video";   // сырые RGB-кадры в stdout -> ffmpeg

    if (!glfwInit()) { std::cerr << "GLFW init failed\n"; return -1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    if (shotMode || videoMode) glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(gWidth, gHeight, "SRS 14 - material stand", nullptr, nullptr);
    if (!window) { std::cerr << "Window creation failed\n"; glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSwapInterval(1);

    if (!shotMode && !videoMode) {
        glfwSetInputMode(window, GLFW_CURSOR, wslMode ? GLFW_CURSOR_CAPTURED : GLFW_CURSOR_DISABLED);
        glfwSetCursorPosCallback(window, mouse_callback);
        glfwSetCursorEnterCallback(window, cursor_enter_callback);
        glfwSetScrollCallback(window, scroll_callback);
        glfwSetKeyCallback(window, key_callback);
        if (glfwRawMouseMotionSupported()) glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }

    if (gladLoadGL(glfwGetProcAddress) == 0) { std::cerr << "GLAD load failed\n"; glfwTerminate(); return -1; }
    glfwGetFramebufferSize(window, &gWidth, &gHeight);
    glViewport(0, 0, gWidth, gHeight);

    unsigned int shader = makeShader(LIT_VS, LIT_FS);
    unsigned int lamp   = makeShader(LAMP_VS, LAMP_FS);

    // один VAO на все кубы и лампу - разные только model и uniform'ы материала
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

    glUseProgram(shader);
    glUniform1i(glGetUniformLocation(shader, "diffuseMap"),  0);
    glUniform1i(glGetUniformLocation(shader, "specularMap"), 1);
    // постоянные параметры: цвет даёт текстура, свет белый, коэффициенты из задания
    glUniform3f(glGetUniformLocation(shader, "material.ambient"), 1.0f, 1.0f, 1.0f);
    glUniform3f(glGetUniformLocation(shader, "material.diffuse"), 1.0f, 1.0f, 1.0f);
    glUniform3f(glGetUniformLocation(shader, "light.ambient"),  0.2f, 0.2f, 0.2f);
    glUniform3f(glGetUniformLocation(shader, "light.diffuse"),  0.8f, 0.8f, 0.8f);
    glUniform3f(glGetUniformLocation(shader, "light.specular"), 1.0f, 1.0f, 1.0f);
    glUniform1f(glGetUniformLocation(shader, "light.Kc"), KC);
    glUniform1f(glGetUniformLocation(shader, "light.Kl"), KL);
    glUniform1f(glGetUniformLocation(shader, "light.Kq"), KQ);
    glUniform1f(glGetUniformLocation(shader, "light.cutOff"),      glm::cos(glm::radians(CUT_OFF)));
    glUniform1f(glGetUniformLocation(shader, "light.outerCutOff"), glm::cos(glm::radians(OUTER_CUT_OFF)));

    const int locModel  = glGetUniformLocation(shader, "model");
    const int locNormal = glGetUniformLocation(shader, "normalMatrix");
    const int locShin   = glGetUniformLocation(shader, "material.shininess");
    const int locSpec   = glGetUniformLocation(shader, "material.specular");

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_DEPTH_TEST);

    resetState();

    std::vector<Shot> shots;
    size_t shotIdx = 0;
    int shotFrame = 0, manualShot = 0, videoFrame = 0;
    const int   VIDEO_FPS = 30;
    const float VIDEO_LEN = 38.0f, VIDEO_SPOT_AT = 22.0f;   // проход света 20 с, затем P
    if (shotMode) shots = makeShots();
    if (videoMode) resetState();
    if (!shotMode && !videoMode)
        std::cout << "B Фонг/Блинн-Фонг | M карта бликов | N ослабление | P прожектор | [ ] shininess x0.5..x4\n"
                     "Space стоп свет | F12 скриншот | R сброс | мышь, колесо, WASD - камера | Esc выход" << std::endl;

    float lastFrame = (float)glfwGetTime();
    float lastTitleTime = -1.0f;

    while (!glfwWindowShouldClose(window)) {
        float now = (float)glfwGetTime();
        float dt = now - lastFrame;
        lastFrame = now;

        if (shotMode) {
            if (shotFrame == 0) { resetState(); shots[shotIdx].setup(); }
        } else if (videoMode) {
            // фиксированный шаг: видео ровно 30 кадров на секунду независимо от скорости рендера
            float t = (float)videoFrame / VIDEO_FPS;
            lightTime = t;
            spotOn = t >= VIDEO_SPOT_AT;
        } else {
            processInput(window, dt);
            if (lightMoving) lightTime += dt;
        }

        if (titleDirty && now - lastTitleTime > 0.25f) {
            updateTitle(window);
            titleDirty = false;
            lastTitleTime = now;
        }

        glClearColor(0.02f, 0.02f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 projection = glm::perspective(glm::radians(fov), (float)gWidth / gHeight, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(camPos, camPos + camFront, camUp);
        glm::vec3 lightPos = currentLightPos();
        glm::vec3 lightDir = glm::normalize(SCENE_CENTER - lightPos);   // прожектор - за светом каждый кадр

        glUseProgram(shader);
        glUniform3fv(glGetUniformLocation(shader, "viewPos"), 1, glm::value_ptr(camPos));   // в цикле!
        glUniform3fv(glGetUniformLocation(shader, "light.position"),  1, glm::value_ptr(lightPos));
        glUniform3fv(glGetUniformLocation(shader, "light.direction"), 1, glm::value_ptr(lightDir));
        glUniform1i(glGetUniformLocation(shader, "useBlinn"), useBlinn);
        glUniform1i(glGetUniformLocation(shader, "useMap"),   useMap);
        glUniform1i(glGetUniformLocation(shader, "useAtt"),   useAtt);
        glUniform1i(glGetUniformLocation(shader, "spotOn"),   spotOn);
        glUniformMatrix4fv(glGetUniformLocation(shader, "view"),       1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, diffuseTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, specularTex);
        glBindVertexArray(vao);

        auto drawCube = [&](glm::vec3 pos, const MatPreset& m) {
            glm::mat4 model = glm::translate(glm::mat4(1.0f), pos);
            glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
            glUniformMatrix4fv(locModel,  1, GL_FALSE, glm::value_ptr(model));
            glUniformMatrix3fv(locNormal, 1, GL_FALSE, glm::value_ptr(normalMatrix));
            // материал - внутри цикла, для каждого куба свой (иначе все пять одинаковые)
            glUniform1f (locShin, m.shininess * shinScale);
            glUniform3fv(locSpec, 1, glm::value_ptr(m.spec));
            glDrawArrays(GL_TRIANGLES, 0, 36);
        };
        for (int i = 0; i < 5; i++) drawCube({ROW1_X[i], ROW1_Y, 0.0f}, row1[i]);        // ряд 1: материалы
        for (int i = 0; i < 5; i++) drawCube({ROW2_X[i], ROW2_Y, ROW2_Z[i]}, row1[2]);   // ряд 2: всё как у C

        // лампа - маленький белый куб на месте источника
        glUseProgram(lamp);
        glm::mat4 lampModel = glm::scale(glm::translate(glm::mat4(1.0f), lightPos), glm::vec3(0.15f));
        glUniformMatrix4fv(glGetUniformLocation(lamp, "model"),      1, GL_FALSE, glm::value_ptr(lampModel));
        glUniformMatrix4fv(glGetUniformLocation(lamp, "view"),       1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(lamp, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glDrawArrays(GL_TRIANGLES, 0, 36);

        if (shotMode) {
            if (++shotFrame >= 3) {
                savePng(std::string(SHOT_DIR) + "/" + shots[shotIdx].file, grabFrame());
                shotFrame = 0;
                if (++shotIdx == shots.size()) glfwSetWindowShouldClose(window, true);
            }
        } else if (videoMode) {
            std::vector<unsigned char> px = grabFrame();   // снизу вверх - ffmpeg перевернёт (vflip)
            std::fwrite(px.data(), 1, px.size(), stdout);
            if (++videoFrame >= (int)(VIDEO_LEN * VIDEO_FPS)) glfwSetWindowShouldClose(window, true);
        } else if (shotRequested) {
            char name[64];
            std::snprintf(name, sizeof(name), "/shot-%02d.png", ++manualShot);
            savePng(std::string(SHOT_DIR) + name, grabFrame());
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
