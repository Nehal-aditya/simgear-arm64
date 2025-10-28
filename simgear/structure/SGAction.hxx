// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2026 James Turner

#pragma once

#include <simgear/props/condition.hxx>
#include <simgear/props/props.hxx>
#include <simgear/props/propsfwd.hxx>
#include <simgear/structure/SGBinding.hxx>
#include <simgear/structure/SGReferenced.hxx>

#include <chrono>
#include <limits>
#include <string>
#include <vector>

class SGProxyAction;
class SGToggleAction;
class SGEnumeratedAction;
class SGNumericalAction;

/**
 * @brief A named user-visible operation that can be triggered from key-bindings,
 * joystick buttons, menus, or scripts.
 *
 * Actions are registered with SGCommandMgr and addressed as commands via the
 * "action-<id>" naming convention.  Proxy actions provide alternate ways to
 * trigger the same underlying action (e.g. "action-gear-toggle", "action-gear-up").
 */
class SGAction : public SGReferenced
{
public:
    virtual ~SGAction() = default;

    // ---------------------------------------------------------------
    // Enumerations
    // ---------------------------------------------------------------

    enum class Type {
        Momentary,  ///< fires once on press, optionally repeated at interval while held
        Toggle,     ///< maintains an on/off boolean state
        Enumerated, ///< cycles through discrete integer states
        Quantized,  ///< maps a normalised 0..1 input to discrete states
        Numerical,  ///< maintains a bounded continuous or integer value
    };

    enum class TriggerSource {
        Unknown,
        Keyboard,
        Joystick,
        Mouse,
        Menu,
        Script,
        Internal,
    };

    enum class TriggerOutcome {
        Fired,          ///< bindings were executed
        FiredAlternate, ///< bindings were executed in alternate mode
        Disabled,       ///< isEnabled() was false
        NoStateChange,  ///< wouldChangeState() was false
        NoDefault,      ///< reset-action called but no default value defined
    };

    enum class ToggleValueType {
        None,
        OnOff,
        UpDown,
        OpenClosed,
    };

    enum class NumericalValueType {
        None,
        Percent, ///< 0.0..1.0, step 0.01, non-cyclical
        Heading, ///< 0..359, step 1, integer, cyclical
    };

    enum class ExplicitEnable {
        Auto,
        ForceOn,
        ForceOff,
    };

    // ---------------------------------------------------------------
    // Value descriptors
    // ---------------------------------------------------------------

    struct EnumeratedValue {
        int value = 0;
        std::string labelKey;
        std::string suffix;      ///< If non-empty, a SetValue proxy with this suffix is auto-generated
        double lowerBound = 0.0; ///< Quantized only: input threshold [0,1]
    };

    struct EnabledCondition {
        SGConditionRef condition;
        std::string descriptionKey; ///< i18n key; empty = no description available
    };

    // ---------------------------------------------------------------
    // Identity
    // ---------------------------------------------------------------

    virtual std::string id() const;
    Type type() const { return _type; }
    virtual bool isProxy() const { return false; }

    // ---------------------------------------------------------------
    // Trigger API
    // ---------------------------------------------------------------

    virtual void fire(bool alternateMode = false,
                      TriggerSource source = TriggerSource::Unknown);
    virtual void release(TriggerSource source = TriggerSource::Unknown);
    virtual void fireWithValue(double inputValue,
                               TriggerSource source = TriggerSource::Unknown);
    /** Fire an increment/decrement proxy using @p offset instead of the
     *  configured step size.  For all other action/proxy types the call
     *  degrades to fire(alternate, source). */
    virtual void fireWithOffset(double offset, bool alternate = false,
                                TriggerSource source = TriggerSource::Unknown);

    // ---------------------------------------------------------------
    // State queries
    // ---------------------------------------------------------------

    virtual bool isActive() const { return _active; }
    virtual bool isEnabled() const;
    virtual bool wouldChangeState() const; ///< Default (Momentary): always true
    virtual bool wouldChangeStateForInput(double input) const;
    bool hasAlternate() const;
    virtual bool isAtDefault() const;
    virtual void resetToDefault();

    // ---------------------------------------------------------------
    // Type-specific virtual read accessors (overridden in derived classes)
    // Useful for UI integrations and SGProxyAction without friend access.
    // ---------------------------------------------------------------

