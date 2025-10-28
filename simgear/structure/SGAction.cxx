// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2026 James Turner

#include <simgear/structure/SGAction.hxx>

#include <simgear/debug/logstream.hxx>
#include <simgear/props/condition.hxx>
#include <simgear/props/props.hxx>
#include <simgear/structure/SGBinding.hxx>
#include <simgear/structure/exception.hxx>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <map>

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

static const char* triggerSourceString(SGAction::TriggerSource s)
{
    switch (s) {
    case SGAction::TriggerSource::Keyboard: return "keyboard";
    case SGAction::TriggerSource::Joystick: return "joystick";
    case SGAction::TriggerSource::Mouse: return "mouse";
    case SGAction::TriggerSource::Menu: return "menu";
    case SGAction::TriggerSource::Script: return "script";
    case SGAction::TriggerSource::Internal: return "internal";
    default: return "unknown";
    }
}

// ---------------------------------------------------------------------------
// SGAction — identity
// ---------------------------------------------------------------------------

std::string SGAction::id() const
{
    return _ident;
}

// ---------------------------------------------------------------------------
// SGAction — static helpers
// ---------------------------------------------------------------------------

std::pair<std::string, std::string>
SGAction::labelKeysForToggleType(ToggleValueType tvt)
{
    switch (tvt) {
    case ToggleValueType::OnOff: return {"sg.toggle.off", "sg.toggle.on"};
    case ToggleValueType::UpDown: return {"sg.toggle.down", "sg.toggle.up"};
    case ToggleValueType::OpenClosed: return {"sg.toggle.closed", "sg.toggle.open"};
    default: return {"", ""};
    }
}

// ---------------------------------------------------------------------------
// SGAction — state queries
// ---------------------------------------------------------------------------

bool SGAction::isEnabled() const
{
    switch (_explicitEnable) {
    case ExplicitEnable::ForceOn: return true;
    case ExplicitEnable::ForceOff: return false;
    case ExplicitEnable::Auto: break;
    }
    for (const auto& ec : _enabledConditions) {
        if (ec.condition && !ec.condition->test())
            return false;
    }
    return true;
}

std::string SGAction::disabledReasonKey() const
{
    if (_explicitEnable == ExplicitEnable::ForceOff)
        return "sg.action.disabled.manually";
    for (const auto& ec : _enabledConditions) {
        if (ec.condition && !ec.condition->test())
            return ec.descriptionKey;
    }
    return {};
}

bool SGAction::hasAlternate() const
{
    return !_altLabelKey.empty();
}

bool SGAction::wouldChangeState() const
{
    return true; // Momentary/default: always would change state
}

bool SGAction::wouldChangeStateForInput(double /*input*/) const
{
    return wouldChangeState();
}

bool SGAction::isAtDefault() const
{
    if (!_hasDefaultValue) return false;
    return !_active; // Momentary: default is not-pressed
}

void SGAction::resetToDefault()
{
    if (!_hasDefaultValue) return;
    if (isAtDefault()) return;
    if (_active) release(TriggerSource::Internal);
}

// ---------------------------------------------------------------------------
// SGAction — enumerated / numerical helpers (base returns degenerate values)
// ---------------------------------------------------------------------------

static const std::vector<SGAction::EnumeratedValue> kEmptyValues;

const std::vector<SGAction::EnumeratedValue>& SGAction::enumeratedValues() const
{
    return kEmptyValues;
}

double SGAction::clampOrWrap(double value) const
{
    // Uses virtual accessors — works for all derived types without override.
    double result;
    if (isCyclical()) {
        const double range = upperBound() - lowerBound();
        if (range <= 0.0) return lowerBound();
        result = std::fmod(value - lowerBound(), range);
        if (result < 0.0) result += range;
        result += lowerBound();
    } else {
        result = std::clamp(value, lowerBound(), upperBound());
    }
    if (isIntegerValue()) {
        result = std::round(result);
    }
    return result;
}

// ---------------------------------------------------------------------------
// SGAction — timing
// ---------------------------------------------------------------------------

std::chrono::milliseconds SGAction::elapsed() const
{
    if (!_active) return {};
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - _lastActivate);
}

// ---------------------------------------------------------------------------
// SGAction — internal firing
// ---------------------------------------------------------------------------

void SGAction::buildArgs(bool alternate, double value,
                         TriggerSource source, double /*inputValue*/)
{
    _args = new SGPropertyNode;
    if (alternate)
        _args->setBoolValue("alternate", true);
    _args->setIntValue("elapsed-ms", (int)elapsed().count());
    _args->setStringValue("source", triggerSourceString(source));
    // Type-specific args appended by derived-class buildArgs() overrides.
}

void SGAction::innerFire(bool alternate, double value,
                         TriggerSource source, double inputValue)
{
    _fired = true;
    buildArgs(alternate, value, source, inputValue);
    fireBindingList(_preBindings, _args.get());
    fireBindingList(_bindings, _args.get());
    fireBindingList(_postBindings, _args.get());
}

