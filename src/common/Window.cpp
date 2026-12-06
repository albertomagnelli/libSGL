#include "sgl/Window.hpp"

#include <atomic>
#include <exception>
#include <mutex>
#include <span>
#include <utility>

#include "backend/Backend.hpp"
#include "common/Internal.hpp"
#include "sgl/Font.hpp"
#include "sgl/GL.hpp"
#include "sgl/Log.hpp"

#if defined(_WIN32) && defined(CreateWindow)
#  undef CreateWindow
#endif

namespace sgl {
namespace {

std::once_flag g_defaultFontOnce;
std::unique_ptr<Window> g_mainWindowOwned;

Window* ActiveWindow() {
    if (g_actualWindow != nullptr) return g_actualWindow;
    return GetCurrentWindow();
}

u64 NextWindowId() {
    static std::atomic<u64> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

} // namespace

WindowHints GetDefaultWindowHints() {
    return WindowHints{};
}

std::expected<std::unique_ptr<Window>, Error> Window::Create(const WindowHints& hints) {
    auto* backend = detail::GetBackend();
    if (!backend) {
        return std::unexpected(detail::MakeError(ErrorCode::NotInitialized,
                                                 "sgl ist nicht initialisiert."));
    }

    Error error;
    auto windowBackend = backend->createWindow(hints, error);
    if (!windowBackend) {
        if (!error.isError()) {
            error = detail::MakeError(ErrorCode::PlatformError, "Fenster konnte nicht erstellt werden.");
        }
        return std::unexpected(std::move(error));
    }

    auto window = std::unique_ptr<Window>(new Window(std::move(windowBackend)));
    window->m_title = hints.title;

    // Beim Erzeugen mittig auf dem aktuellen Monitor platzieren.
    if (!hints.maximized) {
        window->center();
    }

    if (window->isFocused()) {
        g_actualWindow = window.get();
    }

    // OpenGL sofort verfuegbar machen: Kontext aktuell schalten und
    // Funktionszeiger laden. NoApi-Fenster haben bewusst keinen GL-Kontext.
    if (hints.clientApi != ClientApi::NoApi) {
        window->makeContextCurrent();

        if (const gl::LoadReport report = gl::Load(); !report.isComplete()) {
            SLOGW << "OpenGL: " << report.loaded << "/" << report.total
                  << " Funktionen konnten geladen werden.";
        }

        if (gl::glViewport != nullptr) {
            const ivec2 framebuffer = window->getFramebufferSize();
            gl::glViewport(0, 0, framebuffer.x, framebuffer.y);
        }
    }

    std::call_once(g_defaultFontOnce, [] {
        try {
            // Kleiner, gehinteter Bitmap-Font: schnell beim Fensterstart.
            g_defaultFont = Font::LoadDefault(12.0f);
        } catch (const std::exception& error) {
            SLOGW << "Standard-Bitmap-Font konnte nicht geladen werden: "
                  << error.what();
        }
    });

    return window;
}

Window::Window(std::unique_ptr<detail::WindowBackend> backend)
    : m_backend(std::move(backend)), m_windowId(NextWindowId()) {
    m_backend->setEvents(this);
}

Window::~Window() {
    if (g_actualWindow == this) {
        detail::ResetInputStats();
    }
    if (detail::GetCurrentWindow() == this) {
        detail::SetCurrentWindow(nullptr);
    }
    detail::ClearMainWindowIf(this);
}

void Window::makeContextCurrent() {
    m_backend->makeContextCurrent();
    detail::SetCurrentWindow(this);
}

void Window::swapBuffers() const {
    m_backend->swapBuffers();
}

void Window::setSwapInterval(const i32 interval) const {
    m_backend->setSwapInterval(interval);
}

i32 Window::getSwapInterval() const {
    return m_backend->getSwapInterval();
}

void* Window::getProcAddress(const std::string_view name) const {
    const std::string owned(name);
    return m_backend->getProcAddress(owned.c_str());
}

bool Window::isExtensionSupported(const std::string_view name) const {
    const std::string owned(name);
    return m_backend->isExtensionSupported(owned.c_str());
}

bool Window::isCloseRequested() const {
    return m_backend->isCloseRequested();
}

void Window::setCloseRequested(const bool requested) const {
    m_backend->setCloseRequested(requested);
}

std::string Window::getTitle() const {
    return m_backend->getTitle();
}

void Window::setTitle(const std::string_view title) {
    m_title = std::string(title);
    m_backend->setTitle(title);
}

ivec2 Window::getSize() const {
    return m_backend->getSize();
}

void Window::setSize(const ivec2 size) const {
    m_backend->setSize(size);
}

ivec2 Window::getPosition() const {
    return m_backend->getPosition();
}

void Window::setPosition(const ivec2 position) const {
    m_backend->setPosition(position);
}

void Window::center() const {
    // Aktuellen Monitor nehmen, sonst den primaeren.
    const std::optional<Monitor> current = getMonitor();
    const Monitor monitor = current ? *current : GetPrimaryMonitor();
    if (!monitor.isValid()) return;

    // Arbeitsbereich (ohne Taskbar/Leiste); Fallback: voller Videomodus.
    Monitor::Workarea area = monitor.getWorkarea();
    if (area.size.x <= 0 || area.size.y <= 0) {
        area.position = monitor.getPosition();
        area.size = monitor.getVideoMode().size;
    }
    if (area.size.x <= 0 || area.size.y <= 0) return;

    const ivec2 size = getSize();
    setPosition({area.position.x + (area.size.x - size.x) / 2,
                 area.position.y + (area.size.y - size.y) / 2});
}

ivec2 Window::getFramebufferSize() const {
    return m_backend->getFramebufferSize();
}

ivec4 Window::getFrameSize() const {
    return m_backend->getFrameSize();
}

vec2 Window::getContentScale() const {
    return m_backend->getContentScale();
}

void Window::show() const {
    m_backend->show();
}

void Window::hide() const {
    m_backend->hide();
}

void Window::focus() const {
    m_backend->focus();
}

void Window::requestAttention() const {
    m_backend->requestAttention();
}

void Window::iconify() const {
    m_backend->iconify();
}

void Window::restore() const {
    m_backend->restore();
}

void Window::maximize() const {
    m_backend->maximize();
}

bool Window::isAttrib(const WindowAttrib attrib) const {
    return m_backend->getAttrib(attrib) != 0;
}

i32 Window::getAttrib(const WindowAttrib attrib) const {
    return m_backend->getAttrib(attrib);
}

void Window::setAttrib(const WindowAttrib attrib, const bool value) const {
    m_backend->setAttrib(attrib, value);
}

f32 Window::getOpacity() const {
    return m_backend->getOpacity();
}

void Window::setOpacity(const f32 opacity) const {
    m_backend->setOpacity(opacity);
}

void Window::setSizeLimits(const ivec2 minimum, const ivec2 maximum) const {
    m_sizeLimitsMin = minimum;
    m_sizeLimitsMax = maximum;
    m_backend->setSizeLimits(minimum, maximum);
}

bool Window::isFullscreen() const {
    return m_backend->isFullscreen();
}

void Window::setAspectRatio(const i32 numerator, const i32 denominator) const {
    m_backend->setAspectRatio(numerator, denominator);
}

void Window::setIcon(const std::span<const WindowIcon> images) const {
    m_backend->setIcon(images);
}

std::vector<WindowIcon> Window::getIcon() const {
    return m_backend->getIcon();
}

void Window::setMonitor(const Monitor& monitor, const ivec2 position, const ivec2 size, const i32 refreshRate) const {
    m_backend->setMonitor(monitor, position, size, refreshRate);
}

void Window::setMonitor(const Monitor& monitor) const {
    m_backend->setMonitor(monitor, getPosition(), getSize(), 0);
}

std::optional<Monitor> Window::getMonitor() const {
    Monitor monitor = m_backend->getMonitor();
    if (!monitor.isValid()) {
        return std::nullopt;
    }
    return monitor;
}

void Window::setUserPointer(void* pointer) {
    m_userPointer = pointer;
}

void* Window::getUserPointer() const {
    return m_userPointer;
}

void Window::setInputMode(const InputMode mode, const i32 value) const {
    m_backend->setInputMode(mode, value);
}

i32 Window::getInputMode(const InputMode mode) const {
    return m_backend->getInputMode(mode);
}

bool Window::isRawMouseMotionSupported() const {
    return m_backend->isRawMouseMotionSupported();
}

std::string Window::getKeyName(const Key key, const i32 scancode) const {
    return m_backend->getKeyName(key, scancode);
}

i32 Window::getKeyScancode(const Key key) const {
    return m_backend->getKeyScancode(key);
}

bool Window::isKeyPressed(const Key key) const {
    return m_backend->isKeyPressed(key);
}

bool Window::isMouseButtonPressed(const MouseButton button) const {
    return m_backend->isMouseButtonPressed(button);
}

vec2 Window::getCursorPos() const {
    return m_backend->getCursorPos();
}

void Window::setCursorPos(const vec2 position) const {
    m_backend->setCursorPos(position);
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
void Window::setCursor(Cursor* cursor) const {
    m_backend->setCursor(cursor ? cursor->m_backend.get() : nullptr);
}

std::string Window::getClipboardString() const {
    return m_backend->getClipboardString();
}

void Window::setClipboardString(const std::string_view text) const {
    m_backend->setClipboardString(text);
}

void Window::setCloseCallback(std::function<void()> callback) {
    m_closeCallback = std::move(callback);
}

void Window::setSizeCallback(std::function<void(ivec2)> callback) {
    m_sizeCallback = std::move(callback);
}

void Window::setFramebufferSizeCallback(std::function<void(ivec2)> callback) {
    m_framebufferSizeCallback = std::move(callback);
}

void Window::setContentScaleCallback(std::function<void(vec2)> callback) {
    m_contentScaleCallback = std::move(callback);
}

void Window::setPositionCallback(std::function<void(ivec2)> callback) {
    m_positionCallback = std::move(callback);
}

void Window::setFocusCallback(std::function<void(bool)> callback) {
    m_focusCallback = std::move(callback);
}

void Window::setIconifyCallback(std::function<void(bool)> callback) {
    m_iconifyCallback = std::move(callback);
}

void Window::setMaximizeCallback(std::function<void(bool)> callback) {
    m_maximizeCallback = std::move(callback);
}

void Window::setRefreshCallback(std::function<void()> callback) {
    m_refreshCallback = std::move(callback);
}

void Window::setKeyCallback(std::function<void(Key, i32, KeyAction, Modifiers)> callback) {
    m_keyCallback = std::move(callback);
}

void Window::setCharCallback(std::function<void(u32)> callback) {
    m_charCallback = std::move(callback);
}

void Window::setCharModsCallback(std::function<void(u32, Modifiers)> callback) {
    m_charModsCallback = std::move(callback);
}

void Window::setMouseButtonCallback(std::function<void(MouseButton, KeyAction, Modifiers)> callback) {
    m_mouseButtonCallback = std::move(callback);
}

void Window::setCursorPosCallback(std::function<void(vec2)> callback) {
    m_cursorPosCallback = std::move(callback);
}

void Window::setCursorEnterCallback(std::function<void(bool)> callback) {
    m_cursorEnterCallback = std::move(callback);
}

void Window::setScrollCallback(std::function<void(vec2)> callback) {
    m_scrollCallback = std::move(callback);
}

void Window::setDropCallback(std::function<void(std::span<const std::string>)> callback) {
    m_dropCallback = std::move(callback);
}

NativeHandle Window::getNativeHandle() const {
    return m_backend->getNativeHandle();
}

void Window::onClose() {
    if (m_closeCallback) m_closeCallback();
}

void Window::onSize(const ivec2 size) {
    if (m_sizeCallback) m_sizeCallback(size);
}

void Window::onFramebufferSize(const ivec2 size) {
    if (m_framebufferSizeCallback) m_framebufferSizeCallback(size);
}

void Window::onContentScale(const vec2 scale) {
    if (m_contentScaleCallback) m_contentScaleCallback(scale);
}

void Window::onPosition(ivec2 position) {
    if (m_positionCallback) m_positionCallback(position);
}

void Window::onFocus(const bool focused) {
    if (focused) {
        g_actualWindow = this;
        m_inputState.windowFocused = true;
    } else if (g_actualWindow == this) {
        detail::ResetInputStats();
        m_modifiers = Modifiers::None;
    }

    if (m_focusCallback) m_focusCallback(focused);
}

void Window::onIconify(const bool iconified) {
    if (m_iconifyCallback) m_iconifyCallback(iconified);
}

void Window::onMaximize(const bool maximized) {
    if (m_maximizeCallback) m_maximizeCallback(maximized);
}

void Window::onRefresh() {
    if (m_refreshCallback) m_refreshCallback();
}

void Window::onKey(const Key key, const i32 scancode, const KeyAction action, const Modifiers mods) {
    m_modifiers = mods;
    m_inputState.modifiers = mods;

    const i32 index = static_cast<i32>(key);
    if (index >= 0 && static_cast<std::size_t>(index) < m_inputState.keyDown.size()) {
        if (action == KeyAction::Release) {
            m_inputState.keyDown[static_cast<std::size_t>(index)] = false;
        } else {
            m_inputState.keyDown[static_cast<std::size_t>(index)] = true;

            if (action == KeyAction::Press) {
                detail::PushKeyPressed(m_inputState, index);
            }
        }
    }

    // Die konfigurierte Schliesstaste loest dasselbe Close-Event aus wie der
    // Fenstermanager. Key::Unknown deaktiviert die Automatik; Wiederholungen
    // (KeyAction::Repeat) schliessen nicht erneut.
    if (action == KeyAction::Press && m_closeKey != Key::Unknown &&
        key == m_closeKey) {
        setCloseRequested(true);
        onClose();
    }

    if (m_keyCallback) m_keyCallback(key, scancode, action, mods);
}

void Window::onChar(const u32 codepoint) {
    detail::PushCharPressed(m_inputState, codepoint);

    if (m_charCallback) m_charCallback(codepoint);
}

void Window::onCharMods(const u32 codepoint, const Modifiers mods) {
    if (m_charModsCallback) m_charModsCallback(codepoint, mods);
}

void Window::onMouseButton(const MouseButton button, const KeyAction action, const Modifiers mods) {
    m_modifiers = mods;
    m_inputState.modifiers = mods;

    if (const auto index = static_cast<std::size_t>(button); index < m_inputState.mouseButtonDown.size()) {
        m_inputState.mouseButtonDown[index] = action != KeyAction::Release;
    }

    if (m_mouseButtonCallback) m_mouseButtonCallback(button, action, mods);
}

void Window::onCursorPos(const vec2 position) {
    m_inputState.mousePosition = position;

    if (m_cursorPosCallback) m_cursorPosCallback(position);
}

void Window::onCursorEnter(const bool entered) {
    if (m_cursorEnterCallback) m_cursorEnterCallback(entered);
}

void Window::onScroll(const vec2 offset) {
    m_inputState.mouseWheel += offset;

    if (m_scrollCallback) m_scrollCallback(offset);
}

void Window::onDrop(std::vector<std::string> paths) {
    if (m_dropCallback) {
        m_dropCallback(std::span<const std::string>(paths));
    }
}

// ─── Freie Fensterfunktionen ────────────────────────────────────────────────

std::expected<std::unique_ptr<Window>, Error> InitWindow(const WindowHints& hints) {
    if (auto initialized = Init(); !initialized) {
        return std::unexpected(std::move(initialized.error()));
    }

    return Window::Create(hints);
}

std::expected<std::unique_ptr<Window>, Error> CreateWindow(const i32 width, const i32 height,
                                                           const std::string_view title,
                                                           const i32 samples) {
    WindowHints hints;
    hints.width = width;
    hints.height = height;
    hints.title = std::string(title);
    hints.samples = samples;
    hints.contextVersionMajor = 4;
    hints.contextVersionMinor = 6;
    hints.contextProfile = ContextProfile::Core;
    hints.contextForwardCompat = false;

    if (auto result = InitWindow(hints)) return result;

    // Aeltere/Software-Treiber bieten oft nur OpenGL 3.3.
    hints.contextVersionMajor = 3;
    hints.contextVersionMinor = 3;
    return InitWindow(hints);
}

std::expected<Window*, Error> CreateMainWindow(const WindowHints& hints) {
    if (Window* existing = detail::GetMainWindow()) {
        return existing;
    }

    auto created = InitWindow(hints);
    if (!created) {
        return std::unexpected(std::move(created).error());
    }

    Window* raw = created->get();
    g_mainWindowOwned = std::move(*created);
    detail::SetMainWindow(raw);
    return raw;
}

std::expected<Window*, Error> CreateMainWindow(const i32 width, const i32 height,
                                               const std::string_view title,
                                               const i32 samples) {
    WindowHints hints;
    hints.width = width;
    hints.height = height;
    hints.title = std::string(title);
    hints.samples = samples;
    hints.contextVersionMajor = 4;
    hints.contextVersionMinor = 6;
    hints.contextProfile = ContextProfile::Core;
    hints.contextForwardCompat = false;

    if (auto result = CreateMainWindow(hints)) {
        return result;
    }

    // Aeltere/Software-Treiber bieten oft nur OpenGL 3.3.
    hints.contextVersionMajor = 3;
    hints.contextVersionMinor = 3;
    return CreateMainWindow(hints);
}

Window* GetMainWindow() noexcept {
    return detail::GetMainWindow();
}

bool HasMainWindow() noexcept {
    return detail::GetMainWindow() != nullptr;
}

void DestroyMainWindow() noexcept {
    if (g_mainWindowOwned) {
        g_mainWindowOwned.reset();
        return;
    }

    if (Window* window = detail::GetMainWindow()) {
        window->setCloseRequested(true);
        detail::SetMainWindow(nullptr);
    }
}

bool IsWindowReady() { return ActiveWindow() != nullptr; }

bool WindowShouldClose() {
    const Window* window = ActiveWindow();
    return window != nullptr && window->isCloseRequested();
}

void SetWindowShouldClose(const bool close) {
    if (const Window* window = ActiveWindow()) window->setCloseRequested(close);
}

void CloseWindow() { SetWindowShouldClose(true); }

void SetCloseKey(const Key key) {
    if (Window* window = ActiveWindow()) window->setCloseKey(key);
}

bool IsWindowFocused() {
    const Window* window = ActiveWindow();
    return window != nullptr && window->isFocused();
}

bool IsWindowMinimized() {
    const Window* window = ActiveWindow();
    return window != nullptr && window->isIconified();
}

bool IsWindowMaximized() {
    const Window* window = ActiveWindow();
    return window != nullptr && window->isMaximized();
}

bool IsWindowHidden() {
    const Window* window = ActiveWindow();
    return window != nullptr && !window->isVisible();
}

bool IsWindowHovered() {
    Window* window = ActiveWindow();
    return window != nullptr && window->isHovered();
}

bool IsWindowFullscreen() {
    const Window* window = ActiveWindow();
    return window != nullptr && window->isFullscreen();
}

bool IsWindowState(const WindowAttrib attribute) {
    const Window* window = ActiveWindow();
    return window != nullptr && window->isAttrib(attribute);
}

void SetWindowState(const WindowAttrib attribute) {
    if (const Window* window = ActiveWindow()) window->setAttrib(attribute, true);
}

void ClearWindowState(const WindowAttrib attribute) {
    if (const Window* window = ActiveWindow()) window->setAttrib(attribute, false);
}

void SetWindowTitle(const std::string_view title) {
    if (Window* window = ActiveWindow()) window->setTitle(title);
}

void SetWindowPosition(const ivec2 position) {
    if (const Window* window = ActiveWindow()) window->setPosition(position);
}

void SetWindowSize(const ivec2 size) {
    if (const Window* window = ActiveWindow()) window->setSize(size);
}

void SetWindowOpacity(const f32 opacity) {
    if (const Window* window = ActiveWindow()) window->setOpacity(opacity);
}

void SetWindowMinSize(const ivec2 size) {
    if (const Window* window = ActiveWindow()) window->setSizeLimits(size, window->getMaxSizeLimits());
}

void SetWindowMaxSize(const ivec2 size) {
    if (const Window* window = ActiveWindow()) window->setSizeLimits(window->getMinSizeLimits(), size);
}

void SetWindowSizeLimits(const ivec2 minimum, const ivec2 maximum) {
    if (const Window* window = ActiveWindow()) window->setSizeLimits(minimum, maximum);
}

void SetWindowIcon(const std::span<const WindowIcon> icons) {
    if (const Window* window = ActiveWindow()) window->setIcon(icons);
}

void SetWindowMonitor(const Monitor& monitor) {
    if (const Window* window = ActiveWindow()) window->setMonitor(monitor);
}

void SetWindowMonitor(const Monitor& monitor, const ivec2 position, const ivec2 size,
                      const i32 refreshRate) {
    if (const Window* window = ActiveWindow()) window->setMonitor(monitor, position, size, refreshRate);
}

void SetWindowMonitor(const i32 monitor) {
    const Window* window = ActiveWindow();
    if (window == nullptr) return;

    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor >= 0 && static_cast<std::size_t>(monitor) < monitors.size()) {
        window->setMonitor(monitors[static_cast<std::size_t>(monitor)]);
    }
}

void ShowWindow() {
    if (const Window* window = ActiveWindow()) window->show();
}

void HideWindow() {
    if (const Window* window = ActiveWindow()) window->hide();
}

void SwapBuffers() {
    if (const Window* window = ActiveWindow()) window->swapBuffers();
}

void SetWindowFocused() {
    if (const Window* window = ActiveWindow()) window->focus();
}

void MinimizeWindow() {
    if (const Window* window = ActiveWindow()) window->iconify();
}

void MaximizeWindow() {
    if (const Window* window = ActiveWindow()) window->maximize();
}

void RestoreWindow() {
    if (const Window* window = ActiveWindow()) window->restore();
}

void RequestWindowAttention() {
    if (const Window* window = ActiveWindow()) window->requestAttention();
}

void ToggleFullscreen() {
    const Window* window = ActiveWindow();
    if (window == nullptr) return;

    if (window->isFullscreen()) {
        window->setMonitor(Monitor{});
    } else if (const std::optional<Monitor> monitor = window->getMonitor()) {
        window->setMonitor(*monitor);
    }
}

void SetClipboardText(const std::string_view text) {
    if (const Window* window = ActiveWindow()) window->setClipboardString(text);
}

std::string GetClipboardText() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getClipboardString() : std::string{};
}

i32 GetScreenWidth() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getSize().x : 0;
}

