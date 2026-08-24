// ============================================================
// CS2 Аимбот + ВХ (Экстернал, .exe)
// Работает через ReadProcessMemory, НЕ требует инжектора
// Зажимай Alt для активации аимбота
// ============================================================

#include <Windows.h>
#include <cmath>
#include <iostream>

// ============================================================
// СТРУКТУРЫ
// ============================================================
struct Vector3 {
    float x, y, z;
    Vector3() : x(0), y(0), z(0) {}
    Vector3(float x, float y, float z) : x(x), y(y), z(z) {}
    Vector3 operator+(const Vector3& other) const {
        return Vector3(x + other.x, y + other.y, z + other.z);
    }
    Vector3 operator-(const Vector3& other) const {
        return Vector3(x - other.x, y - other.y, z - other.z);
    }
};

// ============================================================
// СМЕЩЕНИЯ (ОБНОВИ НА СВОИ!)
// ============================================================
#define OFFSET_LOCAL_PLAYER 0x1823A08
#define OFFSET_ENTITY_LIST 0x19BDD58
#define OFFSET_VIEW_ANGLES 0x1A2D228
#define OFFSET_TEAM 995
#define OFFSET_LIFE_STATE 0x1      // ⚠️ ВРЕМЕННО! Нужно найти реальное
#define OFFSET_ORIGIN 0x1          // ⚠️ ВРЕМЕННО! Нужно найти реальное
#define OFFSET_VIEW_OFFSET 0x1     // ⚠️ ВРЕМЕННО! Нужно найти реальное
#define OFFSET_BONE_MATRIX 0x1     // ⚠️ ВРЕМЕННО! Нужно найти реальное

#define MAX_PLAYERS 64
#define PI 3.14159265358979323846f

// ============================================================
// ГЛОБАЛЬНЫЕ ПЕРЕМЕННЫЕ
// ============================================================
HANDLE hProcess = NULL;
uintptr_t clientBase = 0;
bool isRunning = true;

// ============================================================
// ФУНКЦИИ ДЛЯ РАБОТЫ С ПАМЯТЬЮ (экстернал)
// ============================================================
template<typename T>
T ReadMemory(uintptr_t address) {
    T value = {};
    ReadProcessMemory(hProcess, (LPCVOID)address, &value, sizeof(T), NULL);
    return value;
}

template<typename T>
void WriteMemory(uintptr_t address, T value) {
    WriteProcessMemory(hProcess, (LPVOID)address, &value, sizeof(T), NULL);
}

Vector3 ReadVector3(uintptr_t address) {
    Vector3 result;
    ReadProcessMemory(hProcess, (LPCVOID)address, &result, sizeof(Vector3), NULL);
    return result;
}

void WriteVector3(uintptr_t address, Vector3 value) {
    WriteProcessMemory(hProcess, (LPVOID)address, &value, sizeof(Vector3), NULL);
}

// ============================================================
// ПОЛУЧЕНИЕ БАЗЫ client.dll
// ============================================================
uintptr_t GetClientBase() {
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetProcessId(hProcess));
    if (hSnapshot == INVALID_HANDLE_VALUE) return 0;

    MODULEENTRY32W moduleEntry;
    moduleEntry.dwSize = sizeof(MODULEENTRY32W);

    if (Module32FirstW(hSnapshot, &moduleEntry)) {
        do {
            if (wcscmp(moduleEntry.szModule, L"client.dll") == 0) {
                CloseHandle(hSnapshot);
                return (uintptr_t)moduleEntry.modBaseAddr;
            }
        } while (Module32NextW(hSnapshot, &moduleEntry));
    }

    CloseHandle(hSnapshot);
    return 0;
}

// ============================================================
// ПОЛУЧЕНИЕ ПОЗИЦИИ ГОЛОВЫ (упрощенно)
// ============================================================
Vector3 GetHeadPos(uintptr_t entity) {
    // Пока просто возвращаем позицию + viewOffset
    Vector3 pos = ReadVector3(entity + OFFSET_ORIGIN);
    Vector3 viewOffset = ReadVector3(entity + OFFSET_VIEW_OFFSET);
    return pos + viewOffset;
}

