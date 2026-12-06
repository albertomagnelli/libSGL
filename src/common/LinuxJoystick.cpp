#include "LinuxJoystick.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <optional>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>

#include "GamepadMapping.hpp"
#include "JoystickSlots.hpp"
#include "LinuxJoystickCaps.hpp"
#include "LinuxJoystickDedup.hpp"

namespace sgl::detail {
namespace {

constexpr std::size_t BitCount(int maxValue) {
    return static_cast<std::size_t>(maxValue / 8 + 1);
}

bool TestBit(const unsigned long* bits, int code) {
    const auto index = static_cast<std::size_t>(code);
    return (bits[index / (sizeof(unsigned long) * 8)] &
            (1UL << (index % (sizeof(unsigned long) * 8)))) != 0;
}

struct AbsAxis {
    int code = 0;
    int minimum = 0;
    int maximum = 0;
    int value = 0;
    int fuzz = 0;
    int flat = 0;
};

struct LinuxDevice {
    std::string path;
    int fd = -1;
    std::string name;
    std::string phys;
    std::string guid;
    u16 bus = 0;
    u16 vendor = 0;
    u16 product = 0;
    u16 version = 0;

    std::vector<f32> axes;
    std::vector<AbsAxis> axisInfo;
    std::vector<int> axisCodes;
    std::unordered_map<int, int> axisIndex;

    std::vector<u8> buttons;
    std::vector<int> buttonCodes;
    std::unordered_map<int, int> buttonIndex;

    std::vector<JoystickHat> hats;
    std::vector<std::pair<int, int>> hatCodes;

    std::optional<GamepadMapping> mapping;
    bool gamepad = false;

    void* userPointer = nullptr;
};


int OpenDevice(const std::string& path, LinuxDevice& device) {
    const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }

    std::array<unsigned long, BitCount(EV_MAX)> eventBits{};
    if (ioctl(fd, EVIOCGBIT(0, sizeof(eventBits)), eventBits.data()) < 0) {
        close(fd);
        return -1;
    }
    if (!TestBit(eventBits.data(), EV_ABS) && !TestBit(eventBits.data(), EV_KEY)) {
        close(fd);
        return -1;
    }

    std::array<char, 256> name{};
    if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name.data()) < 0) {
        close(fd);
        return -1;
    }
    device.name = name.data();

    std::array<char, 256> phys{};
    if (ioctl(fd, EVIOCGPHYS(sizeof(phys) - 1), phys.data()) >= 0) {
        device.phys = phys.data();
    }

    input_id id{};
    if (ioctl(fd, EVIOCGID, &id) == 0) {
        device.bus = id.bustype;
        device.vendor = id.vendor;
        device.product = id.product;
        device.version = id.version;
    }
    device.guid = MakeLinuxGamepadGuid(device.bus, device.vendor, device.product, device.version,
                                       device.name);

    std::array<unsigned long, BitCount(ABS_MAX)> absBits{};
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits.data()) < 0) {
        std::memset(absBits.data(), 0, sizeof(absBits));
    }

    // Aufsteigende ABS-Codes wie bei SDL/GLFW; HAT-Achsen werden separat behandelt.
    for (int code = 0; code <= ABS_MAX; ++code) {
        if (code >= ABS_HAT0X && code <= ABS_HAT3Y) {
            continue;
        }
        if (!TestBit(absBits.data(), code)) {
            continue;
        }
        input_absinfo info{};
        if (ioctl(fd, EVIOCGABS(code), &info) < 0) {
            continue;
        }
        AbsAxis axis;
        axis.code = code;
        axis.minimum = info.minimum;
        axis.maximum = info.maximum;
        axis.value = info.value;
        axis.fuzz = info.fuzz;
        axis.flat = info.flat;
        device.axisIndex[code] = static_cast<int>(device.axes.size());
        device.axisCodes.push_back(code);
        device.axisInfo.push_back(axis);
        device.axes.push_back(info.minimum == info.maximum
                                  ? 0.0f
                                  : 2.0f * (static_cast<f32>(info.value) -
                                            static_cast<f32>(info.minimum)) /
                                            static_cast<f32>(info.maximum - info.minimum) -
                                        1.0f);
    }

    std::array<unsigned long, BitCount(KEY_MAX)> keyBits{};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits.data()) < 0) {
        std::memset(keyBits.data(), 0, sizeof(keyBits));
    }
    if (!HasJoystickButtons(keyBits.data())) {
        close(fd);
        return -1;
    }
    for (int code = BTN_MISC; code <= 0x2ff; ++code) {
        if (static_cast<std::size_t>(code) >= BitCount(KEY_MAX) * sizeof(unsigned long) * 8) {
            break;
        }
        if (!TestBit(keyBits.data(), code)) {
            continue;
        }
        device.buttonIndex[code] = static_cast<int>(device.buttons.size());
        device.buttonCodes.push_back(code);
        device.buttons.push_back(0);
    }

    for (int hat = 0; hat < 4; ++hat) {
        const int x = ABS_HAT0X + hat * 2;
        const int y = ABS_HAT0Y + hat * 2;
        if (TestBit(absBits.data(), x) && TestBit(absBits.data(), y)) {
            device.hatCodes.emplace_back(x, y);
            device.hats.push_back(JoystickHat::Centered);
        }
    }

    device.path = path;
    device.fd = fd;
    device.mapping = GamepadMappingDatabase::Instance().find(device.guid, "Linux");
    device.gamepad = device.mapping.has_value();
    return fd;
}