void SGAction::fire(bool alternate, TriggerSource source)
{
    // Default: Momentary — fire once on press, then repeat if interval is set.
    const auto now = std::chrono::steady_clock::now();
    if (_active) return; // already held
    if (!isEnabled()) return;
    _active = true;
    _lastActivate = now;
    if (_interval.count() > 0) {
        // Periodic: fire immediately, then let update() re-fire each interval.
        _lastTrigger = now;
        innerFire(alternate, 0.0, source);
    } else if (_delay.count() == 0) {
        innerFire(alternate, 0.0, source);
    }
    // else: deferred to update() by delay logic
}

void SGAction::release(TriggerSource source)
{
    // Default: Momentary release.
    if (!_active) return;
    _active = false;
    _fired = false;
    _lastTrigger = {};
    if (_args) {
        _args->setIntValue("elapsed-ms", (int)elapsed().count());
        fireBindingList(_releaseBindings, _args.get());
    }
    _args.reset();
}

void SGAction::fireWithValue(double /*inputValue*/, TriggerSource source)
{
    // Default: delegate to fire().
    fire(false, source);
}

void SGAction::fireWithOffset(double /*offset*/, bool alternate, TriggerSource source)
{
    fire(alternate, source);
}

void SGAction::fireSetOn(TriggerSource source) { fireWithValue(1.0, source); }
void SGAction::fireSetOff(TriggerSource source) { fireWithValue(0.0, source); }

void SGAction::fireCycleNext(bool alternate, TriggerSource source) { fire(alternate, source); }
void SGAction::fireCyclePrev(bool alternate, TriggerSource source) { fire(alternate, source); }

void SGAction::update()
{
    // Momentary delay.
    if (_active && !_fired && _delay.count() > 0 && _interval.count() == 0) {
        if (elapsed() >= _delay) {
            _fired = true;
            innerFire(false, 0.0, TriggerSource::Unknown);
        }
    }
    // Periodic repeat.
    if (periodicTick())
        innerFire(false, 0.0, TriggerSource::Unknown);
}

bool SGAction::periodicTick()
{
    if (!_active || _interval.count() == 0) return false;
    const auto now = std::chrono::steady_clock::now();
    if ((now - _lastTrigger) < _interval) return false;
    _lastTrigger = now;
    return true;
}

void SGAction::parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                      SGPropertyNode& /*propRoot*/,
                                      const SGAction* /*existing*/)
{
    // Base handles Momentary: validate cyclical, then read delay and interval.
    if (_cyclical)
        throw sg_exception("SGAction::fromProps: action '" + id() + "': <cyclical> is not valid for momentary actions");
    _delay = std::chrono::milliseconds(
        node->getIntValue("delay-ms", (int)_delay.count()));
    _interval = std::chrono::milliseconds(
        node->getIntValue("interval-ms", (int)_interval.count()));
}

void SGAction::copyTypeSpecificFieldsFrom(const SGAction& existing)
{
    _delay = existing._delay;
    _interval = existing._interval;
}

void SGAction::buildProxies(std::vector<SGActionRef>& /*proxies*/)
{
    // Base (Momentary): no type-specific proxies.
}

// ===========================================================================
// SGToggleAction
// ===========================================================================

int SGToggleAction::currentEnumeratedValue() const
{
    if (_valueProperty) return _valueProperty->getIntValue();
    return _boolState ? 1 : 0;
}

void SGToggleAction::fire(bool alternate, TriggerSource source)
{
    if (!isEnabled()) return;
    int newVal;
    if (_toggleCondition) {
        newVal = _toggleCondition->test() ? 0 : 1;
    } else if (_valueProperty) {
        newVal = _valueProperty->getBoolValue() ? 0 : 1;
    } else {
        newVal = _boolState ? 0 : 1;
    }
    _boolState = (newVal != 0);
    _active = _boolState;
    if (_valueProperty) _valueProperty->setBoolValue(_boolState);
    _lastActivate = std::chrono::steady_clock::now();
    innerFire(alternate, (double)newVal, source);
}

void SGToggleAction::fireSetOn(TriggerSource source)
{
    if (!isEnabled()) return;
    _boolState = true;
    _active = true;
    if (_valueProperty) _valueProperty->setBoolValue(true);
    _lastActivate = std::chrono::steady_clock::now();
    innerFire(false, 1.0, source);
}

void SGToggleAction::fireSetOff(TriggerSource source)
{
    if (!isEnabled()) return;
    _boolState = false;
    _active = false;
    if (_valueProperty) _valueProperty->setBoolValue(false);
    _lastActivate = std::chrono::steady_clock::now();
    innerFire(false, 0.0, source);
}

void SGToggleAction::buildArgs(bool alternate, double value,
                               TriggerSource source, double inputValue)
{
    SGAction::buildArgs(alternate, value, source, inputValue);
    _args->setBoolValue("on", value != 0.0);
}

bool SGToggleAction::isAtDefault() const
{
    if (!_hasDefaultValue) return false;
    return currentEnumeratedValue() == _defaultValue;
}

void SGToggleAction::resetToDefault()
{
    if (!_hasDefaultValue) return;
    if (isAtDefault()) return;
    const bool val = (_defaultValue != 0);
    _boolState = val;
    _active = val;
    if (_valueProperty) _valueProperty->setBoolValue(val);
    _lastActivate = std::chrono::steady_clock::now();
    innerFire(false, (double)_defaultValue, TriggerSource::Internal);
}

