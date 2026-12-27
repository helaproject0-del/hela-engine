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
// Decorators: Inverter, Repeater & Cooldown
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

// CooldownDecorator: prevents child from executing until cooldown seconds elapsed
struct CooldownDecorator : public BTNode {
    BTPtr Child;
    float Cooldown = 1.0f;
    float TimeSinceLastExecution = 999.0f;

    CooldownDecorator(BTPtr child, float cooldown, const std::string& name = "Cooldown")
        : Child(std::move(child)), Cooldown(cooldown) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        TimeSinceLastExecution += dt;
        if (TimeSinceLastExecution < Cooldown) {
            return BTStatus::Failure;
        }
        if (!Child) return BTStatus::Failure;
        BTStatus s = Child->Tick(bb, dt);
        if (s == BTStatus::Success || s == BTStatus::Running) {
            TimeSinceLastExecution = 0.0f;
        }
        return s;
    }

    void Reset() override {
        if (Child) Child->Reset();
    }
};

// BlackboardCondition: Evaluates comparison operator on blackboard values
struct BlackboardCondition : public BTNode {
    std::string Key;
    enum class Op { Exists, EqualsBool, GreaterFloat, LessFloat };
    Op Operation = Op::Exists;
    float FloatVal = 0.0f;
    bool BoolVal = true;

    BlackboardCondition(const std::string& key, const std::string& name = "BBCondition")
        : Key(key), Operation(Op::Exists) { Name = name; }
    BlackboardCondition(const std::string& key, bool expectedBool, const std::string& name = "BBCondition")
        : Key(key), Operation(Op::EqualsBool), BoolVal(expectedBool) { Name = name; }
    BlackboardCondition(const std::string& key, Op op, float val, const std::string& name = "BBCondition")
        : Key(key), Operation(op), FloatVal(val) { Name = name; }

    BTStatus Tick(Blackboard& bb, float) override {
        if (!bb.Has(Key)) return BTStatus::Failure;
        if (Operation == Op::Exists) return BTStatus::Success;
        if (Operation == Op::EqualsBool) {
            return (bb.Get<bool>(Key, !BoolVal) == BoolVal) ? BTStatus::Success : BTStatus::Failure;
        }
        if (Operation == Op::GreaterFloat) {
            return (bb.Get<float>(Key, -1e9f) > FloatVal) ? BTStatus::Success : BTStatus::Failure;
        }
        if (Operation == Op::LessFloat) {
            return (bb.Get<float>(Key, 1e9f) < FloatVal) ? BTStatus::Success : BTStatus::Failure;
        }
        return BTStatus::Failure;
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
// Higher-Level AI Task Nodes (MoveTo, Patrol, Investigate, Attack)
// =============================================================================

// TaskMoveTo: moves entity towards target coordinate stored on blackboard
struct TaskMoveTo : public BTNode {
    std::string TargetKey = "TargetPos";
    std::string SelfPosKey = "SelfPos";
    float Speed = 4.0f;
    float AcceptanceRadius = 1.2f;

    TaskMoveTo(const std::string& targetKey, float speed = 4.0f, float acceptance = 1.2f, const std::string& name = "MoveTo")
        : TargetKey(targetKey), Speed(speed), AcceptanceRadius(acceptance) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        if (!bb.Has(TargetKey) || !bb.Has(SelfPosKey)) return BTStatus::Failure;
        Vec3 target = bb.Get<Vec3>(TargetKey, {0, 0, 0});
        Vec3 self = bb.Get<Vec3>(SelfPosKey, {0, 0, 0});

        Vec3 toTarget = target - self;
        toTarget.y = 0.0f;
        float dist = toTarget.Length();
        if (dist <= AcceptanceRadius) {
            return BTStatus::Success;
        }

        Vec3 moveDir = toTarget.Normalized();
        Vec3 newPos = self + moveDir * (Speed * dt);
        bb.Set(SelfPosKey, newPos);
        bb.Set("MoveDir", moveDir);
        return BTStatus::Running;
    }
};

// TaskPatrol: cycles waypoints stored on blackboard
struct TaskPatrol : public BTNode {
    std::string WaypointKey = "Waypoints";
    std::string IndexKey = "WPIndex";
    std::string SelfPosKey = "SelfPos";
    float Speed = 2.5f;

    TaskPatrol(float speed = 2.5f, const std::string& name = "Patrol")
        : Speed(speed) { Name = name; }

    BTStatus Tick(Blackboard& bb, float dt) override {
        if (!bb.Has(SelfPosKey)) return BTStatus::Failure;
        Vec3 self = bb.Get<Vec3>(SelfPosKey, {0, 0, 0});
        Vec3 target = bb.Get<Vec3>("CurrentPatrolTarget", {0, 0, 0});

        Vec3 toTarget = target - self;
        toTarget.y = 0.0f;
        float dist = toTarget.Length();
        if (dist <= 0.8f) {
            int idx = bb.Get<int>(IndexKey, 0) + 1;
            bb.Set(IndexKey, idx);
            return BTStatus::Success;
        }

        Vec3 moveDir = toTarget.Normalized();
        bb.Set(SelfPosKey, self + moveDir * (Speed * dt));
        bb.Set("MoveDir", moveDir);
        return BTStatus::Running;
    }
};

// =============================================================================
// Fluent BehaviorTreeBuilder
// =============================================================================
class BehaviorTreeBuilder {
private:
    struct Frame {
        std::string Type;
        std::string Name;
        std::vector<BTPtr> Children;
        float Value = 0.0f;
    };
    std::vector<Frame> m_Stack;
    BTPtr m_Root = nullptr;

