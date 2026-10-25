#include "Application.h"
#include "Log.h"

namespace Agni {

Application::Application() {
    Agni::Log::Info("Agni Engine Application Initialized.");
}

Application::~Application() {
    Agni::Log::Info("Agni Engine Application Shutting Down.");
}

void Application::Run() {
    Agni::Log::Info("Agni Engine Main Loop Running Successfully!");
    while (true) {
        // Main loop placeholder
        break; 
    }
}

} // namespace Agni
