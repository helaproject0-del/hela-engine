#pragma once
#include <iostream>
#include <memory>

namespace Agni {

class Log {
public:
    template<typename... Args>
    static void Info(Args&&... args) {
        std::cout << "[AGNI INFO]: ";
        (std::cout << ... << args) << std::endl;
    }

    template<typename... Args>
    static void Error(Args&&... args) {
        std::cerr << "[AGNI ERROR]: ";
        (std::cerr << ... << args) << std::endl;
    }
};

} // namespace Agni
