#include "app/MainWindow.h"
#include "app/SurfaceExtensions.h"
#include "base/Log.h"
#include "vk/Instance.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <QVulkanInstance>

#include <cstdlib>
#include <exception>
#include <stdexcept>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("MapCreator");

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption quitAfterOption(
        "quit-after", "Quit after <ms> milliseconds (for automated smoke tests).", "ms");
    parser.addOption(quitAfterOption);
    const QCommandLineOption syncValidationOption(
        "sync-validation", "Enable Vulkan synchronization validation (debug builds, slow).");
    parser.addOption(syncValidationOption);
    parser.process(app);

    try {
        // 1. Our own VkInstance (Qt would otherwise create and own it).
        mc::vk::InstanceConfig config;
        config.extensions = mc::app::requiredSurfaceExtensions();
#ifndef NDEBUG
        config.enableValidation = true;
        config.enableSyncValidation = parser.isSet(syncValidationOption);
#endif
        mc::vk::Instance instance(config);

        // 2. Hand it to Qt, which then only does surface creation for windows.
        //    Qt does not destroy an adopted instance.
        QVulkanInstance qtVulkan;
        qtVulkan.setVkInstance(instance.handle());
        if (!qtVulkan.create())
            throw std::runtime_error("QVulkanInstance::create() failed");

        // 3. The UI. Destruction order (reverse of declaration):
        //    mainWindow (-> render window, releases Vulkan) -> qtVulkan -> instance.
        mc::app::MainWindow mainWindow(qtVulkan);
        mainWindow.show();

        if (parser.isSet(quitAfterOption))
            QTimer::singleShot(parser.value(quitAfterOption).toInt(), &app, &QCoreApplication::quit);

        const int exitCode = QApplication::exec();
        mc::log::info("Shutting down");
        return exitCode;
    } catch (const std::exception& e) {
        mc::log::error("Fatal: {}", e.what());
        return EXIT_FAILURE;
    }
}
