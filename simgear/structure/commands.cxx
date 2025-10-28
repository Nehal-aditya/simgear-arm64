// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2001 David Megginson <david@megginson.com>

/**
 * @file
 * @brief Encapsulated commands
 */

#include <simgear_config.h>

#include <cassert>
#include <memory>
#include <mutex>
#include <optional>
#include <set>

#include <simgear/props/props_io.hxx>

#include "commands.hxx"
#include "simgear/props/propsfwd.hxx"

#include <simgear/debug/logstream.hxx>
#include <simgear/structure/SGAction.hxx>
#include <simgear/structure/exception.hxx>
#include <simgear/threads/SGThread.hxx>

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

static SGAction::TriggerSource triggerSourceFromString(const std::string& s)
{
    if (s == "keyboard") return SGAction::TriggerSource::Keyboard;
    if (s == "joystick") return SGAction::TriggerSource::Joystick;
    if (s == "mouse") return SGAction::TriggerSource::Mouse;
    if (s == "menu") return SGAction::TriggerSource::Menu;
    if (s == "script") return SGAction::TriggerSource::Script;
    if (s == "internal") return SGAction::TriggerSource::Internal;
    return SGAction::TriggerSource::Unknown;
}

/// Extract a value from legacy action argument nodes.
/// Checks <value>, <setting>, <offset> in that order; returns nullopt if none present.
static std::optional<double> valueFromArg(const SGPropertyNode* arg)
{
    if (!arg) return std::nullopt;
    if (arg->getChild("value")) return arg->getDoubleValue("value");
    if (arg->getChild("setting")) return arg->getDoubleValue("setting");
    if (arg->getChild("offset")) return arg->getDoubleValue("offset");
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// SGCommandMgr::Private
// ---------------------------------------------------------------------------

struct Invocation
{
    std::string command;
    SGPropertyNode_ptr args;
};

class SGCommandMgr::Private
{
public:
    SGPropertyNode_ptr _rootNode;

    using InvocactionVec = std::vector<Invocation>;
    InvocactionVec _queue;

    std::mutex _mutex;

    using command_map = std::map<std::string, Command*>;
    command_map _commands;

    long _mainThreadId = 0;

    using ActionVec = std::vector<SGActionRef>;
    ActionVec _actions;

    // --- Observer list ---
    int _nextObserverId = 1;
    std::vector<std::pair<int, SGCommandMgr::ActionObserver>> _observers;
    bool _notifying = false;

    // --- Internal helpers ---

    ActionVec::iterator findAction(const std::string& id)
    {
        return std::find_if(_actions.begin(), _actions.end(),
                            [&id](const SGActionRef& a) { return a->id() == id; });
    }

    ActionVec::const_iterator findAction(const std::string& id) const
    {
        return std::find_if(_actions.begin(), _actions.end(),
                            [&id](const SGActionRef& a) { return a->id() == id; });
    }

    /// Resolve "action-<id>" command name to an action, stripping any
    /// "-release" suffix and returning whether it was a release.
    SGActionRef actionForCommand(const std::string& key, bool& isRelease) const
    {
        static const std::string prefix = "action-";
        static const std::string relSfx = "-release";

        if (key.compare(0, prefix.size(), prefix) != 0)
            return {};

        std::string id = key.substr(prefix.size());
        isRelease = false;
        if (id.size() > relSfx.size() &&
            id.compare(id.size() - relSfx.size(), relSfx.size(), relSfx) == 0) {
            id = id.substr(0, id.size() - relSfx.size());
            isRelease = true;
        }

        auto it = findAction(id);
        return (it != _actions.end()) ? *it : SGActionRef{};
    }

    void notifyObservers(SGActionRef act,
                         SGAction::TriggerSource src,
                         SGAction::TriggerOutcome outcome)
    {
        if (_notifying) {
            // Re-entrant call (observer triggered an action): defer is not
            // supported, just skip to avoid iterator invalidation.
            return;
        }
        _notifying = true;
        for (auto& [id, obs] : _observers)
            obs(act, src, outcome);
        _notifying = false;
    }
};

////////////////////////////////////////////////////////////////////////
// Implementation of SGCommandMgr class.
////////////////////////////////////////////////////////////////////////

static SGCommandMgr* static_instance = nullptr;

SGCommandMgr::SGCommandMgr() : d(new Private)
{
    d->_mainThreadId = SGThread::current();
    assert(static_instance == nullptr);
    static_instance = this;

    registerActionCommands();
}

SGCommandMgr::~SGCommandMgr ()
{
    assert(static_instance == this);
    static_instance = nullptr;
}

SGCommandMgr*
SGCommandMgr::instance()
{
    return static_instance ? static_instance : new SGCommandMgr;
}

void SGCommandMgr::setImplicitRoot(SGPropertyNode *root)
{
    assert(root);
    d->_rootNode = root;
}

void
SGCommandMgr::addCommandObject (const std::string &name, Command* command)
{
    if (d->_commands.find(name) != d->_commands.end())
        throw sg_exception("duplicate command name:" + name);

    d->_commands[name] = command;
}

SGCommandMgr::Command*
SGCommandMgr::getCommand (const std::string &name) const
{
    const auto it = d->_commands.find(name);
    return (it != d->_commands.end() ? it->second : nullptr);
}

string_list
SGCommandMgr::getCommandNames () const
{
    string_list names;
    for (const auto& [name, _] : d->_commands)
        names.push_back(name);
    return names;
}

bool SGCommandMgr::execute(const std::string& name,
                           const SGPropertyNode* arg,
                           SGPropertyNode* root) const
{
#if !defined(NDEBUG)
    if (SGThread::current() != d->_mainThreadId) {
        SG_LOG(SG_GENERAL, SG_WARN,
               "SGCommandMgr::execute called from unexpected thread. Command: " << name);
    }
#endif

    // --- Action dispatch via "action-<id>" shorthand ---
    bool isRelease = false;
    SGActionRef act = d->actionForCommand(name, isRelease);
    if (act) {
        if (isRelease) {
            act->release(SGAction::TriggerSource::Unknown);
            return true;
        }
        const std::string sourceStr = arg ? arg->getStringValue("source", "") : "";
        const auto source = triggerSourceFromString(sourceStr);

        if (!act->isEnabled()) {
            d->notifyObservers(act, source, SGAction::TriggerOutcome::Disabled);
            return false;
        }
        if (!act->wouldChangeState()) {
            d->notifyObservers(act, source, SGAction::TriggerOutcome::NoStateChange);
            return true;
        }
        const bool alternate = arg ? arg->getBoolValue("alternate", false) : false;
        if (const auto v = valueFromArg(arg)) {
            act->fireWithValue(*v, source);
        } else {
            act->fire(alternate, source);
        }
        d->notifyObservers(act, source, alternate ? SGAction::TriggerOutcome::FiredAlternate : SGAction::TriggerOutcome::Fired);
        return true;
    }

    // --- Normal command lookup ---
    Command* command = getCommand(name);
    if (command == nullptr) {
        SG_LOG(SG_GENERAL, SG_WARN, "command not found: '" << name << "'");
        return false;
    }

    if (root == nullptr)
        root = d->_rootNode.get();

    try {
        return (*command)(arg, root);
    } catch (sg_exception& e) {
        SG_LOG(SG_GENERAL, SG_ALERT,
               "command '" << name << "' failed with exception\n"
                                      "\tmessage:"
                           << e.getMessage()
                           << " (from " << e.getOrigin() << ")");
    } catch (std::exception& ex) {
        SG_LOG(SG_GENERAL, SG_ALERT,
               "command '" << name << "' failed with exception: " << ex.what());
    } catch (...) {
        SG_LOG(SG_GENERAL, SG_ALERT,
               "command '" << name << "' failed with unknown exception.");
    }
    return false;
}

bool SGCommandMgr::removeCommand(const std::string& name)
{
#if !defined(NDEBUG)
    assert(SGThread::current() == d->_mainThreadId);
#endif
    auto it = d->_commands.find(name);
    if (it == d->_commands.end())
        return false;

    delete it->second;
    d->_commands.erase(it);
    return true;
}

void SGCommandMgr::queuedExecute(const std::string& name,
                                 const SGPropertyNode* arg)
{
    Invocation invoke = {name, new SGPropertyNode};
    copyProperties(arg, invoke.args);
    std::lock_guard<std::mutex> g(d->_mutex);
    d->_queue.push_back(invoke);
}

void SGCommandMgr::executedQueuedCommands()
{
#if !defined(NDEBUG)
    assert(SGThread::current() == d->_mainThreadId);
#endif

    // Locked swap with the shared queue
    Private::InvocactionVec q;
    {
        std::lock_guard<std::mutex> g(d->_mutex);
        d->_queue.swap(q);
    }

    for (auto& inv : q) {
        bool ok = execute(inv.command, inv.args);
        if (!ok) {
            SG_LOG(SG_GENERAL, SG_WARN, "queued execute of command '" << inv.command << "' failed");
        }
    }

    // Drive periodic actions
    for (auto& act : d->_actions)
        act->update();
}

// ---------------------------------------------------------------------------
// Action management
// ---------------------------------------------------------------------------

void SGCommandMgr::addAction(SGActionRef act)
{
    if (!act) return;

    auto it = d->findAction(act->id());
    if (it != d->_actions.end()) {
        const SGActionRef& existing = *it;
        if (existing->isProtected()) {
            SG_LOG(SG_GENERAL, SG_WARN, "SGCommandMgr::addAction: action '" << act->id() << "' is protected; ignoring replacement");
            return;
        }
        if (!act->isOverride()) {
            SG_LOG(SG_GENERAL, SG_WARN, "SGCommandMgr::addAction: action '" << act->id() << "' already registered; use <override> to replace");
            return;
        }
        // Override: remove existing action and its proxies, then fall through to add.
        d->_actions.erase(
            std::remove_if(d->_actions.begin(), d->_actions.end(),
                           [&existing](const SGActionRef& a) {
                               if (a.get() == existing.get()) return true;
                               if (!a->isProxy()) return false;
                               const auto* px = dynamic_cast<const SGProxyAction*>(a.get());
                               return px && px->base().get() == existing.get();
                           }),
            d->_actions.end());
    }
    d->_actions.push_back(act);
}

void SGCommandMgr::removeAction(const std::string& id)
{
    auto it = d->findAction(id);
    if (it == d->_actions.end()) {
        SG_LOG(SG_GENERAL, SG_WARN, "SGCommandMgr::removeAction: unknown action '" << id << "'");
        return;
    }

    SGActionRef act = *it;
    d->_actions.erase(it);

    // Remove proxy actions whose base is the removed action
    if (!act->isProxy()) {
        d->_actions.erase(
            std::remove_if(d->_actions.begin(), d->_actions.end(),
                           [&act](const SGActionRef& a) {
                               if (!a->isProxy()) return false;
                               const auto* px = dynamic_cast<const SGProxyAction*>(a.get());
                               return px && px->base().get() == act.get();
                           }),
            d->_actions.end());
    }
}

SGActionRef SGCommandMgr::findAction(const std::string& id) const
{
    auto it = d->findAction(id);
    return (it != d->_actions.end()) ? *it : SGActionRef{};
}

void SGCommandMgr::defineActionsFromNode(SGConstPropertyNode_ptr node)
{
    if (!d->_rootNode) {
        SG_LOG(SG_GENERAL, SG_WARN,
               "SGCommandMgr::defineActionsFromNode: no root node set");
        return;
    }

    for (const auto& an : node->getChildren("action")) {
        // const_cast is safe: fromProps only reads the node
        SGPropertyNode_ptr mutableNode(const_cast<SGPropertyNode*>(an.get()));
        // Look up any existing action for override pre-population
        const std::string actionId = mutableNode->getStringValue("id");
        const SGAction* existingAction = nullptr;
        if (!actionId.empty()) {
            auto existingRef = findAction(actionId);
            existingAction = existingRef.get();
        }
        auto actions = SGAction::fromProps(mutableNode, *d->_rootNode.get(), existingAction);
        for (auto& a : actions)
            addAction(a);
    }
}

std::vector<SGActionRef> SGCommandMgr::getAllActions() const
{
    std::vector<SGActionRef> result;
    for (const auto& act : d->_actions) {
        if (!act->isProxy())
            result.push_back(act);
    }
    return result;
}

std::vector<SGActionRef>
SGCommandMgr::getActionsForGroup(const std::string& group) const
{
    std::vector<SGActionRef> result;
    for (const auto& act : d->_actions) {
        if (!act->isProxy() && act->group() == group)
            result.push_back(act);
    }
    return result;
}

std::vector<SGActionRef>
SGCommandMgr::getActionsByTag(const std::string& tag) const
{
    std::vector<SGActionRef> result;
    for (const auto& act : d->_actions) {
        if (act->isProxy()) continue;
        const auto& tags = act->tags();
        if (std::find(tags.begin(), tags.end(), tag) != tags.end())
            result.push_back(act);
    }
    return result;
}

std::vector<std::string> SGCommandMgr::getGroups() const
{
    std::set<std::string> seen;
    for (const auto& act : d->_actions) {
        if (!act->isProxy() && !act->group().empty())
            seen.insert(act->group());
    }
    return {seen.begin(), seen.end()};
}

void SGCommandMgr::addPreHook(const std::string& id,
                              const SGBindingList& bindings)
{
    auto it = d->findAction(id);
    if (it == d->_actions.end()) {
        SG_LOG(SG_GENERAL, SG_WARN, "addPreHook: unknown action '" << id << "'");
        return;
    }
    auto& act = *it;
    act->appendPreHook(bindings);
}

void SGCommandMgr::addPostHook(const std::string& id,
                               const SGBindingList& bindings)
{
    auto it = d->findAction(id);
    if (it == d->_actions.end()) {
        SG_LOG(SG_GENERAL, SG_WARN, "addPostHook: unknown action '" << id << "'");
        return;
    }
    auto& act = *it;
    act->appendPostHook(bindings);
}

// ---------------------------------------------------------------------------
// Observer API
// ---------------------------------------------------------------------------

int SGCommandMgr::addActionObserver(ActionObserver observer)
{
    const int id = d->_nextObserverId++;
    d->_observers.emplace_back(id, std::move(observer));
    return id;
}

void SGCommandMgr::removeActionObserver(int handle)
{
    if (d->_notifying) {
        SG_LOG(SG_GENERAL, SG_WARN,
               "removeActionObserver called from within an observer callback; ignored");
        return;
    }
    d->_observers.erase(
        std::remove_if(d->_observers.begin(), d->_observers.end(),
                       [handle](const std::pair<int, ActionObserver>& p) {
                           return p.first == handle;
                       }),
        d->_observers.end());
}

// ---------------------------------------------------------------------------
// Registered action commands
// ---------------------------------------------------------------------------

void SGCommandMgr::registerActionCommands()
{
    addCommand("trigger-action", this, &SGCommandMgr::cmdTriggerAction);
    addCommand("reset-action", this, &SGCommandMgr::cmdResetAction);
    addCommand("enable-action", this, &SGCommandMgr::cmdEnableAction);
    addCommand("disable-action", this, &SGCommandMgr::cmdDisableAction);
}

bool SGCommandMgr::cmdTriggerAction(const SGPropertyNode* arg, SGPropertyNode* /*root*/)
{
    const std::string name = arg->getStringValue("action");
    if (name.empty()) {
        SG_LOG(SG_GENERAL, SG_WARN, "trigger-action: missing <action> argument");
        return false;
    }

    SGActionRef act = findAction(name);
    if (!act) {
        SG_LOG(SG_GENERAL, SG_WARN, "trigger-action: unknown action '" << name << "'");
        return false;
    }

    const auto source = triggerSourceFromString(arg->getStringValue("source", ""));

    if (!act->isEnabled()) {
        d->notifyObservers(act, source, SGAction::TriggerOutcome::Disabled);
        return false;
    }

    // Quantized: requires a value argument (0..1)
    if (act->type() == SGAction::Type::Quantized) {
        const auto v = valueFromArg(arg);
        if (!v) {
            SG_LOG(SG_GENERAL, SG_WARN, "trigger-action: Quantized action '" << name << "' requires a <value>, <setting>, or <offset> argument (0.0-1.0)");
            return false;
        }
        if (!act->wouldChangeStateForInput(*v)) {
            d->notifyObservers(act, source, SGAction::TriggerOutcome::NoStateChange);
            return true;
        }
        act->fireWithValue(*v, source);
        d->notifyObservers(act, source, SGAction::TriggerOutcome::Fired);
        return true;
    }

    // Numerical with optional explicit value
    if (act->type() == SGAction::Type::Numerical) {
        if (const auto v = valueFromArg(arg)) {
            if (!act->wouldChangeStateForInput(*v)) {
                d->notifyObservers(act, source, SGAction::TriggerOutcome::NoStateChange);
                return true;
            }
            act->fireWithValue(*v, source);
            d->notifyObservers(act, source, SGAction::TriggerOutcome::Fired);
            return true;
        }
    }

    // Standard fire
    if (!act->wouldChangeState()) {
        d->notifyObservers(act, source, SGAction::TriggerOutcome::NoStateChange);
        return true;
    }
    const bool alternate = arg->getBoolValue("alternate", false);
    if (const auto v = valueFromArg(arg)) {
        act->fireWithOffset(*v, alternate, source);
    } else {
        act->fire(alternate, source);
    }
    d->notifyObservers(act, source, alternate ? SGAction::TriggerOutcome::FiredAlternate : SGAction::TriggerOutcome::Fired);
    return true;
}

bool SGCommandMgr::cmdResetAction(const SGPropertyNode* arg, SGPropertyNode* /*root*/)
{
    const std::string name = arg->getStringValue("action");
    if (name.empty()) {
        SG_LOG(SG_GENERAL, SG_WARN, "reset-action: missing <action> argument");
        return false;
    }
    SGActionRef act = findAction(name);
    if (!act) {
        SG_LOG(SG_GENERAL, SG_WARN, "reset-action: unknown action '" << name << "'");
        return false;
    }

    const auto source = triggerSourceFromString(arg->getStringValue("source", "internal"));

    if (!act->hasDefaultValue()) {
        SG_LOG(SG_GENERAL, SG_WARN, "reset-action: action '" << name << "' has no <default-value> defined");
        d->notifyObservers(act, source, SGAction::TriggerOutcome::NoDefault);
        return true; // consumed; caller should not treat this as a fatal error
    }
    if (act->isAtDefault()) {
        d->notifyObservers(act, source, SGAction::TriggerOutcome::NoStateChange);
        return true;
    }
    act->resetToDefault();
    d->notifyObservers(act, source, SGAction::TriggerOutcome::Fired);
    return true;
}

bool SGCommandMgr::cmdEnableAction(const SGPropertyNode* arg, SGPropertyNode* /*root*/)
{
    const std::string name = arg->getStringValue("action");
    SGActionRef act = findAction(name);
    if (!act) {
        SG_LOG(SG_GENERAL, SG_WARN, "enable-action: unknown action '" << name << "'");
        return false;
    }

    const std::string mode = arg->getStringValue("mode", "force-on");
    if (mode == "auto")
        act->setExplicitEnable(SGAction::ExplicitEnable::Auto);
    else
        act->setExplicitEnable(SGAction::ExplicitEnable::ForceOn);
    return true;
}

bool SGCommandMgr::cmdDisableAction(const SGPropertyNode* arg, SGPropertyNode* /*root*/)
{
    const std::string name = arg->getStringValue("action");
    SGActionRef act = findAction(name);
    if (!act) {
        SG_LOG(SG_GENERAL, SG_WARN, "disable-action: unknown action '" << name << "'");
        return false;
    }
    act->setExplicitEnable(SGAction::ExplicitEnable::ForceOff);
    return true;
}

// end of commands.cxx
