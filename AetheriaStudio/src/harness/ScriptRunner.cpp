#include "harness/ScriptRunner.hpp"

#include <fstream>
#include <sstream>

namespace primordia::harness {

bool ScriptRunner::LoadFromFile(const std::filesystem::path& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        return false;
    }
    std::stringstream buffer;
    buffer << ifs.rdbuf();
    return LoadFromString(buffer.str());
}

bool ScriptRunner::LoadFromString(const std::string& content) {
    commands_.clear();
    cursor_ = 0;
    pendingWait_ = 0;

    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        auto hash = line.find('#');
        if (hash != std::string::npos) {
            line = line.substr(0, hash);
        }
        std::istringstream ls(line);
        std::string verb;
        if (!(ls >> verb)) {
            continue;
        }

        ScriptCommand cmd;
        if (verb == "wait") {
            cmd.type = ScriptCmdType::WaitTicks;
            if (ls >> cmd.waitTicks) commands_.push_back(cmd);
        } else if (verb == "target") {
            cmd.type = ScriptCmdType::SetTargetCam;
            if (ls >> cmd.f[0] >> cmd.f[1] >> cmd.f[2] >> cmd.f[3] >> cmd.f[4] >> cmd.f[5]) commands_.push_back(cmd);
        } else if (verb == "sun") {
            cmd.type = ScriptCmdType::SetSun;
            if (ls >> cmd.f[0] >> cmd.f[1]) commands_.push_back(cmd);
        } else if (verb == "view") {
            cmd.type = ScriptCmdType::SetView;
            if (ls >> cmd.textA) commands_.push_back(cmd);
        } else if (verb == "inspector") {
            cmd.type = ScriptCmdType::SetInspector;
            std::string state;
            if (ls >> state) {
                cmd.flag = (state == "on" || state == "1" || state == "true");
                commands_.push_back(cmd);
            }
        } else if (verb == "shot") {
            cmd.type = ScriptCmdType::CaptureShot;
            if (ls >> cmd.textA) commands_.push_back(cmd);
        } else if (verb == "set") {
            cmd.type = ScriptCmdType::SetParam;
            if (ls >> cmd.textA >> cmd.textB) commands_.push_back(cmd);
        } else if (verb == "water_mode") {
            cmd.type = ScriptCmdType::WaterMode;
            std::string m;
            if (ls >> m) {
                cmd.flag = (m == "closed");
                commands_.push_back(cmd);
            }
        } else if (verb == "reset_water") {
            cmd.type = ScriptCmdType::ResetWater;
            std::string m;
            if (ls >> m) {
                cmd.flag = (m == "ocean");
                commands_.push_back(cmd);
            }
        } else if (verb == "spring") {
            cmd.type = ScriptCmdType::SpringToggle;
            std::string m;
            if (ls >> m) {
                cmd.flag = (m == "on" || m == "1" || m == "true");
                commands_.push_back(cmd);
            }
        } else if (verb == "spawn_water") {
            cmd.type = ScriptCmdType::SpawnWater;
            if (ls >> cmd.f[0] >> cmd.f[1] >> cmd.f[2] >> cmd.f[3]) commands_.push_back(cmd);
        } else if (verb == "spawn_lava") {
            cmd.type = ScriptCmdType::SpawnLava;
            if (ls >> cmd.f[0] >> cmd.f[1] >> cmd.f[2] >> cmd.f[3]) commands_.push_back(cmd);
        } else if (verb == "erupt") {
            cmd.type = ScriptCmdType::EruptRate;
            if (ls >> cmd.f[0]) commands_.push_back(cmd);
        } else if (verb == "inhale") {
            cmd.type = ScriptCmdType::Inhale;
            int ticks = 45;
            if (ls >> cmd.f[0] >> cmd.f[1] >> ticks) {
                cmd.waitTicks = static_cast<uint64_t>(ticks > 0 ? ticks : 1);
                cmd.textA = "auto";
                ls >> cmd.textA;
                commands_.push_back(cmd);
            }
        } else if (verb == "exhale") {
            cmd.type = ScriptCmdType::Exhale;
            int ticks = 45;
            if (ls >> cmd.f[0] >> cmd.f[1] >> ticks) {
                cmd.waitTicks = static_cast<uint64_t>(ticks > 0 ? ticks : 1);
                commands_.push_back(cmd);
            }
        } else if (verb == "brush_radius") {
            cmd.type = ScriptCmdType::BrushRadius;
            if (ls >> cmd.f[0]) commands_.push_back(cmd);
        } else if (verb == "power") {
            cmd.type = ScriptCmdType::Power;
            cmd.f[2] = 24.0f;
            if (ls >> cmd.textA >> cmd.f[0] >> cmd.f[1]) {
                ls >> cmd.f[2];
                commands_.push_back(cmd);
            }
        } else if (verb == "level") {
            cmd.type = ScriptCmdType::LoadLevel;
            if (ls >> cmd.textA) commands_.push_back(cmd);
        } else if (verb == "hud") {
            cmd.type = ScriptCmdType::SetHud;
            std::string s;
            if (ls >> s) {
                cmd.flag = (s == "on" || s == "1" || s == "true");
                commands_.push_back(cmd);
            }
        } else if (verb == "menu") {
            cmd.type = ScriptCmdType::SetMenu;
            std::string s;
            if (ls >> s) {
                cmd.flag = (s == "on" || s == "1" || s == "true");
                commands_.push_back(cmd);
            }
        } else if (verb == "help") {
            cmd.type = ScriptCmdType::SetHelp;
            std::string s;
            if (ls >> s) {
                cmd.flag = (s == "on" || s == "1" || s == "true");
                commands_.push_back(cmd);
            }
        } else if (verb == "campaign") {
            cmd.type = ScriptCmdType::SetCampaignMap;
            std::string s;
            if (ls >> s) {
                cmd.flag = (s == "on" || s == "1" || s == "true");
                commands_.push_back(cmd);
            }
        } else if (verb == "sandbox") {
            cmd.type = ScriptCmdType::SetSandbox;
            std::string s;
            if (ls >> s) {
                cmd.flag = (s == "on" || s == "1" || s == "true");
                cmd.textA = "atoll";
                ls >> cmd.textA;
                commands_.push_back(cmd);
            }
        } else if (verb == "archetype") {
            cmd.type = ScriptCmdType::SetArchetype;
            if (ls >> cmd.textA) commands_.push_back(cmd);
        } else if (verb == "demo") {
            cmd.type = ScriptCmdType::DemoPreset;
            if (ls >> cmd.iVal) commands_.push_back(cmd);
        } else if (verb == "tsunami") {
            cmd.type = ScriptCmdType::Tsunami;
            std::string edgeStr;
            int dur = 90;
            if (ls >> edgeStr >> cmd.f[0]) {
                ls >> dur;
                if (edgeStr == "east") cmd.iVal = 1;
                else if (edgeStr == "north") cmd.iVal = 2;
                else if (edgeStr == "south") cmd.iVal = 3;
                else cmd.iVal = 0; // west
                cmd.waitTicks = static_cast<uint64_t>(dur > 0 ? dur : 90);
                commands_.push_back(cmd);
            }
        } else if (verb == "step_sim") {
            cmd.type = ScriptCmdType::StepSim;
            if (ls >> cmd.waitTicks) commands_.push_back(cmd);
        } else if (verb == "orbit") {
            cmd.type = ScriptCmdType::OrbitMotion;
            cmd.f[0] = cmd.f[1] = cmd.f[2] = 0.0f;
            if (ls >> cmd.f[0]) {
                ls >> cmd.f[1];
                ls >> cmd.f[2];
                commands_.push_back(cmd);
            }
        } else if (verb == "lightning") {
            cmd.type = ScriptCmdType::LightningStrike;
            cmd.f[0] = 1.0f;
            cmd.f[1] = 0.85f;
            if (ls >> cmd.f[0]) {
                ls >> cmd.f[1];
                commands_.push_back(cmd);
            }
        }
    }
    return true;
}

std::vector<ScriptCommand> ScriptRunner::AdvanceTick() {
    std::vector<ScriptCommand> due;
    if (pendingWait_ > 0) {
        --pendingWait_;
        return due;
    }

    while (cursor_ < commands_.size()) {
        const auto& cmd = commands_[cursor_++];
        if (cmd.type == ScriptCmdType::WaitTicks) {
            pendingWait_ = (cmd.waitTicks > 0) ? (cmd.waitTicks - 1) : 0;
            break;
        }
        due.push_back(cmd);
    }
    return due;
}

} // namespace primordia::harness