void SGToggleAction::parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                            SGPropertyNode& propRoot,
                                            const SGAction* /*existing*/)
{
    if (_cyclical)
        throw sg_exception("SGAction::fromProps: action '" + id() + "': <cyclical> is not valid for toggle actions");

    if (const auto* tn = node->getChild("toggle-condition"))
        _toggleCondition = SGConditionRef(sgReadCondition(&propRoot, tn));

    if (node->getChild("toggle-value-type")) {
        const std::string tvtStr = node->getStringValue("toggle-value-type");
        if (tvtStr == "on-off")
            _toggleValueType = ToggleValueType::OnOff;
        else if (tvtStr == "up-down")
            _toggleValueType = ToggleValueType::UpDown;
        else if (tvtStr == "open-closed")
            _toggleValueType = ToggleValueType::OpenClosed;
        else if (tvtStr == "none")
            _toggleValueType = ToggleValueType::None;
        else
            throw sg_exception("SGAction::fromProps: unknown toggle-value-type '" + tvtStr + "' in action '" + id() + "'");
    } else if (_toggleValueType == ToggleValueType::None) {
        // Fresh Toggle with no XML type and no inherited type → default to on-off.
        _toggleValueType = ToggleValueType::OnOff;
    }

    if (_toggleValueType != ToggleValueType::None && _labelKey.empty() && _activeLabelKey.empty()) {
        auto [inKey, activeKey] = labelKeysForToggleType(_toggleValueType);
        _labelKey = inKey;
        _activeLabelKey = activeKey;
    }
}

void SGToggleAction::copyTypeSpecificFieldsFrom(const SGAction& existing)
{
    const auto& et = static_cast<const SGToggleAction&>(existing);
    _toggleCondition = et._toggleCondition;
    _toggleValueType = et._toggleValueType;
}

void SGToggleAction::buildProxies(std::vector<SGActionRef>& proxies)
{
    SGActionRef self(this);
    proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::Toggle, "-toggle"));
    switch (_toggleValueType) {
    case ToggleValueType::OnOff:
        proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::SetOn, "-on"));
        proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::SetOff, "-off"));
        break;
    case ToggleValueType::UpDown:
        proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::SetOn, "-up"));
        proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::SetOff, "-down"));
        break;
    case ToggleValueType::OpenClosed:
        proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::SetOn, "-open"));
        proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::SetOff, "-close"));
        break;
    default:
        break;
    }
}

// ===========================================================================
// SGEnumeratedAction
// ===========================================================================

int SGEnumeratedAction::currentEnumeratedValue() const
{
    if (_valueProperty) return _valueProperty->getIntValue();
    return _enumState;
}

int SGEnumeratedAction::cycleValue(int direction) const
{
    if (_enumeratedValues.empty()) return 0;
    const int cur = currentEnumeratedValue();
    for (int i = 0; i < (int)_enumeratedValues.size(); ++i) {
        if (_enumeratedValues[i].value == cur) {
            int next = i + direction;
            if (_cyclical) {
                const int n = (int)_enumeratedValues.size();
                next = ((next % n) + n) % n;
            } else {
                next = std::clamp(next, 0, (int)_enumeratedValues.size() - 1);
            }
            return _enumeratedValues[next].value;
        }
    }
    return _enumeratedValues.front().value;
}

int SGEnumeratedAction::quantizeValue(double input) const
{
    if (_enumeratedValues.empty()) return 0;
    int result = _enumeratedValues.front().value;
    for (const auto& ev : _enumeratedValues) {
        if (input >= ev.lowerBound)
            result = ev.value;
        else
            break;
    }
    return result;
}

void SGEnumeratedAction::fire(bool alternate, TriggerSource source)
{
    if (_type == Type::Quantized) {
        SG_LOG(SG_GENERAL, SG_WARN, "SGEnumeratedAction::fire() called on Quantized action '" << id() << "'; use fireWithValue(0..1)");
        return;
    }
    if (!isEnabled()) return;
    const int newVal = cycleValue(alternate ? -1 : +1);
    if (newVal == currentEnumeratedValue() && !_cyclical) return;
    _enumState = newVal;
    if (_valueProperty) _valueProperty->setIntValue(newVal);
    innerFire(alternate, (double)newVal, source);
}

void SGEnumeratedAction::fireWithValue(double inputValue, TriggerSource source)
{
    if (_type == Type::Quantized) {
        if (inputValue < 0.0 || inputValue > 1.0) {
            SG_LOG(SG_GENERAL, SG_WARN, "SGEnumeratedAction::fireWithValue: Quantized action '" << id() << "' value " << inputValue << " is outside [0,1]; clamping");
            inputValue = std::clamp(inputValue, 0.0, 1.0);
        }
        if (!isEnabled()) return;
        const int quantized = quantizeValue(inputValue);
        _enumState = quantized;
        if (_valueProperty) _valueProperty->setIntValue(quantized);
        innerFire(false, (double)quantized, source, inputValue);
    } else {
        if (!isEnabled()) return;
        const int val = (int)std::round(inputValue);
        _enumState = val;
        if (_valueProperty) _valueProperty->setIntValue(val);
        innerFire(false, (double)val, source);
    }
}