// ============================================================
// ВЫЧИСЛЕНИЕ УГЛОВ
// ============================================================
Vector3 CalcAngles(Vector3 src, Vector3 dst) {
    Vector3 delta = dst - src;
    float hyp = sqrt(delta.x * delta.x + delta.y * delta.y);

    Vector3 angles;
    angles.x = -atan2(delta.z, hyp) * (180.0f / PI);
    angles.y = atan2(delta.y, delta.x) * (180.0f / PI);
    angles.z = 0;

    if (angles.x > 89.0f) angles.x = 89.0f;
    if (angles.x < -89.0f) angles.x = -89.0f;

    while (angles.y > 180.0f) angles.y -= 360.0f;
    while (angles.y < -180.0f) angles.y += 360.0f;

    return angles;
}

// ============================================================
// АИМБОТ
// ============================================================
void RunAimbot() {
    if (!(GetAsyncKeyState(VK_MENU) & 0x8000)) return;

    uintptr_t localPlayer = ReadMemory<uintptr_t>(clientBase + OFFSET_LOCAL_PLAYER);
    if (!localPlayer) return;

    int localLife = ReadMemory<int>(localPlayer + OFFSET_LIFE_STATE);
    if (localLife != 0) return;

    Vector3 localPos = ReadVector3(localPlayer + OFFSET_ORIGIN);
    Vector3 viewOffset = ReadVector3(localPlayer + OFFSET_VIEW_OFFSET);
    Vector3 localEyePos = localPos + viewOffset;

    Vector3 currentAngles = ReadVector3(clientBase + OFFSET_VIEW_ANGLES);
    int localTeam = ReadMemory<int>(localPlayer + OFFSET_TEAM);

    uintptr_t bestTarget = 0;
    float bestFov = 999.0f;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        uintptr_t entity = ReadMemory<uintptr_t>(clientBase + OFFSET_ENTITY_LIST + i * 0x10);
        if (!entity || entity == localPlayer) continue;

        int lifeState = ReadMemory<int>(entity + OFFSET_LIFE_STATE);
        if (lifeState != 0) continue;

        int entityTeam = ReadMemory<int>(entity + OFFSET_TEAM);
        if (entityTeam == localTeam) continue;

        Vector3 headPos = GetHeadPos(entity);
        Vector3 aimAngles = CalcAngles(localEyePos, headPos);

        float deltaX = aimAngles.x - currentAngles.x;
        float deltaY = aimAngles.y - currentAngles.y;
        float fov = sqrt(deltaX * deltaX + deltaY * deltaY);

        if (fov < bestFov) {
            bestFov = fov;
            bestTarget = entity;
        }
    }

    if (bestTarget) {
        Vector3 headPos = GetHeadPos(bestTarget);
        Vector3 aimAngles = CalcAngles(localEyePos, headPos);

        float smoothness = 5.0f;
        Vector3 currentAngles2 = ReadVector3(clientBase + OFFSET_VIEW_ANGLES);

        Vector3 newAngles;
        newAngles.x = currentAngles2.x + (aimAngles.x - currentAngles2.x) / smoothness;
        newAngles.y = currentAngles2.y + (aimAngles.y - currentAngles2.y) / smoothness;
        newAngles.z = 0;

        WriteVector3(clientBase + OFFSET_VIEW_ANGLES, newAngles);

        float deltaX = abs(aimAngles.x - currentAngles2.x);
        float deltaY = abs(aimAngles.y - currentAngles2.y);
        if (deltaX < 0.5f && deltaY < 0.5f) {
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
            Sleep(10);
            mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        }
    }
}

// ============================================================
// ПОИСК И ОТКРЫТИЕ ПРОЦЕССА CS2
// ============================================================
bool FindCS2() {
    HWND hwnd = FindWindowA(NULL, "Counter-Strike 2");
    if (!hwnd) return false;

    DWORD pid;
    GetWindowThreadProcessId(hwnd, &pid);
    hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hProcess) return false;

    clientBase = GetClientBase();
    return clientBase != 0;
}

// ============================================================
// ГЛАВНАЯ ФУНКЦИЯ (ТОЧКА ВХОДА ДЛЯ .EXE)
// ============================================================
int main() {
    std::cout << "[CS2] Ищу игру..." << std::endl;

    while (!FindCS2()) {
        Sleep(1000);
        std::cout << "[CS2] Игра не найдена, жду..." << std::endl;
    }

    std::cout << "[CS2] Найдена! client.dll = 0x" << std::hex << clientBase << std::endl;
    std::cout << "[CS2] Аимбот активируется зажатием Alt" << std::endl;
    std::cout << "[CS2] Для выхода нажми Ctrl+C" << std::endl;

    while (isRunning) {
        RunAimbot();
        Sleep(5);
    }

    CloseHandle(hProcess);
    return 0;
}
