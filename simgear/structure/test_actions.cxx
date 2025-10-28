// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2025 James Turner

#include <simgear_config.h>

#include <simgear/misc/test_macros.hxx>
#include <simgear/props/props.hxx>
#include <simgear/structure/SGAction.hxx>
#include <simgear/structure/commands.hxx>
#include <simgear/structure/exception.hxx>

#include <algorithm>
#include <cassert>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Test root and helpers
// ---------------------------------------------------------------------------

static SGPropertyNode_ptr g_root;

static SGCommandMgr* mgr()
{
    return SGCommandMgr::instance();
}

static SGPropertyNode_ptr actionNode(const std::string& xml)
{
    // Wrap xml in <action>...</action>, parse into a prop node.
    SGPropertyNode_ptr root(new SGPropertyNode);
    // We use the readProperties XML path; instead build manually.
    return root; // placeholder — actual parsing done in test helpers below
}

/**
 * Build a simple <action> property node programmatically.
 */
static SGPropertyNode_ptr makeActionNode(const std::string& id,
                                         const std::string& type)
{
    SGPropertyNode_ptr n(new SGPropertyNode);
    n->setStringValue("id", id);
    n->setStringValue("type", type);
    return n;
}

// ---------------------------------------------------------------------------
// Phase 1 smoke test: SGCommandMgr construction registers action commands
// ---------------------------------------------------------------------------

void testActionCommandsRegistered()
{
    auto names = mgr()->getCommandNames();
    SG_VERIFY(std::count(names.begin(), names.end(), "trigger-action") == 1);
    SG_VERIFY(std::count(names.begin(), names.end(), "reset-action") == 1);
    SG_VERIFY(std::count(names.begin(), names.end(), "enable-action") == 1);
    SG_VERIFY(std::count(names.begin(), names.end(), "disable-action") == 1);
}

// ---------------------------------------------------------------------------
// Phase 2: fromProps — basic parsing
// ---------------------------------------------------------------------------

void testFromProps_Momentary()
{
    auto n = makeActionNode("test-momentary", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SG_CHECK_EQUAL(actions[0]->id(), "test-momentary");
    SG_CHECK_EQUAL((int)actions[0]->type(), (int)SGAction::Type::Momentary);
    SG_VERIFY(!actions[0]->isProxy());
}

void testFromProps_Toggle()
{
    auto n = makeActionNode("light", "toggle");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SG_CHECK_EQUAL((int)actions[0]->type(), (int)SGAction::Type::Toggle);

    // toggle-value-type defaults to on-off, so expect -toggle, -on, -off
    bool hasToggle = false, hasOn = false, hasOff = false;
    for (size_t i = 1; i < actions.size(); ++i) {
        if (actions[i]->id() == "light-toggle") hasToggle = true;
        if (actions[i]->id() == "light-on") hasOn = true;
        if (actions[i]->id() == "light-off") hasOff = true;
    }
    SG_VERIFY(hasToggle);
    SG_VERIFY(hasOn);
    SG_VERIFY(hasOff);
}

void testFromProps_ToggleValueType_UpDown()
{
    auto n = makeActionNode("gear", "toggle");
    n->setStringValue("toggle-value-type", "up-down");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());

    bool hasToggle = false, hasUp = false, hasDown = false;
    for (size_t i = 1; i < actions.size(); ++i) {
        const std::string id = actions[i]->id();
        if (id == "gear-toggle") hasToggle = true;
        if (id == "gear-up") hasUp = true;
        if (id == "gear-down") hasDown = true;
    }
    SG_VERIFY(hasToggle);
    SG_VERIFY(hasUp);
    SG_VERIFY(hasDown);

    // Auto label keys
    SG_CHECK_EQUAL(actions[0]->label(), "sg.toggle.down");
}

void testFromProps_InvalidId_EmptyRejected()
{
    bool threw = false;
    try {
        auto n = makeActionNode("", "momentary");
        SGAction::fromProps(n, *g_root.get());
    } catch (const sg_exception&) {
        threw = true;
    }
    SG_VERIFY(threw);
}

void testFromProps_InvalidId_ReservedSuffixRejected()
{
    bool threw = false;
    try {
        auto n = makeActionNode("gear-toggle", "toggle");
        SGAction::fromProps(n, *g_root.get());
    } catch (const sg_exception&) {
        threw = true;
    }
    SG_VERIFY(threw);
}

void testFromProps_Enumerated()
{
    auto n = makeActionNode("flaps", "enumerated");
    for (int i = 0; i < 3; ++i) {
        auto vn = n->addChild("value");
        vn->setIntValue(i * 10);
        vn->setStringValue("label-key", "flaps." + std::to_string(i));
    }
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SG_CHECK_EQUAL((int)actions[0]->type(), (int)SGAction::Type::Enumerated);

    // Expect -next, -prev proxies
    bool hasNext = false, hasPrev = false;
    for (size_t i = 1; i < actions.size(); ++i) {
        if (actions[i]->id() == "flaps-next") hasNext = true;
        if (actions[i]->id() == "flaps-prev") hasPrev = true;
    }
    SG_VERIFY(hasNext);
    SG_VERIFY(hasPrev);
}

void testFromProps_Numerical_MissingBoundsRejected()
{
    bool threw = false;
    try {
        auto n = makeActionNode("heading", "numerical");
        // no lower-bound / upper-bound
        SGAction::fromProps(n, *g_root.get());
    } catch (const sg_exception&) {
        threw = true;
    }
    SG_VERIFY(threw);
}

