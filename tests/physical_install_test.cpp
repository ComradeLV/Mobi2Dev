#include "connector.h"
#include "macos_disk.h"
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace macos_usb {
struct Request {
    uint64_t identity;
    std::vector<std::string> paths;
    std::string deletion;
};
static std::vector<Request> requests;
ConsoleMedia findConsoleMedia() { return {}; }
std::string mountedPath(const std::string &) { return {}; }
QueryResult queryPhysicalStorage() { return {}; }

// Stop at the session boundary so even a failed backup cannot silently fall through to a write.
SessionResult usePhysicalDownloads(const std::function<void(const SectorTransfer &)> &,
                                   uint64_t identity, const std::vector<std::string> &paths,
                                   const std::string &deletion) {
    requests.push_back({identity, paths, deletion});
    return {"Test session stopped", identity};
}
}

int main() {
    using macos_usb::requests;
    QTemporaryDir dir;
    if (!dir.isValid()) return 1;
    const auto source = dir.filePath("04999998.MBA");
    InstallPlan plan{"GBENG", "old", "new", "04999998.MBA", {}, "Practice", true, 0};
    auto expectSession = [](const BackupResult &result, const std::vector<std::string> &paths) {
        if (result.complete || !result.message.contains("Test session stopped") || requests.size() != 1 ||
            requests.front().identity != 42 || requests.front().paths != paths || !requests.front().deletion.empty())
            throw std::runtime_error("Unexpected session or write permissions");
        requests.clear();
    };
    try {
        if (installPhysicalGame(source, plan, InstallBackup::SkipOnce).complete || !requests.empty())
            throw std::runtime_error("Skipping backup must still require a verified device");
        plan.deviceIdentity = 42;
        expectSession(installPhysicalGame(source, plan), {});
        const auto skipped = installPhysicalGame(source, plan, InstallBackup::SkipOnce);
        expectSession(skipped, {"A:\\GBENG\\MBASORT.LST", "A:\\GBENG\\04999998.MBA"});
        if (!skipped.message.contains("No recovery ZIP"))
            throw std::runtime_error("Skipped backup must be disclosed");
        plan.copyGame = false;
        expectSession(installPhysicalGame(source, plan, InstallBackup::SkipOnce), {"A:\\GBENG\\MBASORT.LST"});
        expectSession(installPhysicalGame(source, plan), {});
        Game game{"04999998.MBA", "1", "GBENG", "Practice", {}, 9000, "old", "header"};
        expectSession(deletePhysicalGame(dir.path(), game, 42), {});
        PartialInstall partial{"GBENG", "old", "04999998.MBA", QByteArray(9000, 0), 4096, 0};
        if (removePhysicalPartial(dir.path(), partial).complete || !requests.empty())
            throw std::runtime_error("Cleanup must require a verified device");
        partial.deviceIdentity = 42;
        expectSession(removePhysicalPartial(dir.path(), partial), {});
        expectSession(restorePhysicalDownloads(dir.filePath("restore.zip"), {{"GBENG"}, "old", {}, 42}), {});
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