void SGEnumeratedAction::fireCycleNext(bool alternate, TriggerSource source)
{
    if (!isEnabled()) return;
    const int newVal = cycleValue(+1);
    _enumState = newVal;
    if (_valueProperty) _valueProperty->setIntValue(newVal);
    innerFire(alternate, (double)newVal, source);
}

void SGEnumeratedAction::fireCyclePrev(bool alternate, TriggerSource source)
{
    if (!isEnabled()) return;
    const int newVal = cycleValue(-1);
    _enumState = newVal;
    if (_valueProperty) _valueProperty->setIntValue(newVal);
    innerFire(alternate, (double)newVal, source);
}

void SGEnumeratedAction::buildArgs(bool alternate, double value,
                                   TriggerSource source, double inputValue)
{
    SGAction::buildArgs(alternate, value, source, inputValue);
    _args->setIntValue("value", (int)value);
    if (!std::isnan(inputValue))
        _args->setDoubleValue("input-value", inputValue);
    if (_hasDefaultValue)
        _args->setIntValue("default-value", _defaultValue);
}

bool SGEnumeratedAction::wouldChangeState() const
{
    if (_type == Type::Quantized) return true;
    return _cyclical || (cycleValue(+1) != currentEnumeratedValue());
}

bool SGEnumeratedAction::wouldChangeStateForInput(double input) const
{
    if (_type == Type::Quantized)
        return quantizeValue(input) != currentEnumeratedValue();
    return wouldChangeState();
}

bool SGEnumeratedAction::isAtDefault() const
{
    if (!_hasDefaultValue) return false;
    return currentEnumeratedValue() == _defaultValue;
}

void SGEnumeratedAction::resetToDefault()
{
    if (!_hasDefaultValue) return;
    if (isAtDefault()) return;
    _enumState = _defaultValue;
    if (_valueProperty) _valueProperty->setIntValue(_defaultValue);
    innerFire(false, (double)_defaultValue, TriggerSource::Internal);
}

void SGEnumeratedAction::parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                                SGPropertyNode& /*propRoot*/,
                                                const SGAction* /*existing*/)
{
    const auto valueNodes = node->getChildren("value");
    if (!valueNodes.empty()) {
        _enumeratedValues.clear();
        for (const auto& vn : valueNodes) {
            EnumeratedValue ev;
            if (const auto* in = vn->getChild("int"))
                ev.value = in->getIntValue();
            else
                ev.value = vn->getIntValue();
            ev.labelKey = vn->getStringValue("label-key", ev.labelKey);
            ev.suffix = vn->getStringValue("suffix", ev.suffix);
            ev.lowerBound = vn->getDoubleValue("lower-bound", ev.lowerBound);
            _enumeratedValues.push_back(ev);
        }
    }

    if (type() == Type::Quantized && !_enumeratedValues.empty()) {
        bool ordered = true;
        for (size_t i = 1; i < _enumeratedValues.size(); ++i) {
            if (_enumeratedValues[i].lowerBound < _enumeratedValues[i - 1].lowerBound) {
                ordered = false;
                break;
            }
        }
        if (!ordered) {
            SG_LOG(SG_GENERAL, SG_WARN, "SGAction::fromProps: Quantized action '" << id() << "': lower-bound values out of order; sorting");
            std::sort(_enumeratedValues.begin(), _enumeratedValues.end(),
                      [](const EnumeratedValue& a, const EnumeratedValue& b) {
                          return a.lowerBound < b.lowerBound;
                      });
        }
    }
}

void SGEnumeratedAction::copyTypeSpecificFieldsFrom(const SGAction& existing)
{
    const auto& ee = static_cast<const SGEnumeratedAction&>(existing);
    _enumeratedValues = ee._enumeratedValues;
}

void SGEnumeratedAction::buildProxies(std::vector<SGActionRef>& proxies)
{
    SGActionRef self(this);
    proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::CycleNext, "-next"));
    proxies.push_back(SGProxyAction::makeProxy(self, SGProxyAction::ProxyType::CyclePrev, "-prev"));
    for (const auto& ev : _enumeratedValues) {
        if (!ev.suffix.empty())
            proxies.push_back(SGProxyAction::makeProxy(
                self, SGProxyAction::ProxyType::SetValue, ev.suffix, ev.value));
    }
}

// ===========================================================================
// SGNumericalAction
// ===========================================================================

double SGNumericalAction::currentNumericalValue() const
{
    if (_valueProperty) {
        return _isIntegerValue ? (double)_valueProperty->getIntValue()
                               : _valueProperty->getDoubleValue();
    }
    return _numericalState;
}

void SGNumericalAction::fire(bool alternate, TriggerSource source)
{
    fireWithValue(currentNumericalValue() + (alternate ? -_stepSize : _stepSize), source);
}