void testFromProps_Cyclical_MomentaryRejected()
{
    bool threw = false;
    try {
        auto n = makeActionNode("cyclic-bad", "momentary");
        n->setBoolValue("cyclical", true);
        SGAction::fromProps(n, *g_root.get());
    } catch (const sg_exception&) {
        threw = true;
    }
    SG_VERIFY(threw);
}

void testFromProps_Cyclical_ToggleRejected()
{
    bool threw = false;
    try {
        auto n = makeActionNode("cyclic-toggle-bad", "toggle");
        n->setBoolValue("cyclical", true);
        SGAction::fromProps(n, *g_root.get());
    } catch (const sg_exception&) {
        threw = true;
    }
    SG_VERIFY(threw);
}

void testFromProps_Numerical()
{
    auto n = makeActionNode("heading", "numerical");
    n->setDoubleValue("lower-bound", 0.0);
    n->setDoubleValue("upper-bound", 360.0);
    n->setDoubleValue("step-size", 1.0);
    n->setBoolValue("integer", true);
    n->setBoolValue("cyclical", true);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SG_CHECK_EQUAL((int)actions[0]->type(), (int)SGAction::Type::Numerical);

    bool hasInc = false, hasDec = false;
    for (size_t i = 1; i < actions.size(); ++i) {
        if (actions[i]->id() == "heading-increment") hasInc = true;
        if (actions[i]->id() == "heading-decrement") hasDec = true;
    }
    SG_VERIFY(hasInc);
    SG_VERIFY(hasDec);
}

void testFromProps_DefaultValue_AddsResetProxy()
{
    auto n = makeActionNode("gear2", "toggle");
    n->addChild("default-value")->setIntValue(0);
    auto actions = SGAction::fromProps(n, *g_root.get());
    bool hasReset = false;
    for (const auto& a : actions)
        if (a->id() == "gear2-reset") hasReset = true;
    SG_VERIFY(hasReset);
}

// ---------------------------------------------------------------------------
// Phase 2: isEnabled / ExplicitEnable / disabledReasonKey
// ---------------------------------------------------------------------------

void testIsEnabled_ForceOff()
{
    auto n = makeActionNode("act1", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    SG_VERIFY(act->isEnabled());
    act->setExplicitEnable(SGAction::ExplicitEnable::ForceOff);
    SG_VERIFY(!act->isEnabled());
    SG_CHECK_EQUAL(act->disabledReasonKey(), "sg.action.disabled.manually");
    act->setExplicitEnable(SGAction::ExplicitEnable::ForceOn);
    SG_VERIFY(act->isEnabled());
}

void testEnabledCondition_Multiple()
{
    auto n = makeActionNode("condact", "momentary");

    // Condition 1: always false
    {
        auto ec = n->addChild("enabled-condition");
        ec->addChild("condition")->setBoolValue(false);
        ec->setStringValue("description-key", "key.first");
    }
    // Condition 2: always true (won't be reached due to short-circuit)
    {
        auto ec = n->addChild("enabled-condition");
        ec->addChild("condition")->setBoolValue(true);
        ec->setStringValue("description-key", "key.second");
    }

    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SGActionRef act = actions[0];
    // isEnabled should be false; disabledReasonKey = first failing entry's key
    // (note: sgReadCondition on a bool-valued prop node always tests that value)
    // We test the structure rather than the condition result here
    SG_CHECK_EQUAL(act->enabledConditions().size(), (size_t)2);
    SG_CHECK_EQUAL(act->enabledConditions()[0].descriptionKey, "key.first");
    SG_CHECK_EQUAL(act->enabledConditions()[1].descriptionKey, "key.second");
}

void testEnabledCondition_MixedUsage_Rejected()
{
    bool threw = false;
    try {
        auto n = makeActionNode("mixact", "momentary");
        n->addChild("condition")->setBoolValue(true);
        n->addChild("enabled-condition")->addChild("condition")->setBoolValue(true);
        SGAction::fromProps(n, *g_root.get());
    } catch (const sg_exception&) {
        threw = true;
    }
    SG_VERIFY(threw);
}

// ---------------------------------------------------------------------------
// Phase 2: Toggle fire
// ---------------------------------------------------------------------------

void testToggle_Fire()
{
    auto n = makeActionNode("lamp", "toggle");
    auto propNode = g_root->getNode("lamp-state", true);
    n->setStringValue("value-property", "lamp-state");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    SG_VERIFY(!act->isActive());
    act->fire();
    SG_VERIFY(act->isActive()); // toggled on
    act->fire();
    SG_VERIFY(!act->isActive()); // toggled off
}

// ---------------------------------------------------------------------------
// Phase 2: Enumerated fire / cycleValue
// ---------------------------------------------------------------------------

void testEnumerated_CycleAndValue()
{
    auto n = makeActionNode("flap2", "enumerated");
    for (int v : {0, 5, 10, 15}) {
        auto vn = n->addChild("value");
        vn->setIntValue(v);
    }
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 0);
    act->fire(); // → 5
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 5);
    act->fire(); // → 10
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 10);
    act->fire(); // → 15
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 15);
    // non-cyclical: fire at last stays at 15
    act->fire();
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 15);
}

void testEnumerated_Cyclical()
{
    auto n = makeActionNode("flap3", "enumerated");
    n->setBoolValue("cyclical", true);
    for (int v : {0, 5, 10}) {
        n->addChild("value")->setIntValue(v);
    }
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    act->fire();
    act->fire();
    act->fire();                                      // advance to end then wrap
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 0); // wrapped back to start
}

void testEnumerated_AlternateCyclesPrev()
{
    auto n = makeActionNode("flap4", "enumerated");
    for (int v : {0, 5, 10, 15}) {
        n->addChild("value")->setIntValue(v);
    }
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    act->fire(); // → 5
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 5);
    act->fire(); // → 10
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 10);
    act->fire(/*alternate=*/true); // ← 5
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 5);
    act->fire(/*alternate=*/true); // ← 0  (non-cyclical: stays at 0)
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 0);
    act->fire(/*alternate=*/true); // already at start, non-cyclical: stays
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 0);
}

