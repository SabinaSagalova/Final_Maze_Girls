/*
Neon Brick Maze with THICK VOLUME WALLS + Advanced Features
C++17, OpenGL 3.3, GLFW, GLAD, GLM.
FEATURES: Collectible items, moving enemies, color themes, day/night cycle, particle effects
*/

#include <iostream>
#include <vector>
#include <cmath>
#include <string>
#include <fstream>
#include <sstream>
#include <random>
#include <chrono>
#include <algorithm>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// ---------- Configuration ----------
const unsigned int SCR_WIDTH = 1200;
const unsigned int SCR_HEIGHT = 800;

float lastX = SCR_WIDTH / 2.0f;
float lastY = SCR_HEIGHT / 2.0f;
bool firstMouse = true;

float yaw = -90.0f;
float pitch = 0.0f;
float fov = 60.0f;

// Camera
glm::vec3 cameraPos   = glm::vec3(0.0f, 1.6f,  0.0f);
glm::vec3 cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
glm::vec3 cameraUp    = glm::vec3(0.0f, 1.0f,  0.0f);

float deltaTime = 0.0f;
float lastFrame = 0.0f;

bool mouseCaptured = true;

// Effect controls
float emissivePower = 2.0f;
float rimPower = 3.0f;
float displacementStrength = 0.15f;
bool emissiveOn = true;
bool rimOn = true;
bool displacementOn = true;

// Collision detection
const float PLAYER_RADIUS = 0.3f;

// Global variables for buffers
GLuint VAO, VBO, EBO;
GLuint brickTexture, floorTexture, displacementTexture;
GLuint collectibleVAO, collectibleVBO, collectibleEBO;
GLuint enemyVAO, enemyVBO, enemyEBO;
unsigned int collectibleIndexCount, enemyIndexCount;

// ---------- NEW FEATURES ----------

// Color themes
enum ColorTheme {
    THEME_NEON_PURPLE,
    THEME_CYBER_GREEN,
    THEME_FIERY_RED,
    THEME_ICE_BLUE,
    THEME_GOLDEN
};

ColorTheme currentTheme = THEME_NEON_PURPLE;

// Collectible items
struct Collectible {
    glm::vec3 position;
    bool collected;
    float rotation;
    float bounce;
};

std::vector<Collectible> collectibles;

// Moving enemies
struct Enemy {
    glm::vec3 position;
    glm::vec3 target;
    float speed;
    float rotation;
    bool alive;
    std::vector<glm::vec3> path;
    int currentPathIndex;
};

std::vector<Enemy> enemies;

// Particle system
struct Particle {
    glm::vec3 position;
    glm::vec3 velocity;
    glm::vec3 color;
    float life;
    float size;
};

std::vector<Particle> particles;

// Game state
int score = 0;
bool gameWon = false;
float gameTime = 0.0f;
float dayNightCycle = 0.0f;

// ---------- Maze generator (DFS) ----------
struct Cell {
    int x,y;
    bool visited = false;
    bool walls[4] = {true,true,true,true}; // top right bottom left
};
std::vector<Cell> grid;
int mazeW = 9;
int mazeH = 9;

int idx(int x, int y){ return y*mazeW + x; }

std::vector<Cell> generateMaze(int w, int h)
{
    mazeW = w; mazeH = h;
    grid.clear();
    grid.resize(w*h);
    
    for(int y=0;y<h;y++) {
        for(int x=0;x<w;x++){
            grid[idx(x,y)].x = x;
            grid[idx(x,y)].y = y;
            grid[idx(x,y)].visited = false;
            for(int i=0;i<4;i++) grid[idx(x,y)].walls[i] = true;
        }
    }

    std::vector<Cell*> stack;
    
    Cell* start = &grid[idx(w/2, h/2)];
    start->visited = true;
    stack.push_back(start);

    auto getUnvisitedNeighbors = [&](Cell* c) {
        std::vector<Cell*> neighbors;
        int x = c->x, y = c->y;
        
        const int dx[4] = {0, 1, 0, -1};
        const int dy[4] = {-1, 0, 1, 0};
        
        for(int i=0; i<4; i++){
            int nx = x + dx[i];
            int ny = y + dy[i];
            
            if(nx >= 0 && nx < w && ny >= 0 && ny < h){
                if(!grid[idx(nx,ny)].visited) {
                    neighbors.push_back(&grid[idx(nx,ny)]);
                }
            }
        }
        return neighbors;
    };

    std::random_device rd;
    std::mt19937 rng(rd());
    
    while(!stack.empty()){
        Cell* current = stack.back();
        auto neighbors = getUnvisitedNeighbors(current);
        
        if(!neighbors.empty()){
            std::uniform_int_distribution<int> dist(0, neighbors.size()-1);
            Cell* chosen = neighbors[dist(rng)];
            
            int dx = chosen->x - current->x;
            int dy = chosen->y - current->y;
            
            if(dx == 1) {
                current->walls[1] = false;
                chosen->walls[3] = false;
            }
            else if(dx == -1) {
                current->walls[3] = false;
                chosen->walls[1] = false;
            }
            else if(dy == 1) {
                current->walls[2] = false;
                chosen->walls[0] = false;
            }
            else if(dy == -1) {
                current->walls[0] = false;
                chosen->walls[2] = false;
            }
            
            chosen->visited = true;
            stack.push_back(chosen);
        } else {
            stack.pop_back();
        }
    }

    return grid;
}

