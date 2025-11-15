/*
Maze screensaver with displacement map for walls.
C++17, OpenGL 3.3, GLFW, GLAD, GLM.
Author: generated helper
*/

#include <iostream>
#include <vector>
#include <cmath>
#include <string>
#include <fstream>
#include <sstream>
#include <random>
#include <chrono>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
// We'll use stb_image for image convenience if needed, but textures are generated procedurally.
#include "stb_image.h"

// ---------- Configuration ----------
const unsigned int SCR_WIDTH = 1280;
const unsigned int SCR_HEIGHT = 720;

float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;
bool firstMouse = true;

float yaw = -90.0f;
float pitch = 0.0f;
float fov = 60.0f;

// Camera
glm::vec3 cameraPos   = glm::vec3(0.0f, 1.6f,  3.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp    = glm::vec3(0.0f, 1.0f,  0.0f);

float deltaTime = 0.0f;
float lastFrame = 0.0f;

bool mouseCaptured = true;

// ---------- Utility: file read ----------
std::string readFile(const std::string &path)
{
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// ---------- Shader helper ----------
GLuint compileShader(const std::string &src, GLenum type)
{
    GLuint id = glCreateShader(type);
    const char* cstr = src.c_str();
    glShaderSource(id, 1, &cstr, nullptr);
    glCompileShader(id);
    int success;
    glGetShaderiv(id, GL_COMPILE_STATUS, &success);
    if(!success) {
        char info[1024];
        glGetShaderInfoLog(id, 1024, nullptr, info);
        std::cerr << "Shader compile error: " << info << std::endl;
    }
    return id;
}

GLuint createProgram(const std::string &vertSrc, const std::string &fragSrc)
{
    GLuint vert = compileShader(vertSrc, GL_VERTEX_SHADER);
    GLuint frag = compileShader(fragSrc, GL_FRAGMENT_SHADER);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vert);
    glAttachShader(prog, frag);
    glLinkProgram(prog);
    int success;
    glGetProgramiv(prog, GL_LINK_STATUS, &success);
    if(!success) {
        char info[1024];
        glGetProgramInfoLog(prog, 1024, nullptr, info);
        std::cerr << "Program link error: " << info << std::endl;
    }
    glDeleteShader(vert);
    glDeleteShader(frag);
    return prog;
}

// ---------- Maze generator (DFS) ----------
struct Cell {
    int x,y;
    bool visited = false;
    bool walls[4] = {true,true,true,true}; // top right bottom left
};
std::vector<Cell> grid;
int mazeW = 21; // odd numbers (cells)
int mazeH = 21;

int idx(int x, int y){ return y*mazeW + x; }

std::vector<Cell> generateMaze(int w, int h)
{
    mazeW = w; mazeH = h;
    grid.clear();
    grid.resize(w*h);
    for(int y=0;y<h;y++) for(int x=0;x<w;x++){
        grid[idx(x,y)].x=x; grid[idx(x,y)].y=y;
        grid[idx(x,y)].visited = false;
        for(int i=0;i<4;i++) grid[idx(x,y)].walls[i]=true;
    }

    std::vector<Cell*> stack;
    Cell* start = &grid[idx(1,1)];
    start->visited = true;
    stack.push_back(start);

    auto neighbors = [&](Cell* c){
        std::vector<Cell*> n;
        int x=c->x, y=c->y;
        const int dx[4] = {0,1,0,-1};
        const int dy[4] = {-1,0,1,0};
        for(int i=0;i<4;i++){
            int nx = x + dx[i]*2;
            int ny = y + dy[i]*2;
            if(nx>0 && nx<w-1 && ny>0 && ny<h-1){
                if(!grid[idx(nx,ny)].visited) n.push_back(&grid[idx(nx,ny)]);
            }
        }
        return n;
    };

    std::mt19937 rng((unsigned)std::chrono::high_resolution_clock::now().time_since_epoch().count());
    while(!stack.empty()){
        Cell* current = stack.back();
        auto n = neighbors(current);
        if(!n.empty()){
            std::uniform_int_distribution<int> dist(0, (int)n.size()-1);
            Cell* chosen = n[dist(rng)];
            // remove wall between current and chosen
            int dx = chosen->x - current->x;
            int dy = chosen->y - current->y;
            if(dx==2){
                // current right -> remove current wall right, chosen left
                current->walls[1]=false;
                chosen->walls[3]=false;
                grid[idx(current->x+1, current->y)].visited = true; // mark in-between as visited (corridor)
            } else if(dx==-2){
                current->walls[3]=false;
                chosen->walls[1]=false;
                grid[idx(current->x-1, current->y)].visited = true;
            } else if(dy==2){
                current->walls[2]=false;
                chosen->walls[0]=false;
                grid[idx(current->x, current->y+1)].visited = true;
            } else if(dy==-2){
                current->walls[0]=false;
                chosen->walls[2]=false;
                grid[idx(current->x, current->y-1)].visited = true;
            }
            chosen->visited = true;
            stack.push_back(chosen);
        } else {
            stack.pop_back();
        }
    }

    return grid;
}

// ---------- Build mesh for walls (each wall as quad) ----------
struct Vertex {
    glm::vec3 pos;
    glm::vec2 uv;
    glm::vec3 normal;
    glm::vec3 tangent;
};
std::vector<Vertex> vertices;
std::vector<unsigned int> indices;

void buildMazeMesh()
{
    vertices.clear();
    indices.clear();

    // cell size:
    float cell = 1.0f;
    float halfH = 1.0f; // wall height

    auto pushQuad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 uvA, glm::vec2 uvB, glm::vec2 uvC, glm::vec2 uvD) {
        glm::vec3 normal = glm::normalize(glm::cross(b-a, c-a));
        glm::vec3 tangent = glm::normalize(b-a);
        unsigned int start = vertices.size();
        vertices.push_back({a, uvA, normal, tangent});
        vertices.push_back({b, uvB, normal, tangent});
        vertices.push_back({c, uvC, normal, tangent});
        vertices.push_back({d, uvD, normal, tangent});
        indices.push_back(start+0); indices.push_back(start+1); indices.push_back(start+2);
        indices.push_back(start+2); indices.push_back(start+3); indices.push_back(start+0);
    };

    // iterate through grid cells; for any wall present, create a quad
    for(int y=0;y<mazeH;y++){
        for(int x=0;x<mazeW;x++){
            Cell &c = grid[idx(x,y)];
            // skip outer perimeter non-walls? We'll draw walls where cell has wall true
            // compute cell center
            float cx = (x - mazeW/2) * cell;
            float cz = (y - mazeH/2) * cell;
            // top wall (north) => between (x,y) and (x, y-1)
            if(c.walls[0]){
                glm::vec3 a = glm::vec3(cx - cell/2.0f, 0.0f, cz - cell/2.0f);
                glm::vec3 b = glm::vec3(cx + cell/2.0f, 0.0f, cz - cell/2.0f);
                glm::vec3 c2 = glm::vec3(cx + cell/2.0f, halfH*2.0f, cz - cell/2.0f);
                glm::vec3 d = glm::vec3(cx - cell/2.0f, halfH*2.0f, cz - cell/2.0f);
                pushQuad(a,b,c2,d, {0,0},{1,0},{1,1},{0,1});
            }
            // right wall (east)
            if(c.walls[1]){
                glm::vec3 a = glm::vec3(cx + cell/2.0f, 0.0f, cz - cell/2.0f);
                glm::vec3 b = glm::vec3(cx + cell/2.0f, 0.0f, cz + cell/2.0f);
                glm::vec3 c2 = glm::vec3(cx + cell/2.0f, halfH*2.0f, cz + cell/2.0f);
                glm::vec3 d = glm::vec3(cx + cell/2.0f, halfH*2.0f, cz - cell/2.0f);
                pushQuad(a,b,c2,d, {0,0},{1,0},{1,1},{0,1});
            }
            // bottom wall (south)
            if(c.walls[2]){
                glm::vec3 a = glm::vec3(cx + cell/2.0f, 0.0f, cz + cell/2.0f);
                glm::vec3 b = glm::vec3(cx - cell/2.0f, 0.0f, cz + cell/2.0f);
                glm::vec3 c2 = glm::vec3(cx - cell/2.0f, halfH*2.0f, cz + cell/2.0f);
                glm::vec3 d = glm::vec3(cx + cell/2.0f, halfH*2.0f, cz + cell/2.0f);
                pushQuad(a,b,c2,d, {0,0},{1,0},{1,1},{0,1});
            }
            // left wall (west)
            if(c.walls[3]){
                glm::vec3 a = glm::vec3(cx - cell/2.0f, 0.0f, cz + cell/2.0f);
                glm::vec3 b = glm::vec3(cx - cell/2.0f, 0.0f, cz - cell/2.0f);
                glm::vec3 c2 = glm::vec3(cx - cell/2.0f, halfH*2.0f, cz - cell/2.0f);
                glm::vec3 d = glm::vec3(cx - cell/2.0f, halfH*2.0f, cz + cell/2.0f);
                pushQuad(a,b,c2,d, {0,0},{1,0},{1,1},{0,1});
            }
        }
    }
}