bool ReadDevice(LinuxDevice& device) {
    input_event events[32];
    while (true) {
        const ssize_t count = read(device.fd, events, sizeof(events));
        if (count < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            if (errno == ENODEV || errno == EIO) {
                return false;
            }
            break;
        }
        if (count == 0) {
            break;
        }
        const std::size_t eventCount = static_cast<std::size_t>(count) / sizeof(input_event);
        for (std::size_t i = 0; i < eventCount; ++i) {
            const input_event& event = events[i];
            if (event.type == EV_ABS) {
                const auto axisIt = device.axisIndex.find(event.code);
                if (axisIt != device.axisIndex.end()) {
                    const int index = axisIt->second;
                    if (static_cast<std::size_t>(index) < device.axisInfo.size()) {
                        const AbsAxis& info = device.axisInfo[static_cast<std::size_t>(index)];
                        if (info.maximum != info.minimum) {
                            device.axes[static_cast<std::size_t>(index)] =
                                2.0f * (static_cast<f32>(event.value) -
                                        static_cast<f32>(info.minimum)) /
                                    static_cast<f32>(info.maximum - info.minimum) -
                                1.0f;
                        }
                    }
                }
                for (std::size_t hat = 0; hat < device.hatCodes.size(); ++hat) {
                    if (event.code == device.hatCodes[hat].first) {
                        int value = static_cast<int>(device.hats[hat]);
                        value &= ~(static_cast<int>(JoystickHat::Left) |
                                   static_cast<int>(JoystickHat::Right));
                        if (event.value < 0) value |= static_cast<int>(JoystickHat::Left);
                        if (event.value > 0) value |= static_cast<int>(JoystickHat::Right);
                        device.hats[hat] = static_cast<JoystickHat>(value);
                    } else if (event.code == device.hatCodes[hat].second) {
                        int value = static_cast<int>(device.hats[hat]);
                        value &= ~(static_cast<int>(JoystickHat::Up) |
                                   static_cast<int>(JoystickHat::Down));
                        if (event.value < 0) value |= static_cast<int>(JoystickHat::Up);
                        if (event.value > 0) value |= static_cast<int>(JoystickHat::Down);
                        device.hats[hat] = static_cast<JoystickHat>(value);
                    }
                }
            } else if (event.type == EV_KEY) {
                const auto buttonIt = device.buttonIndex.find(event.code);
                if (buttonIt != device.buttonIndex.end()) {
                    device.buttons[static_cast<std::size_t>(buttonIt->second)] =
                        event.value != 0 ? 1 : 0;
                }
            }
        }
    }
    return true;
}

