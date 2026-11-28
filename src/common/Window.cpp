#include "sgl/Window.hpp"

#include <mutex>
#include <utility>

#include "backend/Backend.hpp"
#include "common/Internal.hpp"
#include "sgl/Font.hpp"

namespace sgl {
namespace {

std::once_flag g_defaultFontOnce;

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

    if (window->isFocused()) {
        g_actualWindow = window.get();
    }

    std::call_once(g_defaultFontOnce, [] {
        g_defaultFont = Font::LoadDefault();
    });

    return window;
}

Window::Window(std::unique_ptr<detail::WindowBackend> backend)
    : m_backend(std::move(backend)) {
    m_backend->setEvents(this);
}

Window::~Window() {
    if (g_actualWindow == this) {
        detail::ResetInputStats();
    }
    if (detail::GetCurrentWindow() == this) {
        detail::SetCurrentWindow(nullptr);
    }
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
    m_backend->setSizeLimits(minimum, maximum);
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
        g_inputStats.windowFocused = true;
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

    if (g_actualWindow == this) {
        const i32 index = static_cast<i32>(key);

        if (index >= 0 && static_cast<std::size_t>(index) < g_inputStats.keyDown.size()) {
            if (action == KeyAction::Release) {
                g_inputStats.keyDown[static_cast<std::size_t>(index)] = false;
            } else {
                g_inputStats.keyDown[static_cast<std::size_t>(index)] = true;

                if (action == KeyAction::Press) {
                    detail::PushKeyPressed(index);
                }
            }
        }

        g_inputStats.modifiers = mods;
    }

    if (m_keyCallback) m_keyCallback(key, scancode, action, mods);
}

void Window::onChar(const u32 codepoint) {
    if (g_actualWindow == this) {
        detail::PushCharPressed(codepoint);
    }

    if (m_charCallback) m_charCallback(codepoint);
}

void Window::onCharMods(const u32 codepoint, const Modifiers mods) {
    if (m_charModsCallback) m_charModsCallback(codepoint, mods);
}

void Window::onMouseButton(const MouseButton button, const KeyAction action, const Modifiers mods) {
    m_modifiers = mods;

    if (g_actualWindow == this) {
        const std::size_t index = static_cast<std::size_t>(button);
        if (index < g_inputStats.mouseButtonDown.size()) {
            g_inputStats.mouseButtonDown[index] = action != KeyAction::Release;
        }
        g_inputStats.modifiers = mods;
    }

    if (m_mouseButtonCallback) m_mouseButtonCallback(button, action, mods);
}

void Window::onCursorPos(const vec2 position) {
    if (g_actualWindow == this) {
        g_inputStats.mousePosition = position;
    }

    if (m_cursorPosCallback) m_cursorPosCallback(position);
}

void Window::onCursorEnter(const bool entered) {
    if (m_cursorEnterCallback) m_cursorEnterCallback(entered);
}

void Window::onScroll(const vec2 offset) {
    if (g_actualWindow == this) {
        g_inputStats.mouseWheel += offset;
    }

    if (m_scrollCallback) m_scrollCallback(offset);
}

void Window::onDrop(std::vector<std::string> paths) {
    if (m_dropCallback) {
        m_dropCallback(std::span<const std::string>(paths));
    }
}

} // namespace sgl