void SGNumericalAction::fireWithValue(double inputValue, TriggerSource source)
{
    if (!isEnabled()) return;
    const double snapped = clampOrWrap(inputValue);
    _numericalState = snapped;
    if (_valueProperty) {
        if (_isIntegerValue)
            _valueProperty->setIntValue((int)std::round(snapped));
        else
            _valueProperty->setDoubleValue(snapped);
    }
    _lastActivate = std::chrono::steady_clock::now();
    innerFire(false, snapped, source, inputValue);
}

void SGNumericalAction::fireWithOffset(double /*offset*/, bool alternate, TriggerSource source)
{
    fire(alternate, source);
}

void SGNumericalAction::buildArgs(bool alternate, double value,
                                  TriggerSource source, double inputValue)
{
    SGAction::buildArgs(alternate, value, source, inputValue);
    if (_isIntegerValue)
        _args->setIntValue("value", (int)std::round(value));
    else
        _args->setDoubleValue("value", value);
    if (!std::isnan(inputValue))
        _args->setDoubleValue("input-value", inputValue);
    if (_hasDefaultValue)
        _args->setDoubleValue("default-value", _defaultNumericalValue);
}

bool SGNumericalAction::wouldChangeState() const
{
    return _cyclical || (currentNumericalValue() + _stepSize <= _upperBound);
}

bool SGNumericalAction::wouldChangeStateForInput(double input) const
{
    const double snapped = clampOrWrap(input);
    const double cur = currentNumericalValue();
    const double epsilon = _isIntegerValue ? 0.5 : 1e-9;
    return std::abs(snapped - cur) >= epsilon;
}

bool SGNumericalAction::isAtDefault() const
{
    if (!_hasDefaultValue) return false;
    const double epsilon = _isIntegerValue ? 0.5 : 1e-9;
    return std::abs(currentNumericalValue() - _defaultNumericalValue) < epsilon;
}

void SGNumericalAction::resetToDefault()
{
    if (!_hasDefaultValue) return;
    if (isAtDefault()) return;
    fireWithValue(_defaultNumericalValue, TriggerSource::Internal);
}

void SGNumericalAction::parseTypeSpecificProps(const SGPropertyNode_ptr& node,
                                               SGPropertyNode& /*propRoot*/,
                                               const SGAction* existing)
{
    // Apply NumericalValueType preset if explicitly specified in XML.
    if (node->getChild("numerical-value-type")) {
        const std::string nvtStr = node->getStringValue("numerical-value-type");
        if (nvtStr == "none") {
            _numericalValueType = NumericalValueType::None;
        } else if (nvtStr == "percent") {
            _numericalValueType = NumericalValueType::Percent;
            _lowerBound = 0.0;
            _upperBound = 1.0;
            _stepSize = 0.01;
            _cyclical = false;
        } else if (nvtStr == "heading") {
            _numericalValueType = NumericalValueType::Heading;
            _lowerBound = 0.0;
            _upperBound = 360.0;
            _stepSize = 1.0;
            _isIntegerValue = true;
            _cyclical = true;
        } else {
            throw sg_exception("SGAction::fromProps: unknown numerical-value-type '" + nvtStr + "' in action '" + id() + "'");
        }
    }

    // Explicit bounds are required when no preset and no same-type existing action.
    const bool hasPreset = (_numericalValueType != NumericalValueType::None);
    const bool sameTypeExisting = (existing && existing->type() == Type::Numerical);
    if (!hasPreset && !sameTypeExisting &&
        (!node->getChild("lower-bound") || !node->getChild("upper-bound")))
        throw sg_exception("SGAction::fromProps: Numerical action '" + id() + "' requires both <lower-bound> and <upper-bound> (or a numerical-value-type preset)");

    if (node->getChild("lower-bound")) _lowerBound = node->getDoubleValue("lower-bound");
    if (node->getChild("upper-bound")) _upperBound = node->getDoubleValue("upper-bound");
    if (_lowerBound >= _upperBound)
        throw sg_exception("SGAction::fromProps: Numerical action '" + id() + "': lower-bound must be < upper-bound");
    if (node->getChild("step-size"))
        _stepSize = node->getDoubleValue("step-size");
    else if (!hasPreset && !sameTypeExisting)
        SG_LOG(SG_GENERAL, SG_WARN, "SGAction::fromProps: Numerical action '" << id() << "': no <step-size>; defaulting to 1.0");
    if (node->getChild("integer"))
        _isIntegerValue = node->getBoolValue("integer");
    if (_isIntegerValue) {
        _lowerBound = std::round(_lowerBound);
        _upperBound = std::round(_upperBound);
        _stepSize = std::round(_stepSize);
    }
    _incrementLabelKey = node->getStringValue("increment-label-key", _incrementLabelKey);
    _decrementLabelKey = node->getStringValue("decrement-label-key", _decrementLabelKey);
    if (node->getChild("increment-offset"))
        _incrementOffset = node->getDoubleValue("increment-offset");
    if (node->getChild("decrement-offset"))
        _decrementOffset = node->getDoubleValue("decrement-offset");
    _interval = std::chrono::milliseconds(
        node->getIntValue("interval-ms", (int)_interval.count()));
}