std::vector<std::string> ListEventPaths() {
    std::vector<std::string> paths;
    DIR* directory = opendir("/dev/input");
    if (directory == nullptr) {
        return paths;
    }

    while (const dirent* entry = readdir(directory)) {
        const std::string name = entry->d_name;
        if (name.size() <= 5 || name.compare(0, 5, "event") != 0) {
            continue;
        }
        const bool numeric =
            std::all_of(name.begin() + 5, name.end(),
                        [](unsigned char character) { return std::isdigit(character) != 0; });
        if (!numeric) {
            continue;
        }
        paths.push_back("/dev/input/" + name);
    }
    closedir(directory);

    std::sort(paths.begin(), paths.end());
    return paths;
}

std::string JoystickIdentityKey(const LinuxDevice& device) {
    return MakeJoystickIdentityKey(device.vendor, device.product, device.phys, device.path);
}

std::size_t JoystickCandidateScore(const LinuxDevice& device) {
    return device.buttons.size() * 1000 + device.axes.size();
}

} // namespace

struct LinuxJoysticks::Impl {
    static_assert(kMaxJoysticks == static_cast<std::size_t>(JoystickLast) + 1,
                  "Joystick-Slotanzahl muss zu JoystickLast passen.");

    std::array<std::optional<LinuxDevice>, kMaxJoysticks> devices;
    std::function<void(i32, bool)> callback;
    int inotifyFd = -1;
    int watchDescriptor = -1;
    bool scanned = false;
    bool scanning = false;

    ~Impl() {
        for (auto& device : devices) {
            if (device && device->fd >= 0) {
                close(device->fd);
            }
        }
        if (inotifyFd >= 0) {
            close(inotifyFd);
        }
    }

    void ensureInotify() {
        if (inotifyFd >= 0) {
            return;
        }
        inotifyFd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (inotifyFd >= 0) {
            watchDescriptor =
                inotify_add_watch(inotifyFd, "/dev/input", IN_CREATE | IN_DELETE | IN_ATTRIB);
        }
    }

    bool pollInotify() {
        if (inotifyFd < 0) {
            return false;
        }
        char buffer[4096];
        bool changed = false;
        while (read(inotifyFd, buffer, sizeof(buffer)) > 0) {
            changed = true;
        }
        return changed;
    }

    void closeSlot(i32 jid) {
        if (jid < 0 || static_cast<std::size_t>(jid) >= kMaxJoysticks) {
            return;
        }
        auto& slot = devices[static_cast<std::size_t>(jid)];
        if (!slot) {
            return;
        }
        if (slot->fd >= 0) {
            close(slot->fd);
        }
        slot.reset();
    }