// ---------- NEW: Initialize game objects ----------
void initializeGameObjects() {
    collectibles.clear();
    enemies.clear();
    particles.clear();
    score = 0;
    gameWon = false;
    gameTime = 0.0f;
    
    float cellSize = 5.0f;
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> dist(-0.4f, 0.4f);
    
    // Create collectibles
    for(int y = 0; y < mazeH; y++) {
        for(int x = 0; x < mazeW; x++) {
            if((x + y) % 3 == 0) { // Place collectibles every 3 cells
                float worldX = (x - mazeW/2) * cellSize + dist(gen) * cellSize;
                float worldZ = (y - mazeH/2) * cellSize + dist(gen) * cellSize;
                collectibles.push_back({glm::vec3(worldX, 1.0f, worldZ), false, 0.0f, 0.0f});
            }
        }
    }
    
    // Create enemies (fewer than collectibles)
    for(int i = 0; i < 3; i++) {
        int x = 1 + i * 2;
        int y = 1 + i * 2;
        float worldX = (x - mazeW/2) * cellSize;
        float worldZ = (y - mazeH/2) * cellSize;
        
        Enemy enemy;
        enemy.position = glm::vec3(worldX, 0.5f, worldZ);
        enemy.speed = 1.5f + i * 0.5f;
        enemy.rotation = 0.0f;
        enemy.alive = true;
        enemy.currentPathIndex = 0;
        
        // Simple patrol path
        enemy.path.push_back(glm::vec3(worldX, 0.5f, worldZ));
        enemy.path.push_back(glm::vec3(worldX + 10, 0.5f, worldZ));
        enemy.path.push_back(glm::vec3(worldX + 10, 0.5f, worldZ + 10));
        enemy.path.push_back(glm::vec3(worldX, 0.5f, worldZ + 10));
        
        enemies.push_back(enemy);
    }
}

// ---------- NEW: Update game objects ----------
void updateGameObjects() {
    gameTime += deltaTime;
    dayNightCycle = sin(gameTime * 0.1f) * 0.5f + 0.5f;
    
    // Update collectibles
    for(auto& collectible : collectibles) {
        if(!collectible.collected) {
            collectible.rotation += deltaTime * 2.0f;
            collectible.bounce = sin(gameTime * 3.0f) * 0.2f;
        }
    }
    
    // Update enemies
    for(auto& enemy : enemies) {
        if(enemy.alive) {
            enemy.rotation += deltaTime * 3.0f;
            
            // Simple AI movement along path
            if(!enemy.path.empty()) {
                glm::vec3 target = enemy.path[enemy.currentPathIndex];
                glm::vec3 direction = glm::normalize(target - enemy.position);
                enemy.position += direction * enemy.speed * deltaTime;
                
                if(glm::length(target - enemy.position) < 0.5f) {
                    enemy.currentPathIndex = (enemy.currentPathIndex + 1) % enemy.path.size();
                }
            }
        }
    }
    
    // Update particles
    for(auto it = particles.begin(); it != particles.end(); ) {
        it->position += it->velocity * deltaTime;
        it->life -= deltaTime;
        it->velocity.y -= 5.0f * deltaTime; // gravity
        
        if(it->life <= 0.0f) {
            it = particles.erase(it);
        } else {
            ++it;
        }
    }
    
    // Check collectible collisions
    for(auto& collectible : collectibles) {
        if(!collectible.collected) {
            float dist = glm::length(collectible.position - cameraPos);
            if(dist < 1.5f) {
                collectible.collected = true;
                score += 10;
                
                // Create particle effect
                for(int i = 0; i < 15; i++) {
                    Particle p;
                    p.position = collectible.position;
                    p.velocity = glm::vec3(
                        (rand() % 100 - 50) * 0.01f,
                        (rand() % 100) * 0.02f,
                        (rand() % 100 - 50) * 0.01f
                    );
                    p.color = glm::vec3(1.0f, 1.0f, 0.0f);
                    p.life = 1.0f + (rand() % 100) * 0.01f;
                    p.size = 0.1f + (rand() % 100) * 0.001f;
                    particles.push_back(p);
                }
                
                std::cout << "Score: " << score << "! Collectibles remaining: "
                          << std::count_if(collectibles.begin(), collectibles.end(),
                             [](const Collectible& c) { return !c.collected; }) << std::endl;
            }
        }
    }
    
    // Check enemy collisions
    for(auto& enemy : enemies) {
        if(enemy.alive) {
            float dist = glm::length(enemy.position - cameraPos);
            if(dist < 1.2f) {
                // Game over or score penalty
                score = std::max(0, score - 5);
                std::cout << "Hit by enemy! Score: " << score << std::endl;
                
                // Push player back
                glm::vec3 pushDir = glm::normalize(cameraPos - enemy.position);
                cameraPos += pushDir * 2.0f;
            }
        }
    }
    
    // Check win condition
    if(!gameWon && std::all_of(collectibles.begin(), collectibles.end(),
       [](const Collectible& c) { return c.collected; })) {
        gameWon = true;
        std::cout << "CONGRATULATIONS! You collected all items! Final score: " << score << std::endl;
        
        // Create victory particle effect
        for(int i = 0; i < 50; i++) {
            Particle p;
            p.position = cameraPos;
            p.velocity = glm::vec3(
                (rand() % 100 - 50) * 0.02f,
                (rand() % 100) * 0.03f,
                (rand() % 100 - 50) * 0.02f
            );
            p.color = glm::vec3(1.0f, 0.5f, 0.0f);
            p.life = 2.0f + (rand() % 100) * 0.02f;
            p.size = 0.2f + (rand() % 100) * 0.002f;
            particles.push_back(p);
        }
    }
}

// ---------- NEW: Get theme colors ----------
glm::vec3 getThemeColor() {
    switch(currentTheme) {
        case THEME_NEON_PURPLE: return glm::vec3(1.0f, 0.5f, 1.0f);
        case THEME_CYBER_GREEN: return glm::vec3(0.0f, 1.0f, 0.5f);
        case THEME_FIERY_RED: return glm::vec3(1.0f, 0.3f, 0.1f);
        case THEME_ICE_BLUE: return glm::vec3(0.3f, 0.8f, 1.0f);
        case THEME_GOLDEN: return glm::vec3(1.0f, 0.84f, 0.0f);
        default: return glm::vec3(1.0f, 0.5f, 1.0f);
    }
}

glm::vec3 getThemeSecondary() {
    switch(currentTheme) {
        case THEME_NEON_PURPLE: return glm::vec3(0.9f, 0.4f, 1.0f);
        case THEME_CYBER_GREEN: return glm::vec3(0.2f, 0.8f, 0.6f);
        case THEME_FIERY_RED: return glm::vec3(1.0f, 0.6f, 0.2f);
        case THEME_ICE_BLUE: return glm::vec3(0.5f, 0.9f, 1.0f);
        case THEME_GOLDEN: return glm::vec3(1.0f, 0.9f, 0.3f);
        default: return glm::vec3(0.9f, 0.4f, 1.0f);
    }
}