void SGNumericalAction::copyTypeSpecificFieldsFrom(const SGAction& existing)
{
    const auto& en = static_cast<const SGNumericalAction&>(existing);
    _numericalValueType = en._numericalValueType;
    _lowerBound = en._lowerBound;
    _upperBound = en._upperBound;
    _stepSize = en._stepSize;
    _isIntegerValue = en._isIntegerValue;
    _incrementLabelKey = en._incrementLabelKey;
    _decrementLabelKey = en._decrementLabelKey;
    _incrementOffset = en._incrementOffset;
    _decrementOffset = en._decrementOffset;
    _interval = en._interval;
}

void SGNumericalAction::buildProxies(std::vector<SGActionRef>& proxies)
{
    SGActionRef self(this);
    proxies.push_back(SGProxyAction::makeProxy(
        self, SGProxyAction::ProxyType::IncrementValue, "-increment",
        0, _incrementOffset, _incrementLabelKey));
    proxies.push_back(SGProxyAction::makeProxy(
        self, SGProxyAction::ProxyType::DecrementValue, "-decrement",
        0, _decrementOffset, _decrementLabelKey));
}

void SGNumericalAction::update()
{
    // Periodic auto-step while held.
    if (periodicTick())
        fire();
}

// ---------------------------------------------------------------------------
// SGAction::fromProps — factory
// ---------------------------------------------------------------------------