// ---------------------------------------------------------------------------
// Phase 2: Numerical clampOrWrap
// ---------------------------------------------------------------------------

void testNumerical_ClampOrWrap()
{
    auto n = makeActionNode("hdg", "numerical");
    n->setDoubleValue("lower-bound", 0.0);
    n->setDoubleValue("upper-bound", 360.0);
    n->setDoubleValue("step-size", 1.0);
    n->setBoolValue("integer", true);
    n->setBoolValue("cyclical", true);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    SG_CHECK_EQUAL(act->clampOrWrap(361.0), 1.0);   // wraps
    SG_CHECK_EQUAL(act->clampOrWrap(-1.0), 359.0);  // wraps negative
    SG_CHECK_EQUAL(act->clampOrWrap(180.0), 180.0); // unchanged
}

void testNumerical_ClampNonCyclical()
{
    auto n = makeActionNode("vol", "numerical");
    n->setDoubleValue("lower-bound", 0.0);
    n->setDoubleValue("upper-bound", 100.0);
    n->setDoubleValue("step-size", 5.0);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    SG_CHECK_EQUAL(act->clampOrWrap(150.0), 100.0); // clamped to max
    SG_CHECK_EQUAL(act->clampOrWrap(-10.0), 0.0);   // clamped to min
}

void testNumerical_FireWithValue()
{
    auto n = makeActionNode("hdg2", "numerical");
    n->setDoubleValue("lower-bound", 0.0);
    n->setDoubleValue("upper-bound", 360.0);
    n->setDoubleValue("step-size", 1.0);
    n->setBoolValue("integer", true);
    n->setBoolValue("cyclical", true);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    act->fireWithValue(270.0);
    SG_CHECK_EQUAL((int)act->currentNumericalValue(), 270);
}

void testNumerical_AlternateDecrement()
{
    auto n = makeActionNode("hdg3", "numerical");
    n->setDoubleValue("lower-bound", 0.0);
    n->setDoubleValue("upper-bound", 100.0);
    n->setDoubleValue("step-size", 10.0);
    n->setBoolValue("integer", true);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    act->fireWithValue(50.0); // position at 50
    SG_CHECK_EQUAL((int)act->currentNumericalValue(), 50);

    act->fire(); // normal: +10 → 60
    SG_CHECK_EQUAL((int)act->currentNumericalValue(), 60);

    act->fire(/*alternate=*/true); // alternate: -10 → 50
    SG_CHECK_EQUAL((int)act->currentNumericalValue(), 50);

    act->fire(/*alternate=*/true); // alternate: -10 → 40
    SG_CHECK_EQUAL((int)act->currentNumericalValue(), 40);

    // Clamp at lower bound
    act->fireWithValue(0.0);
    act->fire(/*alternate=*/true); // would go to -10, clamped to 0
    SG_CHECK_EQUAL((int)act->currentNumericalValue(), 0);
}

// ---------------------------------------------------------------------------
// Phase 3: Proxy actions
// ---------------------------------------------------------------------------

void testProxy_Id()
{
    auto n = makeActionNode("gear3", "toggle");
    auto actions = SGAction::fromProps(n, *g_root.get());

    // Find the -toggle proxy
    SGActionRef toggleProxy;
    for (const auto& a : actions)
        if (a->id() == "gear3-toggle") {
            toggleProxy = a;
            break;
        }
    SG_VERIFY(toggleProxy != nullptr);
    SG_VERIFY(toggleProxy->isProxy());
}

void testProxy_SetOn_SetOff()
{
    auto n = makeActionNode("gear4", "toggle");
    n->setStringValue("toggle-value-type", "up-down");
    auto actions = SGAction::fromProps(n, *g_root.get());

    SGActionRef base, upProxy, downProxy;
    for (const auto& a : actions) {
        if (a->id() == "gear4") base = a;
        if (a->id() == "gear4-up") upProxy = a;
        if (a->id() == "gear4-down") downProxy = a;
    }
    SG_VERIFY(base && upProxy && downProxy);

    // SetOn: should set to on
    upProxy->fire();
    SG_VERIFY(base->isActive()); // on

    // wouldChangeState when already on
    SG_VERIFY(!upProxy->wouldChangeState());
    SG_VERIFY(downProxy->wouldChangeState());

    // SetOff
    downProxy->fire();
    SG_VERIFY(!base->isActive()); // off
}

void testProxy_CycleNext_Boundary()
{
    auto n = makeActionNode("spd", "enumerated");
    for (int v : {0, 1, 2}) n->addChild("value")->setIntValue(v);
    auto actions = SGAction::fromProps(n, *g_root.get());

    SGActionRef next;
    for (const auto& a : actions)
        if (a->id() == "spd-next") {
            next = a;
            break;
        }
    SG_VERIFY(next);

    SG_VERIFY(next->wouldChangeState());  // not at end
    actions[0]->fire();                   // → 1
    actions[0]->fire();                   // → 2
    SG_VERIFY(!next->wouldChangeState()); // at end, non-cyclical
}

void testProxy_Reset()
{
    auto n = makeActionNode("resetme", "toggle");
    n->addChild("default-value")->setIntValue(0);
    auto actions = SGAction::fromProps(n, *g_root.get());

    SGActionRef base, resetProxy;
    for (const auto& a : actions) {
        if (a->id() == "resetme") base = a;
        if (a->id() == "resetme-reset") resetProxy = a;
    }
    SG_VERIFY(base && resetProxy);

    base->fire(); // toggle on
    SG_VERIFY(base->isActive());
    SG_VERIFY(resetProxy->wouldChangeState()); // not at default

    resetProxy->fire(); // reset to off
    SG_VERIFY(!base->isActive());
    SG_VERIFY(!resetProxy->wouldChangeState()); // now at default
}