// ---------- Generate procedural displacement map (simple noise) ----------
int TEXTURE_SIZE = 512;
std::vector<unsigned char> generateDisplacement(int size)
{
    std::vector<unsigned char> data(size*size);
    std::mt19937 rng(1337);
    std::uniform_real_distribution<float> dist(0.0f,1.0f);

    // simple value noise + smoothing
    for(int y=0;y<size;y++){
        for(int x=0;x<size;x++){
            float nx = (float)x/size*4.0f;
            float ny = (float)y/size*4.0f;
            // two-layered noise
            float v = 0.0f;
            v += 0.6f * dist(rng);
            v += 0.4f * ( ( (float)x/size ) * ( (float)y/size ) );
            // clamp
            v = glm::clamp(v, 0.0f, 1.0f);
            data[y*size + x] = (unsigned char)(v * 255.0f);
        }
    }
    // blur a bit for smoother displacement
    std::vector<unsigned char> tmp = data;
    int kernel = 2;
    for(int y=0;y<size;y++){
        for(int x=0;x<size;x++){
            int c=0;
            int sum=0;
            for(int ky=-kernel; ky<=kernel; ky++){
                for(int kx=-kernel; kx<=kernel; kx++){
                    int sx = (x+kx+size)%size;
                    int sy = (y+ky+size)%size;
                    sum += tmp[sy*size + sx];
                    c++;
                }
            }
            data[y*size + x] = sum / c;
        }
    }
    return data;
}