    virtual bool isCyclical() const { return _cyclical; }
    virtual double stepSize() const { return 1.0; }
    virtual double lowerBound() const { return 0.0; }
    virtual double upperBound() const { return 1.0; }
    virtual bool isIntegerValue() const { return false; }
    virtual NumericalValueType numericalValueType() const { return NumericalValueType::None; }
    virtual ToggleValueType toggleValueType() const { return ToggleValueType::None; }
    virtual const std::vector<EnumeratedValue>& enumeratedValues() const;

    virtual int currentEnumeratedValue() const { return 0; }
    virtual double currentNumericalValue() const { return 0.0; }
    /** Clamp or wrap @p value using the virtual lowerBound()/upperBound()/
     *  isCyclical()/isIntegerValue() accessors. Non-virtual. */
    double clampOrWrap(double value) const;
    virtual int cycleValue(int direction) const { return 0; }
    virtual int quantizeValue(double input) const { return 0; }

    // ---------------------------------------------------------------
    // Virtual fire helpers (used by SGProxyAction instead of friend access)
    // ---------------------------------------------------------------

    /** Set to "on"/"active" state and fire. Toggle overrides; default: fireWithValue(1). */
    virtual void fireSetOn(TriggerSource source = TriggerSource::Unknown);
    /** Set to "off"/"inactive" state and fire. Toggle overrides; default: fireWithValue(0). */
    virtual void fireSetOff(TriggerSource source = TriggerSource::Unknown);
    /** Advance to next enumerated value. Enumerated overrides; default: fire(). */
    virtual void fireCycleNext(bool alternate = false,
                               TriggerSource source = TriggerSource::Unknown);
    /** Step back to previous enumerated value. Enumerated overrides; default: fire(). */
    virtual void fireCyclePrev(bool alternate = false,
                               TriggerSource source = TriggerSource::Unknown);

    // ---------------------------------------------------------------
    // Label / description
    // ---------------------------------------------------------------

    std::string label() const { return _labelKey; }
    std::string activeLabel() const { return _activeLabelKey; }
    /** Returns @p activeLabel() when isActive() and non-empty, else label(). */
    std::string currentLabel() const
    {
        return (isActive() && !_activeLabelKey.empty()) ? _activeLabelKey : _labelKey;
    }
    std::string disabledReasonKey() const;

    // ---------------------------------------------------------------
    // Timing
    // ---------------------------------------------------------------

    std::chrono::milliseconds elapsed() const;
    virtual void update();

    // ---------------------------------------------------------------
    // Factory
    // ---------------------------------------------------------------

    static std::vector<SGActionRef> fromProps(const SGPropertyNode_ptr& props,
                                              SGPropertyNode& propRoot,
                                              const SGAction* existingAction = nullptr);

    static std::pair<std::string, std::string>
    labelKeysForToggleType(ToggleValueType tvt);

    // ---------------------------------------------------------------
    // Accessors / hooks
    // ---------------------------------------------------------------

    bool isProtected() const { return _protected; }
    bool isOverride() const { return _isOverride; }
    bool hasDefaultValue() const { return _hasDefaultValue; }

    const std::string& group() const { return _group; }
    const std::vector<std::string>& tags() const { return _tags; }

    const std::vector<EnabledCondition>& enabledConditions() const { return _enabledConditions; }
    void setExplicitEnable(ExplicitEnable e) { _explicitEnable = e; }

    void appendPreHook(const SGBindingList& b)
    { _preBindings.insert(_preBindings.end(), b.begin(), b.end()); }
    void appendPostHook(const SGBindingList& b)
    { _postBindings.insert(_postBindings.end(), b.begin(), b.end()); }

protected:
    explicit SGAction(Type t) : _type(t) {}

    // ---- Mutable state accessible to derived classes ----
    bool _active = false;
    bool _fired = false;
    std::chrono::steady_clock::time_point _lastActivate;

    // ---- Labels (protected so SGProxyAction::makeProxy can set label on new proxies) ----
    std::string _labelKey;
    std::string _activeLabelKey;

    // ---- Shared data used by derived-class fire()/buildArgs() ----
    SGPropertyNode_ptr _valueProperty; ///< Optional property backing for state
    bool _cyclical = false;
    bool _hasDefaultValue = false;
    int _defaultValue = 0;
    double _defaultNumericalValue = 0.0;
    SGPropertyNode_ptr _args; ///< Rebuilt before each inner-fire
    SGBindingList _bindings;  ///< Main bindings