    void scan(bool initial) {
        if (scanning) {
            return;
        }
        scanning = true;

        const std::vector<std::string> allPaths = ListEventPaths();
        std::array<std::string, kMaxJoysticks> currentPaths{};
        std::array<bool, kMaxJoysticks> existedBefore{};
        std::array<bool, kMaxJoysticks> openedNow{};

        for (i32 jid = 0; jid < static_cast<i32>(kMaxJoysticks); ++jid) {
            const auto index = static_cast<std::size_t>(jid);
            if (devices[index]) {
                currentPaths[index] = devices[index]->path;
                existedBefore[index] = true;
            }
        }

        // Nur Pfade an die Slot-Vergabe geben, die entweder bereits offen sind
        // oder sich tatsächlich als Joystick öffnen lassen. Sonst würden
        // unzugängliche event*-Nodes oder Tastaturen Slots blockieren.
        std::vector<std::string> presentPaths;
        presentPaths.reserve(allPaths.size());
        for (const std::string& path : currentPaths) {
            if (!path.empty() &&
                std::find(allPaths.begin(), allPaths.end(), path) != allPaths.end()) {
                presentPaths.push_back(path);
            }
        }

        std::vector<std::pair<std::string, LinuxDevice>> candidates;
        for (const std::string& path : allPaths) {
            const bool alreadyOpen =
                std::find(currentPaths.begin(), currentPaths.end(), path) != currentPaths.end();
            if (alreadyOpen) {
                continue;
            }
            LinuxDevice device;
            if (OpenDevice(path, device) >= 0) {
                presentPaths.push_back(path);
                candidates.emplace_back(path, std::move(device));
            }
        }

        const auto reconciliation = ReconcileJoystickSlots(currentPaths, presentPaths);
        std::vector<JoystickSlotChange> events;

        // Zuerst Trennungen, damit die Slots für neue Geräte frei werden.
        for (const auto& change : reconciliation.changes) {
            if (!change.connected) {
                closeSlot(change.jid);
                events.push_back(change);
            }
        }

        // Neue Geräte aus den bereits geöffneten Kandidaten übernehmen.
        for (const auto& change : reconciliation.changes) {
            if (!change.connected) {
                continue;
            }
            const auto index = static_cast<std::size_t>(change.jid);
            const std::string& path = reconciliation.paths[index];
            const auto candidate =
                std::find_if(candidates.begin(), candidates.end(),
                             [&path](const auto& entry) { return entry.first == path; });
            if (candidate != candidates.end() && candidate->second.fd >= 0) {
                devices[index] = std::move(candidate->second);
                candidate->second.fd = -1;
                openedNow[index] = true;
            }
        }

        // Nicht zugewiesene Kandidaten schließen (z. B. mehr Geräte als Slots).
        for (auto& candidate : candidates) {
            if (candidate.second.fd >= 0) {
                close(candidate.second.fd);
                candidate.second.fd = -1;
            }
        }

        for (i32 jid = 0; jid < static_cast<i32>(kMaxJoysticks); ++jid) {
            const auto index = static_cast<std::size_t>(jid);
            if (!devices[index]) {
                continue;
            }
            if (!ReadDevice(*devices[index])) {
                closeSlot(jid);
                if (existedBefore[index] && !openedNow[index]) {
                    events.push_back({jid, false});
                }
            }
        }

        deduplicate(events, existedBefore, openedNow);

        if (!initial && callback) {
            for (const auto& event : events) {
                if (!event.connected) {
                    callback(event.jid, false);
                }
            }
            for (const auto& change : reconciliation.changes) {
                if (change.connected &&
                    devices[static_cast<std::size_t>(change.jid)].has_value()) {
                    callback(change.jid, true);
                }
            }
        }

        scanning = false;
    }

    void deduplicate(std::vector<JoystickSlotChange>& events,
                     const std::array<bool, kMaxJoysticks>& existedBefore,
                     const std::array<bool, kMaxJoysticks>& openedNow) {
        const auto better = [](const LinuxDevice& lhs, const LinuxDevice& rhs) {
            const std::size_t lhsScore = JoystickCandidateScore(lhs);
            const std::size_t rhsScore = JoystickCandidateScore(rhs);
            if (lhsScore != rhsScore) {
                return lhsScore > rhsScore;
            }
            return lhs.path < rhs.path;
        };

        for (i32 a = 0; a < static_cast<i32>(kMaxJoysticks); ++a) {
            const auto ai = static_cast<std::size_t>(a);
            if (!devices[ai]) {
                continue;
            }
            for (i32 b = a + 1; b < static_cast<i32>(kMaxJoysticks); ++b) {
                const auto bi = static_cast<std::size_t>(b);
                if (!devices[bi]) {
                    continue;
                }
                if (JoystickIdentityKey(*devices[ai]) != JoystickIdentityKey(*devices[bi])) {
                    continue;
                }

                const i32 loser = better(*devices[ai], *devices[bi]) ? b : a;
                const auto li = static_cast<std::size_t>(loser);
                closeSlot(loser);
                if (existedBefore[li] && !openedNow[li]) {
                    events.push_back({loser, false});
                }
                if (loser == a) {
                    break;
                }
            }
        }
    }

    void poll() {
        if (scanning) {
            return;
        }
        ensureInotify();
        if (!scanned) {
            scanned = true;
            scan(true);
            return;
        }
        if (pollInotify()) {
            scan(false);
            return;
        }

        std::vector<JoystickSlotChange> disconnected;
        for (i32 jid = 0; jid < static_cast<i32>(kMaxJoysticks); ++jid) {
            const auto index = static_cast<std::size_t>(jid);
            if (!devices[index]) {
                continue;
            }
            if (!ReadDevice(*devices[index])) {
                closeSlot(jid);
                disconnected.push_back({jid, false});
            }
        }
        if (callback) {
            for (const auto& event : disconnected) {
                callback(event.jid, false);
            }
        }
    }
};