    void AddNode(BTPtr node) {
        if (m_Stack.empty()) {
            m_Root = std::move(node);
        } else {
            m_Stack.back().Children.push_back(std::move(node));
        }
    }

public:
    BehaviorTreeBuilder() = default;

    BehaviorTreeBuilder& Selector(const std::string& name = "Selector") {
        m_Stack.push_back({"Selector", name, {}, 0.0f});
        return *this;
    }

    BehaviorTreeBuilder& Sequence(const std::string& name = "Sequence") {
        m_Stack.push_back({"Sequence", name, {}, 0.0f});
        return *this;
    }

    BehaviorTreeBuilder& Invert(const std::string& name = "Invert") {
        m_Stack.push_back({"Invert", name, {}, 0.0f});
        return *this;
    }

    BehaviorTreeBuilder& Cooldown(float seconds, const std::string& name = "Cooldown") {
        m_Stack.push_back({"Cooldown", name, {}, seconds});
        return *this;
    }

    BehaviorTreeBuilder& Action(std::function<BTStatus(Blackboard&, float)> func, const std::string& name = "Action") {
        AddNode(std::make_unique<Hela::Action>(std::move(func), name));
        return *this;
    }

    BehaviorTreeBuilder& Condition(std::function<bool(Blackboard&)> pred, const std::string& name = "Condition") {
        AddNode(std::make_unique<Hela::Condition>(std::move(pred), name));
        return *this;
    }

    BehaviorTreeBuilder& BBCondition(const std::string& key, const std::string& name = "BBCondition") {
        AddNode(std::make_unique<Hela::BlackboardCondition>(key, name));
        return *this;
    }

    BehaviorTreeBuilder& BBCondition(const std::string& key, bool expectedBool, const std::string& name = "BBCondition") {
        AddNode(std::make_unique<Hela::BlackboardCondition>(key, expectedBool, name));
        return *this;
    }

    BehaviorTreeBuilder& BBCondition(const std::string& key, BlackboardCondition::Op op, float val, const std::string& name = "BBCondition") {
        AddNode(std::make_unique<Hela::BlackboardCondition>(key, op, val, name));
        return *this;
    }

    BehaviorTreeBuilder& MoveTo(const std::string& targetKey, float speed = 4.0f, float acceptance = 1.2f) {
        AddNode(std::make_unique<TaskMoveTo>(targetKey, speed, acceptance));
        return *this;
    }

    BehaviorTreeBuilder& Wait(float duration, const std::string& name = "Wait") {
        AddNode(std::make_unique<Hela::Wait>(duration, name));
        return *this;
    }

    BehaviorTreeBuilder& End() {
        if (m_Stack.empty()) return *this;
        Frame top = std::move(m_Stack.back());
        m_Stack.pop_back();

        BTPtr createdNode = nullptr;
        if (top.Type == "Selector") {
            auto sel = std::make_unique<Hela::Selector>(top.Name);
            sel->Children = std::move(top.Children);
            createdNode = std::move(sel);
        } else if (top.Type == "Sequence") {
            auto seq = std::make_unique<Hela::Sequence>(top.Name);
            seq->Children = std::move(top.Children);
            createdNode = std::move(seq);
        } else if (top.Type == "Invert") {
            auto inv = std::make_unique<Hela::Inverter>(!top.Children.empty() ? std::move(top.Children[0]) : nullptr, top.Name);
            createdNode = std::move(inv);
        } else if (top.Type == "Cooldown") {
            auto cd = std::make_unique<Hela::CooldownDecorator>(!top.Children.empty() ? std::move(top.Children[0]) : nullptr, top.Value, top.Name);
            createdNode = std::move(cd);
        }

        if (createdNode) {
            AddNode(std::move(createdNode));
        }
        return *this;
    }

    BTPtr Build() {
        while (!m_Stack.empty()) {
            End();
        }
        return std::move(m_Root);
    }
};

// =============================================================================
// Prebuilt AAA Standard Behavior Trees
// =============================================================================
struct StandardBehaviorTrees {
    // Combat Melee Enemy: Chase if seen, attack when in range, otherwise patrol
    static inline BTPtr BuildMeleeGuard() {
        return BehaviorTreeBuilder()
            .Selector("MeleeRoot")
                .Sequence("CombatBranch")
                    .Condition([](Blackboard& bb) { return bb.Get<bool>("TargetDetected", false); }, "IsTargetSeen")
                    .Selector("CombatActions")
                        .Sequence("AttackSeq")
                            .Condition([](Blackboard& bb) { return bb.Get<float>("TargetDistance", 999.0f) <= 2.0f; }, "InAttackRange")
                            .Cooldown(1.2f, "AttackCooldown")
                                .Action([](Blackboard& bb, float) {
                                    bb.Set("IsAttacking", true);
                                    bb.Set("DamageDealt", 25.0f);
                                    return BTStatus::Success;
                                }, "PerformSlash")
                            .End()
                        .End()
                        .MoveTo("TargetPos", 4.5f, 1.8f)
                    .End()
                .End()
                .Sequence("InvestigateBranch")
                    .Condition([](Blackboard& bb) { return bb.Get<bool>("IsSuspicious", false); }, "IsSuspicious")
                    .MoveTo("LastKnownPos", 3.0f, 1.0f)
                    .Wait(2.0f, "LookAround")
                    .Action([](Blackboard& bb, float) {
                        bb.Set("IsSuspicious", false);
                        return BTStatus::Success;
                    }, "ClearAlert")
                .End()
                .Sequence("PatrolBranch")
                    .Action([](Blackboard& bb, float) {
                        bb.Set("PatrolActive", true);
                        return BTStatus::Success;
                    }, "Patrol")
                    .Wait(1.5f, "PauseAtPost")
                .End()
            .End()
            .Build();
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
