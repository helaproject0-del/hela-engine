with open('src/main.cpp', 'r', encoding='utf-8') as f:
    lines = f.readlines()

for i, l in enumerate(lines):
    if 'void Initialize(' in l:
        print(f'Found Initialize at {i+1}: {l.strip()}')
        lines[i] = '        void Initialize(bool isGameMode = false, bool isDemoMode = false, bool isRecordDemo = false,\n'
        lines[i+1] = '                        bool isStoryMode = false, bool isRecordStory = false, bool isTLOUStory = false,\n'
        lines[i+2] = '                        const std::string& customScenePath = "") {\n'
        break

for i, l in enumerate(lines):
    if 'bool m_TLOUMode = false;' in l:
        print(f'Found m_TLOUMode at {i+1}: {l.strip()}')
        lines.insert(i+1, '    std::string customScenePath = "";\n')
        break

for i, l in enumerate(lines):
    if 'if (arg == "--game"' in l:
        lines[i] = '        if (arg.size() >= 5 && arg.rfind(".hela") == arg.size() - 5) {\n            customScenePath = arg;\n        } else ' + lines[i].lstrip()
        break

with open('src/main.cpp', 'w', encoding='utf-8') as f:
    f.writelines(lines)
print('Fixed lines successfully!')
