#pragma once

#include <memory>
#include <vector>
#include <functional>
#include <string>
#include <unordered_map>
#include <variant>
#include <algorithm>
#include <cmath>
#include "../Math/HelaMath.h"

namespace Hela {

// =============================================================================
// Behavior Tree Execution Status
// =============================================================================
enum class BTStatus {
    Success,
    Failure,
    Running
};

// =============================================================================
// Heterogeneous Blackboard Memory Store
// =============================================================================
struct Blackboard {
    std::unordered_map<std::string, std::variant<float, int, bool, std::string, Vec3>> Data;

    template <typename T>
    void Set(const std::string& key, T value) {
        Data[key] = value;
    }

    template <typename T>
    [[nodiscard]] T Get(const std::string& key, T defaultValue = {}) const {
        auto it = Data.find(key);
        if (it == Data.end()) return defaultValue;
        if (auto p = std::get_if<T>(&it->second)) return *p;
        return defaultValue;
    }

    [[nodiscard]] bool Has(const std::string& key) const noexcept {
        return Data.find(key) != Data.end();
    }

    void Erase(const std::string& key) {
        Data.erase(key);
    }

    void Clear() noexcept {
        Data.clear();
    }
};

// =============================================================================
// Abstract Behavior Tree Node
// =============================================================================
struct BTNode {
    std::string Name = "Node";
    virtual ~BTNode() = default;

    virtual BTStatus Tick(Blackboard& bb, float dt) = 0;
    virtual void Reset() {}

    using Ptr = std::unique_ptr<BTNode>;
};

using BTPtr = BTNode::Ptr;

// =============================================================================
// Composites: Sequence & Selector
// =============================================================================

// Sequence: executes children in order. Succeeds if ALL succeed. Fails if ANY fails.
struct Sequence : public BTNode {
    std::vector<BTPtr> Children;
    size_t CurrentIndex = 0;

    Sequence(const std::string& name = "Sequence") { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        while (CurrentIndex < Children.size()) {
            BTStatus s = Children[CurrentIndex]->Tick(bb, dt);
            if (s == BTStatus::Running) return BTStatus::Running;
            if (s == BTStatus::Failure) {
                Reset();
                return BTStatus::Failure;
            }
            CurrentIndex++;
        }
        Reset();
        return BTStatus::Success;
    }

    void Reset() override {
        CurrentIndex = 0;
        for (auto& child : Children) child->Reset();
    }
};

// Selector: executes children in order. Succeeds if ANY succeeds. Fails if ALL fail.
struct Selector : public BTNode {
    std::vector<BTPtr> Children;
    size_t CurrentIndex = 0;

    Selector(const std::string& name = "Selector") { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        while (CurrentIndex < Children.size()) {
            BTStatus s = Children[CurrentIndex]->Tick(bb, dt);
            if (s == BTStatus::Running) return BTStatus::Running;
            if (s == BTStatus::Success) {
                Reset();
                return BTStatus::Success;
            }
            CurrentIndex++;
        }
        Reset();
        return BTStatus::Failure;
    }

    void Reset() override {
        CurrentIndex = 0;
        for (auto& child : Children) child->Reset();
    }
};

// Parallel: ticks all children concurrently
struct Parallel : public BTNode {
    enum class Policy { RequireAll, RequireOne };

    std::vector<BTPtr> Children;
    Policy SuccessPolicy = Policy::RequireAll;

    Parallel(Policy policy = Policy::RequireAll, const std::string& name = "Parallel")
        : SuccessPolicy(policy) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        size_t successCount = 0;
        size_t failureCount = 0;

        for (auto& child : Children) {
            BTStatus s = child->Tick(bb, dt);
            if (s == BTStatus::Success) successCount++;
            else if (s == BTStatus::Failure) failureCount++;
        }

        if (SuccessPolicy == Policy::RequireOne && successCount > 0) {
            Reset();
            return BTStatus::Success;
        }
        if (SuccessPolicy == Policy::RequireAll && successCount == Children.size()) {
            Reset();
            return BTStatus::Success;
        }
        if (failureCount == Children.size()) {
            Reset();
            return BTStatus::Failure;
        }

        return BTStatus::Running;
    }

    void Reset() override {
        for (auto& child : Children) child->Reset();
    }
};

// =============================================================================
// Decorators: Inverter & Repeater
// =============================================================================

