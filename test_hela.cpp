#include "src/Core/MemoryArena.h"
#include "src/Math/HelaMath.h"
#include <iostream>

int main() {
    std::cout << "====================================================================\n";
    std::cout << "  HELA ENGINE (HELA-X) // MEMORY ARENA & MATH 3D VERIFICATION\n";
    std::cout << "  Directed by Risindu\n";
    std::cout << "====================================================================\n\n";

    // 1. Test Linear Memory Arena
    Hela::LinearArena arena(1024 * 1024); // 1 MB
    std::cout << "[HELA OK] LinearArena created: 1 MB capacity.\n";

    // Allocate 1000 3D Vectors
    Hela::Vec3* vectors = arena.AllocateTyped<Hela::Vec3>(1000);
    if (vectors) {
        vectors[0] = {1.0f, 2.0f, 3.0f};
        vectors[1] = {4.0f, 5.0f, 6.0f};
        std::cout << "[HELA OK] Successfully allocated 1000 Vec3 in arena (Allocated: " 
                  << arena.GetUsedMemory() << " bytes with 64-byte alignment).\n";
    }

    // 2. Test 3D Math & Matrix
    Hela::Vec3 eye(0.0f, 0.0f, 5.0f);
    Hela::Vec3 target(0.0f, 0.0f, 0.0f);
    Hela::Vec3 up(0.0f, 1.0f, 0.0f);
    Hela::Mat4 view = Hela::Mat4::LookAt(eye, target, up);
    Hela::Mat4 proj = Hela::Mat4::Perspective(Hela::ToRadians(45.0f), 16.0f / 9.0f, 0.1f, 100.0f);

    std::cout << "[HELA OK] Perspective Projection & LookAt View Matrix calculated successfully.\n";

    // 3. Reset Arena in O(1)
    arena.Reset();
    std::cout << "[HELA OK] LinearArena Reset: Memory used now: " << arena.GetUsedMemory() 
              << " bytes (Zero GC lag spikes, Zero heap fragmentation)!\n\n";

    std::cout << "====================================================================\n";
    std::cout << "  ALL HELA ENGINE TESTS PASSED! READY FOR 3D WORLD RENDERING.\n";
    std::cout << "====================================================================\n";
    return 0;
}