LinuxJoysticks& GetLinuxJoysticks() {
    static LinuxJoysticks manager;
    return manager;
}

LinuxJoysticks::Impl& LinuxJoysticks::impl() {
    static Impl instance;
    return instance;
}

const LinuxJoysticks::Impl& LinuxJoysticks::impl() const {
    return const_cast<LinuxJoysticks*>(this)->impl();
}

bool LinuxJoysticks::isPresent(i32 jid) const {
    auto& instance = const_cast<LinuxJoysticks*>(this)->impl();
    if (!instance.scanned) {
        instance.poll();
    }
    return jid >= 0 && static_cast<std::size_t>(jid) < kMaxJoysticks &&
           instance.devices[static_cast<std::size_t>(jid)].has_value();
}

std::string LinuxJoysticks::getName(i32 jid) const {
    return isPresent(jid) ? impl().devices[static_cast<std::size_t>(jid)]->name : std::string{};
}

std::string LinuxJoysticks::getGuid(i32 jid) const {
    return isPresent(jid) ? impl().devices[static_cast<std::size_t>(jid)]->guid : std::string{};
}

std::span<const f32> LinuxJoysticks::getAxes(i32 jid) const {
    return isPresent(jid) ? std::span<const f32>(
                                impl().devices[static_cast<std::size_t>(jid)]->axes)
                          : std::span<const f32>{};
}

std::span<const u8> LinuxJoysticks::getButtons(i32 jid) const {
    return isPresent(jid) ? std::span<const u8>(
                                impl().devices[static_cast<std::size_t>(jid)]->buttons)
                          : std::span<const u8>{};
}

std::span<const JoystickHat> LinuxJoysticks::getHats(i32 jid) const {
    return isPresent(jid) ? std::span<const JoystickHat>(
                                impl().devices[static_cast<std::size_t>(jid)]->hats)
                          : std::span<const JoystickHat>{};
}

void LinuxJoysticks::setUserPointer(i32 jid, void* pointer) {
    if (isPresent(jid)) {
        impl().devices[static_cast<std::size_t>(jid)]->userPointer = pointer;
    }
}

void* LinuxJoysticks::getUserPointer(i32 jid) const {
    return isPresent(jid) ? impl().devices[static_cast<std::size_t>(jid)]->userPointer : nullptr;
}

bool LinuxJoysticks::isGamepad(i32 jid) const {
    return isPresent(jid) && impl().devices[static_cast<std::size_t>(jid)]->gamepad;
}

std::string LinuxJoysticks::getGamepadName(i32 jid) const {
    if (!isPresent(jid)) {
        return {};
    }
    const auto& device = *impl().devices[static_cast<std::size_t>(jid)];
    return device.mapping ? device.mapping->name : std::string{};
}

std::optional<GamepadState> LinuxJoysticks::getGamepadState(i32 jid) const {
    if (!isPresent(jid)) {
        return std::nullopt;
    }
    const auto& device = *impl().devices[static_cast<std::size_t>(jid)];
    if (!device.mapping) {
        return std::nullopt;
    }
    return ApplyGamepadMapping(*device.mapping, device.axes, device.buttons, device.hats);
}

bool LinuxJoysticks::updateGamepadMappings(std::string_view mappings) {
    auto& instance = impl();
    const bool added = GamepadMappingDatabase::Instance().addMappings(mappings);
    for (auto& device : instance.devices) {
        if (!device) {
            continue;
        }
        device->mapping = GamepadMappingDatabase::Instance().find(device->guid, "Linux");
        device->gamepad = device->mapping.has_value();
    }
    return added;
}

void LinuxJoysticks::setCallback(std::function<void(i32, bool)> callback) {
    impl().callback = std::move(callback);
}

void LinuxJoysticks::poll() {
    impl().poll();
}

} // namespace sgl::detail
