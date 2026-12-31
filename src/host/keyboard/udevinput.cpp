// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "udevinput.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <dlfcn.h>

namespace ticktock::input
{

// libudev's opaque types; the part of its public API used here is in
// Private (libudev.h, stable since systemd 183).
namespace udevapi
{
struct udev;
struct udev_device;
struct udev_enumerate;
struct udev_list_entry;
struct udev_monitor;
}
using namespace udevapi;

struct Udev::Private {
    void *lib = nullptr;
    udev *ctx = nullptr;
    udev_monitor *monitor = nullptr;
    std::string error;

    udev *(*udev_new)() = nullptr;
    udev *(*udev_unref)(udev *) = nullptr;
    udev_enumerate *(*udev_enumerate_new)(udev *) = nullptr;
    udev_enumerate *(*udev_enumerate_unref)(udev_enumerate *) = nullptr;
    int (*udev_enumerate_add_match_subsystem)(udev_enumerate *, const char *) = nullptr;
    int (*udev_enumerate_scan_devices)(udev_enumerate *) = nullptr;
    udev_list_entry *(*udev_enumerate_get_list_entry)(udev_enumerate *) = nullptr;
    udev_list_entry *(*udev_list_entry_get_next)(udev_list_entry *) = nullptr;
    const char *(*udev_list_entry_get_name)(udev_list_entry *) = nullptr;
    const char *(*udev_list_entry_get_value)(udev_list_entry *) = nullptr;
    udev_device *(*udev_device_new_from_syspath)(udev *, const char *) = nullptr;
    udev_device *(*udev_device_unref)(udev_device *) = nullptr;
    const char *(*udev_device_get_devnode)(udev_device *) = nullptr;
    const char *(*udev_device_get_property_value)(udev_device *, const char *) = nullptr;
    udev_list_entry *(*udev_device_get_properties_list_entry)(udev_device *) = nullptr;
    udev_device *(*udev_device_get_parent_with_subsystem_devtype)(udev_device *, const char *, const char *) = nullptr;
    udev_monitor *(*udev_monitor_new_from_netlink)(udev *, const char *) = nullptr;
    udev_monitor *(*udev_monitor_unref)(udev_monitor *) = nullptr;
    int (*udev_monitor_filter_add_match_subsystem_devtype)(udev_monitor *, const char *, const char *) = nullptr;
    int (*udev_monitor_enable_receiving)(udev_monitor *) = nullptr;
    int (*udev_monitor_get_fd)(udev_monitor *) = nullptr;
    udev_device *(*udev_monitor_receive_device)(udev_monitor *) = nullptr;

    template<typename F>
    bool resolve(F &fn, const char *name)
    {
        fn = reinterpret_cast<F>(dlsym(lib, name));
        if (!fn && error.empty()) {
            error = std::string("libudev has no ") + name;
        }
        return fn != nullptr;
    }

