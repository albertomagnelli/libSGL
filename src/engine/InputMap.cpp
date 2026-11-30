#include <sgl/engine/InputMap.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

#include <sgl/Window.hpp>

namespace sgl::engine {
namespace {

constexpr std::size_t KeyIndex(const Key key) noexcept {
    const i32 value = static_cast<i32>(key);
    return value >= 0 ? static_cast<std::size_t>(value) : kInputKeyCount;
}

constexpr std::size_t MouseIndex(const MouseButton button) noexcept {
    return static_cast<std::size_t>(button);
}

constexpr std::size_t GamepadButtonIndex(const GamepadButton button) noexcept {
    return static_cast<std::size_t>(button);
}

constexpr std::size_t GamepadAxisIndex(const GamepadAxis axis) noexcept {
    return static_cast<std::size_t>(axis);
}

}  // namespace

void InputMap::bind(std::string action, const Key key) {
    ButtonBinding binding;
    binding.source = ButtonSource::Key;
    binding.key = key;
    m_bindings[std::move(action)].buttons.push_back(binding);
}

void InputMap::bind(std::string action, const MouseButton button) {
    ButtonBinding binding;
    binding.source = ButtonSource::MouseButton;
    binding.mouse = button;
    m_bindings[std::move(action)].buttons.push_back(binding);
}

void InputMap::bind(std::string action, const GamepadButton button, const i32 gamepad) {
    ButtonBinding binding;
    binding.source = ButtonSource::GamepadButton;
    binding.gamepadButton = button;
    binding.gamepad = gamepad;
    m_bindings[std::move(action)].buttons.push_back(binding);
}

void InputMap::bind(std::string action, const AxisBinding axis) {
    m_bindings[std::move(action)].axes.push_back(axis);
}

void InputMap::bind(std::string action, const AxisBinding x, const AxisBinding y) {
    m_bindings[std::move(action)].vectors.push_back(VectorBinding{x, y});
}

const InputMap::ActionBindings* InputMap::find(const std::string_view action) const {
    const std::string key(action);
    const auto found = m_bindings.find(key);
    return found == m_bindings.end() ? nullptr : &found->second;
}

bool InputMap::buttonDown(const ButtonBinding& binding) const {
    switch (binding.source) {
    case ButtonSource::Key: {
        const std::size_t index = KeyIndex(binding.key);
        return index < m_state.keyDown.size() && m_state.keyDown[index];
    }
    case ButtonSource::MouseButton: {
        const std::size_t index = MouseIndex(binding.mouse);
        return index < m_state.mouseButtonDown.size() && m_state.mouseButtonDown[index];
    }
    case ButtonSource::GamepadButton: {
        if (binding.gamepad < 0 ||
            static_cast<std::size_t>(binding.gamepad) >= m_state.gamepadState.size()) {
            return false;
        }
        const std::size_t index = GamepadButtonIndex(binding.gamepadButton);
        const GamepadState& state =
            m_state.gamepadState[static_cast<std::size_t>(binding.gamepad)];
        return index < state.buttons.size() && state.buttons[index] != 0;
    }
    }
    return false;
}

bool InputMap::buttonPreviouslyDown(const ButtonBinding& binding) const {
    switch (binding.source) {
    case ButtonSource::Key: {
        const std::size_t index = KeyIndex(binding.key);
        return index < m_state.keyPrevious.size() && m_state.keyPrevious[index];
    }
    case ButtonSource::MouseButton: {
        const std::size_t index = MouseIndex(binding.mouse);
        return index < m_state.mouseButtonPrevious.size() &&
               m_state.mouseButtonPrevious[index];
    }
    case ButtonSource::GamepadButton: {
        if (binding.gamepad < 0 ||
            static_cast<std::size_t>(binding.gamepad) >= m_state.gamepadPreviousState.size()) {
            return false;
        }
        const std::size_t index = GamepadButtonIndex(binding.gamepadButton);
        const GamepadState& state =
            m_state.gamepadPreviousState[static_cast<std::size_t>(binding.gamepad)];
        return index < state.buttons.size() && state.buttons[index] != 0;
    }
    }
    return false;
}

f32 InputMap::axisValue(const AxisBinding& binding) const {
    f32 value = 0.0f;

    if (binding.gamepadAxis != GamepadAxis::Count) {
        if (binding.gamepad < 0 ||
            static_cast<std::size_t>(binding.gamepad) >= m_state.gamepadState.size()) {
            return 0.0f;
        }
        const std::size_t index = GamepadAxisIndex(binding.gamepadAxis);
        const GamepadState& state =
            m_state.gamepadState[static_cast<std::size_t>(binding.gamepad)];
        if (index >= state.axes.size()) return 0.0f;
        value = state.axes[index];
        if (std::abs(value) < binding.deadzone) return 0.0f;
    } else {
        const std::size_t negative = KeyIndex(binding.negative);
        const std::size_t positive = KeyIndex(binding.positive);
        const bool negativeDown =
            negative < m_state.keyDown.size() && m_state.keyDown[negative];
        const bool positiveDown =
            positive < m_state.keyDown.size() && m_state.keyDown[positive];
        value = static_cast<f32>(positiveDown) - static_cast<f32>(negativeDown);
    }

    return std::clamp(value * binding.scale, -1.0f, 1.0f);
}

bool InputMap::pressed(const std::string_view action) const {
    const ActionBindings* bindings = find(action);
    if (bindings == nullptr) return false;

    for (const ButtonBinding& binding : bindings->buttons) {
        if (buttonDown(binding) && !buttonPreviouslyDown(binding)) return true;
    }
    return false;
}

bool InputMap::down(const std::string_view action) const {
    const ActionBindings* bindings = find(action);
    if (bindings == nullptr) return false;

    for (const ButtonBinding& binding : bindings->buttons) {
        if (buttonDown(binding)) return true;
    }
    for (const AxisBinding& binding : bindings->axes) {
        if (axisValue(binding) != 0.0f) return true;
    }
    for (const VectorBinding& binding : bindings->vectors) {
        if (axisValue(binding.x) != 0.0f || axisValue(binding.y) != 0.0f) return true;
    }
    return false;
}

bool InputMap::pressedOnce(const std::string_view action) {
    if (!pressed(action)) return false;
    const std::string key(action);
    if (m_consumed.contains(key)) return false;
    m_consumed.insert(key);
    return true;
}

f32 InputMap::heldTime(const std::string_view action) const {
    const auto found = m_heldSince.find(std::string(action));
    if (found == m_heldSince.end()) return 0.0f;
    const auto elapsed = std::chrono::steady_clock::now() - found->second;
    return std::chrono::duration<f32>(elapsed).count();
}

void InputMap::refreshActionStates() {
    for (const auto& [name, bindings] : m_bindings) {
        (void)bindings;
        if (down(name)) {
            if (!m_heldSince.contains(name)) {
                m_heldSince.emplace(name, std::chrono::steady_clock::now());
            }
        } else {
            m_heldSince.erase(name);
            m_consumed.erase(name);
        }
    }
}

bool InputMap::released(const std::string_view action) const {
    const ActionBindings* bindings = find(action);
    if (bindings == nullptr) return false;

    for (const ButtonBinding& binding : bindings->buttons) {
        if (!buttonDown(binding) && buttonPreviouslyDown(binding)) return true;
    }
    return false;
}

f32 InputMap::axis(const std::string_view action) const {
    const ActionBindings* bindings = find(action);
    if (bindings == nullptr) return 0.0f;

    f32 value = 0.0f;
    for (const AxisBinding& binding : bindings->axes) {
        value += axisValue(binding);
    }
    if (!bindings->vectors.empty()) {
        value += axisValue(bindings->vectors.front().x);
    }
    return std::clamp(value, -1.0f, 1.0f);
}

vec2 InputMap::vector(const std::string_view action) const {
    const ActionBindings* bindings = find(action);
    if (bindings == nullptr) return vec2(0.0f);

    vec2 value(0.0f);
    for (const VectorBinding& binding : bindings->vectors) {
        value.x += axisValue(binding.x);
        value.y += axisValue(binding.y);
    }
    if (bindings->vectors.empty()) {
        value.x = axis(action);
    } else {
        value.x = std::clamp(value.x, -1.0f, 1.0f);
        value.y = std::clamp(value.y, -1.0f, 1.0f);
    }
    return value;
}

void InputMap::update() {
    if (g_actualWindow != nullptr) {
        m_state = g_actualWindow->getInputState();
    } else {
        m_state = g_inputStats;
    }
    refreshActionStates();
}

void InputMap::update(const Window& window) {
    m_state = window.getInputState();
    refreshActionStates();
}

void InputMap::update(const InputState& state) {
    m_state = state;
    refreshActionStates();
}

}  // namespace sgl::engine
