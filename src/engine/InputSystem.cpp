#include <sgl/engine/InputSystem.hpp>

#include <algorithm>
#include <utility>

#include <sgl/scene/Scene.hpp>

namespace sgl::engine {
namespace {

constexpr std::string_view kMoveAction = "move";
constexpr std::string_view kLookAction = "look";
constexpr std::string_view kFireAction = "fire";
constexpr std::string_view kPrimaryAction = "primary";
constexpr std::string_view kQuitAction = "quit";

}  // namespace

InputSystem::InputSystem() : m_map(&m_ownedMap) {
    bindDefaultActions();
}

InputSystem::InputSystem(InputMap& map) : m_map(&map) {}

void InputSystem::bindDefaultActions() {
    // WASD: y wachst nach unten (Bildschirmkoordinaten).
    m_map->bind(std::string(kMoveAction), AxisBinding{Key::A, Key::D},
                AxisBinding{Key::W, Key::S});
    m_map->bind(std::string(kLookAction), AxisBinding{Key::Left, Key::Right},
                AxisBinding{Key::Up, Key::Down});
    m_map->bind(std::string(kFireAction), Key::Space);
    m_map->bind(std::string(kPrimaryAction), MouseButton::Left);
    m_map->bind(std::string(kQuitAction), Key::Escape);
}

void InputSystem::update(Window* window) {
    if (window != nullptr) {
        m_map->update(*window);
    } else if (Window* main = GetMainWindow()) {
        m_map->update(*main);
    } else {
        m_map->update(sgl::InputState{});
    }
    fillStateFromMap();
}

void InputSystem::update(const Window& window) {
    m_map->update(window);
    fillStateFromMap();
}

void InputSystem::update(const sgl::InputState& rawState) {
    m_map->update(rawState);
    fillStateFromMap();
}

void InputSystem::update(Window* window, flecs::world& world) {
    update(window);
    world.set<InputState>(m_state);
}

void InputSystem::update(const Window& window, flecs::world& world) {
    update(window);
    world.set<InputState>(m_state);
}

void InputSystem::update(const sgl::InputState& rawState, flecs::world& world) {
    update(rawState);
    world.set<InputState>(m_state);
}

void InputSystem::fillStateFromMap() {
    m_state.move = m_map->vector(kMoveAction);
    m_state.look = m_map->vector(kLookAction);
    m_state.fire = m_map->down(kFireAction);
    m_state.primaryDown = m_map->down(kPrimaryAction);
    m_state.quit = m_map->pressedOnce(kQuitAction);

    const sgl::InputState& raw = m_map->getState();
    m_state.mouse = raw.mousePosition;
    m_state.mouseDelta = raw.mousePosition - raw.mousePreviousPosition;
    m_state.wheel = raw.mouseWheel;
    m_state.gamepadConnected =
        std::any_of(raw.gamepadConnected.begin(), raw.gamepadConnected.end(),
                    [](bool connected) { return connected; });
}

InputSystem& InputSystem::instance() {
    static InputSystem input;
    return input;
}

std::shared_ptr<InputSystem> InputSystem::RegisterInputSystem(
    flecs::world& world, scene::Scene& scene, std::shared_ptr<InputSystem> system) {
    if (!system) {
        system = std::make_shared<InputSystem>();
    }

    world.component<InputState>();
    world.set<InputState>(system->state());

    world.system("InputSystem")
        .kind(flecs::PreUpdate)
        .run([system, &world](flecs::iter&) {
            system->update(GetMainWindow(), world);
        });

    (void)scene;
    return system;
}

std::shared_ptr<InputSystem> RegisterInputSystem(
    flecs::world& world, scene::Scene& scene, std::shared_ptr<InputSystem> system) {
    return InputSystem::RegisterInputSystem(world, scene, std::move(system));
}

}  // namespace sgl::engine