    bool load()
    {
        lib = dlopen("libudev.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            const char *why = dlerror();
            error = std::string("cannot load libudev.so.1: ") + (why ? why : "unknown error");
            return false;
        }
        bool all = true;
        all &= resolve(udev_new, "udev_new");
        all &= resolve(udev_unref, "udev_unref");
        all &= resolve(udev_enumerate_new, "udev_enumerate_new");
        all &= resolve(udev_enumerate_unref, "udev_enumerate_unref");
        all &= resolve(udev_enumerate_add_match_subsystem, "udev_enumerate_add_match_subsystem");
        all &= resolve(udev_enumerate_scan_devices, "udev_enumerate_scan_devices");
        all &= resolve(udev_enumerate_get_list_entry, "udev_enumerate_get_list_entry");
        all &= resolve(udev_list_entry_get_next, "udev_list_entry_get_next");
        all &= resolve(udev_list_entry_get_name, "udev_list_entry_get_name");
        all &= resolve(udev_list_entry_get_value, "udev_list_entry_get_value");
        all &= resolve(udev_device_new_from_syspath, "udev_device_new_from_syspath");
        all &= resolve(udev_device_unref, "udev_device_unref");
        all &= resolve(udev_device_get_devnode, "udev_device_get_devnode");
        all &= resolve(udev_device_get_property_value, "udev_device_get_property_value");
        all &= resolve(udev_device_get_properties_list_entry, "udev_device_get_properties_list_entry");
        all &= resolve(udev_device_get_parent_with_subsystem_devtype, "udev_device_get_parent_with_subsystem_devtype");
        all &= resolve(udev_monitor_new_from_netlink, "udev_monitor_new_from_netlink");
        all &= resolve(udev_monitor_unref, "udev_monitor_unref");
        all &= resolve(udev_monitor_filter_add_match_subsystem_devtype, "udev_monitor_filter_add_match_subsystem_devtype");
        all &= resolve(udev_monitor_enable_receiving, "udev_monitor_enable_receiving");
        all &= resolve(udev_monitor_get_fd, "udev_monitor_get_fd");
        all &= resolve(udev_monitor_receive_device, "udev_monitor_receive_device");
        if (!all) {
            return false;
        }
        ctx = udev_new();
        if (!ctx) {
            error = "udev_new failed";
            return false;
        }
        return true;
    }
};

Udev::Udev()
    : d(std::make_unique<Private>())
{
    d->load();
}

Udev::~Udev()
{
    if (d->monitor) {
        d->udev_monitor_unref(d->monitor);
    }
    if (d->ctx) {
        d->udev_unref(d->ctx);
    }
    if (d->lib) {
        dlclose(d->lib);
    }
}

bool Udev::ok() const
{
    return d->ctx != nullptr;
}

std::string Udev::error() const
{
    return d->error;
}

std::optional<std::vector<DeviceProperties>> Udev::inputDevices()
{
    if (!ok()) {
        return std::nullopt;
    }
    udev_enumerate *e = d->udev_enumerate_new(d->ctx);
    if (!e) {
        d->error = "udev_enumerate_new failed";
        return std::nullopt;
    }
    std::vector<DeviceProperties> devices;
    if (d->udev_enumerate_add_match_subsystem(e, "input") < 0 || d->udev_enumerate_scan_devices(e) < 0) {
        d->error = "cannot list udev's input devices";
        d->udev_enumerate_unref(e);
        return std::nullopt;
    }
    for (udev_list_entry *entry = d->udev_enumerate_get_list_entry(e); entry; entry = d->udev_list_entry_get_next(entry)) {
        udev_device *dev = d->udev_device_new_from_syspath(d->ctx, d->udev_list_entry_get_name(entry));
        if (!dev) {
            continue;
        }
        const char *node = d->udev_device_get_devnode(dev);
        if (node && std::strncmp(node, "/dev/input/event", 16) == 0) {
            DeviceProperties props;
            for (udev_list_entry *p = d->udev_device_get_properties_list_entry(dev); p; p = d->udev_list_entry_get_next(p)) {
                const char *value = d->udev_list_entry_get_value(p);
                props[d->udev_list_entry_get_name(p)] = value ? value : "";
            }
            props["DEVNAME"] = node;
            // The parent inputN holds the capabilities and the name; it
            // belongs to dev and is not unreferenced on its own.
            if (udev_device *parent = d->udev_device_get_parent_with_subsystem_devtype(dev, "input", nullptr)) {
                for (const char *key : {"KEY", "PRODUCT", "NAME"}) {
                    if (const char *value = d->udev_device_get_property_value(parent, key)) {
                        props[key] = value;
                    }
                }
            }
            devices.push_back(std::move(props));
        }
        d->udev_device_unref(dev);
    }
    d->udev_enumerate_unref(e);
    return devices;
}

int Udev::startMonitor()
{
    if (!ok()) {
        return -1;
    }
    if (!d->monitor) {
        d->monitor = d->udev_monitor_new_from_netlink(d->ctx, "udev");
        if (!d->monitor) {
            d->error = "cannot listen for udev events";
            return -1;
        }
        if (d->udev_monitor_filter_add_match_subsystem_devtype(d->monitor, "input", nullptr) < 0 || d->udev_monitor_enable_receiving(d->monitor) < 0) {
            d->error = "cannot listen for udev's input events";
            d->udev_monitor_unref(d->monitor);
            d->monitor = nullptr;
            return -1;
        }
    }
    return d->udev_monitor_get_fd(d->monitor);
}

bool Udev::drainMonitor()
{
    bool any = false;
    if (!d->monitor) {
        return false;
    }
    while (udev_device *dev = d->udev_monitor_receive_device(d->monitor)) {
        any = true;
        d->udev_device_unref(dev);
    }
    return any;
}

namespace
{
std::string firstLine(const std::string &path)
{
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) {
        line.pop_back();
    }
    return line;
}
}

MachineInfo readMachine()
{
    const char *dir = std::getenv("TICKTOCK_DMI_DIR");
    const std::string base = dir && *dir ? dir : "/sys/class/dmi/id";
    return {firstLine(base + "/sys_vendor"), firstLine(base + "/product_name")};
}

std::optional<bool> forcedKeyboardPresence()
{
    const char *forced = std::getenv("TICKTOCK_KEYBOARD_PRESENT");
    if (!forced) {
        return std::nullopt;
    }
    if (std::strcmp(forced, "1") == 0) {
        return true;
    }
    if (std::strcmp(forced, "0") == 0) {
        return false;
    }
    return std::nullopt;
}

}