// ---------- Collision detection ----------
bool checkCollision(float x, float z)
{
    float cellSize = 5.0f;
    int gridX = static_cast<int>(std::round(x / cellSize + mazeW / 2));
    int gridZ = static_cast<int>(std::round(z / cellSize + mazeH / 2));
    
    if (gridX < 0 || gridX >= mazeW || gridZ < 0 || gridZ >= mazeH)
        return true;
    
    Cell& cell = grid[idx(gridX, gridZ)];
    
    float cellWorldX = (gridX - mazeW / 2) * cellSize;
    float cellWorldZ = (gridZ - mazeH / 2) * cellSize;
    
    // Collision for THICK walls
    float wallThickness = 1.2f;
    
    if (cell.walls[0] && z < cellWorldZ - cellSize/2 + PLAYER_RADIUS + wallThickness) return true;
    if (cell.walls[1] && x > cellWorldX + cellSize/2 - PLAYER_RADIUS - wallThickness) return true;
    if (cell.walls[2] && z > cellWorldZ + cellSize/2 - PLAYER_RADIUS - wallThickness) return true;
    if (cell.walls[3] && x < cellWorldX - cellSize/2 + PLAYER_RADIUS + wallThickness) return true;
    
    return false;
}

// ---------- Build mesh ----------
struct Vertex {
    glm::vec3 pos;
    glm::vec2 uv;
    glm::vec3 normal;
};
std::vector<Vertex> vertices;
std::vector<unsigned int> indices;

