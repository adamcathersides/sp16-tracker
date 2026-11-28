// The part of libdbus-1 the desktop uses (plan §15: optional system libraries are loaded with dlopen): blocking method
// calls on the session or system bus. Own declarations of libdbus's stable C ABI, no headers or link dependency.
// Tests fill a DBusApi with fakes.
#pragma once

#include "base/Result.h"
#include "base/os/DynLib.h"

#include <cstdint>
#include <string>

namespace platform::linux_desktop::dbus
{
struct Connection;
struct Message;
using Bool = std::uint32_t;

// DBusError's layout: two strings, five one-bit flags in an unsigned int, one pointer.
struct Error
{
    const char* name = nullptr;
    const char* message = nullptr;
    unsigned int bits = 0;
    void* padding = nullptr;
};

inline constexpr int kSessionBus = 0;
inline constexpr int kSystemBus = 1;
inline constexpr int kTypeInvalid = 0;
inline constexpr int kTypeString = 's';
inline constexpr int kTypeUint32 = 'u';

struct DBusApi
{
    void (*error_init)(Error*) = nullptr;
    void (*error_free)(Error*) = nullptr;
    Bool (*error_is_set)(const Error*) = nullptr;
    Connection* (*bus_get_private)(int type, Error*) = nullptr;
    void (*connection_set_exit_on_disconnect)(Connection*, Bool) = nullptr;
    void (*connection_close)(Connection*) = nullptr;
    void (*connection_unref)(Connection*) = nullptr;
    Message* (*message_new_method_call)(const char* destination, const char* path, const char* interface,
                                        const char* method) = nullptr;
    Bool (*message_append_args)(Message*, int firstType, ...) = nullptr;
    Message* (*connection_send_with_reply_and_block)(Connection*, Message*, int timeoutMs, Error*) = nullptr;
    Bool (*message_get_args)(Message*, Error*, int firstType, ...) = nullptr;
    void (*message_unref)(Message*) = nullptr;

    bool complete() const noexcept;
};

base::Result<DBusApi> loadDBus(base::os::DynLib& library, const std::string& path = {});
} // namespace platform::linux_desktop::dbus