    void innerFire(bool alternate, double value,
                   TriggerSource source = TriggerSource::Unknown,
                   double inputValue = std::numeric_limits<double>::quiet_NaN());
    virtual void buildArgs(bool alternate, double value,
                           TriggerSource source, double inputValue);

    /** Returns true and updates _lastTrigger when a periodic tick is due.
     *  Returns false if _interval is zero or the interval hasn't elapsed yet. */
    bool periodicTick();

    /// Parse type-specific XML properties after shared fields have been read.
    /// @param existing  The prior action being overridden, or nullptr.
    virtual void parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                        SGPropertyNode& propRoot,
                                        const SGAction* existing);

    /// Copy type-specific fields from @p existing when overriding a same-type action.
    virtual void copyTypeSpecificFieldsFrom(const SGAction& existing);

    /// Append auto-generated proxy actions to @p proxies.
    virtual void buildProxies(std::vector<SGActionRef>& proxies);

private:
    // --- identity ---
    Type _type = Type::Momentary;
    std::string _ident;

    // --- labels / descriptions ---
    std::string _descriptionKey;
    std::string _altLabelKey;
    std::string _altDescriptionKey;

    // --- grouping / tagging ---
    std::string _group;
    std::vector<std::string> _tags;

    // --- enabled conditions ---
    ExplicitEnable _explicitEnable = ExplicitEnable::Auto;
    std::vector<EnabledCondition> _enabledConditions;

    // --- default value (shared; type-specific fields live in derived classes) ---
    bool _protected = false;
    bool _isOverride = false;

    SGBindingList _preBindings;
    SGBindingList _postBindings;
    SGBindingList _releaseBindings;

    // --- Momentary delay ---
    std::chrono::milliseconds _delay{0};

    // --- Periodic repeat (Momentary and Numerical; zero = disabled) ---
    std::chrono::milliseconds _interval{0};
    std::chrono::steady_clock::time_point _lastTrigger;

    // Grant fromProps/makeProxy access to derived-class private fields
    friend class SGToggleAction;
    friend class SGEnumeratedAction;
    friend class SGNumericalAction;
};

// ---------------------------------------------------------------------------
// SGToggleAction — maintains an on/off (or up/down, open/closed) boolean state
// ---------------------------------------------------------------------------

class SGToggleAction : public SGAction
{
public:
    SGToggleAction() : SGAction(Type::Toggle) {}

    ToggleValueType toggleValueType() const override { return _toggleValueType; }
    int currentEnumeratedValue() const override;
    bool wouldChangeState() const override { return true; }
    bool isAtDefault() const override;
    void resetToDefault() override;

    void fireSetOn(TriggerSource source = TriggerSource::Unknown) override;
    void fireSetOff(TriggerSource source = TriggerSource::Unknown) override;
    void fire(bool alternate = false,
              TriggerSource source = TriggerSource::Unknown) override;

protected:
    void buildArgs(bool alternate, double value,
                   TriggerSource source, double inputValue) override;
    void parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                SGPropertyNode& propRoot,
                                const SGAction* existing) override;
    void copyTypeSpecificFieldsFrom(const SGAction& existing) override;
    void buildProxies(std::vector<SGActionRef>& proxies) override;

private:
    SGConditionRef _toggleCondition;
    ToggleValueType _toggleValueType = ToggleValueType::OnOff;
    bool _boolState = false;
    friend class SGAction;
};

// ---------------------------------------------------------------------------
// SGEnumeratedAction — cycles through discrete integer states (Enumerated), or
//                      maps a normalised 0..1 input to discrete states (Quantized)
// ---------------------------------------------------------------------------

class SGEnumeratedAction : public SGAction
{
public:
    explicit SGEnumeratedAction(Type t) : SGAction(t) {}

    bool isCyclical() const override { return _cyclical; }
    const std::vector<EnumeratedValue>& enumeratedValues() const override { return _enumeratedValues; }
    int currentEnumeratedValue() const override;
    int cycleValue(int direction) const override;
    int quantizeValue(double input) const override;
    bool wouldChangeState() const override;
    bool wouldChangeStateForInput(double) const override;
    bool isAtDefault() const override;
    void resetToDefault() override;