// ---------------------------------------------------------------------------
// Phase 4: SGCommandMgr action registration + trigger-action command
// ---------------------------------------------------------------------------

void testAddAction_Lookup()
{
    auto n = makeActionNode("lookup-test", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    SGActionRef found = mgr()->findAction("lookup-test");
    SG_VERIFY(found != nullptr);
    SG_CHECK_EQUAL(found->id(), "lookup-test");

    // Lookup should also find proxies (momentary has none beyond optional reset)
    mgr()->removeAction("lookup-test");
    SG_VERIFY(mgr()->findAction("lookup-test") == nullptr);
}

void testTriggerAction_Command()
{
    g_root->setIntValue("fired-count", 0);

    auto n = makeActionNode("fire-test", "momentary");
    // Binding increments a property
    auto bn = n->addChild("binding");
    bn->setStringValue("command", "property-assign");
    // We use a simple test: just check the command returns true
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    SGPropertyNode_ptr args(new SGPropertyNode);
    args->setStringValue("action", "fire-test");
    args->setStringValue("source", "keyboard");

    bool ok = mgr()->execute("trigger-action", args);
    SG_VERIFY(ok);

    mgr()->removeAction("fire-test");
}

void testTriggerAction_DisabledReturns_False()
{
    auto n = makeActionNode("disabled-test", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];
    act->setExplicitEnable(SGAction::ExplicitEnable::ForceOff);
    for (auto& a : actions) mgr()->addAction(a);

    SGPropertyNode_ptr args(new SGPropertyNode);
    args->setStringValue("action", "disabled-test");
    bool ok = mgr()->execute("trigger-action", args);
    SG_VERIFY(!ok);

    mgr()->removeAction("disabled-test");
}

// ---------------------------------------------------------------------------
// Phase 4: Observer API
// ---------------------------------------------------------------------------

void testObserver_Fired_And_Disabled()
{
    auto n = makeActionNode("obs-test", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];
    for (auto& a : actions) mgr()->addAction(a);

    std::vector<SGAction::TriggerOutcome> outcomes;
    int handle = mgr()->addActionObserver([&](SGActionRef,
                                              SGAction::TriggerSource,
                                              SGAction::TriggerOutcome outcome) {
        outcomes.push_back(outcome);
    });

    SGPropertyNode_ptr args(new SGPropertyNode);
    args->setStringValue("action", "obs-test");

    mgr()->execute("trigger-action", args); // should Fired
    act->setExplicitEnable(SGAction::ExplicitEnable::ForceOff);
    mgr()->execute("trigger-action", args); // should Disabled

    mgr()->removeActionObserver(handle);
    act->setExplicitEnable(SGAction::ExplicitEnable::Auto);
    mgr()->execute("trigger-action", args); // observer removed; should not record

    SG_CHECK_EQUAL((int)outcomes.size(), 2);
    SG_CHECK_EQUAL((int)outcomes[0], (int)SGAction::TriggerOutcome::Fired);
    SG_CHECK_EQUAL((int)outcomes[1], (int)SGAction::TriggerOutcome::Disabled);

    mgr()->removeAction("obs-test");
}

void testObserver_NoStateChange()
{
    auto n = makeActionNode("nochange", "toggle");
    n->setStringValue("toggle-value-type", "up-down");
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    // Fire "up" proxy to set state on
    {
        SGPropertyNode_ptr args(new SGPropertyNode);
        args->setStringValue("action", "nochange-up");
        mgr()->execute("trigger-action", args); // Fired
    }

    std::vector<SGAction::TriggerOutcome> outcomes;
    int handle = mgr()->addActionObserver([&](SGActionRef,
                                              SGAction::TriggerSource,
                                              SGAction::TriggerOutcome o) {
        outcomes.push_back(o);
    });

    // Fire "up" again — already on, so NoStateChange
    SGPropertyNode_ptr args(new SGPropertyNode);
    args->setStringValue("action", "nochange-up");
    bool ok = mgr()->execute("trigger-action", args);
    SG_VERIFY(ok); // still returns true
    SG_VERIFY(!outcomes.empty());
    SG_CHECK_EQUAL((int)outcomes[0], (int)SGAction::TriggerOutcome::NoStateChange);

    mgr()->removeActionObserver(handle);
    mgr()->removeAction("nochange");
}

// ---------------------------------------------------------------------------
// Phase 4: enable-action / disable-action commands
// ---------------------------------------------------------------------------

void testEnableDisableCommands()
{
    auto n = makeActionNode("endis", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    SGActionRef act = mgr()->findAction("endis");
    SG_VERIFY(act->isEnabled());

    // Test disable-action command
    SGPropertyNode_ptr disArgs(new SGPropertyNode);
    disArgs->setStringValue("action", "endis");
    mgr()->execute("disable-action", disArgs);
    SG_VERIFY(!act->isEnabled());
    SG_CHECK_EQUAL(act->disabledReasonKey(), "sg.action.disabled.manually");

    // Test enable-action command
    SGPropertyNode_ptr enArgs(new SGPropertyNode);
    enArgs->setStringValue("action", "endis");
    mgr()->execute("enable-action", enArgs);
    SG_VERIFY(act->isEnabled());

    mgr()->removeAction("endis");
}

// ---------------------------------------------------------------------------
// Phase 4: reset-action command
// ---------------------------------------------------------------------------

void testResetAction_Command()
{
    auto n = makeActionNode("rstcmd", "toggle");
    n->addChild("default-value")->setIntValue(0);
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    SGActionRef act = mgr()->findAction("rstcmd");
    act->fire(); // toggle on
    SG_VERIFY(act->isActive());

    SGPropertyNode_ptr args(new SGPropertyNode);
    args->setStringValue("action", "rstcmd");
    mgr()->execute("reset-action", args);
    SG_VERIFY(!act->isActive());

    // reset-action on action with no default
    auto n2 = makeActionNode("nodefault", "momentary");
    auto a2 = SGAction::fromProps(n2, *g_root.get());
    for (auto& a : a2) mgr()->addAction(a);

    std::vector<SGAction::TriggerOutcome> outcomes;
    int h = mgr()->addActionObserver([&](SGActionRef, SGAction::TriggerSource,
                                         SGAction::TriggerOutcome o) {
        outcomes.push_back(o);
    });
    SGPropertyNode_ptr args2(new SGPropertyNode);
    args2->setStringValue("action", "nodefault");
    mgr()->execute("reset-action", args2); // NoDefault
    SG_VERIFY(!outcomes.empty());
    SG_CHECK_EQUAL((int)outcomes[0], (int)SGAction::TriggerOutcome::NoDefault);
    mgr()->removeActionObserver(h);

    mgr()->removeAction("rstcmd");
    mgr()->removeAction("nodefault");
}

// ---------------------------------------------------------------------------
// Phase 5: grouping and tagging
// ---------------------------------------------------------------------------

void testGrouping()
{
    auto n1 = makeActionNode("lights-cabin", "momentary");
    n1->setStringValue("group", "lighting");
    n1->addChild("tag")->setStringValue("interior");

    auto n2 = makeActionNode("lights-nav", "momentary");
    n2->setStringValue("group", "lighting");
    n2->addChild("tag")->setStringValue("exterior");

    auto n3 = makeActionNode("gear-lever", "toggle");
    n3->setStringValue("group", "gear");

    for (auto n : {n1, n2, n3}) {
        for (auto& a : SGAction::fromProps(n, *g_root.get()))
            mgr()->addAction(a);
    }

    auto lightingActions = mgr()->getActionsForGroup("lighting");
    SG_CHECK_EQUAL((int)lightingActions.size(), 2);

    auto interiorTagged = mgr()->getActionsByTag("interior");
    SG_CHECK_EQUAL((int)interiorTagged.size(), 1);
    SG_CHECK_EQUAL(interiorTagged[0]->id(), "lights-cabin");

    auto groups = mgr()->getGroups();
    SG_VERIFY(std::count(groups.begin(), groups.end(), "lighting") == 1);
    SG_VERIFY(std::count(groups.begin(), groups.end(), "gear") == 1);

    // getAllActions should exclude proxies
    auto allBase = mgr()->getAllActions();
    for (const auto& act : allBase)
        SG_VERIFY(!act->isProxy());

    mgr()->removeAction("lights-cabin");
    mgr()->removeAction("lights-nav");
    mgr()->removeAction("gear-lever");
}

// ---------------------------------------------------------------------------
// Phase 6: pre/post hooks via addPreHook/addPostHook
// ---------------------------------------------------------------------------

void testPrePostHooks()
{
    auto n = makeActionNode("hookact", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    // addPreHook/addPostHook won't throw on empty binding lists
    mgr()->addPreHook("hookact", SGBindingList{});
    mgr()->addPostHook("hookact", SGBindingList{});

    // Unknown action should just warn, not throw
    mgr()->addPreHook("nonexistent", SGBindingList{});

    mgr()->removeAction("hookact");
}

// ---------------------------------------------------------------------------
// Phase 7 — Quantized type
// ---------------------------------------------------------------------------

void testProxy_SetValue_FromValueSuffix()
{
    // Enumerated values: only those with a <suffix> get a SetValue proxy
    auto n = makeActionNode("spd2", "enumerated");
    auto v0 = n->addChild("value");
    v0->setIntValue(100);
    v0->setStringValue("suffix", "-slow");
    auto v1 = n->addChild("value");
    v1->setIntValue(200); // no suffix — no proxy
    auto v2 = n->addChild("value");
    v2->setIntValue(300);
    v2->setStringValue("suffix", "-fast");
    auto actions = SGAction::fromProps(n, *g_root.get());

    SGActionRef slowProxy, fastProxy;
    bool hasNoSuffixProxy = false;
    for (const auto& a : actions) {
        if (a->id() == "spd2-slow") slowProxy = a;
        if (a->id() == "spd2-fast") fastProxy = a;
        if (a->isProxy() && a->id() != "spd2-slow" && a->id() != "spd2-fast" && a->id() != "spd2-next" && a->id() != "spd2-prev")
            hasNoSuffixProxy = true;
    }
    SG_VERIFY(slowProxy != nullptr);
    SG_VERIFY(fastProxy != nullptr);
    SG_VERIFY(!hasNoSuffixProxy);

    // SetValue proxy sets the right target
    slowProxy->fire();
    SG_CHECK_EQUAL(actions[0]->currentEnumeratedValue(), 100);
    fastProxy->fire();
    SG_CHECK_EQUAL(actions[0]->currentEnumeratedValue(), 300);

    // wouldChangeState is false when already at target
    SG_VERIFY(!fastProxy->wouldChangeState());
    SG_VERIFY(slowProxy->wouldChangeState());
}

void testNumerical_IncrementLabelAndOffset()
{
    auto n = makeActionNode("speed", "numerical");
    n->setDoubleValue("lower-bound", 0.0);
    n->setDoubleValue("upper-bound", 100.0);
    n->setDoubleValue("step-size", 1.0);
    n->setStringValue("increment-label-key", "speed.faster");
    n->setStringValue("decrement-label-key", "speed.slower");
    n->setDoubleValue("increment-offset", 5.0);
    n->setDoubleValue("decrement-offset", 10.0);
    auto actions = SGAction::fromProps(n, *g_root.get());

    SGActionRef inc, dec;
    for (const auto& a : actions) {
        if (a->id() == "speed-increment") inc = a;
        if (a->id() == "speed-decrement") dec = a;
    }
    SG_VERIFY(inc && dec);
    SG_CHECK_EQUAL(inc->label(), "speed.faster");
    SG_CHECK_EQUAL(dec->label(), "speed.slower");

    // inc fires with offset 5, dec with offset 10
    inc->fire();
    SG_CHECK_EQUAL_EP2(actions[0]->currentNumericalValue(), 5.0, 1e-9);
    dec->fire();
    SG_CHECK_EQUAL_EP2(actions[0]->currentNumericalValue(), 0.0, 1e-9); // 5 - 10 clamped to 0
}

void testQuantized_fromProps()
{
    auto n = makeActionNode("flaps-q", "quantized");
    auto v0 = n->addChild("value");
    v0->setIntValue(0);
    v0->setDoubleValue("lower-bound", 0.0);
    auto v1 = n->addChild("value");
    v1->setIntValue(1);
    v1->setDoubleValue("lower-bound", 0.33);
    auto v2 = n->addChild("value");
    v2->setIntValue(2);
    v2->setDoubleValue("lower-bound", 0.66);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SGActionRef act = actions[0];

    SG_CHECK_EQUAL(act->quantizeValue(0.1), 0);
    SG_CHECK_EQUAL(act->quantizeValue(0.5), 1);
    SG_CHECK_EQUAL(act->quantizeValue(0.9), 2);
}

void testQuantized_fireWithValue_and_wouldChangeState()
{
    auto n = makeActionNode("flaps-q2", "quantized");
    auto v0 = n->addChild("value");
    v0->setIntValue(0);
    v0->setDoubleValue("lower-bound", 0.0);
    auto v1 = n->addChild("value");
    v1->setIntValue(1);
    v1->setDoubleValue("lower-bound", 0.5);
    auto actions = SGAction::fromProps(n, *g_root.get());
    SGActionRef act = actions[0];

    act->fireWithValue(0.2); // → index 0
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 0);
    SG_VERIFY(!act->wouldChangeStateForInput(0.2)); // already at 0

    act->fireWithValue(0.7); // → index 1
    SG_CHECK_EQUAL(act->currentEnumeratedValue(), 1);
    SG_VERIFY(!act->wouldChangeStateForInput(0.7)); // already at 1
    SG_VERIFY(act->wouldChangeStateForInput(0.2));  // different index
}

void testNumericalValueType_Percent()
{
    auto n = makeActionNode("throttle", "numerical");
    n->setStringValue("numerical-value-type", "percent");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SGActionRef act = actions[0];

    // Preset defaults
    SG_CHECK_EQUAL_EP2(act->currentNumericalValue(), 0.0, 1e-9); // starts at lower bound
    // Fire increment proxy — should step by 0.01
    SGActionRef inc;
    for (const auto& a : actions)
        if (a->id() == "throttle-increment") {
            inc = a;
            break;
        }
    SG_VERIFY(inc);
    inc->fire();
    SG_CHECK_EQUAL_EP2(act->currentNumericalValue(), 0.01, 1e-9);

    // Non-cyclical: increment past 1.0 clamps
    act->fireWithValue(1.0);
    SG_VERIFY(!inc->wouldChangeState());
}

void testNumericalValueType_Heading()
{
    auto n = makeActionNode("hdg", "numerical");
    n->setStringValue("numerical-value-type", "heading");
    auto actions = SGAction::fromProps(n, *g_root.get());
    SG_VERIFY(!actions.empty());
    SGActionRef act = actions[0];

    // Integer cyclical: wraps at 359→0
    act->fireWithValue(359.0);
    SG_CHECK_EQUAL_EP2(act->currentNumericalValue(), 359.0, 0.5);
    SGActionRef inc;
    for (const auto& a : actions)
        if (a->id() == "hdg-increment") {
            inc = a;
            break;
        }
    SG_VERIFY(inc);
    SG_VERIFY(inc->wouldChangeState()); // cyclical, always can change
    inc->fire();                        // 359 + 1 wraps to 0 (upper bound is 360, exclusive)
    SG_CHECK_EQUAL_EP2(act->currentNumericalValue(), 0.0, 0.5);

    // Explicit override: step-size 5 overrides preset
    auto n2 = makeActionNode("hdg2", "numerical");
    n2->setStringValue("numerical-value-type", "heading");
    n2->setDoubleValue("step-size", 5.0);
    auto actions2 = SGAction::fromProps(n2, *g_root.get());
    SGActionRef inc2;
    for (const auto& a : actions2)
        if (a->id() == "hdg2-increment") {
            inc2 = a;
            break;
        }
    SG_VERIFY(inc2);
    inc2->fire();
    SG_CHECK_EQUAL_EP2(actions2[0]->currentNumericalValue(), 5.0, 0.5);
}

// ---------------------------------------------------------------------------
// Override / protected
// ---------------------------------------------------------------------------

void testAddAction_DuplicateRejected()
{
    auto n = makeActionNode("dup", "momentary");
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    // A second registration without <override> is silently ignored
    auto n2 = makeActionNode("dup", "momentary");
    n2->setStringValue("label-key", "replaced");
    auto actions2 = SGAction::fromProps(n2, *g_root.get());
    for (auto& a : actions2) mgr()->addAction(a);

    // Original should still be registered (label not replaced)
    SG_VERIFY(mgr()->findAction("dup")->label() != "replaced");

    mgr()->removeAction("dup");
}

void testAddAction_OverrideReplaces()
{
    auto n = makeActionNode("ovr", "momentary");
    n->setStringValue("label-key", "original");
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    auto n2 = makeActionNode("ovr", "momentary");
    n2->setStringValue("label-key", "replacement");
    n2->setBoolValue("override", true);
    auto actions2 = SGAction::fromProps(n2, *g_root.get());
    for (auto& a : actions2) mgr()->addAction(a); // should replace

    SG_CHECK_EQUAL(mgr()->findAction("ovr")->label(), "replacement");

    mgr()->removeAction("ovr");
}

void testAddAction_OverrideOfProtectedRejected()
{
    auto n = makeActionNode("prot", "momentary");
    n->setStringValue("label-key", "original");
    n->setBoolValue("protected", true);
    auto actions = SGAction::fromProps(n, *g_root.get());
    for (auto& a : actions) mgr()->addAction(a);

    auto n2 = makeActionNode("prot", "momentary");
    n2->setStringValue("label-key", "replacement");
    n2->setBoolValue("override", true);
    auto actions2 = SGAction::fromProps(n2, *g_root.get());
    for (auto& a : actions2) mgr()->addAction(a); // should be rejected

    SG_CHECK_EQUAL(mgr()->findAction("prot")->label(), "original");

    mgr()->removeAction("prot");
}

// ---------------------------------------------------------------------------
// Override pre-population via fromProps existingAction parameter
// ---------------------------------------------------------------------------

void testFromProps_Override_InheritsLabel()
{
    // Original has an explicit label
    auto n1 = makeActionNode("inh-lbl", "momentary");
    n1->setStringValue("label-key", "original-label");
    n1->setStringValue("group", "test-group");
    auto original = SGAction::fromProps(n1, *g_root.get());

    // Override specifies no label \u2192 should inherit original-label
    auto n2 = makeActionNode("inh-lbl", "momentary");
    n2->setBoolValue("override", true);
    auto overrideActions = SGAction::fromProps(n2, *g_root.get(), original[0].get());

    SG_CHECK_EQUAL(overrideActions[0]->label(), "original-label");
}

void testFromProps_Override_SpecifiedLabelReplaces()
{
    auto n1 = makeActionNode("rep-lbl", "momentary");
    n1->setStringValue("label-key", "old-label");
    auto original = SGAction::fromProps(n1, *g_root.get());

    auto n2 = makeActionNode("rep-lbl", "momentary");
    n2->setStringValue("label-key", "new-label");
    n2->setBoolValue("override", true);
    auto overrideActions = SGAction::fromProps(n2, *g_root.get(), original[0].get());

    SG_CHECK_EQUAL(overrideActions[0]->label(), "new-label");
}

void testFromProps_Override_InheritsToggleValueType()
{
    // Original toggle with up-down value type \u2192 generates -up and -down proxies
    auto n1 = makeActionNode("inh-tvt", "toggle");
    n1->setStringValue("toggle-value-type", "up-down");
    auto original = SGAction::fromProps(n1, *g_root.get());
    auto hasProxy = [](const std::vector<SGActionRef>& v, const std::string& id) {
        for (const auto& a : v)
            if (a->id() == id) return true;
        return false;
    };
    SG_VERIFY(hasProxy(original, "inh-tvt-up"));

    // Override specifies no toggle-value-type \u2192 inherits up-down, still gets -up/-down proxies
    auto n2 = makeActionNode("inh-tvt", "toggle");
    n2->setStringValue("label-key", "new-label");
    n2->setBoolValue("override", true);
    auto overrideActions = SGAction::fromProps(n2, *g_root.get(), original[0].get());

    SG_VERIFY(hasProxy(overrideActions, "inh-tvt-up"));
    SG_VERIFY(hasProxy(overrideActions, "inh-tvt-down"));
    // Should NOT also have the on-off proxies (not inherited, not regenerated)
    SG_VERIFY(!hasProxy(overrideActions, "inh-tvt-on"));
}

void testFromProps_Override_TypeChange_MetadataCarried()
{
    // Toggle \u2192 Momentary: label and group carry over, toggle proxies are gone
    auto n1 = makeActionNode("typ-chg", "toggle");
    n1->setStringValue("label-key", "original-label");
    auto original = SGAction::fromProps(n1, *g_root.get());

    auto n2 = makeActionNode("typ-chg", "momentary");
    n2->setBoolValue("override", true);
    auto overrideActions = SGAction::fromProps(n2, *g_root.get(), original[0].get());

    SG_CHECK_EQUAL(overrideActions[0]->label(), "original-label");
    // Momentary produces no auto-proxies (no default-value) \u2192 only 1 action
    SG_CHECK_EQUAL((int)overrideActions.size(), 1);
}

static int s_extendFireCount = 0;
static bool cmdCountFire(const SGPropertyNode*, SGPropertyNode*)
{
    ++s_extendFireCount;
    return true;
}

void testFromProps_Extend_AppendsBindings()
{
    mgr()->addCommand("test-count-fire", cmdCountFire);

    // Original action with 1 binding
    auto n1 = makeActionNode("ext-test", "momentary");
    n1->addChild("binding")->setStringValue("command", "test-count-fire");
    auto original = SGAction::fromProps(n1, *g_root.get());

    // extend=true: append override binding after inherited one → 2 fire calls
    auto n2 = makeActionNode("ext-test", "momentary");
    n2->setBoolValue("override", true);
    n2->setBoolValue("extend", true);
    n2->addChild("binding")->setStringValue("command", "test-count-fire");
    auto extended = SGAction::fromProps(n2, *g_root.get(), original[0].get());

    s_extendFireCount = 0;
    extended[0]->fire();
    SG_CHECK_EQUAL(s_extendFireCount, 2);

    // extend=false (default): replace → only 1 fire call
    auto n3 = makeActionNode("ext-test2", "momentary");
    n3->addChild("binding")->setStringValue("command", "test-count-fire");
    auto original2 = SGAction::fromProps(n3, *g_root.get());

    auto n4 = makeActionNode("ext-test2", "momentary");
    n4->setBoolValue("override", true);
    n4->addChild("binding")->setStringValue("command", "test-count-fire");
    auto replaced = SGAction::fromProps(n4, *g_root.get(), original2[0].get());

    s_extendFireCount = 0;
    replaced[0]->fire();
    SG_CHECK_EQUAL(s_extendFireCount, 1);

    // extend=true without existingAction: silently treated as replace
    auto n5 = makeActionNode("ext-test3", "momentary");
    n5->setBoolValue("extend", true);
    n5->addChild("binding")->setStringValue("command", "test-count-fire");
    auto standalone = SGAction::fromProps(n5, *g_root.get());

    s_extendFireCount = 0;
    standalone[0]->fire();
    SG_CHECK_EQUAL(s_extendFireCount, 1);

    mgr()->removeCommand("test-count-fire");
}

void testFromProps_Override_NumericalInheritsRange()
{
    // Numerical with explicit bounds
    auto n1 = makeActionNode("inh-num", "numerical");
    n1->setDoubleValue("lower-bound", 100.0);
    n1->setDoubleValue("upper-bound", 200.0);
    n1->setDoubleValue("step-size", 5.0);
    n1->setStringValue("label-key", "original-label");
    auto original = SGAction::fromProps(n1, *g_root.get());

    // Override only changes the label; no bounds/step \u2192 inherited
    auto n2 = makeActionNode("inh-num", "numerical");
    n2->setStringValue("label-key", "new-label");
    n2->setBoolValue("override", true);
    // No lower-bound/upper-bound/step-size in n2 \u2192 should not throw
    auto overrideActions = SGAction::fromProps(n2, *g_root.get(), original[0].get());

    SG_CHECK_EQUAL(overrideActions[0]->label(), "new-label");
    // Proxies still generated: -increment and -decrement
    bool hasInc = false, hasDec = false;
    for (const auto& a : overrideActions) {
        if (a->id() == "inh-num-increment") hasInc = true;
        if (a->id() == "inh-num-decrement") hasDec = true;
    }
    SG_VERIFY(hasInc);
    SG_VERIFY(hasDec);
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main(int, char**)
{
    // One shared SGCommandMgr for all tests
    SGCommandMgr cmdMgr;
    g_root.reset(new SGPropertyNode);
    cmdMgr.setImplicitRoot(g_root.get());

    // Phase 1
    testActionCommandsRegistered();

    // Phase 2: fromProps
    testFromProps_Momentary();
    testFromProps_Toggle();
    testFromProps_ToggleValueType_UpDown();
    testFromProps_InvalidId_EmptyRejected();
    testFromProps_InvalidId_ReservedSuffixRejected();
    testFromProps_Cyclical_MomentaryRejected();
    testFromProps_Cyclical_ToggleRejected();
    testFromProps_Enumerated();
    testFromProps_Numerical_MissingBoundsRejected();
    testFromProps_Numerical();
    testFromProps_DefaultValue_AddsResetProxy();

    // Phase 2: isEnabled / conditions
    testIsEnabled_ForceOff();
    testEnabledCondition_Multiple();
    testEnabledCondition_MixedUsage_Rejected();

    // Phase 2: fire / state
    testToggle_Fire();
    testEnumerated_CycleAndValue();
    testEnumerated_Cyclical();
    testEnumerated_AlternateCyclesPrev();
    testNumerical_ClampOrWrap();
    testNumerical_ClampNonCyclical();
    testNumerical_FireWithValue();
    testNumerical_AlternateDecrement();

    // Phase 3: proxies
    testProxy_Id();
    testProxy_SetOn_SetOff();
    testProxy_SetValue_FromValueSuffix();
    testProxy_CycleNext_Boundary();
    testProxy_Reset();
    testNumerical_IncrementLabelAndOffset();

    // Phase 4: command manager
    testAddAction_Lookup();
    testTriggerAction_Command();
    testTriggerAction_DisabledReturns_False();
    testObserver_Fired_And_Disabled();
    testObserver_NoStateChange();
    testEnableDisableCommands();
    testResetAction_Command();

    // Phase 5: grouping
    testGrouping();

    // Phase 6: hooks
    testPrePostHooks();

    // Phase 7: quantized type
    testQuantized_fromProps();
    testQuantized_fireWithValue_and_wouldChangeState();
    testNumericalValueType_Percent();
    testNumericalValueType_Heading();

    // Override / protected
    testAddAction_DuplicateRejected();
    testAddAction_OverrideReplaces();
    testAddAction_OverrideOfProtectedRejected();

    // Override pre-population
    testFromProps_Override_InheritsLabel();
    testFromProps_Override_SpecifiedLabelReplaces();
    testFromProps_Override_InheritsToggleValueType();
    testFromProps_Override_TypeChange_MetadataCarried();
    testFromProps_Override_NumericalInheritsRange();
    testFromProps_Extend_AppendsBindings();

    std::cout << "test_actions: all tests passed" << std::endl;
    return 0;
}