i32 GetScreenHeight() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getSize().y : 0;
}

i32 GetRenderWidth() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getFramebufferSize().x : 0;
}

i32 GetRenderHeight() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getFramebufferSize().y : 0;
}

ivec2 GetRenderSize() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getFramebufferSize() : ivec2{0,0};
}

ivec2 GetWindowPosition() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getPosition() : ivec2(0);
}

vec2 GetWindowScaleDPI() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getContentScale() : vec2(1.0f);
}

NativeHandle GetWindowHandle() {
    const Window* window = ActiveWindow();
    return window != nullptr ? window->getNativeHandle() : NativeHandle{};
}

i32 GetMonitorCount() { return static_cast<i32>(GetMonitors().size()); }

i32 GetCurrentMonitor() {
    const Window* window = ActiveWindow();
    if (window == nullptr) return -1;

    const std::optional<Monitor> current = window->getMonitor();
    if (!current) return -1;

    const std::vector<Monitor> monitors = GetMonitors();
    for (std::size_t i = 0; i < monitors.size(); ++i) {
        if (monitors[i] == *current) return static_cast<i32>(i);
    }

    return monitors.empty() ? -1 : 0;
}

ivec2 GetMonitorPosition(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return ivec2(0);

    return monitors[static_cast<std::size_t>(monitor)].getPosition();
}

i32 GetMonitorWidth(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return 0;

    const Monitor& target = monitors[static_cast<std::size_t>(monitor)];
    const VideoMode mode = target.getVideoMode();
    return mode.size.x > 0 ? mode.size.x : target.getWorkarea().size.x;
}

i32 GetMonitorHeight(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return 0;

    const Monitor& target = monitors[static_cast<std::size_t>(monitor)];
    const VideoMode mode = target.getVideoMode();
    return mode.size.y > 0 ? mode.size.y : target.getWorkarea().size.y;
}

i32 GetMonitorPhysicalWidth(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return 0;

    return monitors[static_cast<std::size_t>(monitor)].getPhysicalSize().x;
}

i32 GetMonitorPhysicalHeight(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return 0;

    return monitors[static_cast<std::size_t>(monitor)].getPhysicalSize().y;
}

i32 GetMonitorRefreshRate(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return 0;

    return monitors[static_cast<std::size_t>(monitor)].getVideoMode().refreshRate;
}

std::string GetMonitorName(const i32 monitor) {
    const std::vector<Monitor> monitors = GetMonitors();
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors.size()) return {};

    return monitors[static_cast<std::size_t>(monitor)].getName();
}

} // namespace sgl