// ---------- Procedural albedo (pastel neon gradient) ----------
std::vector<unsigned char> generateAlbedo(int size)
{
    std::vector<unsigned char> data(size*size*3);
    for(int y=0;y<size;y++){
        for(int x=0;x<size;x++){
            float u = (float)x / (size-1);
            float v = (float)y / (size-1);
            // gradient from pink to purple with neon boost
            glm::vec3 c1 = glm::vec3(1.0f, 0.6f, 0.85f); // pastel pink
            glm::vec3 c2 = glm::vec3(0.6f, 0.1f, 0.9f);  // purple-magenta
            glm::vec3 color = glm::mix(c1, c2, (sin((u+v)*3.14159f)+1.0f)/2.0f);
            // slight vignetting
            float cx = u - 0.5f; float cy = v - 0.5f;
            float d = sqrt(cx*cx + cy*cy);
            color *= 1.0f - 0.4f * d;
            int idx = (y*size + x)*3;
            data[idx+0] = (unsigned char)(glm::clamp(color.r,0.0f,1.0f)*255);
            data[idx+1] = (unsigned char)(glm::clamp(color.g,0.0f,1.0f)*255);
            data[idx+2] = (unsigned char)(glm::clamp(color.b,0.0f,1.0f)*255);
        }
    }
    return data;
}

// ---------- Input callbacks ----------
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    glViewport(0,0,width,height);
}

