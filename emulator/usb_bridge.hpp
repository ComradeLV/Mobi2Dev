// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Private stdio connection to the desktop parent. No host USB or disk access.
#include "usb_panel.hpp"
#include <cerrno>
#include <fcntl.h>
#include <regex>
#include <unistd.h>

namespace mobigo {

class UsbBridge {
public:
    explicit UsbBridge(Bus &bus) : bus(bus) {
        const int flags = fcntl(STDIN_FILENO, F_GETFL);
        if (flags < 0 || fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) < 0)
            throw std::runtime_error("Cannot open mobi2dev control pipe");
        if (const char *path = std::getenv("MOBI2DEV_NAND_PROFILE")) profile = path;
        bus.set_usb_host_available(true);
        reply("HELLO 3");
    }

    bool cableBusy() const { return pending != Pending::None || bus.usb_host_connected; }
    bool attaching() const { return pending == Pending::Attach; }
    bool uploading() const { return pending == Pending::Upload; }

    // Only the emulation thread touches the bus or USB controller.
    bool receive() {
        char bytes[4096];
        const ssize_t count = ::read(STDIN_FILENO, bytes, sizeof(bytes));
        if (count < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
        if (count == 0) return false;
        input.append(bytes, size_t(count));
        size_t end;
        while ((end = input.find('\n')) != std::string::npos) {
            if (end > maxLine) return false;
            command(input.substr(0, end));
            input.erase(0, end + 1);
        }
        return input.size() <= maxLine;
    }

    void step(uint64_t instructions) {
        if (pending == Pending::None) return;
        if (std::chrono::steady_clock::now() >= deadline) {
            const bool connected = bus.usb_host_connected;
            clearCable();
            if (connected) reply("DETACHED");
            reply("ERR Virtual USB timed out");
            return;
        }
        if (pending == Pending::Attach) {
            // The stock firmware needs to finish booting before cable insertion.
            if (instructions < 250000000) return;
            if (!bus.usb_host_connected) bus.set_usb_host_connected(true);
            if (!bus.usb_enumerated) return;
            pending = Pending::None;
            reply("OK");
        } else if (pending == Pending::Settling) {
            if (instructions < detachAt) return;
            pending = Pending::None;
            reply("OK");
        } else if (pending == Pending::Upload) {
            host.poll(bus);
            if (host.busy()) return;
            pending = Pending::None;
            if (host.status.starts_with("FILE UPLOAD COMPLETE")) reply("OK");
            else reply("ERR " + host.status);
        } else if (pending == Pending::Detach) {
            if (host.busy()) {
                host.poll(bus);
                return;
            }
            if (host.status.starts_with("ERROR:")) {
                const auto message = host.status;
                clearCable();
                reply("ERR " + message);
                return;
            }
            if (!detachAt) detachAt = instructions + 10000000;
            if (instructions < detachAt) return;
            clearCable();
            // The firmware needs time to return to its menu before reinsertion.
            detachAt = instructions + 60000000;
            pending = Pending::Settling;
        } else {
            const int result = host.poll_bot(bus);
            if (!result) return;
            pending = Pending::None;
            if (result < 0) {
                const auto message = host.status;
                clearCable();
                reply("DETACHED");
                reply("ERR " + message);
            } else if (host.bot_write) {
                reply("OK");
            } else {
                static constexpr char hex[] = "0123456789abcdef";
                std::string data = "OK ";
                for (uint8_t byte : host.bot_data) {
                    data += hex[byte >> 4];
                    data += hex[byte & 15];
                }
                reply(data);
            }
        }
    }

    void reset() {
        if (pending == Pending::Settling) return;
        const bool outstanding = pending != Pending::None;
        const bool connected = bus.usb_host_connected;
        clearCable();
        if (outstanding) reply("ERR Console reset");
        if (connected) reply("DETACHED");
    }

private:
    enum class Pending { None, Attach, Transfer, Upload, Detach, Settling };
    static constexpr size_t maxLine = 8256;
    Bus &bus;
    std::filesystem::path profile;
    UsbHostProtocol host;
    Pending pending = Pending::None;
    uint64_t detachAt = 0;
    std::chrono::steady_clock::time_point deadline;
    std::string input;

    static void reply(const std::string &message) {
        std::cout << "MOBI2DEV " << message << '\n' << std::flush;
    }

    void clearCable() {
        bus.set_usb_host_connected(false);
        host.reset();
        pending = Pending::None;
        detachAt = 0;
    }

    void command(const std::string &line) {
        if (pending != Pending::None) {
            reply("ERR USB operation already pending");
            return;
        }
        deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        if (line == "ATTACH") {
            pending = Pending::Attach;
        } else if (line == "SAVE") {
            if (profile.empty()) {
                reply("ERR No persistent virtual storage");
                return;
            }
            try {
                write_file_bytes_atomic(profile, bus.nand.bytes);
                reply("OK");
            } catch (const std::exception &) {
                reply("ERR Could not save virtual console storage");
            }
        } else if (!bus.usb_enumerated) {
            reply("ERR Virtual USB cable is disconnected");
        } else if (line.starts_with("UPLOAD ")) {
            upload(line);
        } else if (line == "DETACH") {
            if (host.request_disconnect(bus)) pending = Pending::Detach;
            else reply("ERR Firmware disconnect unavailable");
        } else {
            transfer(line);
        }
    }

    void upload(const std::string &line) {
        std::istringstream parser(line);
        std::string operation, destination, hex, extra;
        static const std::regex downloadsPath(R"(^A:\\[A-Z]{5}\\([0-9]{8}\.MBA|MBASORT\.LST)$)");
        if (!(parser >> operation >> destination >> hex) || (parser >> extra) ||
            !std::regex_match(destination, downloadsPath) || hex.size() % 2 ||
            hex.find_first_not_of("0123456789abcdef") != std::string::npos) {
            reply("ERR Invalid virtual Downloads upload");
            return;
        }
        std::string local;
        for (size_t i = 0; i < hex.size(); i += 2)
            local.push_back(char(std::stoul(hex.substr(i, 2), nullptr, 16)));
        if (!host.write_file(bus, destination, std::filesystem::path(local))) {
            reply("ERR " + host.status);
            return;
        }
        deadline = std::chrono::steady_clock::now() + std::chrono::seconds(170);
        pending = Pending::Upload;
    }

    void transfer(const std::string &line) {
        std::istringstream parser(line);
        std::string operation, hex, extra;
        uint32_t lba = 0;
        unsigned blocks = 0;
        if (!(parser >> operation >> lba >> blocks) || blocks < 1 || blocks > 8) {
            reply("ERR Invalid virtual USB transfer");
            return;
        }
        const bool write = operation == "WRITE";
        std::vector<uint8_t> data;
        if (write) {
            parser >> hex;
            if (hex.size() != blocks * 1024 ||
                hex.find_first_not_of("0123456789abcdef") != std::string::npos) {
                reply("ERR Invalid virtual USB data");
                return;
            }
            for (size_t i = 0; i < hex.size(); i += 2)
                data.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
        }
        if ((!write && operation != "READ") || (parser >> extra) ||
            !host.start_scsi(bus, lba, write, data, uint16_t(blocks))) {
            reply("ERR Virtual USB transfer unavailable");
            return;
        }
        pending = Pending::Transfer;
    }
};

} // namespace mobigo
