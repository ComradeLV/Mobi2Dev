// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "boot.hpp"
#include "mba_overlay.hpp"
#include "usb_panel.hpp"
#include "video.hpp"
#include <regex>

namespace mobigo {
namespace install_session {

struct DownloadsFiles {
    bool has_game = false;
    std::optional<std::vector<uint8_t>> game;
    std::vector<uint8_t> catalog;
};

inline DownloadsFiles read_downloads(std::vector<uint8_t> &raw, const std::string &region,
                                     const std::string &filename, bool read_game) {
    using namespace mba_overlay_detail;
    const RawNand nand(raw);
    const auto snapshots = find_snapshots(nand.logical);
    const auto newest = std::max_element(snapshots.begin(), snapshots.end(),
        [](const Snapshot &a, const Snapshot &b) { return a.generation < b.generation; });
    const auto root = read_directory(nand.logical, newest->base, 2);
    const auto folder = std::find_if(root.begin(), root.end(),
        [&](const DirectoryEntry &entry) { return entry.is_directory && entry.name == region; });
    if (folder == root.end()) die("Could not find the Downloads region in saved virtual storage");
    const auto entries = read_directory(nand.logical, newest->base, folder->target);
    DownloadsFiles files;
    for (const auto &entry : entries) {
        if (entry.is_directory) continue;
        if (entry.name == "MBASORT.LST") files.catalog = read_file(nand.logical, entry.target);
        else if (entry.name == filename) {
            files.has_game = true;
            if (read_game) files.game = read_file(nand.logical, entry.target);
        }
    }
    return files;
}

class Session {
public:
    Session(const std::filesystem::path &rom, const std::filesystem::path &spi,
            const std::filesystem::path &nand) {
        bus.internal_rom = bytes_to_words(read_file_bytes(rom), false);
        bus.spi.bytes = read_file_bytes(spi);
        bus.nand.bytes = read_file_bytes(nand);
        bus.internal_rom_shadow_low = false;
        bus.internal_rom_fetch_mirror64 = false;
        bus.mmio[0x7ae2 - kMmioBase] = 0x0300;
        bus.set_usb_host_available(true);
        cpu.track_recent_history = false;
        rom_boot(bus, cpu, 0, false);
        cpu.next_progress_print = UINT64_MAX;
    }

    std::vector<uint8_t> &storage() { return bus.nand.bytes; }

    void connect() {
        run(250000000);
        bus.set_usb_host_connected(true);
        const auto limit = cpu.insns + 250000000;
        while (cpu.insns < limit && !bus.usb_enumerated) step();
        if (!bus.usb_enumerated) die("Virtual USB enumeration timed out");
        read_sector(0);
        if (!host.parse_boot_sector()) {
            if (!host.find_fat_partition()) die("Could not find the virtual USB volume");
            read_sector(host.volume_lba);
            if (!host.parse_boot_sector()) die("The virtual USB volume format is unsupported");
        }
        run(5000000);
    }

    void upload(const std::string &path, const std::filesystem::path &source) {
        if (!host.write_file(bus, path, source)) die(path + ": " + host.status);
        finish("FILE UPLOAD COMPLETE");
    }

    void disconnect() {
        if (!host.request_disconnect(bus)) die("Could not disconnect virtual USB");
        finish("DISCONNECT REQUEST SENT");
        run(10000000);
        bus.set_usb_host_connected(false);
        run(60000000);
    }

private:
    Bus bus;
    Cpu cpu{bus};
    UsbHostProtocol host;
    Video video;

    void step() {
        cpu.step();
        if (bus.ppu_go_pending && bus.cycles >= bus.ppu_go_due_cycles)
            video.render_ppu_to_framebuffer(bus);
        if (bus.system_reset_requested || bus.poweroff_requested || cpu.halted)
            die("The virtual console stopped while retrying the USB install");
    }

    void run(uint64_t instructions) {
        const auto limit = cpu.insns + instructions;
        while (cpu.insns < limit) step();
    }

    void finish(std::string_view expected) {
        const auto limit = cpu.insns + 1500000000;
        while (cpu.insns < limit && host.busy()) {
            step();
            if (cpu.insns % 64 == 0) host.poll(bus);
        }
        if (host.busy() || !host.status.starts_with(expected)) die(host.status);
    }

    void read_sector(uint32_t lba) {
        if (!host.start_scsi(bus, lba, false)) die("Could not read the virtual USB boot sector");
        for (size_t i = 0; i < 100000000; ++i) {
            step();
            if (i % 64 != 0) continue;
            const auto result = host.poll_bot(bus);
            if (result > 0) return;
            if (result < 0) die(host.status);
        }
        die("Virtual USB boot sector read timed out");
    }
};

inline int run(int argc, char **argv) {
    if (argc != 11) die("Invalid virtual Downloads recovery request");
    const std::string region(argv[5]), filename(argv[6]);
    if (!std::regex_match(region, std::regex("[A-Z]{5}")) ||
        !std::regex_match(filename, std::regex("[0-9]{8}\\.MBA")))
        die("Invalid virtual Downloads path");
    const auto original = read_file_bytes(argv[8]);
    const auto updated = read_file_bytes(argv[9]);
    const bool copy = std::string_view(argv[10]) == "copy";
    Session session(argv[2], argv[3], argv[4]);
    const auto before = read_downloads(session.storage(), region, filename, !copy);
    if (before.catalog != original || (copy ? before.has_game : before.game != read_file_bytes(argv[7])))
        die("Saved Downloads changed after the install preview");

    const std::string folder = "A:\\" + region + "\\";
    session.connect();
    if (copy) session.upload(folder + filename, argv[7]);
    session.upload(folder + "MBASORT.LST", argv[9]);
    session.disconnect();
    const auto after = read_downloads(session.storage(), region, filename, false);
    if (after.catalog != updated || !after.has_game)
        die("The retried install failed verification in virtual storage");
    write_file_bytes_atomic(argv[4], session.storage());
    return 0;
}

} // namespace install_session
} // namespace mobigo