void processInput(GLFWwindow *window)
{
    float cameraSpeed = 3.0f * deltaTime;
    if(glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        cameraPos += cameraSpeed * cameraFront;
    if(glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        cameraPos -= cameraSpeed * cameraFront;
    if(glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        cameraPos -= glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    if(glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        cameraPos += glm::normalize(glm::cross(cameraFront, cameraUp)) * cameraSpeed;
    if(glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        if(mouseCaptured) {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            mouseCaptured = false;
        } else {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            mouseCaptured = true;
            firstMouse = true;
        }
    }
}

void mouse_callback(GLFWwindow* window, double xpos, double ypos)
{
    if(!mouseCaptured) return;

    if(firstMouse){
        lastX = xpos; lastY = ypos; firstMouse=false;
    }
    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos; lastY = ypos;

    float sensitivity = 0.12f;
    xoffset *= sensitivity; yoffset *= sensitivity;

    yaw   += xoffset;
    pitch += yoffset;
    if(pitch > 89.0f) pitch = 89.0f;
    if(pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

// ---------- Main ----------
int main()
{
    // init GLFW
    if(!glfwInit()){
        std::cerr << "Failed to init GLFW\n";
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Maze Screensaver - Displacement Walls", NULL, NULL);
    if(!window){
        std::cerr << "Failed to create window\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    // load GL functions via glad
    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)){
        std::cerr << "Failed to init GLAD\n";
        return -1;
    }

    // compile shaders
    std::string vertSrc = readFile("src/shaders/wall.vert");
    std::string fragSrc = readFile("src/shaders/wall.frag");
    GLuint shader = createProgram(vertSrc, fragSrc);

    // generate maze
    generateMaze(21,21);
    buildMazeMesh();

    // create VAO/VBO/EBO
    GLuint VAO, VBO, EBO;
    glGenVertexArrays(1,&VAO);
    glGenBuffers(1,&VBO);
    glGenBuffers(1,&EBO);

    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size()*sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size()*sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    // attributes: pos(0) vec3, tex(1) vec2, normal(2) vec3, tangent(3) vec3
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,normal));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,tangent));

    glBindVertexArray(0);

    // generate procedural textures
    std::vector<unsigned char> disp = generateDisplacement(TEXTURE_SIZE);
    std::vector<unsigned char> alb = generateAlbedo(TEXTURE_SIZE);

    // displacement texture (R8)
    GLuint dispTex;
    glGenTextures(1,&dispTex);
    glBindTexture(GL_TEXTURE_2D, dispTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, TEXTURE_SIZE, TEXTURE_SIZE, 0, GL_RED, GL_UNSIGNED_BYTE, disp.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // albedo texture (RGB)
    GLuint albTex;
    glGenTextures(1,&albTex);
    glBindTexture(GL_TEXTURE_2D, albTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, TEXTURE_SIZE, TEXTURE_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, alb.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // OpenGL state
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    // uniforms
    glUseProgram(shader);
    glUniform1i(glGetUniformLocation(shader, "albedoMap"), 0);
    glUniform1i(glGetUniformLocation(shader, "displacementMap"), 1);
    float heightScale = 0.08f;
    glUniform1f(glGetUniformLocation(shader, "heightScale"), heightScale);

    // light
    glm::vec3 lightPos = glm::vec3(0.0f, 6.0f, 0.0f);

    // render loop
    while(!glfwWindowShouldClose(window)){
        float currentFrame = glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        // clear
        glClearColor(0.04f, 0.02f, 0.06f, 1.0f); // deep purple background
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // bind textures
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, albTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, dispTex);

        // camera matrices
        glm::mat4 projection = glm::perspective(glm::radians(fov), (float)SCR_WIDTH/(float)SCR_HEIGHT, 0.1f, 200.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 model = glm::mat4(1.0f);

        // send uniforms
        glUseProgram(shader);
        glUniformMatrix4fv(glGetUniformLocation(shader,"projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniformMatrix4fv(glGetUniformLocation(shader,"view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shader,"model"), 1, GL_FALSE, glm::value_ptr(model));
        glUniform3fv(glGetUniformLocation(shader,"viewPos"), 1, glm::value_ptr(cameraPos));
        glUniform3fv(glGetUniformLocation(shader,"lightPos"), 1, glm::value_ptr(lightPos));
        glUniform1f(glGetUniformLocation(shader,"heightScale"), heightScale);

        // draw maze
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, indices.size(), GL_UNSIGNED_INT, 0);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // cleanup
    glDeleteVertexArrays(1,&VAO);
    glDeleteBuffers(1,&VBO);
    glDeleteBuffers(1,&EBO);
    glDeleteProgram(shader);

    glfwTerminate();
    return 0;
}