// Inverter: Flips Success to Failure, and Failure to Success
struct Inverter : public BTNode {
    BTPtr Child;

    Inverter(BTPtr child, const std::string& name = "Inverter")
        : Child(std::move(child)) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        if (!Child) return BTStatus::Failure;
        BTStatus s = Child->Tick(bb, dt);
        if (s == BTStatus::Success) return BTStatus::Failure;
        if (s == BTStatus::Failure) return BTStatus::Success;
        return s;
    }

    void Reset() override {
        if (Child) Child->Reset();
    }
};

// Repeater: repeats execution N times (-1 for infinite)
struct Repeater : public BTNode {
    BTPtr Child;
    int TargetCount = -1;
    int CurrentCount = 0;

    Repeater(BTPtr child, int count = -1, const std::string& name = "Repeater")
        : Child(std::move(child)), TargetCount(count) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        if (!Child) return BTStatus::Failure;
        BTStatus s = Child->Tick(bb, dt);
        if (s == BTStatus::Running) return BTStatus::Running;

        CurrentCount++;
        if (TargetCount > 0 && CurrentCount >= TargetCount) {
            Reset();
            return BTStatus::Success;
        }
        Child->Reset();
        return BTStatus::Running;
    }

    void Reset() override {
        CurrentCount = 0;
        if (Child) Child->Reset();
    }
};

// =============================================================================
// Leaf Nodes: Condition, Action, Wait
// =============================================================================

// Condition: evaluates predicate lambda on blackboard
struct Condition : public BTNode {
    std::function<bool(Blackboard&)> Predicate;

    explicit Condition(std::function<bool(Blackboard&)> pred, const std::string& name = "Condition")
        : Predicate(std::move(pred)) { Name = name; }

    BTStatus Tick(Blackboard& bb, float) override {
        if (!Predicate) return BTStatus::Failure;
        return Predicate(bb) ? BTStatus::Success : BTStatus::Failure;
    }
};

// Action: runs an action lambda
struct Action : public BTNode {
    std::function<BTStatus(Blackboard&, float)> ActionFunc;

    explicit Action(std::function<BTStatus(Blackboard&, float)> func, const std::string& name = "Action")
        : ActionFunc(std::move(func)) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        if (!ActionFunc) return BTStatus::Failure;
        return ActionFunc(bb, dt);
    }
};

// Wait: timer node
struct Wait : public BTNode {
    float Duration = 1.0f;
    float Timer = 0.0f;

    explicit Wait(float duration, const std::string& name = "Wait")
        : Duration(duration) { Name = name; }

    BTStatus Tick(Blackboard&, float dt) override {
        Timer += dt;
        if (Timer >= Duration) {
            Timer = 0.0f;
            return BTStatus::Success;
        }
        return BTStatus::Running;
    }

    void Reset() override {
        Timer = 0.0f;
    }
};

// =============================================================================
// AI Perception System (Vision Cone + Hearing Sphere + Dynamic Awareness)
// =============================================================================
struct AIPerception {
    float ViewDistance = 22.0f;         // Max sight range
    float ViewAngleDeg = 110.0f;        // Field of view cone in degrees
    float HearingRadius = 14.0f;        // Sound detection radius
    float Awareness = 0.0f;             // 0.0 (Unaware) to 1.0 (Fully Detected)
    float GainRate = 0.90f;             // Speed awareness rises when seen/heard
    float DecayRate = 0.22f;            // Speed awareness cools down in shadow

    Vec3 LastKnownTargetPos{0.0f, 0.0f, 0.0f};
    bool HasTarget = false;
    float TimeSinceLastSeen = 0.0f;

    void Update(float dt, const Vec3& eyePos, const Vec3& forwardDir,
                const Vec3& targetPos, float targetNoise = 0.0f, float targetVisibility = 1.0f,
                const std::function<bool(const Vec3&, const Vec3&)>& losBlocked = nullptr);

    [[nodiscard]] bool IsDetected() const noexcept { return Awareness >= 1.0f; }
    [[nodiscard]] bool IsSuspicious() const noexcept { return Awareness > 0.25f && Awareness < 1.0f; }

    void ClearTarget() noexcept {
        HasTarget = false;
        Awareness = 0.0f;
        TimeSinceLastSeen = 0.0f;
    }
};

} // namespace Hela
