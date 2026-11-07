#pragma once

namespace Hela {

class Application {
public:
    Application();
    virtual ~Application();

    virtual void Run() {}
};

} // namespace Hela