std::vector<SGActionRef>
SGAction::fromProps(const SGPropertyNode_ptr& node, SGPropertyNode& propRoot,
                    const SGAction* existingAction)
{
    // --- ID validation ---
    const std::string id = node->getStringValue("id");
    if (id.empty())
        throw sg_exception("SGAction::fromProps: action has no <id>");

    static const std::vector<std::string> kReservedSuffixes = {
        "-toggle", "-reset", "-next", "-prev", "-release",
        "-increment", "-decrement",
        "-on", "-off", "-up", "-down", "-open", "-close"};
    for (const auto& suffix : kReservedSuffixes) {
        if (id.size() > suffix.size() &&
            id.compare(id.size() - suffix.size(), suffix.size(), suffix) == 0) {
            throw sg_exception("SGAction::fromProps: id '" + id + "' ends with reserved suffix '" + suffix + "'");
        }
    }

    // --- Type ---
    const std::string typeStr = node->getStringValue("type", "momentary");
    Type type;
    if (typeStr == "toggle")
        type = Type::Toggle;
    else if (typeStr == "enumerated")
        type = Type::Enumerated;
    else if (typeStr == "quantized")
        type = Type::Quantized;
    else if (typeStr == "numerical")
        type = Type::Numerical;
    else {
        if (typeStr != "momentary" && typeStr != "delayed") {
            SG_LOG(SG_GENERAL, SG_WARN, "SGAction::fromProps: unknown type '" << typeStr << "' for action '" << id << "'; defaulting to Momentary");
        }
        type = Type::Momentary;
    }

    // Create the correctly-typed derived instance
    SGActionRef act;
    switch (type) {
    case Type::Toggle:
        act = SGActionRef(new SGToggleAction());
        break;
    case Type::Enumerated:
    case Type::Quantized:
        act = SGActionRef(new SGEnumeratedAction(type));
        break;
    case Type::Numerical:
        act = SGActionRef(new SGNumericalAction());
        break;
    default: // Momentary
        act = SGActionRef(new SGAction(Type::Momentary));
        break;
    }
    act->_ident = id;

    // --- Pre-populate from existing action (for override inheritance) ---
    if (existingAction) {
        // Type-independent metadata — always inherited
        act->_labelKey = existingAction->_labelKey;
        act->_activeLabelKey = existingAction->_activeLabelKey;
        act->_descriptionKey = existingAction->_descriptionKey;
        act->_altLabelKey = existingAction->_altLabelKey;
        act->_altDescriptionKey = existingAction->_altDescriptionKey;
        act->_group = existingAction->_group;
        act->_tags = existingAction->_tags;
        act->_enabledConditions = existingAction->_enabledConditions;
        act->_bindings = existingAction->_bindings;
        act->_releaseBindings = existingAction->_releaseBindings;
        act->_preBindings = existingAction->_preBindings;
        act->_postBindings = existingAction->_postBindings;

        if (type == existingAction->_type) {
            act->_valueProperty = existingAction->_valueProperty;
            act->_cyclical = existingAction->_cyclical;
            act->_hasDefaultValue = existingAction->_hasDefaultValue;
            act->_defaultValue = existingAction->_defaultValue;
            act->_defaultNumericalValue = existingAction->_defaultNumericalValue;
            act->copyTypeSpecificFieldsFrom(*existingAction);
        }
    }

    // --- Labels and descriptions ---
    act->_labelKey = node->getStringValue("label", node->getStringValue("label-key", act->_labelKey));
    act->_activeLabelKey = node->getStringValue("active-label", act->_activeLabelKey);
    act->_descriptionKey = node->getStringValue("description", node->getStringValue("description-key", act->_descriptionKey));

    // --- Group and tags ---
    act->_group = node->getStringValue("group", act->_group);
    if (node->getChild("tag")) {
        act->_tags.clear();
        for (const auto& gn : node->getChildren("tag"))
            act->_tags.push_back(gn->getStringValue());
    }

    // --- Enabled conditions ---
    const bool hasBareCondition = (node->getChild("condition") != nullptr);
    const auto ecNodes = node->getChildren("enabled-condition");

    if (hasBareCondition && !ecNodes.empty())
        throw sg_exception("SGAction::fromProps: action '" + id + "': mixing bare <condition> and <enabled-condition> is not allowed");

    if (hasBareCondition || !ecNodes.empty()) {
        act->_enabledConditions.clear();
        if (hasBareCondition) {
            EnabledCondition ec;
            ec.condition = SGConditionRef(sgReadCondition(&propRoot, node->getChild("condition")));
            act->_enabledConditions.push_back(std::move(ec));
        } else {
            for (const auto& ecn : ecNodes) {
                EnabledCondition ec;
                if (const auto* cn = ecn->getChild("condition"))
                    ec.condition = SGConditionRef(sgReadCondition(&propRoot, cn));
                ec.descriptionKey = ecn->getStringValue("description-key", ec.descriptionKey);
                act->_enabledConditions.push_back(std::move(ec));
            }
        }
    }

    // --- Value property (shared across Toggle, Enumerated, Quantized, Numerical) ---
    if (const auto* vn = node->getChild("value-property")) {
        const std::string path = vn->getStringValue();
        if (!path.empty())
            act->_valueProperty = propRoot.getNode(path, true);
    }

    // --- Cyclical flag (type-specific validation is done in parseTypeSpecificProps) ---
    act->_cyclical = node->getBoolValue("cyclical", act->_cyclical);

    // --- Default value ---
    if (const auto* dvn = node->getChild("default-value")) {
        act->_hasDefaultValue = true;
        if (type == Type::Numerical)
            act->_defaultNumericalValue = dvn->getDoubleValue();
        else
            act->_defaultValue = dvn->getIntValue();
    }

    // --- Bindings — replace or extend if specified in XML, otherwise keep inherited ---
    // <extend>true</extend>: append new bindings after the inherited ones (requires existingAction).
    const bool extend = node->getBoolValue("extend", false) && (existingAction != nullptr);
    if (node->getChild("binding")) {
        auto newB = readBindingList(node->getChildren("binding"), &propRoot);
        if (extend)
            act->_bindings.insert(act->_bindings.end(), newB.begin(), newB.end());
        else
            act->_bindings = std::move(newB);
    }
    if (node->getChild("release-binding")) {
        auto newB = readBindingList(node->getChildren("release-binding"), &propRoot);
        if (extend)
            act->_releaseBindings.insert(act->_releaseBindings.end(), newB.begin(), newB.end());
        else
            act->_releaseBindings = std::move(newB);
    }
    if (node->getChild("pre-binding")) {
        auto newB = readBindingList(node->getChildren("pre-binding"), &propRoot);
        if (extend)
            act->_preBindings.insert(act->_preBindings.end(), newB.begin(), newB.end());
        else
            act->_preBindings = std::move(newB);
    }
    if (node->getChild("post-binding")) {
        auto newB = readBindingList(node->getChildren("post-binding"), &propRoot);
        if (extend)
            act->_postBindings.insert(act->_postBindings.end(), newB.begin(), newB.end());
        else
            act->_postBindings = std::move(newB);
    }

    // --- Alternate ---
    if (const auto* an = node->getChild("alternate")) {
        act->_altLabelKey = an->getStringValue("label-key", act->_altLabelKey);
        act->_altDescriptionKey = an->getStringValue("description-key", act->_altDescriptionKey);
    }

    // --- Protected / override flags ---
    act->_protected = node->getBoolValue("protected", act->_protected);
    act->_isOverride = node->getBoolValue("override", act->_isOverride);

    // --- Type-specific XML parsing and validation ---
    act->parseTypeSpecificProps(node, propRoot, existingAction);

    // --- Auto-generate proxies ---
    std::vector<SGActionRef> result;
    result.push_back(act);
    act->buildProxies(result);
    if (act->_hasDefaultValue)
        result.push_back(SGProxyAction::makeProxy(act, SGProxyAction::ProxyType::Reset, "-reset"));

    return result;
}

// ===========================================================================
// SGProxyAction
// ===========================================================================

