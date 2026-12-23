#include "mailbox.h"
#include <QtEndian>
#include <iostream>
#include <stdexcept>

namespace {
// Minimal mailbox for one regional catalog and an optional game. No writes
// are implemented. The cleanup test may explicitly authorize one removal.
template<class Operation>
auto withMailbox(bool listed, QByteArray file, Operation operation, bool allowCleanup = false) {
    const QByteArray catalog = listed ? "0001\r\n04999998.MBA 1\r\n" : "0000\r\n";
    constexpr quint32 base = 2;
    QByteArray reply, opened;
    quint32 offset = 0;
    const SectorTransfer usb = [&](quint32 lba, int blocks, const QByteArray &output) -> QByteArray {
        if (!lba) {
            QByteArray boot(512, 0);
            qToLittleEndian<quint16>(512, boot.data() + 11);
            boot[14] = boot[16] = boot[22] = 1;
            boot.replace(54, 8, "FAT16   ");
            qToLittleEndian<quint16>(0xaa55, boot.data() + 510);
            return boot;
        }
        if (lba == base + 0x3d28 || lba == base + 0x3d2a) return {};
        if (lba == base + 0x3b00) {
            const auto data = reply.leftJustified(blocks * 512, 0, true);
            reply.clear();
            return data;
        }
        if (lba != base + 0x3c00 || output.size() != 512) throw std::runtime_error("Unexpected USB transfer");
        reply.fill(0, 512);
        const auto entry = [&](int row, const QByteArray &name, int kind, int size) {
            const int pos = 28 * row;
            reply.replace(pos + 4, name.size(), name);
            reply[pos + 18] = char(kind);
            qToLittleEndian<quint32>(size, reply.data() + pos + 24);
        };
        const auto path = QByteArray(output.constData() + 4);
        switch (qFromLittleEndian<quint32>(output.constData())) {
        case 6:
            if (path == "A:\\") {
                entry(0, "GBENG", 2, 0);
                reply[29] = char(0x80);
            } else {
                entry(0, "MBASORT.LST", 1, catalog.size());
                if (!file.isNull()) entry(1, "04999998.MBA", 1, file.size());
                reply[file.isNull() ? 29 : 57] = char(0x80);
            }
            break;
        case 2:
            if (output[46] != 1) throw std::runtime_error("Preview attempted a write");
            opened = path.endsWith("MBASORT.LST") ? catalog : file;
            reply[0] = 1;
            break;
        case 3: reply = opened.mid(offset); break;
        case 5: break;
        case 0x0c: offset = qFromLittleEndian<quint32>(output.constData() + 4); break;
        case 0x10:
            if (path != "A:\\GBENG\\04999998.MBA") throw std::runtime_error("Wrong target");
            reply[0] = file.isNull() ? 0 : 1;
            break;
        case 8:
            if (!allowCleanup || listed || file.isNull() || path != "A:\\GBENG\\04999998.MBA")
                throw std::runtime_error("Unexpected deletion");
            file = QByteArray{};
            allowCleanup = false;
            break;
        case 0x11:
            qToLittleEndian<quint32>(100000, reply.data() + 4);
            qToLittleEndian<quint32>(90000, reply.data() + 8);
            break;
        default: throw std::runtime_error("Unexpected mailbox command");
        }
        return {};
    };
    return operation(usb);
}

InstallPlan preview(const QByteArray &game, bool listed, const QByteArray &file) {
    return withMailbox(listed, file, [&](const SectorTransfer &usb) {
        return previewLiveInstall(usb, game, 16384);
    });
}
}

int main() {
    QByteArray game(9000, 0);
    game.replace(0, 8, "bM_gbMQa");
    qToLittleEndian<quint32>(4500, game.data() + 8);
    qToLittleEndian<quint32>(4999998, game.data() + 16);
    qToLittleEndian<quint16>(0x7703, game.data() + 60);
    auto blocked = [&](bool listed, const QByteArray &file, const QByteArray &reason) {
        try {
            preview(game, listed, file);
        } catch (const std::runtime_error &error) {
            if (QByteArray(error.what()).contains(reason)) return;
            throw;
        }
        throw std::runtime_error("Conflict was accepted");
    };
    try {
        blocked(true, {}, "file is missing");
        blocked(false, game.left(4096), "Console: 4096 bytes. Selected MBA: 9000 bytes.");
        blocked(false, QByteArray(""), "Console: 0 bytes.");
        auto different = game;
        different.back() = 1;
        blocked(false, different, "absent from the Games menu");
        blocked(true, different, "SHA-256 prefixes");
        const auto inspect = [&](const SectorTransfer &usb) { return previewInstallOrCleanup(usb, game, 16384); };
        const auto partial = withMailbox(false, game.left(4096), inspect);
        if (!partial.partial || partial.plan || partial.partial->partialBytes != 4096)
            throw std::runtime_error("Expected cleanup only");
        auto clipped = game.left(4096);
        clipped.back() = 1;
        const auto cleanup = [&](const SectorTransfer &usb) {
            removeLivePartial(usb, *partial.partial, 16384);
        };
        auto mustRefuse = [](auto action, const QByteArray &reason) {
            try {
                action();
            } catch (const std::runtime_error &error) {
                if (QByteArray(error.what()).contains(reason)) return;
                throw;
            }
            throw std::runtime_error("Unsafe cleanup accepted");
        };
        mustRefuse([&] { withMailbox(false, clipped, inspect); }, "already uses");
        mustRefuse([&] { withMailbox(true, game.left(4096), inspect); }, "already uses");
        mustRefuse([&] { withMailbox(false, clipped, cleanup); }, "Cleanup blocked");
        mustRefuse([&] { withMailbox(true, game.left(4096), cleanup); }, "changed");
        withMailbox(false, game.left(4096), cleanup, true);
        const auto plan = preview(game, false, game);
        if (plan.copyGame || plan.proposedCatalog != "0001\r\n04999998.MBA 1\r\n")
            throw std::runtime_error("Identical unlisted file must only need a menu entry");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