    void fireCycleNext(bool alternate = false,
                       TriggerSource source = TriggerSource::Unknown) override;
    void fireCyclePrev(bool alternate = false,
                       TriggerSource source = TriggerSource::Unknown) override;
    void fire(bool alternate = false,
              TriggerSource source = TriggerSource::Unknown) override;
    void fireWithValue(double inputValue,
                       TriggerSource source = TriggerSource::Unknown) override;

protected:
    void buildArgs(bool alternate, double value,
                   TriggerSource source, double inputValue) override;
    void parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                SGPropertyNode& propRoot,
                                const SGAction* existing) override;
    void copyTypeSpecificFieldsFrom(const SGAction& existing) override;
    void buildProxies(std::vector<SGActionRef>& proxies) override;

private:
    std::vector<EnumeratedValue> _enumeratedValues;
    int _enumState = 0;
    friend class SGAction;
};

// ---------------------------------------------------------------------------
// SGNumericalAction — maintains a bounded continuous or integer value
// ---------------------------------------------------------------------------

class SGNumericalAction : public SGAction
{
public:
    SGNumericalAction() : SGAction(Type::Numerical) {}

    bool isCyclical() const override { return _cyclical; }
    double stepSize() const override { return _stepSize; }
    double lowerBound() const override { return _lowerBound; }
    double upperBound() const override { return _upperBound; }
    bool isIntegerValue() const override { return _isIntegerValue; }
    NumericalValueType numericalValueType() const override { return _numericalValueType; }
    double currentNumericalValue() const override;
    bool wouldChangeState() const override;
    bool wouldChangeStateForInput(double) const override;
    bool isAtDefault() const override;
    void resetToDefault() override;

    void fire(bool alternate = false,
              TriggerSource source = TriggerSource::Unknown) override;
    void fireWithValue(double inputValue,
                       TriggerSource source = TriggerSource::Unknown) override;
    void fireWithOffset(double offset, bool alternate = false,
                        TriggerSource source = TriggerSource::Unknown) override;
    void update() override;

protected:
    void buildArgs(bool alternate, double value,
                   TriggerSource source, double inputValue) override;
    void parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                SGPropertyNode& propRoot,
                                const SGAction* existing) override;
    void copyTypeSpecificFieldsFrom(const SGAction& existing) override;
    void buildProxies(std::vector<SGActionRef>& proxies) override;

private:
    NumericalValueType _numericalValueType = NumericalValueType::None;
    double _lowerBound = 0.0;
    double _upperBound = 1.0;
    double _stepSize = 1.0;
    bool _isIntegerValue = false;
    double _numericalState = 0.0;

    std::string _incrementLabelKey;
    std::string _decrementLabelKey;
    double _incrementOffset = std::numeric_limits<double>::quiet_NaN();
    double _decrementOffset = std::numeric_limits<double>::quiet_NaN();
    friend class SGAction;
};

// ---------------------------------------------------------------------------
// SGProxyAction — delegates a named action-id to another action with a role
// ---------------------------------------------------------------------------

/**
 * @brief Proxy action: binds a name to another action with a specific role.
 *
 * Examples: cycling to next value, setting absolute state, toggling,
 * or incrementing a numerical action.  Alternate mode is not a proxy —
 * it is signalled at fire-time via the trigger source / modifier state.
 */
class SGProxyAction : public SGAction
{
public:
    enum class ProxyType {
        Toggle,
        SetOn,
        SetOff,
        CycleNext,
        CyclePrev,
        SetValue,
        Reset,
        IncrementValue,
        DecrementValue,
    };

    static SGActionRef makeProxy(SGActionRef base,
                                 ProxyType pt,
                                 std::string suffix,
                                 int targetValue = 0,
                                 double offsetOverride = std::numeric_limits<double>::quiet_NaN(),
                                 std::string labelKeyOverride = {});

    std::string id() const override;
    bool isProxy() const override { return true; }
    SGActionRef base() const { return _base; }

    virtual bool isActive() const override { return _base ? _base->isActive() : false; }

    void fire(bool alternateMode = false,
              TriggerSource source = TriggerSource::Unknown) override;
    void release(TriggerSource source = TriggerSource::Unknown) override;
    void fireWithValue(double inputValue,
                       TriggerSource source = TriggerSource::Unknown) override;
    void fireWithOffset(double offset, bool alternate = false,
                        TriggerSource source = TriggerSource::Unknown) override;

    bool isEnabled() const override;
    bool wouldChangeState() const override;
    void update() override;

private:
    SGProxyAction() : SGAction(Type::Momentary) {}

    SGActionRef _base;
    ProxyType _proxyType = ProxyType::Toggle;
    int _targetValue = 0;
    double _offsetOverride = std::numeric_limits<double>::quiet_NaN();
    std::string _suffix;
};
