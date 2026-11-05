import os

p = 'src/main.cpp'
with open(p, 'rb') as f:
    data = f.read().decode('utf-8')

old_init = """        void Initialize(bool isGameMode = false, bool isDemoMode = false, bool isRecordDemo = false,
                        bool isStoryMode = false, bool isRecordStory = false, bool isTLOUStory = false) {"""

new_init = """        void Initialize(bool isGameMode = false, bool isDemoMode = false, bool isRecordDemo = false,
                        bool isStoryMode = false, bool isRecordStory = false, bool isTLOUStory = false,
                        const std::string& customScenePath = "") {"""

if old_init in data:
    data = data.replace(old_init, new_init, 1)

old_load1 = """                std::string defaultScene = "assets/scenes/third_person_starter.hela";"""
new_load1 = """                std::string defaultScene = !customScenePath.empty() ? customScenePath : "assets/scenes/third_person_starter.hela";"""
data = data.replace(old_load1, new_load1, 2)

old_pos1 = """                g_Camera.SetPosition({0.0f, 2.0f, 5.5f});
                g_Camera.SetPlayerFeetPosition({0.0f, 0.0f, 0.0f});"""

new_pos1 = """                Vec3 playerPos = {0.0f, 0.0f, 0.0f};
                for (const auto& rec : m_Scene->GetEntities()) {
                    if (IsPlayerEntity(rec)) { playerPos = rec.Transform.Position; break; }
                }
                g_Camera.SetPlayerFeetPosition(playerPos);
                g_Camera.SetPosition(playerPos + Vec3(0.0f, 1.8f, 4.2f));"""

if old_pos1 in data:
    data = data.replace(old_pos1, new_pos1, 1)

old_pos2 = """                g_Camera.SetPlayerFeetPosition({0.0f, 0.0f, 0.0f});
                g_Camera.SetPosition({0.0f, 1.8f, 4.2f});"""

if old_pos2 in data:
    data = data.replace(old_pos2, new_pos1, 1)

old_args = """    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--game" || arg == "-game" || arg == "-g" || arg == "--play" || arg == "-play") {"""

new_args = """    std::string customScenePath = "";
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg.size() >= 5 && arg.rfind(".hela") == arg.size() - 5) {
            customScenePath = arg;
        } else if (arg == "--game" || arg == "-game" || arg == "-g" || arg == "--play" || arg == "-play") {"""

if old_args in data:
    data = data.replace(old_args, new_args, 1)

old_run = """    engine.Initialize(isGameMode, isDemoMode, isRecordDemo, isStoryMode, isRecordStory, m_TLOUMode);"""
new_run = """    engine.Initialize(isGameMode, isDemoMode, isRecordDemo, isStoryMode, isRecordStory, m_TLOUMode, customScenePath);"""

if old_run in data:
    data = data.replace(old_run, new_run, 1)

with open(p, 'wb') as f:
    f.write(data.encode('utf-8'))

print("Updated main.cpp cleanly!")