SGActionRef SGProxyAction::makeProxy(SGActionRef base, ProxyType pt,
                                     std::string suffix, int targetValue,
                                     double offsetOverride, std::string labelKeyOverride)
{
    auto* px = new SGProxyAction();
    px->_base = base;
    px->_proxyType = pt;
    px->_suffix = std::move(suffix);
    px->_targetValue = targetValue;
    px->_offsetOverride = offsetOverride;

    // Auto-generate label key
    switch (pt) {
    case ProxyType::Toggle:
        px->_labelKey = "sg.proxy.label.toggle";
        break;
    case ProxyType::SetOn: {
        auto [iKey, aKey] = SGAction::labelKeysForToggleType(base->toggleValueType());
        px->_labelKey = aKey.empty() ? "sg.proxy.label.set-on" : aKey;
        break;
    }
    case ProxyType::SetOff: {
        auto [iKey, aKey] = SGAction::labelKeysForToggleType(base->toggleValueType());
        px->_labelKey = iKey.empty() ? "sg.proxy.label.set-off" : iKey;
        break;
    }
    case ProxyType::CycleNext:
        px->_labelKey = "sg.proxy.label.next";
        break;
    case ProxyType::CyclePrev:
        px->_labelKey = "sg.proxy.label.prev";
        break;
    case ProxyType::IncrementValue:
        px->_labelKey = "sg.proxy.label.increment";
        break;
    case ProxyType::DecrementValue:
        px->_labelKey = "sg.proxy.label.decrement";
        break;
    case ProxyType::SetValue:
        for (const auto& ev : base->enumeratedValues()) {
            if (ev.value == targetValue) {
                px->_labelKey = ev.labelKey;
                break;
            }
        }
        break;
    case ProxyType::Reset:
        px->_labelKey = "sg.proxy.label.reset";
        break;
    }

    if (!labelKeyOverride.empty())
        px->_labelKey = std::move(labelKeyOverride);

    return SGActionRef(px);
}

std::string SGProxyAction::id() const
{
    return _base ? _base->id() + _suffix : _suffix;
}

bool SGProxyAction::isEnabled() const
{
    return _base ? _base->isEnabled() : false;
}

bool SGProxyAction::wouldChangeState() const
{
    if (!_base) return false;

    switch (_proxyType) {
    case ProxyType::Toggle:
        return true;
    case ProxyType::SetOn:
        return _base->currentEnumeratedValue() == 0;
    case ProxyType::SetOff:
        return _base->currentEnumeratedValue() != 0;
    case ProxyType::CycleNext: {
        const auto& vals = _base->enumeratedValues();
        const int count = (int)vals.size();
        if (count == 0) return false;
        const int cur = _base->currentEnumeratedValue();
        for (int i = 0; i < count; ++i) {
            if (vals[i].value == cur)
                return _base->isCyclical() || (i < count - 1);
        }
        return true;
    }
    case ProxyType::CyclePrev: {
        const auto& vals = _base->enumeratedValues();
        const int count = (int)vals.size();
        if (count == 0) return false;
        const int cur = _base->currentEnumeratedValue();
        for (int i = 0; i < count; ++i) {
            if (vals[i].value == cur)
                return _base->isCyclical() || (i > 0);
        }
        return true;
    }
    case ProxyType::SetValue:
        return _base->currentEnumeratedValue() != _targetValue;
    case ProxyType::Reset:
        return !_base->isAtDefault();
    case ProxyType::IncrementValue: {
        const double step = std::isnan(_offsetOverride) ? _base->stepSize() : _offsetOverride;
        return _base->isCyclical() ||
               (_base->currentNumericalValue() + step <= _base->upperBound());
    }
    case ProxyType::DecrementValue: {
        const double step = std::isnan(_offsetOverride) ? _base->stepSize() : _offsetOverride;
        return _base->isCyclical() ||
               (_base->currentNumericalValue() - step >= _base->lowerBound());
    }
    }
    return true;
}

void SGProxyAction::fire(bool alternate, TriggerSource source)
{
    if (!_base || !isEnabled()) return;

    switch (_proxyType) {
    case ProxyType::Toggle:
        _base->fire(false, source);
        return;
    case ProxyType::SetOn:
        _base->fireSetOn(source);
        return;
    case ProxyType::SetOff:
        _base->fireSetOff(source);
        return;
    case ProxyType::CycleNext:
        _base->fireCycleNext(alternate, source);
        return;
    case ProxyType::CyclePrev:
        _base->fireCyclePrev(alternate, source);
        return;
    case ProxyType::SetValue:
        _base->fireWithValue((double)_targetValue, source);
        return;
    case ProxyType::Reset:
        _base->resetToDefault();
        return;
    case ProxyType::IncrementValue: {
        const double step = std::isnan(_offsetOverride) ? _base->stepSize() : _offsetOverride;
        _base->fireWithValue(
            _base->clampOrWrap(_base->currentNumericalValue() + step), source);
        return;
    }
    case ProxyType::DecrementValue: {
        const double step = std::isnan(_offsetOverride) ? _base->stepSize() : _offsetOverride;
        _base->fireWithValue(
            _base->clampOrWrap(_base->currentNumericalValue() - step), source);
        return;
    }
    }
}

void SGProxyAction::release(TriggerSource source)
{
    if (_base) _base->release(source);
}

void SGProxyAction::fireWithValue(double inputValue, TriggerSource source)
{
    if (_base) _base->fireWithValue(inputValue, source);
}

void SGProxyAction::fireWithOffset(double offset, bool alternate, TriggerSource source)
{
    if (!_base || !isEnabled()) return;

    if (_proxyType == ProxyType::IncrementValue) {
        _base->fireWithValue(
            _base->clampOrWrap(_base->currentNumericalValue() + offset), source);
    } else if (_proxyType == ProxyType::DecrementValue) {
        _base->fireWithValue(
            _base->clampOrWrap(_base->currentNumericalValue() - offset), source);
    } else {
        fire(alternate, source);
    }
}

void SGProxyAction::update()
{
    if (_base) _base->update();
}