void buildMazeMesh()
{
    vertices.clear();
    indices.clear();

    float cellSize = 5.0f;
    float wallHeight = 4.0f;
    float wallThickness = 1.2f; // THICK WALLS

    auto addQuad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 normal, bool isFloor = false) {
        unsigned int start = vertices.size();
        
        float width = glm::length(b - a);
        float height = glm::length(c - b);
        
        float uScale = isFloor ? 0.05f : 0.8f;
        float vScale = isFloor ? 0.05f : 0.8f;
        
        vertices.push_back({a, {0.0f, 0.0f}, normal});
        vertices.push_back({b, {width * uScale, 0.0f}, normal});
        vertices.push_back({c, {width * uScale, height * vScale}, normal});
        vertices.push_back({d, {0.0f, height * vScale}, normal});
        
        // Counter-clockwise winding order for front faces
        indices.push_back(start); indices.push_back(start+1); indices.push_back(start+2);
        indices.push_back(start+2); indices.push_back(start+3); indices.push_back(start);
    };

    // Add floor
    float floorSize = std::max(mazeW, mazeH) * cellSize * 1.2f;
    glm::vec3 floorNormal(0.0f, 1.0f, 0.0f);
    addQuad(
        glm::vec3(-floorSize, 0.0f, -floorSize),
        glm::vec3(floorSize, 0.0f, -floorSize),
        glm::vec3(floorSize, 0.0f, floorSize),
        glm::vec3(-floorSize, 0.0f, floorSize),
        floorNormal, true
    );

    // Add THICK VOLUME WALLS - COMPLETE BOXES with CORRECT FACE CULLING
    for(int y = 0; y < mazeH; y++) {
        for(int x = 0; x < mazeW; x++) {
            Cell &cell = grid[idx(x,y)];
            float worldX = (x - mazeW/2) * cellSize;
            float worldZ = (y - mazeH/2) * cellSize;
            
            float halfCell = cellSize / 2.0f;
            float halfThick = wallThickness / 2.0f;
            
            // THICK WALLS - each wall is a complete thick volume with ALL 6 faces
            if(cell.walls[0]) { // Top wall - COMPLETE BOX
                // Main front face (facing forward) - CORRECT ORDER
                glm::vec3 frontA(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontB(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontC(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 frontD(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(frontA, frontB, frontC, frontD, glm::vec3(0.0f, 0.0f, 1.0f));
                
                // Back face (facing into the cell) - CORRECT ORDER
                glm::vec3 backA(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell + halfThick);
                glm::vec3 backB(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell + halfThick);
                glm::vec3 backC(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell + halfThick);
                glm::vec3 backD(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell + halfThick);
                addQuad(backA, backB, backC, backD, glm::vec3(0.0f, 0.0f, -1.0f));
                
                // Top face - CORRECT ORDER
                glm::vec3 topA(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 topB(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 topC(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell + halfThick);
                glm::vec3 topD(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell + halfThick);
                addQuad(topA, topB, topC, topD, glm::vec3(0.0f, 1.0f, 0.0f));
                
                // Bottom face - CORRECT ORDER
                glm::vec3 bottomA(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell + halfThick);
                glm::vec3 bottomB(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell + halfThick);
                glm::vec3 bottomC(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 bottomD(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                addQuad(bottomA, bottomB, bottomC, bottomD, glm::vec3(0.0f, -1.0f, 0.0f));
                
                // Left side face - CORRECT ORDER
                glm::vec3 leftA(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell + halfThick);
                glm::vec3 leftB(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 leftC(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 leftD(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell + halfThick);
                addQuad(leftA, leftB, leftC, leftD, glm::vec3(-1.0f, 0.0f, 0.0f));
                
                // Right side face - CORRECT ORDER
                glm::vec3 rightA(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 rightB(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell + halfThick);
                glm::vec3 rightC(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell + halfThick);
                glm::vec3 rightD(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(rightA, rightB, rightC, rightD, glm::vec3(1.0f, 0.0f, 0.0f));
            }
            
            if(cell.walls[1]) { // Right wall - COMPLETE BOX
                // Main front face (facing right) - CORRECT ORDER
                glm::vec3 frontA(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontB(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 frontC(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 frontD(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(frontA, frontB, frontC, frontD, glm::vec3(-1.0f, 0.0f, 0.0f));
                
                // Back face (facing into the cell) - CORRECT ORDER
                glm::vec3 backA(worldX + halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 backB(worldX + halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 backC(worldX + halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 backD(worldX + halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(backA, backB, backC, backD, glm::vec3(1.0f, 0.0f, 0.0f));
                
                // Top face - CORRECT ORDER
                glm::vec3 topA(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 topB(worldX + halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 topC(worldX + halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 topD(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(topA, topB, topC, topD, glm::vec3(0.0f, 1.0f, 0.0f));
                
                // Bottom face - CORRECT ORDER
                glm::vec3 bottomA(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 bottomB(worldX + halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 bottomC(worldX + halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 bottomD(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                addQuad(bottomA, bottomB, bottomC, bottomD, glm::vec3(0.0f, -1.0f, 0.0f));
                
                // Front side face (facing forward) - CORRECT ORDER
                glm::vec3 frontSideA(worldX + halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontSideB(worldX + halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontSideC(worldX + halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 frontSideD(worldX + halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(frontSideA, frontSideB, frontSideC, frontSideD, glm::vec3(0.0f, 0.0f, -1.0f));
                
                // Back side face (facing backward) - CORRECT ORDER
                glm::vec3 backSideA(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 backSideB(worldX + halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 backSideC(worldX + halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 backSideD(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(backSideA, backSideB, backSideC, backSideD, glm::vec3(0.0f, 0.0f, 1.0f));
            }
            
            if(cell.walls[2]) { // Bottom wall - COMPLETE BOX
                // Main front face (facing backward) - CORRECT ORDER
                glm::vec3 frontA(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 frontB(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 frontC(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 frontD(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(frontA, frontB, frontC, frontD, glm::vec3(0.0f, 0.0f, -1.0f));
                
                // Back face (facing into the cell) - CORRECT ORDER
                glm::vec3 backA(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell - halfThick);
                glm::vec3 backB(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell - halfThick);
                glm::vec3 backC(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell - halfThick);
                glm::vec3 backD(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell - halfThick);
                addQuad(backA, backB, backC, backD, glm::vec3(0.0f, 0.0f, 1.0f));
                
                // Top face - CORRECT ORDER
                glm::vec3 topA(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 topB(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 topC(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell - halfThick);
                glm::vec3 topD(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell - halfThick);
                addQuad(topA, topB, topC, topD, glm::vec3(0.0f, 1.0f, 0.0f));
                
                // Bottom face - CORRECT ORDER
                glm::vec3 bottomA(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell - halfThick);
                glm::vec3 bottomB(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell - halfThick);
                glm::vec3 bottomC(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 bottomD(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                addQuad(bottomA, bottomB, bottomC, bottomD, glm::vec3(0.0f, -1.0f, 0.0f));
                
                // Left side face - CORRECT ORDER
                glm::vec3 leftA(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell - halfThick);
                glm::vec3 leftB(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 leftC(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 leftD(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell - halfThick);
                addQuad(leftA, leftB, leftC, leftD, glm::vec3(-1.0f, 0.0f, 0.0f));
                
                // Right side face - CORRECT ORDER
                glm::vec3 rightA(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 rightB(worldX + halfCell + halfThick, 0.0f, worldZ + halfCell - halfThick);
                glm::vec3 rightC(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell - halfThick);
                glm::vec3 rightD(worldX + halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(rightA, rightB, rightC, rightD, glm::vec3(1.0f, 0.0f, 0.0f));
            }
            
            if(cell.walls[3]) { // Left wall - COMPLETE BOX
                // Main front face (facing left) - CORRECT ORDER
                glm::vec3 frontA(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 frontB(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontC(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 frontD(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(frontA, frontB, frontC, frontD, glm::vec3(1.0f, 0.0f, 0.0f));
                
                // Back face (facing into the cell) - CORRECT ORDER
                glm::vec3 backA(worldX - halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 backB(worldX - halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 backC(worldX - halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 backD(worldX - halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(backA, backB, backC, backD, glm::vec3(-1.0f, 0.0f, 0.0f));
                
                // Top face - CORRECT ORDER
                glm::vec3 topA(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 topB(worldX - halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 topC(worldX - halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 topD(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(topA, topB, topC, topD, glm::vec3(0.0f, 1.0f, 0.0f));
                
                // Bottom face - CORRECT ORDER
                glm::vec3 bottomA(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 bottomB(worldX - halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 bottomC(worldX - halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 bottomD(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                addQuad(bottomA, bottomB, bottomC, bottomD, glm::vec3(0.0f, -1.0f, 0.0f));
                
                // Front side face (facing forward) - CORRECT ORDER
                glm::vec3 frontSideA(worldX - halfCell + halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontSideB(worldX - halfCell - halfThick, 0.0f, worldZ - halfCell - halfThick);
                glm::vec3 frontSideC(worldX - halfCell - halfThick, wallHeight, worldZ - halfCell - halfThick);
                glm::vec3 frontSideD(worldX - halfCell + halfThick, wallHeight, worldZ - halfCell - halfThick);
                addQuad(frontSideA, frontSideB, frontSideC, frontSideD, glm::vec3(0.0f, 0.0f, -1.0f));
                
                // Back side face (facing backward) - CORRECT ORDER
                glm::vec3 backSideA(worldX - halfCell - halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 backSideB(worldX - halfCell + halfThick, 0.0f, worldZ + halfCell + halfThick);
                glm::vec3 backSideC(worldX - halfCell + halfThick, wallHeight, worldZ + halfCell + halfThick);
                glm::vec3 backSideD(worldX - halfCell - halfThick, wallHeight, worldZ + halfCell + halfThick);
                addQuad(backSideA, backSideB, backSideC, backSideD, glm::vec3(0.0f, 0.0f, 1.0f));
            }
        }
    }
}

// ---------- NEW: Create simple sphere for collectibles ----------
void createCollectibleMesh() {
    std::vector<glm::vec3> collectibleVertices;
    std::vector<unsigned int> collectibleIndices;
    
    const int segments = 16;
    const int rings = 8;
    const float radius = 0.3f;
    
    for (int i = 0; i <= rings; i++) {
        float phi = glm::pi<float>() * i / rings;
        for (int j = 0; j <= segments; j++) {
            float theta = 2.0f * glm::pi<float>() * j / segments;
            
            float x = radius * sin(phi) * cos(theta);
            float y = radius * cos(phi);
            float z = radius * sin(phi) * sin(theta);
            
            collectibleVertices.push_back(glm::vec3(x, y, z));
        }
    }
    
    for (int i = 0; i < rings; i++) {
        for (int j = 0; j < segments; j++) {
            int first = i * (segments + 1) + j;
            int second = first + segments + 1;
            
            collectibleIndices.push_back(first);
            collectibleIndices.push_back(second);
            collectibleIndices.push_back(first + 1);
            
            collectibleIndices.push_back(second);
            collectibleIndices.push_back(second + 1);
            collectibleIndices.push_back(first + 1);
        }
    }
    
    glGenVertexArrays(1, &collectibleVAO);
    glGenBuffers(1, &collectibleVBO);
    glGenBuffers(1, &collectibleEBO);
    
    glBindVertexArray(collectibleVAO);
    glBindBuffer(GL_ARRAY_BUFFER, collectibleVBO);
    glBufferData(GL_ARRAY_BUFFER, collectibleVertices.size() * sizeof(glm::vec3), collectibleVertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, collectibleEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, collectibleIndices.size() * sizeof(unsigned int), collectibleIndices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    
    collectibleIndexCount = collectibleIndices.size();
}

// ---------- NEW: Create simple cube for enemies ----------
void createEnemyMesh() {
    std::vector<glm::vec3> enemyVertices = {
        // Front face
        {-0.4f, -0.4f,  0.4f}, { 0.4f, -0.4f,  0.4f}, { 0.4f,  0.4f,  0.4f}, {-0.4f,  0.4f,  0.4f},
        // Back face
        {-0.4f, -0.4f, -0.4f}, { 0.4f, -0.4f, -0.4f}, { 0.4f,  0.4f, -0.4f}, {-0.4f,  0.4f, -0.4f},
        // Top face
        {-0.4f,  0.4f, -0.4f}, { 0.4f,  0.4f, -0.4f}, { 0.4f,  0.4f,  0.4f}, {-0.4f,  0.4f,  0.4f},
        // Bottom face
        {-0.4f, -0.4f, -0.4f}, { 0.4f, -0.4f, -0.4f}, { 0.4f, -0.4f,  0.4f}, {-0.4f, -0.4f,  0.4f},
        // Right face
        { 0.4f, -0.4f, -0.4f}, { 0.4f,  0.4f, -0.4f}, { 0.4f,  0.4f,  0.4f}, { 0.4f, -0.4f,  0.4f},
        // Left face
        {-0.4f, -0.4f, -0.4f}, {-0.4f,  0.4f, -0.4f}, {-0.4f,  0.4f,  0.4f}, {-0.4f, -0.4f,  0.4f}
    };
    
    std::vector<unsigned int> enemyIndices = {
        0,1,2, 2,3,0,       // Front
        4,5,6, 6,7,4,       // Back
        8,9,10, 10,11,8,    // Top
        12,13,14, 14,15,12, // Bottom
        16,17,18, 18,19,16, // Right
        20,21,22, 22,23,20  // Left
    };
    
    glGenVertexArrays(1, &enemyVAO);
    glGenBuffers(1, &enemyVBO);
    glGenBuffers(1, &enemyEBO);
    
    glBindVertexArray(enemyVAO);
    glBindBuffer(GL_ARRAY_BUFFER, enemyVBO);
    glBufferData(GL_ARRAY_BUFFER, enemyVertices.size() * sizeof(glm::vec3), enemyVertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, enemyEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, enemyIndices.size() * sizeof(unsigned int), enemyIndices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    
    enemyIndexCount = enemyIndices.size();
}

// ---------- Texture generators ----------
std::vector<unsigned char> generateBrickTexture(int width, int height)
{
    std::vector<unsigned char> data(width * height * 3, 0);
    
    int brickWidth = width / 4;
    int brickHeight = height / 8;
    int mortarSize = brickWidth / 8;
    
    glm::vec3 brickColor1 = getThemeColor();
    glm::vec3 brickColor2 = getThemeSecondary();
    glm::vec3 mortarColor(0.08f, 0.03f, 0.12f);
    
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int brickRow = y / (brickHeight + mortarSize);
            int brickCol = x / (brickWidth + mortarSize);
            
            int localX = x % (brickWidth + mortarSize);
            int localY = y % (brickHeight + mortarSize);
            
            glm::vec3 color = mortarColor;
            
            if (localX >= mortarSize && localY >= mortarSize &&
                localX < brickWidth + mortarSize - 1 && localY < brickHeight + mortarSize - 1) {
                
                if ((brickRow + brickCol) % 2 == 0) {
                    color = brickColor1;
                } else {
                    color = brickColor2;
                }
                
                float variation = 0.8f + 0.2f * sin(x * 0.03f) * cos(y * 0.03f);
                color *= variation;
            }
            
            int index = (y * width + x) * 3;
            data[index] = (unsigned char)(color.r * 255);
            data[index + 1] = (unsigned char)(color.g * 255);
            data[index + 2] = (unsigned char)(color.b * 255);
        }
    }
    
    return data;
}

std::vector<unsigned char> generateDisplacementMap(int width, int height)
{
    std::vector<unsigned char> data(width * height, 0);
    
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int brickWidth = width / 4;
            int brickHeight = height / 8;
            int mortarSize = brickWidth / 8;
            
            int brickRow = y / (brickHeight + mortarSize);
            int brickCol = x / (brickWidth + mortarSize);
            
            int localX = x % (brickWidth + mortarSize);
            int localY = y % (brickHeight + mortarSize);
            
            float value = 0.0f;
            
            if (localX >= mortarSize && localY >= mortarSize &&
                localX < brickWidth + mortarSize - 1 && localY < brickHeight + mortarSize - 1) {
                
                float brickX = (localX - mortarSize) / float(brickWidth);
                float brickY = (localY - mortarSize) / float(brickHeight);
                
                float dx = (brickX - 0.5f) * 2.0f;
                float dy = (brickY - 0.5f) * 2.0f;
                float dist = sqrt(dx * dx + dy * dy);
                
                value = 1.0f - dist;
                value = glm::clamp(value, 0.0f, 1.0f);
                
                float noise = 0.7f + 0.3f * sin(x * 0.1f) * cos(y * 0.1f);
                value *= noise;
                
                value = pow(value, 1.5f);
                
            } else {
                value = 0.0f;
            }
            
            data[y * width + x] = (unsigned char)(value * 255);
        }
    }
    
    return data;
}

std::vector<unsigned char> generateFloorTexture(int width, int height)
{
    std::vector<unsigned char> data(width * height * 3);
    
    glm::vec3 floorColor1(1.0f, 0.95f, 0.7f);
    glm::vec3 floorColor2(0.95f, 0.9f, 0.6f);
    
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            float u = (float)x / width;
            float v = (float)y / height;
            
            float pattern = (sin(u * 10.0f) * sin(v * 10.0f) > 0.7f) ? 1.0f : 0.0f;
            glm::vec3 color = glm::mix(floorColor1, floorColor2, pattern * 0.2f);
            
            float noise = 0.97f + 0.03f * sin(x * 0.03f) * cos(y * 0.03f);
            color *= noise;
            
            int index = (y * width + x) * 3;
            data[index] = (unsigned char)(color.r * 255);
            data[index + 1] = (unsigned char)(color.g * 255);
            data[index + 2] = (unsigned char)(color.b * 255);
        }
    }
    
    return data;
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

// ---------- Input callbacks ----------
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
}

void processInput(GLFWwindow *window)
{
    if(glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    float cameraSpeed = 8.0f * deltaTime;
    
    glm::vec3 oldPos = cameraPos;
    glm::vec3 newPos = cameraPos;

    if(glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
        newPos += cameraSpeed * glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z));
    }
    if(glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
        newPos -= cameraSpeed * glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z));
    }
    if(glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
        newPos -= glm::normalize(glm::cross(glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z)), cameraUp)) * cameraSpeed;
    }
    if(glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
        newPos += glm::normalize(glm::cross(glm::normalize(glm::vec3(cameraFront.x, 0.0f, cameraFront.z)), cameraUp)) * cameraSpeed;
    }

    if (!checkCollision(newPos.x, newPos.z)) {
        cameraPos = newPos;
    } else {
        glm::vec3 slideX = glm::vec3(newPos.x, oldPos.y, oldPos.z);
        if (!checkCollision(slideX.x, slideX.z)) {
            cameraPos = slideX;
        } else {
            glm::vec3 slideZ = glm::vec3(oldPos.x, oldPos.y, newPos.z);
            if (!checkCollision(slideZ.x, slideZ.z)) {
                cameraPos = slideZ;
            }
        }
    }

    static bool keysLastState[8] = {false};
    
    // Existing controls
    bool eCurrent = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    if(eCurrent && !keysLastState[0]) {
        emissiveOn = !emissiveOn;
        std::cout << "Emissive: " << (emissiveOn ? "ON" : "OFF") << std::endl;
    }
    keysLastState[0] = eCurrent;
    
    bool rCurrent = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
    if(rCurrent && !keysLastState[1]) {
        rimOn = !rimOn;
        std::cout << "Rim lighting: " << (rimOn ? "ON" : "OFF") << std::endl;
    }
    keysLastState[1] = rCurrent;
    
    bool tCurrent = glfwGetKey(window, GLFW_KEY_T) == GLFW_PRESS;
    if(tCurrent && !keysLastState[2]) {
        displacementOn = !displacementOn;
        std::cout << "Displacement mapping: " << (displacementOn ? "ON" : "OFF") << std::endl;
    }
    keysLastState[2] = tCurrent;
    
    bool mCurrent = glfwGetKey(window, GLFW_KEY_M) == GLFW_PRESS;
    if(mCurrent && !keysLastState[3]) {
        std::cout << "Generating new maze..." << std::endl;
        grid = generateMaze(mazeW, mazeH);
        buildMazeMesh();
        initializeGameObjects();
        
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
        
        cameraPos = glm::vec3(0.0f, 1.6f, 0.0f);
        yaw = -90.0f;
        pitch = 0.0f;
        cameraFront = glm::vec3(0.0f, 0.0f, -1.0f);
        
        std::cout << "New maze generated!" << std::endl;
    }
    keysLastState[3] = mCurrent;
    
    // NEW: Theme cycling
    bool cCurrent = glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS;
    if(cCurrent && !keysLastState[4]) {
        currentTheme = static_cast<ColorTheme>((currentTheme + 1) % 5);
        std::cout << "Theme changed!" << std::endl;
        
        // Regenerate textures with new theme
        auto brickData = generateBrickTexture(512, 512);
        glBindTexture(GL_TEXTURE_2D, brickTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 512, 512, 0, GL_RGB, GL_UNSIGNED_BYTE, brickData.data());
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    keysLastState[4] = cCurrent;
    
    // NEW: Debug info
    bool iCurrent = glfwGetKey(window, GLFW_KEY_I) == GLFW_PRESS;
    if(iCurrent && !keysLastState[5]) {
        std::cout << "=== GAME INFO ===" << std::endl;
        std::cout << "Score: " << score << std::endl;
        std::cout << "Collectibles: " << std::count_if(collectibles.begin(), collectibles.end(),
                   [](const Collectible& c) { return !c.collected; }) << " remaining" << std::endl;
        std::cout << "Enemies: " << enemies.size() << " active" << std::endl;
        std::cout << "Game Time: " << (int)gameTime << "s" << std::endl;
    }
    keysLastState[5] = iCurrent;
}

void mouse_callback(GLFWwindow* window, double xpos, double ypos)
{
    if(!mouseCaptured) return;

    if(firstMouse){
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
        return;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos;
    lastX = xpos;
    lastY = ypos;

    float sensitivity = 0.1f;
    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw += xoffset;
    pitch += yoffset;

    if(pitch > 89.0f) pitch = 89.0f;
    if(pitch < -89.0f) pitch = -89.0f;

    glm::vec3 front;
    front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    front.y = sin(glm::radians(pitch));
    front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    cameraFront = glm::normalize(front);
}

// ---------- Shaders ----------
std::string vertSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
layout (location = 2) in vec3 aNormal;

out vec3 FragPos;
out vec2 TexCoord;
out vec3 Normal;

uniform mat4 projection;
uniform mat4 view;
uniform mat4 model;
uniform float displacementStrength;
uniform sampler2D displacementMap;
uniform bool displacementOn;

void main()
{
    vec3 displacedPos = aPos;
    
    if (displacementOn) {
        float displacement = texture(displacementMap, TexCoord).r;
        displacedPos += aNormal * displacement * displacementStrength;
    }
    
    FragPos = vec3(model * vec4(displacedPos, 1.0));
    TexCoord = aTexCoord;
    Normal = aNormal;
    
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

std::string fragSrc = R"(
#version 330 core
out vec4 FragColor;

in vec3 FragPos;
in vec2 TexCoord;
in vec3 Normal;

uniform sampler2D textureMap;
uniform vec3 viewPos;
uniform vec3 lightPos;
uniform float emissivePower;
uniform float rimPower;
uniform bool isFloor;
uniform float dayNightCycle;

void main()
{
    vec3 texColor = texture(textureMap, TexCoord).rgb;
    
    vec3 normal = normalize(Normal);
    vec3 lightDir = normalize(lightPos - FragPos);
    vec3 viewDir = normalize(viewPos - FragPos);
    
    // Basic lighting
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 diffuse = diff * vec3(1.0);
    vec3 ambient = vec3(0.3) * dayNightCycle;
    
    if (!isFloor) {
        // STRONG rim lighting
        float rim = 1.0 - max(dot(normal, viewDir), 0.0);
        rim = smoothstep(0.2, 1.0, rim);
        vec3 rimLight = rim * vec3(1.0, 0.6, 1.0) * rimPower;
        
        // STRONG emissive effect
        vec3 emissive = texColor * emissivePower * 0.8;
        
        // Combine all lighting
        texColor = (ambient + diffuse) * texColor + rimLight + emissive;
        
        // Boost saturation for neon effect
        texColor = mix(texColor, texColor * 1.3, 0.5);
    } else {
        // Floor - simpler lighting
        texColor = (ambient + diffuse * 0.5) * texColor;
    }
    
    // Dynamic fog based on day/night
    float dist = length(viewPos - FragPos);
    float fog = exp(-dist * 0.003 * dayNightCycle);
    texColor = mix(vec3(0.1, 0.1, 0.15) * dayNightCycle, texColor, fog);
    
    FragColor = vec4(texColor, 1.0);
}
)";

std::string objectVertSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

out vec3 FragPos;

uniform mat4 projection;
uniform mat4 view;
uniform mat4 model;

void main()
{
    FragPos = vec3(model * vec4(aPos, 1.0));
    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

std::string objectFragSrc = R"(
#version 330 core
out vec4 FragColor;

in vec3 FragPos;

uniform vec3 objectColor;
uniform vec3 viewPos;
uniform float time;
uniform float dayNightCycle;

void main()
{
    vec3 color = objectColor;
    
    // Pulsing effect
    float pulse = sin(time * 3.0) * 0.2 + 0.8;
    color *= pulse;
    
    // Simple rim lighting
    vec3 viewDir = normalize(viewPos - FragPos);
    float rim = 1.0 - abs(dot(normalize(FragPos - viewPos), viewDir));
    rim = smoothstep(0.3, 1.0, rim);
    color += rim * objectColor * 0.5;
    
    // Day/night effect
    color *= dayNightCycle;
    
    FragColor = vec4(color, 0.8);
}
)";

// ---------- Main ----------
int main()
{
    if(!glfwInit()){
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Enhanced Neon Brick Maze - Collect Items, Avoid Enemies!", NULL, NULL);
    if(!window){
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)){
        std::cerr << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // Create shaders
    GLuint mazeShader = createProgram(vertSrc, fragSrc);
    GLuint objectShader = createProgram(objectVertSrc, objectFragSrc);

    // Generate initial maze and game objects
    generateMaze(mazeW, mazeH);
    buildMazeMesh();
    initializeGameObjects();
    createCollectibleMesh();
    createEnemyMesh();

    std::cout << "Maze generated with " << vertices.size() << " vertices" << std::endl;
    std::cout << collectibles.size() << " collectibles placed" << std::endl;
    std::cout << enemies.size() << " enemies spawned" << std::endl;

    // Create buffers
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));

    glBindVertexArray(0);

    // Generate textures
    int TEXTURE_SIZE = 512;
    auto brickData = generateBrickTexture(TEXTURE_SIZE, TEXTURE_SIZE);
    auto floorData = generateFloorTexture(TEXTURE_SIZE, TEXTURE_SIZE);
    auto displacementData = generateDisplacementMap(TEXTURE_SIZE, TEXTURE_SIZE);

    // Brick texture
    glGenTextures(1, &brickTexture);
    glBindTexture(GL_TEXTURE_2D, brickTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, TEXTURE_SIZE, TEXTURE_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, brickData.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    
    // Floor texture
    glGenTextures(1, &floorTexture);
    glBindTexture(GL_TEXTURE_2D, floorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, TEXTURE_SIZE, TEXTURE_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, floorData.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    
    // Displacement texture
    glGenTextures(1, &displacementTexture);
    glBindTexture(GL_TEXTURE_2D, displacementTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, TEXTURE_SIZE, TEXTURE_SIZE, 0, GL_RED, GL_UNSIGNED_BYTE, displacementData.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Set up shader
    glUseProgram(mazeShader);
    glUniform1i(glGetUniformLocation(mazeShader, "textureMap"), 0);
    glUniform1i(glGetUniformLocation(mazeShader, "displacementMap"), 1);

    glm::vec3 lightPos(0.0f, 15.0f, 0.0f);

    // Print enhanced controls
    std::cout << "\n=== ENHANCED NEON BRICK MAZE ===" << std::endl;
    std::cout << "WASD - Move around" << std::endl;
    std::cout << "Mouse - Look around" << std::endl;
    std::cout << "ESC - Exit" << std::endl;
    std::cout << "E - Toggle emissive glow" << std::endl;
    std::cout << "R - Toggle rim lighting" << std::endl;
    std::cout << "T - Toggle displacement mapping" << std::endl;
    std::cout << "M - Generate new maze" << std::endl;
    std::cout << "C - Cycle color themes" << std::endl;
    std::cout << "I - Show game info" << std::endl;
    std::cout << "==================================" << std::endl;
    std::cout << "COLLECT all glowing orbs while avoiding enemies!" << std::endl;
    std::cout << "Each collectible: +10 points" << std::endl;
    std::cout << "Enemy collision: -5 points" << std::endl;
    std::cout << "==================================\n" << std::endl;

    unsigned int floorIndicesCount = 6;

    // Render loop
    while(!glfwWindowShouldClose(window)) {
        float currentFrame = glfwGetTime();
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);
        updateGameObjects();

        // Rendering
        glClearColor(0.1f * dayNightCycle, 0.1f * dayNightCycle, 0.15f * dayNightCycle, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Camera matrices
        glm::mat4 projection = glm::perspective(glm::radians(fov), (float)SCR_WIDTH/(float)SCR_HEIGHT, 0.1f, 100.0f);
        glm::mat4 view = glm::lookAt(cameraPos, cameraPos + cameraFront, cameraUp);
        glm::mat4 model = glm::mat4(1.0f);

        // Render maze
        glUseProgram(mazeShader);
        glUniformMatrix4fv(glGetUniformLocation(mazeShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
        glUniformMatrix4fv(glGetUniformLocation(mazeShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(mazeShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
        glUniform3fv(glGetUniformLocation(mazeShader, "viewPos"), 1, glm::value_ptr(cameraPos));
        glUniform3fv(glGetUniformLocation(mazeShader, "lightPos"), 1, glm::value_ptr(lightPos));
        glUniform1f(glGetUniformLocation(mazeShader, "emissivePower"), emissiveOn ? emissivePower : 0.0f);
        glUniform1f(glGetUniformLocation(mazeShader, "rimPower"), rimOn ? rimPower : 0.0f);
        glUniform1f(glGetUniformLocation(mazeShader, "displacementStrength"), displacementStrength);
        glUniform1i(glGetUniformLocation(mazeShader, "displacementOn"), displacementOn);
        glUniform1f(glGetUniformLocation(mazeShader, "dayNightCycle"), dayNightCycle);

        // Render floor
        glUniform1i(glGetUniformLocation(mazeShader, "isFloor"), 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, floorTexture);
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, floorIndicesCount, GL_UNSIGNED_INT, 0);

        // Render walls
        glUniform1i(glGetUniformLocation(mazeShader, "isFloor"), 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, brickTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, displacementTexture);
        glDrawElements(GL_TRIANGLES, indices.size() - floorIndicesCount, GL_UNSIGNED_INT, (void*)(floorIndicesCount * sizeof(unsigned int)));

        // Render collectibles
        glUseProgram(objectShader);
        glUniform3fv(glGetUniformLocation(objectShader, "viewPos"), 1, glm::value_ptr(cameraPos));
        glUniform1f(glGetUniformLocation(objectShader, "time"), gameTime);
        glUniform1f(glGetUniformLocation(objectShader, "dayNightCycle"), dayNightCycle);
        
        for(const auto& collectible : collectibles) {
            if(!collectible.collected) {
                glm::mat4 model = glm::mat4(1.0f);
                model = glm::translate(model, collectible.position);
                model = glm::translate(model, glm::vec3(0.0f, collectible.bounce, 0.0f));
                model = glm::rotate(model, collectible.rotation, glm::vec3(0.0f, 1.0f, 0.0f));
                model = glm::scale(model, glm::vec3(1.0f, 1.0f, 1.0f));
                
                glUniformMatrix4fv(glGetUniformLocation(objectShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
                glUniformMatrix4fv(glGetUniformLocation(objectShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
                glUniformMatrix4fv(glGetUniformLocation(objectShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
                glUniform3fv(glGetUniformLocation(objectShader, "objectColor"), 1, glm::value_ptr(getThemeColor()));
                
                glBindVertexArray(collectibleVAO);
                glDrawElements(GL_TRIANGLES, collectibleIndexCount, GL_UNSIGNED_INT, 0);
            }
        }

        // Render enemies
        for(const auto& enemy : enemies) {
            if(enemy.alive) {
                glm::mat4 model = glm::mat4(1.0f);
                model = glm::translate(model, enemy.position);
                model = glm::rotate(model, enemy.rotation, glm::vec3(0.0f, 1.0f, 0.0f));
                model = glm::scale(model, glm::vec3(1.0f, 1.0f, 1.0f));
                
                glUniformMatrix4fv(glGetUniformLocation(objectShader, "projection"), 1, GL_FALSE, glm::value_ptr(projection));
                glUniformMatrix4fv(glGetUniformLocation(objectShader, "view"), 1, GL_FALSE, glm::value_ptr(view));
                glUniformMatrix4fv(glGetUniformLocation(objectShader, "model"), 1, GL_FALSE, glm::value_ptr(model));
                glUniform3fv(glGetUniformLocation(objectShader, "objectColor"), 1, glm::value_ptr(glm::vec3(1.0f, 0.0f, 0.0f)));
                
                glBindVertexArray(enemyVAO);
                glDrawElements(GL_TRIANGLES, enemyIndexCount, GL_UNSIGNED_INT, 0);
            }
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Cleanup
    glDeleteVertexArrays(1, &VAO);
    glDeleteVertexArrays(1, &collectibleVAO);
    glDeleteVertexArrays(1, &enemyVAO);
    glDeleteBuffers(1, &VBO);
    glDeleteBuffers(1, &EBO);
    glDeleteBuffers(1, &collectibleVBO);
    glDeleteBuffers(1, &collectibleEBO);
    glDeleteBuffers(1, &enemyVBO);
    glDeleteBuffers(1, &enemyEBO);
    glDeleteProgram(mazeShader);
    glDeleteProgram(objectShader);
    glDeleteTextures(1, &brickTexture);
    glDeleteTextures(1, &floorTexture);
    glDeleteTextures(1, &displacementTexture);

    glfwTerminate();
    return 0;
}
